#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "Match/RTSEconomy.h"

#include "RTSIncomeComponent.generated.h"

enum class ERTSIncomeType : uint8
{
	Resources,
	Industry,
	Food
};

UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSIncomeComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	URTSIncomeComponent();

	// 启动资源生产
	bool StartIncome(int32 Amount, float Interval, ERTSIncomeType Type = ERTSIncomeType::Resources);
	int32 Yield() const;
	FRTSBundle Outputs() const;
	bool HasFuel() const
	{
		return BurnTime > 0 && IsIncomeActive();
	}
	bool CanSwitch() const;
	bool IsTurbine() const;
	bool IsPoweredMine() const;
	bool IsCrystal() const;

	float PerMinute() const;
	void StartProcess();
	const FRTSRecipe* Recipe() const;
	void NextRecipe();
	FString Blocked() const;
	float EffectiveCycles() const;
	FRTSBundle Inputs() const;
	ERTSIncomeType Kind() const
	{
		return OutputType;
	}
	void TogglePaused();
	bool IsPaused() const;
	float GetProgress() const;

	// 停止资源生产
	void StopIncome();

	// 判断收入定时器是否正在运行
	bool IsIncomeActive() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	double BurnTime = 0;
	int RecipeIndex = 0;
	double Progress = 0;
	float Cycles = 0;
	class ARTSPlayerState* Account() const;
	float Speed() const;

	int32 BaseAmount = 0;
	ERTSIncomeType OutputType = ERTSIncomeType::Resources;
	// 收入定时器句柄
	FTimerHandle IncomeTimerHandle;

	// 检查当前组件是否可以执行资源生产
	bool CanRunIncome() const;

	// 执行一次资源生产
	void GenerateIncome();
};