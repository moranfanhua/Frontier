#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "RTSAttackComponent.generated.h"

class ARTSUnit;

// 只装配到具备攻击能力的单位。玩家命令与守卫共用寻路、距离检查和伤害计算。
UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSAttackComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	URTSAttackComponent();
	// 每次出手单独通知，表现层是否播放动画不影响命中。
	FSimpleMulticastDelegate OnAttackStarted;
	bool IsWindingUp() const;
	bool TryAttack(AActor* Enemy, bool Automatic = false);
	bool AutoOrder = false;
	FVector Anchor = FVector::ZeroVector;
	bool CanAcquire(AActor* Enemy) const;
	static int AdjustDamage(const ARTSUnit* Unit, AActor* Enemy, int Damage);
	void StopAttack();
	bool CanTarget(const AActor* Enemy) const;
	AActor* GetTarget() const
	{
		return Target.Get();
	}

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	TWeakObjectPtr<AActor> Target;
	FTimerHandle PursuitTimer;
	FTimerHandle CooldownTimer;
	FTimerHandle WindupTimer;
	void CooldownEnded();
	bool bChasing = false;
	float NextTrack = 0;
	float ChaseStart = 0.f;

	FVector AimPoint(const AActor* Enemy) const;
	bool InReach(const AActor* Enemy) const;
	void UpdateAttack();
	void Strike();
};
