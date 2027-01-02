#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AITypes.h"
#include "TimerManager.h"

#include "RTSBuilderComponent.generated.h"

class ARTSPlayerState;
class AResourceNode;
class UPathFollowingComponent;
struct FPathFollowingResult;

// 由单位根据兵种能力动态创建
UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSBuilderComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	URTSBuilderComponent();
	void CancelBuildOrder();
	bool CanLeaveSite() const;

	// 尝试接收采集设施建造指令
	bool TryBuildExtractorCommand(ARTSPlayerState* RequestingPlayer, AResourceNode* Node);

	// 查询当前施工进度和剩余时间
	bool TryGetBuildProgress(float& OutFraction, float& OutRemaining) const;

	// 建造任务发生变化时触发
	FSimpleMulticastDelegate OnBuildOrderChanged;

	// 检查当前是否有建造任务
	bool HasBuildOrder() const
	{
		return PendingBuildNode.IsValid();
	}

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// ==================== 建造任务数据 ====================

	// 当前等待执行的矿点建造目标
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|Build")
	TWeakObjectPtr<AResourceNode> PendingBuildNode;

	// 发出当前建造指令的玩家
	TWeakObjectPtr<ARTSPlayerState> BuildRequester;

	// 当前建造导航对应的路径跟随组件
	TWeakObjectPtr<UPathFollowingComponent> BuildPath;

	// 当前建造移动请求编号
	FAIRequestID BuildMoveId;

	// 导航完成事件的绑定句柄
	FDelegateHandle BuildFinishedHandle;

	// ==================== 施工数据 ====================

	// 建造采集设施需要消耗的资源
	int32 BuildCost = 20;

	// 建造采集设施所需要的时间，单位为秒
	float BuildSeconds = 12.f;

	// 施工定时器句柄
	FTimerHandle ConstructionTimer;

	// 检查当前任务是否仍然满足施工条件
	bool CanConstruct() const;

	// 处理施工完成
	void FinishConstruction();

	// ==================== 建造任务管理 ====================

	// 检查指定位置是否满足建造范围
	bool IsInBuildRange(const FVector& Feet, const AResourceNode* Node) const;

	// 只清理建造导航数据
	void ClearBuildMove();

	// 清理当前建造指令并释放预占
	void ClearBuildOrder();

	// 当前建造目标离开游戏世界时触发
	UFUNCTION()
	void OnBuildNodeEnded(AActor* Actor, EEndPlayReason::Type Reason);

	// 处理建造寻路结束
	bool FinishBuildApproach(bool bMoveSucceeded);

	// 监听导航请求完成事件
	void OnBuildMoveFinished(FAIRequestID Id, const FPathFollowingResult& Result);
};