#pragma once
#include "CoreMinimal.h"
#include "Match/RTSThreatDirector.h"
#include "Units/RTSUnit.h"
#include "RTSRaiderComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRTSEnemyCue, FName, Cue);

UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class FRONTIER_API URTSRaiderComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ERTSHostile Kind = ERTSHostile::Infantry;
	bool Elite = false;
	FLinearColor Color;
	UPROPERTY(BlueprintAssignable)
	FRTSEnemyCue OnCue;
	UPROPERTY(BlueprintReadOnly)
	FName LastCue;
	void Setup(const FRTSEnemySpec& Spec);
	void Decide(const TArray<TWeakObjectPtr<AActor>>& Visible, AActor* Objective, FVector Order, float Radius,
	            bool Retreat = false);
	int Strike(int Damage);
	int Absorb(int Damage) const;
	void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend struct FRTSThreatCheck;
	void Cue(FName Name);
	void Changed(ERTSUnitState State);
	void Hit(int HP, int Max, AActor* Source);
	void Died();
	void AttackStarted();
	bool Supported() const;
	float Distance = 0, NextOrder = 0, StepBack = 0;
	FVector Last = FVector::ZeroVector;
	int LastHP = 0;
	bool Detonated = false;
};