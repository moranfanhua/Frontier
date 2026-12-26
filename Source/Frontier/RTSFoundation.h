#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSSelectable.h"
#include "TimerManager.h"
#include "RTSFoundation.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UArrowComponent;
class ARTSPlayerState;
class ARTSUnit;
class UInstancedStaticMeshComponent;

UENUM()
enum class ERTSProductionState : uint8
{
	Idle,
	Training,
	WaitingForSpace
};

USTRUCT()
struct FRTSTrainingOrder
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere)
	FGuid OrderId;

	UPROPERTY(VisibleAnywhere)
	TWeakObjectPtr<ARTSPlayerState> Payer;

	UPROPERTY(VisibleAnywhere)
	TSubclassOf<ARTSUnit> UnitClass;

	UPROPERTY(VisibleAnywhere)
	int32 PaidCost = 0;

	UPROPERTY(VisibleAnywhere)
	float Duration = 0.f;

	UPROPERTY(VisibleAnywhere)
	int32 ReservedPopulation = 1;
};

UCLASS()
class FRONTIER_API ARTSFoundation : public AActor, public IRTSSelectable
{
	GENERATED_BODY()

public:
	ARTSFoundation();

	// 获取单位出生位置
	FVector GetUnitSpawnLocation() const;

	// 实现可选择接口
	virtual void SetRTSSelected(bool bSelected) override;

	// 尝试训练一名士兵
	bool TryTrainSoldier(ARTSPlayerState* RequestingPlayer);

	// 尝试设置基地集结点
	bool TrySetRallyPoint(ARTSPlayerState* RequestingPlayer, const FVector& TargetLocation);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 根组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Foundation")
	TObjectPtr<USceneComponent> SceneRoot;

	// 基地模型
	UPROPERTY(VisibleAnywhere, Category = "RTS|Foundation")
	TObjectPtr<UStaticMeshComponent> FoundationMesh;

	// 单位出生点
	UPROPERTY(VisibleAnywhere, Category = "RTS|Foundation")
	TObjectPtr<UArrowComponent> UnitSpawnPoint;

	// 基地选中圆环
	UPROPERTY(VisibleAnywhere, Category = "RTS|Selection")
	TObjectPtr<UStaticMeshComponent> SelectionRing;

	// ==================== 资源生产系统 ====================

	// 每次生产的资源数量
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Economy", meta = (ClampMin = "1"))
	int32 IncomeAmount = 1;

	// 资源生产间隔（秒）
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Economy", meta = (ClampMin = "0.1"))
	float IncomeInterval = 5.f;

	// 资源生产定时器句柄
	FTimerHandle IncomeTimerHandle;

	// 执行一次资源生产
	void GenerateIncome();

	// ==================== 士兵生产系统 ====================

	// 士兵蓝图类
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Production")
	TSubclassOf<ARTSUnit> SoldierClass;

	// 士兵训练所需资源
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Production", meta = (ClampMin = "1"))
	int32 SoldierCost = 35;

	// 士兵训练时间（秒）
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Production", meta = (ClampMin = "0.1"))
	float SoldierTrainingTime = 12.f;

	// 队首也占一个位置
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Production", meta = (ClampMin = "1"))
	int32 MaxQueueSize = 5;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|Production")
	TArray<FRTSTrainingOrder> TrainingQueue;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|Production")
	ERTSProductionState ProductionState = ERTSProductionState::Idle;

	// 训练与重试不会同时发生，共用一个定时器
	FTimerHandle TrainingTimerHandle;
	bool bUpdatingQueue = false;

	void StartFrontOrder();
	void FinishTrainSoldier();
	void ClearTrainingQueue(bool bRefund);

	bool TrySpawnTrainedSoldier(const FRTSTrainingOrder& Order, bool& bOutNoSpace);
	ARTSUnit* SpawnSoldierNearExit(TSubclassOf<ARTSUnit> UnitClass, bool& bOutNoSpace);

	// ==================== 基地集结点系统 ====================

	// 是否已经设置集结点
	UPROPERTY(VisibleInstanceOnly, Category = "RTS|RallyPoint")
	bool bHasRallyPoint = false;

	// 集结点世界坐标
	UPROPERTY(VisibleInstanceOnly, Category = "RTS|RallyPoint")
	FVector RallyPointLocation = FVector::ZeroVector;

	// 设置集结点的玩家
	TWeakObjectPtr<ARTSPlayerState> RallyPointPlayer;

	// 向新生成的士兵下达集结命令
	void SendUnitToRallyPoint(ARTSUnit* Unit, ARTSPlayerState* RequestingPlayer);

	// ==================== 集结点可视化 ====================

	// 集结点可视化组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|RallyPoint")
	TObjectPtr<UInstancedStaticMeshComponent> RallyVisual;

	// 当前基地是否被选中
	bool bIsRTSSelected = false;

	// 刷新集结点可视化
	void RefreshRallyVisual();
};