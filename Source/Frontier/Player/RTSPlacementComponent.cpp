#include "RTSPlacementComponent.h"
#include "Buildings/RTSMilitary.h"
#include "World/RTSSpace.h"
#include "World/RTSWorldMap.h"
#include "Match/RTSVictory.h"
#include "Match/RTSGameMode.h"
#include "Buildings/RTSResearchLab.h"
#include "RTSPlayerController.h"
#include "RTSSelectionComponent.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSIndustry.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSBuilderComponent.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSRelic.h"
#include "Units/RTSUnit.h"
#include "Engine/EngineTypes.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"

URTSPlacementComponent::URTSPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Catalog = {ARTSPlanter::StaticClass(),       ARTSHouse::StaticClass(),     ARTSResearchLab::StaticClass(),
	           ARTSGreenhouse::StaticClass(),    ARTSGranary::StaticClass(),   ARTSTower::StaticClass(),
	           ARTSFoundry::StaticClass(),       ARTSPump::StaticClass(),      ARTSWorkshop::StaticClass(),
	           ARTSGenerator::StaticClass(),     ARTSWarehouse::StaticClass(), ARTSShaper::StaticClass(),
	           ARTSPurifier::StaticClass(),      ARTSPackager::StaticClass(),  ARTSReactor::StaticClass(),
	           ARTSTurbine::StaticClass(),       ARTSDepot::StaticClass(),     ARTSSpaceport::StaticClass(),
	           ARTSObservatory::StaticClass(),   ARTSAscender::StaticClass(),  ARTSBarracks::StaticClass(),
	           ARTSVehicleFactory::StaticClass()};
}

ARTSUnit* URTSPlacementComponent::BuilderFor(FVector Point) const
{
	auto* PC = GetOwner<ARTSPlayerController>();
	if (!PC || !PC->HasAuthority() || PC->IsBattlefieldLocked() || PC->IsFoundationWindowOpen())
		return nullptr;
	ARTSUnit* Best = nullptr;
	for (auto Ref : PC->FindComponentByClass<URTSSelectionComponent>()->GetUnits())
	{
		auto* Unit = Ref.Get();
		if (!PC->CanControlActor(Unit) || Unit->IsConstructing() || !Unit->FindComponentByClass<URTSBuilderComponent>())
			continue;
		if (!Best || RTSWorld::Squared(GetWorld(), Unit->GetActorLocation(), Point) <
		                 RTSWorld::Squared(GetWorld(), Best->GetActorLocation(), Point))
			Best = Unit;
	}
	return Best;
}

FString URTSPlacementComponent::Check(const ARTSConstructionSite* Type, ARTSUnit* Worker, FVector& Center,
                                      FRotator Rotation) const
{
	if (!Worker || !Type || Center.ContainsNaN())
		return TEXT("请选择可用工人");
	auto* PC = GetOwner<ARTSPlayerController>();
	auto* Account = PC->GetPlayerState<ARTSPlayerState>();
	if (!Account || !Account->GetResearch()->Has(Type->Unlock))
		return TEXT("需要前置科技");
	auto* World = GetWorld();
	FString Reason;
	if (auto* Mode = World->GetAuthGameMode<ARTSGameMode>();
	    Mode && !Mode->Victory->BuildingAllowed(Type, Center, Reason))
		return Reason;
	const FVector Half = Type->HalfSize();
	if (auto* Map = RTSWorld::Map(World); Map && !Map->Visible(Center))
		return TEXT("需要己方视野");
	FCollisionQueryParams Query;
	for (TActorIterator<ARTSUnit> It(World); It; ++It)
		RTSWorld::Ignore(Query, *It);
	// 中心、四角、四边都必须落在合法地面。
	double Lowest = DBL_MAX, Highest = -DBL_MAX;
	for (int32 i = -1; i <= 1; ++i)
		for (int32 j = -1; j <= 1; ++j)
		{
			const FVector Pos = Center + Rotation.RotateVector({i * Half.X, j * Half.Y, 0});
			if (auto* Surface = RTSWorld::Map(World);
			    Surface && Surface->Layout.Tiles[RTSWorld::Index(Pos)] == RTSWorld::Forest)
				return TEXT("林地无法建造");
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Pos + FVector(0, 0, 500), Pos - FVector(0, 0, 500),
			                                     ECC_Visibility, Query) ||
			    !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(TEXT("RTSGround")))
				return TEXT("需要完整空地");
			if (Hit.ImpactNormal.Z < .985)
				return TEXT("坡度过大");
			Lowest = FMath::Min(Lowest, Hit.ImpactPoint.Z);
			Highest = FMath::Max(Highest, Hit.ImpactPoint.Z);
		}
	if (Highest - Lowest > 10)
		return TEXT("地面高差过大");
	Center.Z = Highest;
	// 使用与最终实体一致的旋转盒，检查采样点之间的细墙、矿点和未开工地基。
	TArray<FOverlapResult> Hits;
	World->OverlapMultiByObjectType(Hits, Center + FVector(0, 0, Half.Z + 1), Rotation.Quaternion(),
	                                FCollisionObjectQueryParams::AllObjects,
	                                FCollisionShape::MakeBox(Half + FVector(4, 4, 0)));
	for (const auto& Hit : Hits)
	{
		auto* Other = RTSWorld::Resolve(Hit.GetActor());
		if (!Other || Other->ActorHasTag(TEXT("RTSGround")))
			continue;
		if (auto* Unit = Cast<ARTSUnit>(Other))
		{
			if (Unit->IsHidden() || Unit->IsDead())
				continue;
			if (!PC->CanControlActor(Unit))
				return TEXT("敌方或中立单位占用");
			if (Unit->IsConstructing())
				return TEXT("正在施工的工人占用");
			continue;
		}
		if (Other->IsA<ARTSWorldMap>() || Other->IsA<AResourceNode>() || Other->IsA<ARTSFoundation>() ||
		    Other->IsA<ARTSRelic>() ||
		    (Hit.Component.IsValid() && Hit.Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block))
			return TEXT("与建筑或障碍重叠");
	}
	for (TActorIterator<ARTSFoundation> It(World); It; ++It)
	{
		const FVector Gap =
		    Rotation.UnrotateVector(RTSWorld::Delta(World, Center, It->GetUnitSpawnLocation())).GetAbs() - Half;
		if (Gap.X < 160 && Gap.Y < 160)
			return TEXT("请保留基地出口");
	}
	FVector Stand;
	if (!ARTSConstructionSite::FindStand(Worker, Center, Rotation, Half, Stand))
		return TEXT("工人无法抵达");
	return {};
}

ARTSConstructionSite* URTSPlacementComponent::PlaceAt(int32 Index, FVector Point, int32 Turns)
{
	if (!Catalog.IsValidIndex(Index) || !Catalog[Index])
		return nullptr;
	auto* PC = GetOwner<ARTSPlayerController>();
	auto* P = PC->GetPlayerState<ARTSPlayerState>();
	Point = RTSWorld::Canonical(GetWorld(), Point);
	auto* Worker = BuilderFor(Point);
	const FRotator Rot(0, (Turns % 4) * 90, 0);
	auto* Type = Catalog[Index].GetDefaultObject();
	const FString Error = Check(Type, Worker, Point, Rot);
	if (!Error.IsEmpty() || !P || !P->CanPay(Type->Quote(P->GetResearch())))
	{
		Status = FText::FromString(
		    Error.IsEmpty() && P ? TEXT("缺 ") + P->Missing(Type->Quote(P->GetResearch())).Describe() : Error);
		return nullptr;
	}
	auto* Site = GetWorld()->SpawnActor<ARTSConstructionSite>(Catalog[Index], Point, Rot);
	if (!Site)
		return nullptr;
	auto* Builder = Worker->FindComponentByClass<URTSBuilderComponent>();
	if (!Site->Plan(P) || !IsValid(Builder) || !Builder->TryBuildExtractorCommand(P, Site))
	{
		if (IsValid(Site))
			Site->Destroy();
		Status = FText::FromString(TEXT("工人未能接单"));
		return nullptr;
	}
	return Site;
}

void URTSPlacementComponent::Open()
{
	if (bActive)
	{
		Cancel();
		return;
	}
	if (!BuilderFor(FVector::ZeroVector))
		return;
	bActive = true;
	GetOwner<ARTSPlayerController>()->FindComponentByClass<URTSSelectionComponent>()->CancelDrag();
	Status = FText::GetEmpty();
}
void URTSPlacementComponent::Choose(int32 Index)
{
	if (!bActive || !Catalog.IsValidIndex(Index) || !Catalog[Index])
		return;
	auto* P = GetOwner<ARTSPlayerController>()->GetPlayerState<ARTSPlayerState>();
	if (!P || !P->GetResearch()->Has(Catalog[Index].GetDefaultObject()->Unlock))
	{
		Status = FText::FromString(TEXT("需要前置科技"));
		return;
	}
	if (Preview.IsValid())
		Preview->Destroy();
	Choice = Index;
	QuarterTurns = 0;
	Preview = GetWorld()->SpawnActor<ARTSConstructionSite>(Catalog[Index], FVector(0, 0, -5000), FRotator::ZeroRotator);
	if (!Preview.IsValid())
	{
		Cancel();
		return;
	}
	Preview->SetActorEnableCollision(false);
	Preview->SetCanBeDamaged(false);
	Preview->SetActorHiddenInGame(true);
	NextCheck = 0;
	UpdateCursor();
}
void URTSPlacementComponent::Rotate()
{
	if (Preview.IsValid())
	{
		QuarterTurns = (QuarterTurns + 1) % 4;
		NextCheck = 0;
		UpdateCursor();
	}
}
void URTSPlacementComponent::UpdateCursor(bool bConfirm)
{
	if (!bActive)
		return;
	auto* PC = GetOwner<ARTSPlayerController>();
	if (!BuilderFor(FVector::ZeroVector))
	{
		Cancel();
		return;
	}
	if (!Preview.IsValid())
		return;
	FHitResult Hit;
	if (!PC->GetHitResultUnderCursorByChannel(UEngineTypes::ConvertToTraceType(ECC_Visibility), false, Hit))
	{
		Preview->SetActorHiddenInGame(true);
		Status = FText::FromString(TEXT("请指向地面"));
		return;
	}
	FVector Point = Hit.ImpactPoint;
	if (bConfirm)
	{
		if (PlaceAt(Choice, Point, QuarterTurns))
			Cancel();
		return;
	}
	UpdatePreviewAt(Point);
}
void URTSPlacementComponent::UpdatePreviewAt(FVector Point)
{
	auto* PC = GetOwner<ARTSPlayerController>();
	const FRotator Rot(0, 90 * QuarterTurns, 0);
	Preview->SetActorHiddenInGame(false);
	Preview->SetActorLocationAndRotation(Point, Rot);
	// 预览跟随真实时间，战术暂停期间也要重新检查落点。
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now < NextCheck)
		return;
	NextCheck = Now + .075;
	const FString Error = Check(Preview.Get(), BuilderFor(Point), Point, Rot);
	auto* P = PC->GetPlayerState<ARTSPlayerState>();
	auto lack = P->Missing(Preview->Quote(P->GetResearch()));
	const bool Funds = lack.Empty();
	Preview->SetPreview(Error.IsEmpty(), Funds);
	Status = !Error.IsEmpty() ? FText::FromString(Error)
	         : Funds          ? FText::GetEmpty()
	                          : FText::FromString(TEXT("缺 ") + lack.Describe());
}
void URTSPlacementComponent::Cancel()
{
	bActive = false;
	if (Preview.IsValid())
		Preview->Destroy();
	Preview.Reset();
	Choice = INDEX_NONE;
	Status = FText::GetEmpty();
}
void URTSPlacementComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Cancel();
	Super::EndPlay(Reason);
}
void URTSPlacementComponent::Demolish()
{
	auto* PC = GetOwner<ARTSPlayerController>();
	if (bActive || !PC->HasAuthority() || PC->IsBattlefieldLocked() || PC->IsFoundationWindowOpen())
		return;
	auto* Site = Cast<ARTSConstructionSite>(PC->FindComponentByClass<URTSSelectionComponent>()->GetNonUnit());
	if (Site && PC->CanControlActor(Site))
		Site->Destroy();
}
