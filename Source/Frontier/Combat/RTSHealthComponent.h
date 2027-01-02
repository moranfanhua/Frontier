#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTSHealthComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_ThreeParams(FRTSHealthChanged, int32 /* Current */, int32 /* Max */, AActor* /* Source */);

// 只管理生命值。单位和建筑各自决定死亡后的表现与清理。
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class FRONTIER_API URTSHealthComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	URTSHealthComponent();

	FRTSHealthChanged OnHealthChanged;
	FSimpleMulticastDelegate OnDeath;
	FSimpleMulticastDelegate OnSurvivedHit;

	int32 GetHealth() const
	{
		return Health;
	}
	int32 GetMaxHealth() const
	{
		return MaxHealth;
	}
	bool IsDead() const
	{
		return Health <= 0;
	}

	// 变更最大值时保留已损生命，不能通过重复应用配置复活或回血。
	void Configure(int32 NewMax);
	// 原生建筑构造时指定默认值，蓝图可覆盖。
	void SetDefaultHealth(int32 Value)
	{
		if (!IsRegistered())
			Health = MaxHealth = FMath::Max(1, Value);
	}
	int32 ApplyDamage(int32 Amount, AActor* Source = nullptr);
	int32 Heal(int32 Amount, AActor* Source = nullptr);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Health", meta = (ClampMin = "1"))
	int32 MaxHealth = 100;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|Health")
	int32 Health = 100;

	bool CanChange() const;

	UFUNCTION()
	void ReceiveDamage(AActor* DamagedActor, float Damage, const UDamageType* Type, AController* Instigator,
	                   AActor* Causer);
};
