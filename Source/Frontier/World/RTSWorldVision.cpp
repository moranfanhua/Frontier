#include "World/RTSWorldMap.h"
#include "Match/RTSSession.h"
#include "World/RTSWorldImage.h"
#include "World/RTSSpace.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSRelic.h"
#include "Buildings/ResourceNode.h"
#include "Buildings/Extractor.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSResearchLab.h"
#include "Units/RTSUnitDefinition.h"
#include "Buildings/RTSConstructionSite.h"
#include "Units/RTSUnit.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Texture2D.h"
#include "Misc/App.h"

void ARTSWorldMap::Survey(APlayerController* PC)
{
	using namespace RTSWorld;
	auto* Player = PC->GetPlayerState<ARTSPlayerState>();
	for (auto& Cell : Sight)
		if (Cell == 2)
			Cell = 1;
	if (auto* Session = URTSGameInstance::Get(GetWorld()); Session && !Session->Rules.Fog)
		Sight.Init(2, Cells * Cells);
	Objects.Reset();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		auto* Actor = *It;
		auto* Team = Actor->FindComponentByClass<URTSOwnershipComponent>();
		if (!Team && !Actor->IsA<AResourceNode>() && !Actor->IsA<ARTSRelic>() && !Actor->IsA<AExtractor>())
			continue;
		if (auto* Site = Cast<ARTSConstructionSite>(Actor); Site && (!Team || !Team->HasValidPlayer()))
			continue;
		Objects.Add(Actor);
		if (!Team || !Team->IsFriendlyTo(Player) || Actor->IsHidden())
			continue;
		auto* Unit = Cast<ARTSUnit>(Actor);
		if (Unit && Unit->IsDead())
			continue;
		if (auto* Site = Cast<ARTSConstructionSite>(Actor); Site && !Site->IsBuilt())
			continue;
		const int32 Radius = Unit ? (Unit->GetDefinition() ? Unit->GetDefinition()->SightCells : 0)
		                     : Actor->IsA<ARTSFoundation>() ? Vision->Foundation
		                     : Actor->IsA<ARTSTower>()      ? Vision->Tower
		                                                    : Vision->Standard;
		const int32 Range = FMath::Clamp(Radius, 0, Cells / 2);
		if (!Range)
			continue;
		const int32 Id = Index(Actor->GetActorLocation());
		for (int32 X = -Range; X <= Range; ++X)
			for (int32 Y = -Range; Y <= Range; ++Y)
				if (X * X + Y * Y <= Range * Range)
					Sight[CellIndex(Id % Cells + X, Id / Cells + Y)] = 2;
	}
}

void ARTSWorldMap::UploadFog()
{
	using namespace RTSWorld;
	if (Sight == UploadedSight)
		return;
	// 渲染线程异步消费像素，上传完成前由清理回调持有快照。
	auto Pixels = MakeShared<TArray<FColor>, ESPMode::ThreadSafe>();
	Pixels->Reserve(Sight.Num());
	for (uint8 State : Sight)
		Pixels->Emplace(255, 255, 255, State == 0 ? 246 : State == 1 ? 125 : 0);
	auto* Data = reinterpret_cast<uint8*>(Pixels->GetData());
	if (!FogTexture)
	{
		FogTexture = UTexture2D::CreateTransient(Cells, Cells, PF_B8G8R8A8, NAME_None,
		                                         TConstArrayView64<uint8>(Data, Pixels->Num() * sizeof(FColor)));
		FogTexture->SRGB = false;
		FogTexture->NeverStream = true;
		FogTexture->AddressX = TA_Wrap;
		FogTexture->AddressY = TA_Wrap;
		FogTexture->Filter = TF_Bilinear;
		FogTexture->UpdateResource();
	}
	else if (FApp::CanEverRender())
	{
		if (!FogTexture->GetResource())
			return;
		static const FUpdateTextureRegion2D Region(0, 0, 0, 0, Cells, Cells);
		FogTexture->UpdateTextureRegions(0, 1, &Region, Cells * sizeof(FColor), sizeof(FColor), Data,
		                                 [Pixels](uint8*, const FUpdateTextureRegion2D*) {});
	}
	UploadedSight = Sight;
}

bool ARTSWorldMap::Concealed(const AActor* Actor) const
{
	if (!Actor || Actor->IsA<ARTSRelic>())
		return false;
	if (Actor->IsA<AResourceNode>() && !Actor->IsA<ARTSConstructionSite>())
		return !Known(Actor->GetActorLocation());
	const auto* Team = Actor->FindComponentByClass<URTSOwnershipComponent>();
	return Team && Team->HasValidPlayer() && Team->GetTeamID() != 0 && !Visible(Actor->GetActorLocation());
}

void ARTSWorldMap::IgnoreImages(FCollisionQueryParams& Query, const AActor* Actor) const
{
	if (auto* List = Images.Find(const_cast<AActor*>(Actor)))
		for (auto Ref : *List)
			if (Ref.IsValid())
				Query.AddIgnoredActor(Ref.Get());
}

void ARTSWorldMap::UpdateImages(APlayerController* PC, bool bRefreshStatic)
{
	using namespace RTSWorld;
	auto Hide = [PC](AActor* Item, bool Hidden)
	{
		if (Hidden)
			PC->HiddenActors.AddUnique(Item);
		else
			PC->HiddenActors.RemoveSingleSwap(Item);
	};
	const FVector Eye = PC->GetPawn()->GetActorLocation();
	for (auto Ref : Objects)
	{
		AActor* Source = Ref.Get();
		if (!Source || (!bRefreshStatic && !Source->IsA<ARTSUnit>()))
			continue;
		const bool Hidden = Concealed(Source);
		Hide(Source, Hidden);
		auto& List = Images.FindOrAdd(Source);
		int32 Used = 0;
		auto Add = [&](FVector Offset)
		{
			if (!List.IsValidIndex(Used))
				List.AddDefaulted();
			auto& Image = List[Used++];
			if (!Image.IsValid())
			{
				FActorSpawnParameters Params;
				Params.Owner = Source;
				Image = GetWorld()->SpawnActor<ARTSWorldImage>(Params);
			}
			if (Image.IsValid())
			{
				Image->Sync(Source, Offset);
				Hide(Image.Get(), Hidden);
			}
		};
		const FVector At = Source->GetActorLocation();
		if (Source->IsA<ARTSUnit>())
		{
			const FVector View = Eye + ShortestDelta(Eye, At);
			if (!Hidden && !View.Equals(At, .01) && (View - Eye).SizeSquared2D() < FMath::Square(9500.))
				Add(View - At);
		}
		else
		{
			for (int32 X = -1; X <= 1; ++X)
				for (int32 Y = -1; Y <= 1; ++Y)
				{
					FVector Offset(X * Side, Y * Side, 0);
					if ((X || Y) && (At + Offset).GetAbsMax() <= 35000)
						Add(Offset);
				}
		}
		while (List.Num() > Used)
			if (auto* Extra = List.Pop().Get())
			{
				Hide(Extra, false);
				Extra->Destroy();
			}
	}
	for (auto It = Images.CreateIterator(); It; ++It)
		if (!It.Key().IsValid())
		{
			for (auto Image : It.Value())
				if (Image.IsValid())
				{
					Hide(Image.Get(), false);
					Image->Destroy();
				}
			It.RemoveCurrent();
		}
}

void ARTSWorldMap::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FinishGround();
	auto* PC = GetWorld()->GetFirstPlayerController();
	if (GetWorld()->IsPaused())
	{
		// 战术暂停只同步镜头附近的周期镜像，不重新调查视野或推进迷雾。
		const auto* Session = URTSGameInstance::Get(GetWorld());
		if (Session && Session->Tactical && !Session->Open && PC && PC->GetPawn() && !Sight.IsEmpty())
			UpdateImages(PC, false);
		return;
	}
	if (!PC || !PC->GetPawn() || Sight.IsEmpty())
		return;
	const bool bRefreshStatic = GetWorld()->GetTimeSeconds() >= NextSurvey;
	if (bRefreshStatic)
	{
		Survey(PC);
		UploadFog();
		NextSurvey = GetWorld()->GetTimeSeconds() + .15f;
	}
	UpdateImages(PC, bRefreshStatic);
}
