#include "RTSGuardComponent.h"
#include "RTSAttackComponent.h"
#include "RTSHealthComponent.h"
#include "Units/RTSUnit.h"
#include "EngineUtils.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"

URTSGuardComponent::URTSGuardComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URTSGuardComponent::BeginPlay()
{
	Super::BeginPlay();
	auto* Unit = GetOwner<ARTSUnit>();
	if (!Unit || !Unit->HasAuthority() || GetNetMode() == NM_Client)
		return;
	Home = Unit->GetActorLocation();
	LastHealth = Unit->GetHealthComponent()->GetHealth();
	Unit->GetHealthComponent()->OnDeath.AddUObject(this, &URTSGuardComponent::StopThinking);
	Unit->GetHealthComponent()->OnHealthChanged.AddUObject(this, &URTSGuardComponent::HandleHit);
	GetWorld()->GetTimerManager().SetTimer(ThinkTimer, this, &URTSGuardComponent::Think, 0.25f, true);
}

void URTSGuardComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	StopThinking();
	Super::EndPlay(Reason);
}

void URTSGuardComponent::StopThinking()
{
	AssaultTarget.Reset();
	GetWorld()->GetTimerManager().ClearTimer(ThinkTimer);
	if (auto* Unit = GetOwner<ARTSUnit>())
	{
		Unit->GetHealthComponent()->OnDeath.RemoveAll(this);
		Unit->GetHealthComponent()->OnHealthChanged.RemoveAll(this);
	}
}

ERTSGuardState URTSGuardComponent::GetGuardState() const
{
	const auto* Unit = GetOwner<ARTSUnit>();
	if (!Unit || Unit->IsDead())
		return ERTSGuardState::Dead;
	if (bReturning)
		return ERTSGuardState::Return;
	if (Unit->GetUnitState() == ERTSUnitState::Attacking)
		return ERTSGuardState::Attack;
	const auto* Attack = Unit->FindComponentByClass<URTSAttackComponent>();
	return Attack && Attack->GetTarget() ? ERTSGuardState::Chase : ERTSGuardState::Idle;
}

void URTSGuardComponent::ScheduleAssault(AActor* Building, float Delay)
{
	AssaultTarget = Building;
	AssaultTime = GetWorld()->GetTimeSeconds() + Delay;
}

bool URTSGuardComponent::AllowsTarget(const AActor* Target) const
{
	if (IsAssaulting())
		return Target == AssaultTarget.Get();
	return !bReturning && IsValid(Target) && FVector::Dist2D(Home, Target->GetActorLocation()) <= LeashRadius &&
	       FVector::Dist2D(Home, GetOwner()->GetActorLocation()) <= LeashRadius;
}

void URTSGuardComponent::HandleHit(int32 Health, int32 Maximum, AActor* Source)
{
	const bool bDamaged = Health < LastHealth;
	LastHealth = Health;
	if (!bDamaged || Health <= 0 || !AllowsTarget(Source))
		return;
	auto* Attack = GetOwner()->FindComponentByClass<URTSAttackComponent>();
	if (Attack && !Attack->GetTarget())
		Attack->TryAttack(Source);
}

void URTSGuardComponent::Think()
{
	auto* Unit = GetOwner<ARTSUnit>();
	if (!IsValid(Unit) || Unit->IsDead())
		return;
	auto* Attack = Unit->FindComponentByClass<URTSAttackComponent>();
	auto* AI = Cast<AAIController>(Unit->GetController());
	if (!Attack || !AI)
		return;

	// 已经接战时先打完，再离开哨位。只有指定的基地可以越过追击边界。
	if (AssaultTarget.IsValid() && GetWorld()->GetTimeSeconds() >= AssaultTime && !Attack->GetTarget())
	{
		bReturning = false;
		bAssaulting = true;
		Attack->TryAttack(AssaultTarget.Get());
		return;
	}

	if (auto* Target = Attack->GetTarget())
	{
		if (Attack->CanTarget(Target))
			return;
		Attack->StopAttack();
	}

	// 丢失目标后先回到守卫点，途中不被路过的单位再次引走。
	if (FVector::Dist2D(Home, Unit->GetActorLocation()) > 65.f)
	{
		if (!bReturning || AI->GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			bReturning = true;
			Unit->MoveToLocationCommand(Home);
		}
		return;
	}
	if (bReturning)
	{
		bReturning = false;
		AI->StopMovement();
	}

	AActor* Nearest = nullptr;
	double Best = FMath::Square(double(SightRadius));
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const double D = FVector::DistSquared2D(Unit->GetActorLocation(), It->GetActorLocation());
		if (D <= Best && It->FindComponentByClass<URTSHealthComponent>() && Attack->CanTarget(*It))
		{
			Nearest = *It;
			Best = D;
		}
	}
	if (Nearest)
		Attack->TryAttack(Nearest);
}
