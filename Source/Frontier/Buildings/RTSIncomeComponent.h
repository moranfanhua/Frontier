#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"

#include "RTSIncomeComponent.generated.h"

enum class ERTSIncomeType : uint8
{
	Resources,
	Food
};

UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSIncomeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URTSIncomeComponent();

	// 启动资源生产
	bool StartIncome(int32 Amount, float Interval, ERTSIncomeType Type = ERTSIncomeType::Resources);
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
	// 收入定时器句柄
	FTimerHandle IncomeTimerHandle;

	// 检查当前组件是否可以执行资源生产
	bool CanRunIncome() const;

	// 执行一次资源生产
	void GenerateIncome(int32 Amount, ERTSIncomeType Type);
};