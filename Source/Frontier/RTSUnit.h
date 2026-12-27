#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AITypes.h"

#include "RTSSelectable.h"
#include "RTSUnitDefinition.h"

#include "RTSUnit.generated.h"

class UStaticMeshComponent;
class ARTSPlayerState;
class AResourceNode;
class UPathFollowingComponent;
struct FPathFollowingResult;

// 单位行为状态
UENUM(BlueprintType)
enum class ERTSUnitState : uint8
{
	Idle,
	Moving
};

// 单位状态变化事件
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRTSUnitStateChanged, ERTSUnitState);

UCLASS()
class FRONTIER_API ARTSUnit : public ACharacter, public IRTSSelectable
{
	GENERATED_BODY()

public:
	ARTSUnit();

	// ==================== 单位状态系统 ====================

	// 单位状态发生变化时通知监听者
	FOnRTSUnitStateChanged OnUnitStateChanged;

	// 获取当前单位状态
	ERTSUnitState GetUnitState() const
	{
		return UnitState;
	}

	// ==================== 兵种配置 ====================

	// 应用兵种配置
	bool ApplyUnitDefinition(URTSUnitDefinition* InDefinition);

	// 获取当前单位的兵种类型
	ERTSUnitType GetUnitType() const;

	// 判断当前单位是否拥有指定能力
	bool HasAbility(ERTSUnitAbility Ability) const;

	// ==================== 选择与移动 ====================

	// 设置单位选中状态
	virtual void SetRTSSelected(bool bSelected) override;

	// 接收移动指令
	void MoveToLocationCommand(const FVector& TargetLocation);

	// ==================== 建造系统 ====================

	// 尝试接收采集设施建造指令
	bool TryBuildExtractorCommand(ARTSPlayerState* RequestingPlayer, AResourceNode* Node);

protected:
	virtual void BeginPlay() override;

private:
	// ==================== 单位状态系统 ====================

	// 当前单位行为状态
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|State")
	ERTSUnitState UnitState = ERTSUnitState::Idle;

	// 单位连续静止时间
	float StationarySeconds = 0.f;

	// 统一修改单位状态
	void SetUnitState(ERTSUnitState NewState);

	// 根据当前状态刷新模型颜色
	void RefreshStateColor(ERTSUnitState NewState);

	// 监听角色移动组件的实际移动更新
	UFUNCTION()
	void HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

	// ==================== 兵种配置 ====================

	// 当前单位的兵种配置
	UPROPERTY(EditInstanceOnly, Category = "RTS|Unit")
	TObjectPtr<URTSUnitDefinition> UnitDefinition;

	// ==================== 选择系统 ====================

	// 单位脚下的选中圆环
	UPROPERTY(VisibleAnywhere, Category = "RTS|Selection")
	TObjectPtr<UStaticMeshComponent> SelectionRing;

	// ==================== 建造系统 ====================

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

	// 检查指定位置是否满足建造范围
	bool IsInBuildRange(const FVector& Feet, const AResourceNode* Node) const;

	// 清理当前建造指令
	void ClearBuildOrder();

	// 处理建造寻路结束
	bool FinishBuildApproach(bool bMoveSucceeded);

	// 监听导航请求完成事件
	void OnBuildMoveFinished(FAIRequestID Id, const FPathFollowingResult& Result);
};