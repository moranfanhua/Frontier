#include "World/RTSWorldPreview.h"
#include "World/RTSWorldImage.h"
#include "World/RTSSpace.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSRelic.h"
#include "Buildings/ResourceNode.h"
#include "Buildings/Extractor.h"
#include "Buildings/RTSConstructionSite.h"
#include "Units/RTSUnit.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void ARTSWorldPreview::Survey(APlayerController* PC)
{
	using namespace RTSWorld;
	auto* Player = PC->GetPlayerState<ARTSPlayerState>();
	for (auto& Cell : Sight)
		if (Cell == 2)
			Cell = 1;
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
		const int32 Range = Unit ? (Unit->GetUnitType() == ERTSUnitType::Scout ? 8 : 5) : 6;
		const int32 Id = Index(Actor->GetActorLocation());
		for (int32 X = -Range; X <= Range; ++X)
			for (int32 Y = -Range; Y <= Range; ++Y)
				if (X * X + Y * Y <= Range * Range)
					Sight[CellIndex(Id % Cells + X, Id / Cells + Y)] = 2;
	}
}

bool ARTSWorldPreview::Concealed(const AActor* Actor) const
{
	if (!Actor || Actor->IsA<ARTSRelic>())
		return false;
	if (Actor->IsA<AResourceNode>() && !Actor->IsA<ARTSConstructionSite>())
		return !Known(Actor->GetActorLocation());
	const auto* Team = Actor->FindComponentByClass<URTSOwnershipComponent>();
	return Team && Team->HasValidPlayer() && Team->GetTeamID() != 0 && !Visible(Actor->GetActorLocation());
}

void ARTSWorldPreview::IgnoreImages(FCollisionQueryParams& Query, const AActor* Actor) const
{
	if (auto* List = Images.Find(const_cast<AActor*>(Actor)))
		for (auto Ref : *List)
			if (Ref.IsValid())
				Query.AddIgnoredActor(Ref.Get());
}

void ARTSWorldPreview::UpdateImages(APlayerController* PC)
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
		if (!Source)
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

void ARTSWorldPreview::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	auto* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->GetPawn() || Sight.IsEmpty())
		return;
	if (GetWorld()->GetTimeSeconds() >= NextSurvey)
	{
		Survey(PC);
		NextSurvey = GetWorld()->GetTimeSeconds() + .15f;
	}
	UpdateImages(PC);
}
