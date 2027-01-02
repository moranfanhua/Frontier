#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "RTSPopulationGrowthComponent.generated.h"

class ARTSFoundation;

UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSPopulationGrowthComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	URTSPopulationGrowthComponent();
	void Start(ARTSFoundation* Home);
	void Stop();
	void AddFood(int32 Amount);
	bool Consume(int32 Amount)
	{
		if (Amount < 0 || GetFood() < Amount || !GetOwner()->HasAuthority())
			return false;
		SetFoodTicks(FoodTicks - int64(Amount) * 60);
		return true;
	}
	void ChangeStorage(int32 Delta)
	{
		FoodCap += Delta;
		SetFoodTicks(FoodTicks);
	}
	double GetFood() const
	{
		return FoodTicks / 60.0;
	}
	int32 GetFoodCap() const
	{
		return FoodCap;
	}
	double GetProgress() const
	{
		return Progress;
	}
	int32 GetHungerSeconds() const
	{
		return HungerSeconds;
	}
	bool IsWaitingForExit() const
	{
		return bWaitingForExit;
	}
	double GetRate() const;
	static double PopulationFactor(int32 People, int32 Capacity);
	FSimpleMulticastDelegate OnFoodChanged;

private:
	friend struct FRTSGrowthCheck;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void AdvanceSecond();
	int32 RequiredFood() const;
	void SetFoodTicks(int64 Value);
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Food", meta = (ClampMin = "0"))
	int32 InitialFood = 50;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Food", meta = (ClampMin = "20"))
	int32 FoodCap = 200;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Growth", meta = (ClampMin = "1"))
	int32 BirthCost = 20;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Growth", meta = (ClampMin = "1"))
	float PeakSeconds = 60;
	// 1 刻 = 1/60 食物，每人每秒消耗一刻。
	int64 FoodTicks = 0;
	double Progress = 0;
	int32 HungerSeconds = 0;
	bool bWaitingForExit = false;
	bool bStarted = false;
	TWeakObjectPtr<ARTSFoundation> Base;
	FTimerHandle Clock;
};
