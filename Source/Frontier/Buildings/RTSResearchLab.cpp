#include "RTSResearchLab.h"
#include "World/RTSSpace.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPopulationGrowthComponent.h"
#include "Player/RTSSelectionComponent.h"
#include "Units/RTSUnit.h"
#include "Combat/RTSHealthComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "EngineUtils.h"

ARTSResearchLab::ARTSResearchLab()
{
	NameText = TEXT("研究所");
	Health->SetDefaultHealth(350);
	Watts = 6;
	BuildCost = 60;
	BuildSeconds = 20;
	Size = {220, 200};
	UpgradeTech = ERTSTech::Instruments;
	Part(TEXT("Office"), {0, 0, 52}, {208, 188, 88}, {.13f, .17f, .29f});
	Part(TEXT("Band"), {0, 0, 89}, {214, 194, 12}, {.08f, .95f, 1.f});
	Part(TEXT("Deck"), {0, 0, 105}, {184, 164, 19}, {.38f, .55f, .65f});
	Part(TEXT("Core"), {0, 0, 140}, {52, 52, 58}, {.3f, .12f, .95f});
}
void ARTSWorkplace::Completed(ARTSPlayerState* Account)
{
	Account->GetResearch()->Register(this);
}
bool ARTSWorkplace::Contains(ARTSUnit* Person) const
{
	return People.Contains(Person) || Arrivals.Contains(Person);
}
int32 ARTSWorkplace::Staff() const
{
	int32 N = 0;
	for (auto Ref : People)
		if (Ref.IsValid() && !Ref->IsDead())
			++N;
	return N;
}
bool ARTSWorkplace::Assign(ARTSUnit* Person, ARTSPlayerState* Account)
{
	if (!HasAuthority() || !IsBuilt() || !IsValid(Account) || !BelongsTo(Account) || !IsValid(Person) ||
	    Person->IsHidden() || Person->IsDead() || Person->GetUnitType() != ERTSUnitType::Civilian ||
	    URTSResearchComponent::For(Person) != Account->GetResearch() || Contains(Person) ||
	    Staff() + Incoming() >= Seats() || !Cast<AAIController>(Person->GetController()))
		return false;
	FVector Stand;
	if (!FindStand(Person, GetActorLocation(), GetActorRotation(), HalfSize(), Stand))
		return false;
	Person->MoveToLocationCommand(Stand);
	Arrivals.Add(Person, GetWorld()->GetTimeSeconds() + 45.);
	Person->OnCommandInterrupted.AddUObject(this, &ARTSWorkplace::CancelArrival, Person);
	if (!GetWorldTimerManager().IsTimerActive(Doors))
		GetWorldTimerManager().SetTimer(Doors, this, &ARTSWorkplace::Admit, .2f, true);
	Account->RefreshStaff();
	return true;
}
void ARTSWorkplace::CancelArrival(ARTSUnit* Person)
{
	if (Arrivals.Remove(Person))
	{
		Person->OnCommandInterrupted.RemoveAll(this);
		if (auto* Info = FindComponentByClass<URTSOwnershipComponent>())
			if (auto* P = Info->GetOwningPlayerState())
				P->RefreshStaff();
	}
}
void ARTSWorkplace::Admit()
{
	auto* P = FindComponentByClass<URTSOwnershipComponent>()->GetOwningPlayerState();
	if (!IsValid(P))
		return;
	TArray<TWeakObjectPtr<ARTSUnit>> Pending;
	Arrivals.GetKeys(Pending);
	for (auto Ref : Pending)
	{
		auto* Person = Ref.Get();
		if (!Person)
		{
			Arrivals.Remove(Ref);
			continue;
		}
		if (Person->IsDead() || Person->IsHidden() || URTSResearchComponent::For(Person) != P->GetResearch() ||
		    GetWorld()->GetTimeSeconds() > Arrivals.FindRef(Ref))
		{
			CancelArrival(Person);
			continue;
		}
		auto* Move = Person->GetCharacterMovement();
		if (!InReach(Move->GetFeetLocation()))
		{
			// 出口拥堵时重复向同一站位移动可能一直被挡。派遣未被取消时，先交替尝试两侧短距离让行。
			auto* AI = Cast<AAIController>(Person->GetController());
			double TravelSeconds = GetWorld()->GetTimeSeconds() - (Arrivals.FindRef(Ref) - 45.);
			if (AI && TravelSeconds > 1. && Move->Velocity.SizeSquared2D() < 25.)
			{
				const auto Step = FMath::RoundToInt(TravelSeconds * 5.);
				if (Step % 15 == 10)
				{
					const FVector Feet = Move->GetFeetLocation();
					const FVector Side = RTSWorld::Delta(GetWorld(), Feet, GetActorLocation())
					                         .GetSafeNormal2D()
					                         .RotateAngleAxis((Step / 15) % 2 ? 90. : -90., FVector::UpVector);
					AI->MoveToLocation(Feet + Side * 160., 20.f, false, true, true, false, nullptr, false);
				}
				else if (Step % 15 == 0 || (Step % 5 == 0 && AI->GetMoveStatus() == EPathFollowingStatus::Idle))
				{
					FVector Stand;
					if (FindStand(Person, GetActorLocation(), GetActorRotation(), HalfSize(), Stand))
						AI->MoveToLocation(RTSWorld::Prepare(Person, Stand), 20.f, false, true, true, false, nullptr,
						                   false);
				}
			}
			continue;
		}
		Person->OnCommandInterrupted.RemoveAll(this);
		Arrivals.Remove(Ref);
		People.Add(Ref);
		if (auto* AI = Cast<AAIController>(Person->GetController()))
			AI->StopMovement();
		Move->StopMovementImmediately();
		Move->DisableMovement();
		Person->SetRTSSelected(false);
		Person->SetActorHiddenInGame(true);
		Person->SetActorEnableCollision(false);
		Person->SetCanBeDamaged(false);
		if (auto* PC = Cast<APlayerController>(P->GetOwner()))
			if (auto* Sel = PC->FindComponentByClass<URTSSelectionComponent>())
				Sel->CleanupInvalidUnits();
		P->RefreshStaff();
	}
	if (Arrivals.IsEmpty())
		GetWorldTimerManager().ClearTimer(Doors);
}
void ARTSWorkplace::Release(ARTSUnit* Person)
{
	if (!IsValid(Person))
		return;
	CancelArrival(Person);
	if (!People.Remove(Person) || Person->IsDead())
		return;
	// 入楼时保留了真实的门外位置，优先在附近寻找无碰撞出口。
	Person->SetActorEnableCollision(true);
	FVector Goal = Person->GetActorLocation();
	FRotator Rot = Person->GetActorRotation();
	if (GetWorld()->FindTeleportSpot(Person, Goal, Rot))
		Person->SetActorLocation(Goal, false, nullptr, ETeleportType::TeleportPhysics);
	Person->SetActorHiddenInGame(false);
	Person->SetCanBeDamaged(true);
	Person->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (auto* P = FindComponentByClass<URTSOwnershipComponent>()->GetOwningPlayerState())
		P->RefreshStaff();
}
void ARTSWorkplace::Withdraw()
{
	if (!HasAuthority())
		return;
	for (auto Ref : People)
		if (Ref.IsValid())
		{
			Release(Ref.Get());
			return;
		}
	for (auto Pair : Arrivals)
		if (Pair.Key.IsValid())
		{
			Release(Pair.Key.Get());
			return;
		}
}
void ARTSWorkplace::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(Doors);
	if (auto* P = FindComponentByClass<URTSOwnershipComponent>()->GetOwningPlayerState())
		P->GetResearch()->Unregister(this);
	if (Reason == EEndPlayReason::Destroyed)
	{
		auto Copy = People;
		for (auto Pair : Arrivals)
			Copy.Add(Pair.Key);
		for (auto Ref : Copy)
			Release(Ref.Get());
	}
	Super::EndPlay(Reason);
}
ARTSGreenhouse::ARTSGreenhouse()
{
	NameText = TEXT("温室");
	Watts = 6;
	Materials.Metal = 2;
	BuildCost = 65;
	BuildSeconds = 20;
	IncomeAmount = 4;
	Size = {200, 180};
	Unlock = ERTSTech::Greenhouse;
	for (int32 i = 0; i < 2; ++i)
		Part(i ? TEXT("RailA") : TEXT("RailB"), {i ? 88. : -88., 0, 48}, {14, 172, 80}, {.02f, .65f, .5f});
}
ARTSGranary::ARTSGranary()
{
	NameText = TEXT("粮仓");
	BuildCost = 35;
	BuildSeconds = 12;
	Unlock = ERTSTech::Storage;
	UpgradeTech = ERTSTech::Ecology;
	Part(TEXT("Tank"), {0, 0, 65}, {135, 135, 112}, {.74f, .45f, .08f});
	Part(TEXT("Cap"), {0, 0, 127}, {144, 144, 14}, {.17f, .21f, .25f});
}
void ARTSGranary::Completed(ARTSPlayerState* Account)
{
	CapacityBonus = Account->GetResearch()->Has(ERTSTech::Preservation) ? 100 : 0;
	Account->GetGrowth()->ChangeStorage(150 + CapacityBonus);
}
void ARTSGranary::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsBuilt() && Reason == EEndPlayReason::Destroyed)
		if (auto* P = FindComponentByClass<URTSOwnershipComponent>()->GetOwningPlayerState())
			P->GetGrowth()->ChangeStorage((IsUpgraded() ? -300 : -150) - CapacityBonus);
	Super::EndPlay(Reason);
}
ARTSTower::ARTSTower()
{
	NameText = TEXT("防御塔");
	BuildCost = 60;
	BuildSeconds = 18;
	Unlock = ERTSTech::Defense;
	UpgradeTech = ERTSTech::Targeting;
	Part(TEXT("Fort"), {0, 0, 75}, {94, 94, 135}, {.085f, .14f, .21f});
	Part(TEXT("Turret"), {0, 0, 141}, {124, 124, 32}, {.83f, .24f, .075f});
}
void ARTSTower::Completed(ARTSPlayerState* Account)
{
	GetWorldTimerManager().SetTimer(FireTimer, this, &ARTSTower::Fire, 1.f, true);
}
void ARTSTower::Fire()
{
	ARTSUnit* Target = nullptr;
	auto* R = URTSResearchComponent::For(this);
	if (!R)
		return;
	double Range = R->Has(ERTSTech::Radar) ? 950 : 700;
	const FVector Origin = GetActorLocation() + FVector(0, 0, 160);
	for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || It->IsHidden() || !URTSOwnershipComponent::AreHostile(this, *It))
			continue;
		const FVector Aim = RTSWorld::Near(GetWorld(), Origin, It->GetActorLocation());
		double Dist = FVector::Dist2D(Origin, Aim);
		if (Dist > Range)
			continue;
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(this);
		RTSWorld::Ignore(Query, *It);
		if (GetWorld()->LineTraceTestByChannel(Origin, Aim, ECC_Visibility, Query))
			continue;
		Target = *It;
		Range = Dist;
	}
	if (Target)
		Target->GetHealthComponent()->ApplyDamage((IsUpgraded() ? 20 : 12) + (R->Has(ERTSTech::Artillery) ? 12 : 0) +
		                                              (R->Has(ERTSTech::Shield) ? 6 : 0) +
		                                              (R->Has(ERTSTech::Fortress) ? 10 : 0),
		                                          this);
}
