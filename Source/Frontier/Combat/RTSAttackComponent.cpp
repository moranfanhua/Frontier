#include "RTSAttackComponent.h"
#include "EngineUtils.h"
#include "World/RTSWorldMap.h"
#include "Match/RTSPlayerState.h"
#include "World/RTSSpace.h"
#include "RTSRaiderComponent.h"
#include "Match/RTSResearchComponent.h"
#include "RTSHealthComponent.h"
#include "RTSGuardComponent.h"
#include "Match/RTSOwnershipComponent.h"
#include "Units/RTSUnit.h"
#include "AIController.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"

static bool SoldierTech(const ARTSUnit* Unit, ERTSTech Tech)
{
	const auto* R = URTSResearchComponent::For(Unit);
	return Unit->GetUnitType() == ERTSUnitType::Soldier && R && R->Has(Tech);
}
static float EffectiveRange(const ARTSUnit* Unit)
{
	if (auto* R = URTSResearchComponent::For(Unit);
	    Unit->GetUnitType() == ERTSUnitType::Sniper && R && R->Has(ERTSTech::Rangefinder))
		return Unit->GetDefinition()->AttackRange * 1.2f;
	return Unit->GetDefinition()->AttackRange * (SoldierTech(Unit, ERTSTech::Rifling) ? 1.15f : 1.f);
}
URTSAttackComponent::URTSAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URTSAttackComponent::BeginPlay()
{
	Super::BeginPlay();
	if (auto* Unit = GetOwner<ARTSUnit>())
	{
		Unit->OnCommandInterrupted.AddUObject(this, &URTSAttackComponent::StopAttack);
	}
}

void URTSAttackComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Unit = GetOwner<ARTSUnit>())
	{
		Unit->OnCommandInterrupted.RemoveAll(this);
	}
	StopAttack();
	GetWorld()->GetTimerManager().ClearTimer(CooldownTimer);
	Super::EndPlay(Reason);
}

bool URTSAttackComponent::CanTarget(const AActor* Enemy) const
{
	const auto* Unit = GetOwner<ARTSUnit>();
	if (!HasBegunPlay() || !IsValid(Unit) || !Unit->HasAuthority() || GetNetMode() == NM_Client || Unit->IsDead() ||
	    Unit->IsConstructing() || !Unit->HasAbility(ERTSUnitAbility::Attack) ||
	    !URTSOwnershipComponent::AreHostile(Unit, Enemy) || Enemy->IsHidden() || !Enemy->CanBeDamaged())
	{
		return false;
	}
	if (const auto* Guard = Unit->FindComponentByClass<URTSGuardComponent>(); Guard && !Guard->AllowsTarget(Enemy))
	{
		return false;
	}
	if (auto* Map = RTSWorld::Map(GetWorld()); Map && !Unit->FindComponentByClass<URTSRaiderComponent>() &&
	                                           !Unit->FindComponentByClass<URTSGuardComponent>() &&
	                                           Map->Concealed(Enemy))
		return false;
	const auto* HP = Enemy->FindComponentByClass<URTSHealthComponent>();
	return HP && !HP->IsDead();
}

FVector URTSAttackComponent::AimPoint(const AActor* Enemy) const
{
	if (Enemy->IsA<ARTSUnit>())
	{
		return RTSWorld::Near(GetWorld(), GetOwner()->GetActorLocation(), Enemy->GetActorLocation());
	}
	// 大型建筑按最近的碰撞边界判定，避免要求士兵走进地基。
	const FBox Bounds = Enemy->GetComponentsBoundingBox(false);
	const FVector Here = GetOwner()->GetActorLocation();
	const FVector Local = RTSWorld::Near(GetWorld(), Enemy->GetActorLocation(), Here);
	return RTSWorld::Near(GetWorld(), Here,
	                      Bounds.IsValid ? Bounds.GetClosestPointTo(Local) : Enemy->GetActorLocation());
}

bool URTSAttackComponent::InReach(const AActor* Enemy) const
{
	const auto* Unit = GetOwner<ARTSUnit>();
	const FVector From = Unit->GetActorLocation();
	const FVector To = AimPoint(Enemy);
	if (FVector::Dist(From, To) > EffectiveRange(Unit) ||
	    FVector::Dist2D(From, To) < Unit->GetDefinition()->MinimumRange)
	{
		return false;
	}
	if (Unit->HasAbility(ERTSUnitAbility::Siege))
		return true;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Unit);
	RTSWorld::Ignore(Params, Enemy);
	return !GetWorld()->LineTraceTestByObjectType(From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

bool URTSAttackComponent::CanAcquire(AActor* Enemy) const
{
	if (!CanTarget(Enemy))
		return false;
	auto* U = GetOwner<ARTSUnit>();
	const double D = FVector::Dist2D(U->GetActorLocation(), AimPoint(Enemy));
	return D >= U->GetDefinition()->MinimumRange &&
	       (InReach(Enemy) || (U->Stance == ERTSStance::Aggressive && D <= EffectiveRange(U) + 650));
}
bool URTSAttackComponent::TryAttack(AActor* Enemy, bool Automatic)
{
	if (!CanTarget(Enemy))
		return false;
	if (Target.Get() == Enemy)
	{
		if (!Automatic)
			AutoOrder = false;
		return true;
	}
	auto* Unit = GetOwner<ARTSUnit>();
	Unit->OnCommandInterrupted.Broadcast();
	if (!CanTarget(Enemy))
		return false;

	Target = Enemy;
	AutoOrder = Automatic;
	Anchor = Unit->GetActorLocation();
	ChaseStart = GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(PursuitTimer, this, &URTSAttackComponent::UpdateAttack, 0.1f, true);
	UpdateAttack();
	return Target.IsValid();
}

void URTSAttackComponent::StopAttack()
{
	Target.Reset();
	AutoOrder = false;
	// 改令取消尚未命中的挥击，保留已开始的冷却，防止反复点击加速。
	GetWorld()->GetTimerManager().ClearTimer(WindupTimer);
	GetWorld()->GetTimerManager().ClearTimer(PursuitTimer);
	if (auto* Unit = GetOwner<ARTSUnit>(); IsValid(Unit) && !Unit->IsActorBeingDestroyed())
	{
		if (bChasing)
		{
			if (auto* AI = Cast<AAIController>(Unit->GetController()))
				AI->StopMovement();
		}
		Unit->SetAttacking(false);
	}
	bChasing = false;
}

void URTSAttackComponent::UpdateAttack()
{
	auto* Enemy = Target.Get();
	if (!CanTarget(Enemy))
	{
		StopAttack();
		return;
	}

	auto* Unit = GetOwner<ARTSUnit>();
	auto* AI = Cast<AAIController>(Unit->GetController());
	if (!AI)
	{
		StopAttack();
		return;
	}

	if (FVector::Dist2D(Unit->GetActorLocation(), AimPoint(Enemy)) < Unit->GetDefinition()->MinimumRange ||
	    (AutoOrder && ((Unit->Stance == ERTSStance::Hold && !InReach(Enemy)) ||
	                   RTSWorld::Distance(GetWorld(), Anchor, Unit->GetActorLocation()) >
	                       (Unit->Stance == ERTSStance::Aggressive ? 700 : 180))))
	{
		StopAttack();
		return;
	}
	if (!InReach(Enemy))
	{
		GetWorld()->GetTimerManager().ClearTimer(WindupTimer);
		Unit->SetAttacking(false);
		const float Now = GetWorld()->GetTimeSeconds();
		if (!bChasing)
			ChaseStart = Now;
		if (Now - ChaseStart > 20.f)
		{
			StopAttack();
			return;
		}
		if (bChasing && AI->GetMoveStatus() == EPathFollowingStatus::Moving &&
		    (!RTSWorld::Map(GetWorld()) || !Enemy->IsA<ARTSUnit>() || Now < NextTrack))
			return;

		bChasing = true;
		NextTrack = Now + .65f;
		const FVector Goal = AimPoint(Enemy);
		const float Radius = EffectiveRange(Unit) * (AutoOrder ? 0.94f : 0.65f);
		// 追逐移动目标时由路径跟随组件跟踪 Actor。建筑从外沿接近。
		const auto Result =
		    Enemy->IsA<ARTSUnit>() && !RTSWorld::Map(GetWorld())
		        ? AI->MoveToActor(Enemy, FMath::Max(5.f, Radius - 34.f), false, true, true, nullptr, false)
		        : AI->MoveToLocation(
		              RTSWorld::Prepare(Unit, Goal + (Unit->GetActorLocation() - Goal).GetSafeNormal2D() * Radius),
		              15.f, false, true, true, false, nullptr, false);
		if (Result != EPathFollowingRequestResult::RequestSuccessful)
			StopAttack();
		return;
	}

	bChasing = false;
	if (AI->GetMoveStatus() != EPathFollowingStatus::Idle)
		AI->StopMovement();
	Unit->GetCharacterMovement()->StopMovementImmediately();
	Unit->SetActorRotation(FRotator(
	    0.f, RTSWorld::Delta(GetWorld(), Unit->GetActorLocation(), Enemy->GetActorLocation()).Rotation().Yaw, 0.f));
	Unit->SetAttacking(true);
	if (!CanTarget(Enemy) || Target.Get() != Enemy)
		return;
	auto& Timers = GetWorld()->GetTimerManager();
	if (!Timers.TimerExists(CooldownTimer) && !IsWindingUp())
	{
		const auto* Def = Unit->GetDefinition();
		float Efficiency = 1;
		if (Def->Mechanical())
			if (auto* Team = Unit->FindComponentByClass<URTSOwnershipComponent>())
				if (auto* P = Team->GetOwningPlayerState())
					Efficiency = .5f + .5f * P->Grid().Factor();
		Timers.SetTimer(CooldownTimer, this, &URTSAttackComponent::CooldownEnded,
		                Def->AttackInterval / Efficiency * (SoldierTech(Unit, ERTSTech::Loader) ? .8f : 1.f), false);
		Timers.SetTimer(WindupTimer, this, &URTSAttackComponent::Strike, Def->AttackWindup, false);
		OnAttackStarted.Broadcast();
	}
}

bool URTSAttackComponent::IsWindingUp() const
{
	return GetWorld() && GetWorld()->GetTimerManager().TimerExists(WindupTimer);
}

void URTSAttackComponent::CooldownEnded()
{
	CooldownTimer.Invalidate();
	if (Target.IsValid())
		UpdateAttack();
}

void URTSAttackComponent::Strike()
{
	auto* Enemy = Target.Get();
	if (CanTarget(Enemy) && InReach(Enemy) && GetOwner<ARTSUnit>()->GetUnitState() == ERTSUnitState::Attacking)
	{
		auto* Unit = GetOwner<ARTSUnit>();
		auto* Research = URTSResearchComponent::For(Unit);
		int32 Damage = Unit->GetDefinition()->AttackDamage;
		if (Research && Unit->GetUnitType() == ERTSUnitType::Heavy && Research->Has(ERTSTech::Assault))
			Damage = FMath::RoundToInt(Damage * 1.5f);
		if (Research && Unit->GetUnitType() == ERTSUnitType::Sniper && Research->Has(ERTSTech::Ambush))
			Damage = FMath::RoundToInt(Damage * 1.4f);
		if (auto* Brain = Unit->FindComponentByClass<URTSRaiderComponent>())
			Damage = Brain->Strike(Damage);
		if (Research)
		{
			using Tech = ERTSTech;
			if (Enemy->IsA<ARTSEnemyCamp>())
			{
				if (Research->Has(Tech::Siege))
					Damage = FMath::RoundToInt(Damage * 1.25f);
				if (Research->Has(Tech::Bombard))
					Damage = FMath::RoundToInt(Damage * 1.4f);
			}
			if (Unit->GetUnitType() == ERTSUnitType::Soldier && Enemy->IsA<ARTSUnit>() &&
			    Research->Has(Tech::Logistics))
				Damage = FMath::RoundToInt(Damage * 1.1f);
			if (auto* Foe = Enemy->FindComponentByClass<URTSRaiderComponent>())
			{
				if (Foe->Elite && Research->Has(Tech::Command))
					Damage = FMath::RoundToInt(Damage * 1.2f);
				if (Foe->Kind == ERTSHostile::Bulwark && Research->Has(Tech::Breach))
					Damage = FMath::RoundToInt(Damage * 1.35f);
			}
		}
		const bool Boost = Unit->GetUnitType() == ERTSUnitType::Soldier && Research && Research->Has(ERTSTech::Weapons);
		if (Boost)
			Damage = FMath::RoundToInt(Damage * 1.25f);
		const auto Impact = Enemy->GetActorLocation();
		const float Radius = Unit->GetDefinition()->BlastRadius;
		Enemy->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(AdjustDamage(Unit, Enemy, Damage), Unit);
		if (Radius > 0)
			for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
			{
				if (*It != Enemy && RTSWorld::Distance(GetWorld(), Impact, It->GetActorLocation()) <= Radius &&
				    CanTarget(*It))
					It->GetHealthComponent()->ApplyDamage(AdjustDamage(Unit, *It, Damage / 2), Unit);
			}
		if (IsValid(this) && Target.Get() == Enemy && !CanTarget(Enemy))
			StopAttack();
	}
}

int URTSAttackComponent::AdjustDamage(const ARTSUnit* Unit, AActor* Enemy, int Damage)
{
	auto* Other = Cast<ARTSUnit>(Enemy);
	ERTSArmor Armor = Other && Other->GetDefinition() ? Other->GetDefinition()->Armor : ERTSArmor::Vehicle;
	if (auto* Raider = Enemy->FindComponentByClass<URTSRaiderComponent>();
	    Raider && Raider->Kind == ERTSHostile::Bulwark)
		Armor = ERTSArmor::Plating;
	float Scale = 1;
	switch (Unit->GetDefinition()->Weapon)
	{
	case ERTSWeapon::SmallArms:
		Scale = !Other || Armor == ERTSArmor::Infantry ? 1.f : Armor == ERTSArmor::Heavy ? .7f : .5f;
		break;
	case ERTSWeapon::Energy:
		Scale = Armor == ERTSArmor::Infantry ? .55f : 1.65f;
		break;
	case ERTSWeapon::Precision:
		Scale = Armor == ERTSArmor::Vehicle || Armor == ERTSArmor::Plating ? .4f : 1.f;
		break;
	case ERTSWeapon::Explosive:
		Scale = !Other ? 1.45f : Armor == ERTSArmor::Plating ? .65f : 1.f;
		break;
	case ERTSWeapon::Cannon:
		Scale = Armor == ERTSArmor::Infantry ? .8f : 1.2f;
		break;
	}
	return FMath::Max(1, FMath::RoundToInt(Damage * Scale));
}
