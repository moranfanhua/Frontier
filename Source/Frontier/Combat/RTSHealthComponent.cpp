#include "RTSHealthComponent.h"
#include "RTSRaiderComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"

URTSHealthComponent::URTSHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URTSHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth = FMath::Max(1, MaxHealth);
	GetOwner()->OnTakeAnyDamage.AddUniqueDynamic(this, &URTSHealthComponent::ReceiveDamage);
}

void URTSHealthComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	GetOwner()->OnTakeAnyDamage.RemoveDynamic(this, &URTSHealthComponent::ReceiveDamage);
	Super::EndPlay(Reason);
}

bool URTSHealthComponent::CanChange() const
{
	const AActor* Owner = GetOwner();
	return IsValid(Owner) && !Owner->IsActorBeingDestroyed() && Owner->HasAuthority() && GetNetMode() != NM_Client &&
	       !IsDead();
}

void URTSHealthComponent::Configure(int32 NewMax)
{
	if (NewMax < 1 || !CanChange() || MaxHealth == NewMax)
	{
		return;
	}

	const int32 Missing = MaxHealth - Health;
	MaxHealth = NewMax;
	Health = FMath::Max(1, MaxHealth - Missing);
	OnHealthChanged.Broadcast(Health, MaxHealth, nullptr);
}

void URTSHealthComponent::ReceiveDamage(AActor* DamagedActor, float Damage, const UDamageType* Type,
                                        AController* Instigator, AActor* Causer)
{
	if (FMath::IsFinite(Damage) && Damage > 0.f)
	{
		ApplyDamage(Damage >= float(Health) ? Health : FMath::CeilToInt(Damage), Causer);
	}
}

int32 URTSHealthComponent::ApplyDamage(int32 Amount, AActor* Source)
{
	if (Amount <= 0 || !HasBegunPlay() || !CanChange() || !GetOwner()->CanBeDamaged())
	{
		return 0;
	}

	if (auto* Brain = GetOwner()->FindComponentByClass<URTSRaiderComponent>())
		Amount = Brain->Absorb(Amount);
	const int32 Applied = FMath::Min(Amount, Health);
	Health -= Applied;
	// 广播期间监听者可能再次造成伤害，先记录本次是否致死。
	const bool bLethal = IsDead();
	OnHealthChanged.Broadcast(Health, MaxHealth, Source);
	if (Applied > 0 && !bLethal && !IsDead())
		OnSurvivedHit.Broadcast();
	if (bLethal)
	{
		OnDeath.Broadcast();
	}
	return Applied;
}

int32 URTSHealthComponent::Heal(int32 Amount, AActor* Source)
{
	if (Amount <= 0 || !HasBegunPlay() || !CanChange() || Health == MaxHealth)
	{
		return 0;
	}
	const int32 Applied = FMath::Min(Amount, MaxHealth - Health);
	Health += Applied;
	OnHealthChanged.Broadcast(Health, MaxHealth, Source);
	return Applied;
}
