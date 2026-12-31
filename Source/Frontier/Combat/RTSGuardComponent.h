#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "RTSGuardComponent.generated.h"

UENUM()
enum class ERTSGuardState : uint8
{
	Idle,
	Chase,
	Attack,
	Return,
	Dead
};

// 决策层只负责找目标和回防。寻路追击、前摇和命中由 AttackComponent 统一处理。
UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSGuardComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	URTSGuardComponent();
	ERTSGuardState GetGuardState() const;
	bool AllowsTarget(const AActor* Target) const;
	void ScheduleAssault(AActor* Building, float Delay);
	bool IsAssaulting() const
	{
		return bAssaulting && AssaultTarget.IsValid();
	}
	FVector GetHome() const
	{
		return Home;
	}

	UPROPERTY(EditAnywhere, Category = "RTS|Guard", meta = (ClampMin = "100"))
	float SightRadius = 600.f;

	UPROPERTY(EditAnywhere, Category = "RTS|Guard", meta = (ClampMin = "100"))
	float LeashRadius = 1050.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	FVector Home = FVector::ZeroVector;
	bool bReturning = false;
	int32 LastHealth = 0;
	FTimerHandle ThinkTimer;
	TWeakObjectPtr<AActor> AssaultTarget;
	float AssaultTime = 0.f;
	bool bAssaulting = false;
	void Think();
	void StopThinking();
	void HandleHit(int32 Health, int32 Maximum, AActor* Source);
};
