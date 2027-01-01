#include "RTSRaiderComponent.h"
#include "World/RTSSpace.h"
#include "RTSAttackComponent.h"
#include "RTSHealthComponent.h"
#include "Match/RTSOwnershipComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

using K = ERTSHostile;
void URTSRaiderComponent::Setup(const FRTSEnemySpec& Spec)
{
	auto* U = GetOwner<ARTSUnit>();
	Last = U->GetActorLocation();
	Color = Spec.Tint;
	auto* HP = U->GetHealthComponent();
	LastHP = HP->GetHealth();
	HP->OnHealthChanged.AddUObject(this, &URTSRaiderComponent::Hit);
	HP->OnDeath.AddUObject(this, &URTSRaiderComponent::Died);
	U->OnUnitStateChanged.AddUObject(this, &URTSRaiderComponent::Changed);
	U->FindComponentByClass<URTSAttackComponent>()->OnAttackStarted.AddUObject(this,
	                                                                           &URTSRaiderComponent::AttackStarted);
	if (auto* Body = U->FindComponentByTag<UStaticMeshComponent>(TEXT("UnitBody")))
		Body->SetRelativeScale3D(Body->GetRelativeScale3D() * Spec.Scale * (Elite ? 1.22 : 1.));
	U->RefreshAppearance();
	Cue(TEXT("Idle"));
}
void URTSRaiderComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* U = GetOwner<ARTSUnit>())
	{
		U->OnUnitStateChanged.RemoveAll(this);
		if (auto* HP = U->GetHealthComponent())
		{
			HP->OnHealthChanged.RemoveAll(this);
			HP->OnDeath.RemoveAll(this);
		}
		if (auto* Atk = U->FindComponentByClass<URTSAttackComponent>())
			Atk->OnAttackStarted.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}
void URTSRaiderComponent::Cue(FName Name)
{
	LastCue = Name;
	OnCue.Broadcast(Name);
}
void URTSRaiderComponent::Changed(ERTSUnitState State)
{
	if (State == ERTSUnitState::Idle)
		Cue(TEXT("Idle"));
	if (State == ERTSUnitState::Moving)
		Cue(TEXT("Move"));
}
void URTSRaiderComponent::AttackStarted()
{
	Cue(TEXT("Attack"));
}
void URTSRaiderComponent::Hit(int HP, int Max, AActor* Source)
{
	if (HP > 0 && HP < LastHP)
		Cue(TEXT("Hit"));
	LastHP = HP;
}
void URTSRaiderComponent::Died()
{
	if (Detonated)
		return;
	Detonated = true;
	if (Kind == K::Volatile)
	{
		Cue(TEXT("Skill"));
		TArray<TWeakObjectPtr<URTSHealthComponent>> Blast;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (!It->IsHidden() &&
			    RTSWorld::Squared(GetWorld(), It->GetActorLocation(), GetOwner()->GetActorLocation()) <=
			        FMath::Square(320.) &&
			    URTSOwnershipComponent::AreHostile(GetOwner(), *It))
				if (auto* HP = It->FindComponentByClass<URTSHealthComponent>())
					Blast.Add(HP);
		for (auto Ref : Blast)
			if (auto* HP = Ref.Get())
				HP->ApplyDamage(42, GetOwner());
	}
	Cue(TEXT("Die"));
}
bool URTSRaiderComponent::Supported() const
{
	auto* Team = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();
	if (!Team || !Team->HasValidPlayer())
		return false;
	for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
	{
		if (*It == GetOwner() || It->IsDead() ||
		    RTSWorld::Squared(GetWorld(), It->GetActorLocation(), GetOwner()->GetActorLocation()) > FMath::Square(850.))
			continue;
		auto* Ally = It->FindComponentByClass<URTSRaiderComponent>();
		auto* Info = It->FindComponentByClass<URTSOwnershipComponent>();
		if (Ally && Ally->Kind == K::Captain && Info && Info->IsFriendlyTo(Team->GetOwningPlayerState()))
			return true;
	}
	return false;
}
int URTSRaiderComponent::Strike(int Damage)
{
	if (Kind == K::Lancer)
	{
		if (Distance >= 750)
		{
			Damage *= 2;
			Cue(TEXT("Skill"));
		}
		Distance = 0;
		GetOwner<ARTSUnit>()->GetCharacterMovement()->MaxWalkSpeed = GetOwner<ARTSUnit>()->GetDefinition()->MoveSpeed;
	}
	return Supported() ? FMath::RoundToInt(Damage * 1.2f) : Damage;
}
int URTSRaiderComponent::Absorb(int Damage) const
{
	if (Damage >= MAX_int32 / 2)
		return Damage;
	return FMath::Max(1, FMath::RoundToInt(Damage * (Kind == K::Bulwark ? .65f : 1.f) * (Supported() ? .85f : 1.f)));
}
void URTSRaiderComponent::Decide(const TArray<TWeakObjectPtr<AActor>>& Visible, AActor* Objective, FVector Order,
                                 float Radius, bool Retreat)
{
	auto* U = GetOwner<ARTSUnit>();
	if (!IsValid(U) || U->IsDead())
		return;
	auto* AI = Cast<AAIController>(U->GetController());
	auto* Attack = U->FindComponentByClass<URTSAttackComponent>();
	if (!AI || !Attack)
		return;
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Here = U->GetActorLocation();
	if (Kind == K::Lancer)
	{
		float Step = RTSWorld::Distance(GetWorld(), Here, Last);
		if (Step > 10 && Step < 450)
			Distance = FMath::Min(1100.f, Distance + Step);
		else if (!Attack->GetTarget())
			Distance = 0;
		Last = Here;
		U->GetCharacterMovement()->MaxWalkSpeed = U->GetDefinition()->MoveSpeed + Distance * .18f;
	}
	auto Go = [&](FVector Dest)
	{
		if (Now < NextOrder)
			return;
		U->MoveToLocationCommand(Dest);
		NextOrder = Now + 1.5f;
	};
	if (Retreat)
	{
		if (Attack->GetTarget())
			Attack->StopAttack();
		if (AI->GetMoveStatus() == EPathFollowingStatus::Idle)
			Go(Order);
		return;
	}
	// 锁定已开始的前摇。战略目标被摧毁时由调度层决定是否撤退。
	if (Attack->IsWindingUp())
		return;
	auto* Current = Attack->GetTarget();
	AActor* Best = nullptr;
	float Highest = -FLT_MAX;
	for (auto Ref : Visible)
	{
		auto* A = Ref.Get();
		if (!A || !Attack->CanTarget(A))
			continue;
		float D = RTSWorld::Distance(GetWorld(), Here, A->GetActorLocation());
		auto* Person = Cast<ARTSUnit>(A);
		if (D > Radius && A != Objective)
			continue;
		if (!Objective && RTSWorld::Distance(GetWorld(), Order, A->GetActorLocation()) > 1300)
			continue;
		float Value = A == Objective ? 55.f : 20.f;
		if (Person)
		{
			const auto Type = Person->GetUnitType();
			bool Civil = Type == ERTSUnitType::Civilian || Type == ERTSUnitType::Worker;
			Value = Civil ? 12.f : 82.f;
			if (Kind == K::Runner && Civil)
			{
				bool Covered = Visible.ContainsByPredicate(
				    [&](auto W)
				    {
					    auto* Ally = Cast<ARTSUnit>(W.Get());
					    return Ally && Ally->HasAbility(ERTSUnitAbility::Attack) &&
					           RTSWorld::Distance(GetWorld(), Ally->GetActorLocation(), A->GetActorLocation()) < 500;
				    });
				Value = Covered ? 25.f : 118.f;
			}
			if (Kind == K::Marksman && Type == ERTSUnitType::Sniper)
				Value += 38;
		}
		Value -= FMath::Min(D * .035f, 40.f);
		if (A == Current)
			Value += 12;
		if (Value > Highest)
		{
			Highest = Value;
			Best = A;
		}
	}
	if (Best)
	{
		if (Kind == K::Marksman && Best->IsA<ARTSUnit>() &&
		    RTSWorld::Distance(GetWorld(), Here, Best->GetActorLocation()) < 260 && Now >= StepBack)
		{
			StepBack = Now + 4;
			Go(Here + RTSWorld::Delta(GetWorld(), Best->GetActorLocation(), Here).GetSafeNormal2D() * 320);
			return;
		}
		if (Now < StepBack - 3.4f)
			return;
		if (Best != Current)
			Attack->TryAttack(Best);
	}
	else
	{
		if (Current)
			Attack->StopAttack();
		if (RTSWorld::Distance(GetWorld(), Here, Order) > 100 && AI->GetMoveStatus() == EPathFollowingStatus::Idle)
			Go(Order);
	}
}
