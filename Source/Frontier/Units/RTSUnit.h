#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "Player/RTSSelectable.h"
#include "RTSUnitDefinition.h"

#include "RTSUnit.generated.h"

class UStaticMeshComponent;
class URTSHealthComponent;

// 单位行为状态
UENUM(BlueprintType)
enum class ERTSUnitState : uint8
{
	Idle,         // 待机
	Moving,       // 移动
	Constructing, // 施工
	Dead,         // 已死亡，等待清理表现
	Attacking
};

// 单位状态变化事件
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRTSUnitStateChanged, ERTSUnitState);

// 新指令接管单位时通知旧任务退出
DECLARE_MULTICAST_DELEGATE(FOnRTSCommandInterrupted);

UCLASS()
class FRONTIER_API ARTSUnit : public ACharacter, public IRTSSelectable
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSUnit();
	ERTSStance Stance = ERTSStance::Defensive;
	void SetStance(ERTSStance Mode);
	bool OrderSupport(AActor* Target);
	bool CanSupport(AActor* Target) const;
	AActor* SupportOrder() const
	{
		return SupportTarget.Get();
	}

private:
	TWeakObjectPtr<AActor> SupportTarget;
	float NextSupport = 0, NextApproach = 0;
	void ClearSupport();
	void Think();
	void RebuildKit();
	FTimerHandle DecisionTimer;

public:
	URTSHealthComponent* GetHealthComponent() const
	{
		return Health;
	}
	bool IsDead() const;
	void SetAttacking(bool bActive);
	const URTSUnitDefinition* GetDefinition() const
	{
		return UnitDefinition;
	}
	void RefreshVisual();
	void RefreshAppearance()
	{
		RefreshStateColor(UnitState);
	}

	// ==================== 单位状态系统 ====================

	// 单位状态发生变化时通知监听者
	FOnRTSUnitStateChanged OnUnitStateChanged;

	// 单位接收新指令时通知其他任务退出
	FOnRTSCommandInterrupted OnCommandInterrupted;

	// 获取当前单位状态
	ERTSUnitState GetUnitState() const
	{
		return UnitState;
	}

	// 判断单位是否正在施工
	bool IsConstructing() const
	{
		return UnitState == ERTSUnitState::Constructing;
	}

	// 设置单位施工状态
	void SetConstructing(bool bActive);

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

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "RTS|Health")
	TObjectPtr<URTSHealthComponent> Health;

	void HandleDeath();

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

	// 根据当前兵种能力更新组件
	void RefreshAbilityComponents();

	// ==================== 选择系统 ====================

	// 单位脚下的选中圆环
	UPROPERTY(VisibleAnywhere, Category = "RTS|Selection")
	TObjectPtr<UStaticMeshComponent> SelectionRing;
};
