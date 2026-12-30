#include "RTSAttackComponent.h"
#include "RTSHealthComponent.h"
#include "RTSOwnershipComponent.h"
#include "RTSUnit.h"
#include "AIController.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"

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
	const auto* HP = Enemy->FindComponentByClass<URTSHealthComponent>();
	return HP && !HP->IsDead();
}

FVector URTSAttackComponent::AimPoint(const AActor* Enemy) const
{
	if (Enemy->IsA<ARTSUnit>())
	{
		return Enemy->GetActorLocation();
	}
	// 大型建筑按最近的碰撞边界判定，避免要求士兵走进地基。
	const FBox Bounds = Enemy->GetComponentsBoundingBox(false);
	return Bounds.IsValid ? Bounds.GetClosestPointTo(GetOwner()->GetActorLocation()) : Enemy->GetActorLocation();
}

bool URTSAttackComponent::InReach(const AActor* Enemy) const
{
	const auto* Unit = GetOwner<ARTSUnit>();
	const FVector From = Unit->GetActorLocation();
	const FVector To = AimPoint(Enemy);
	if (FVector::Dist(From, To) > Unit->GetDefinition()->AttackRange)
	{
		return false;
	}
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Unit);
	Params.AddIgnoredActor(Enemy);
	return !GetWorld()->LineTraceTestByObjectType(From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

bool URTSAttackComponent::TryAttack(AActor* Enemy)
{
	if (!CanTarget(Enemy))
		return false;
	if (Target.Get() == Enemy)
		return true;
	auto* Unit = GetOwner<ARTSUnit>();
	Unit->OnCommandInterrupted.Broadcast();
	if (!CanTarget(Enemy))
		return false;

	Target = Enemy;
	ChaseStart = GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(PursuitTimer, this, &URTSAttackComponent::UpdateAttack, 0.1f, true);
	UpdateAttack();
	return Target.IsValid();
}

void URTSAttackComponent::StopAttack()
{
	Target.Reset();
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

	if (!InReach(Enemy))
	{
		Unit->SetAttacking(false);
		const float Now = GetWorld()->GetTimeSeconds();
		if (!bChasing)
			ChaseStart = Now;
		if (Now - ChaseStart > 20.f)
		{
			StopAttack();
			return;
		}
		if (bChasing && AI->GetMoveStatus() == EPathFollowingStatus::Moving)
			return;

		bChasing = true;
		const FVector Goal = AimPoint(Enemy);
		const float Radius = Unit->GetDefinition()->AttackRange * 0.65f;
		// 追逐移动目标时由路径跟随组件跟踪 Actor。建筑从外沿接近。
		const auto Result =
		    Enemy->IsA<ARTSUnit>()
		        ? AI->MoveToActor(Enemy, FMath::Max(5.f, Radius - 34.f), false, true, true, nullptr, false)
		        : AI->MoveToLocation(Goal + (Unit->GetActorLocation() - Goal).GetSafeNormal2D() * Radius, 15.f, false,
		                             true, true, false, nullptr, false);
		if (Result != EPathFollowingRequestResult::RequestSuccessful)
			StopAttack();
		return;
	}

	bChasing = false;
	if (AI->GetMoveStatus() != EPathFollowingStatus::Idle)
		AI->StopMovement();
	Unit->GetCharacterMovement()->StopMovementImmediately();
	Unit->SetActorRotation(FRotator(0.f, (Enemy->GetActorLocation() - Unit->GetActorLocation()).Rotation().Yaw, 0.f));
	Unit->SetAttacking(true);
	if (!CanTarget(Enemy) || Target.Get() != Enemy)
		return;
	auto& Timers = GetWorld()->GetTimerManager();
	if (!Timers.TimerExists(CooldownTimer))
	{
		Timers.SetTimer(CooldownTimer, this, &URTSAttackComponent::UpdateAttack, Unit->GetDefinition()->AttackInterval,
		                false);
		Strike();
	}
}

void URTSAttackComponent::Strike()
{
	auto* Enemy = Target.Get();
	if (CanTarget(Enemy) && InReach(Enemy))
	{
		auto* Unit = GetOwner<ARTSUnit>();
		Enemy->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(Unit->GetDefinition()->AttackDamage, Unit);
	}
}
