#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "Player/RTSSelectable.h"
#include "TimerManager.h"
#include "Units/RTSUnitDefinition.h"
#include "Match/RTSEconomy.h"
#include "RTSFoundation.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UArrowComponent;
class ARTSPlayerState;
class ARTSUnit;
class UInstancedStaticMeshComponent;
class URTSIncomeComponent;

UENUM()
enum class ERTSProductionState : uint8
{
	Idle,
	Training,
	WaitingForSpace
};

// 训练请求执行结果
UENUM()
enum class ERTSTrainResult : uint8
{
	Rejected,           // 请求被拒绝
	Success,            // 下单成功
	QueueFull,          // 生产队列已满
	NotEnoughResources, // 资源不足
	NotEnoughCivilians  // 平民不足
};

USTRUCT()
struct FRTSTrainingOrder
{
	GENERATED_BODY()

	// 订单唯一编号
	UPROPERTY(VisibleAnywhere)
	FGuid OrderId;

	// 付款玩家
	UPROPERTY(VisibleAnywhere)
	TWeakObjectPtr<ARTSPlayerState> Payer;

	// 兵种数据资产
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<URTSUnitDefinition> Definition;

	// 生成的单位蓝图类
	UPROPERTY(VisibleAnywhere)
	TSubclassOf<ARTSUnit> UnitClass;

	// 实际支付费用
	UPROPERTY(VisibleAnywhere)
	FRTSBundle PaidCost;

	// 训练持续时间
	UPROPERTY(VisibleAnywhere)
	float Duration = 0.f;

	// 预留人口数量
	UPROPERTY(VisibleAnywhere)
	int32 ReservedPopulation = 1;
};

// 提供给 UI 使用的生产订单快照
struct FRTSQueueEntry
{
	// 订单唯一编号
	FGuid OrderId;

	// 兵种显示名称
	FText UnitName;

	// 订单训练时长
	float Duration = 0.f;

	// 是否正在等待出生空位
	bool bWaitingForSpace = false;
};

UCLASS()
class FRONTIER_API URTSUnitProductionComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;
	friend class ARTSFoundation;

public:
	ERTSProducer Channel = ERTSProducer::Headquarters;
	FVector GetUnitSpawnLocation() const;
	float Duration(const URTSUnitDefinition* Def, ARTSPlayerState* P) const;
	void EndPlay(const EEndPlayReason::Type Reason) override;
	// ==================== 生产状态查询 ====================

	// 生产队列发生变化时通知监听者
	FSimpleMulticastDelegate OnProductionChanged;

	// 获取当前训练队列数量（包含正在训练的单位）
	int32 GetTrainingCount() const
	{
		return TrainingQueue.Num();
	}

	// 查询队首订单的训练进度及剩余时间
	bool TryGetFrontProgress(float& OutFraction, float& OutRemaining) const;

	// 获取当前生产队列的展示快照
	TArray<FRTSQueueEntry> GetQueueSnapshot() const;

	// 获取生产队列最大容量
	int32 GetQueueCapacity() const
	{
		return MaxQueueSize;
	}

	// 获取当前生产状态
	ERTSProductionState GetProductionState() const
	{
		return ProductionState;
	}

	// 获取当前队首订单的兵种数据资产
	const URTSUnitDefinition* GetFrontDefinition() const
	{
		return TrainingQueue.IsEmpty() ? nullptr : TrainingQueue[0].Definition.Get();
	}

	// 查询当前基地可以训练的兵种
	URTSUnitDefinition* FindTrainableUnit(ERTSUnitType Type) const;

	// 获取所有合法的可训练兵种，按兵种枚举顺序排列
	TArray<const URTSUnitDefinition*> GetTrainableDefinitions() const;

	// 尝试训练指定单位
	ERTSTrainResult TryTrainUnit(ARTSPlayerState* RequestingPlayer, ERTSUnitType UnitType);

	// 尝试取消指定的生产订单
	bool TryCancelTraining(ARTSPlayerState* RequestingPlayer, FGuid OrderId);

	// 尝试设置基地集结点
	bool TrySetRallyPoint(ARTSPlayerState* RequestingPlayer, const FVector& TargetLocation);

private:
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
	void FinishFrontOrder();
	void ClearTrainingQueue(bool bRefund);

	bool TrySpawnTrainedUnit(const FRTSTrainingOrder& Order, bool& bOutNoSpace);
	ARTSUnit* SpawnUnitNearExit(TSubclassOf<ARTSUnit> UnitClass, bool& bOutNoSpace);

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
};

UCLASS()
class FRONTIER_API ARTSFoundation : public AActor, public IRTSSelectable
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSFoundation();
	static FRTSBundle TrainingBill(const URTSUnitDefinition* Def);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<URTSUnitProductionComponent> Production;
	int GetTrainingCount() const
	{
		return Production->GetTrainingCount();
	}
	bool TryGetFrontProgress(float& F, float& R) const
	{
		return Production->TryGetFrontProgress(F, R);
	}
	TArray<FRTSQueueEntry> GetQueueSnapshot() const
	{
		return Production->GetQueueSnapshot();
	}
	int GetQueueCapacity() const
	{
		return Production->GetQueueCapacity();
	}
	ERTSProductionState GetProductionState() const
	{
		return Production->GetProductionState();
	}
	const URTSUnitDefinition* GetFrontDefinition() const
	{
		return Production->GetFrontDefinition();
	}
	URTSUnitDefinition* FindTrainableUnit(ERTSUnitType T) const
	{
		return Production->FindTrainableUnit(T);
	}
	TArray<const URTSUnitDefinition*> GetTrainableDefinitions() const
	{
		return Production->GetTrainableDefinitions();
	}
	ERTSTrainResult TryTrainUnit(ARTSPlayerState* P, ERTSUnitType T)
	{
		return Production->TryTrainUnit(P, T);
	}
	bool TryCancelTraining(ARTSPlayerState* P, FGuid Id)
	{
		return Production->TryCancelTraining(P, Id);
	}
	bool TrySetRallyPoint(ARTSPlayerState* P, const FVector& Point)
	{
		return Production->TrySetRallyPoint(P, Point);
	}
	void StartBaseIncome();
	// 获取单位出生位置
	FVector GetUnitSpawnLocation() const;
	bool AddCivilian(ARTSPlayerState* Player);
	bool TryRetire(ARTSPlayerState* Player, ARTSUnit* Unit);

	// 实现可选择接口
	virtual void SetRTSSelected(bool bSelected) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "RTS|Health")
	TObjectPtr<class URTSHealthComponent> Health;

	void HandleDeath();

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

	// 资源收入组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Economy")
	TObjectPtr<URTSIncomeComponent> IncomeComponent;

	ARTSUnit* SpawnCivilian(ARTSPlayerState* Player);
	friend class URTSUnitProductionComponent;
	// ==================== 集结点可视化 ====================

	// 集结点可视化组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|RallyPoint")
	TObjectPtr<UInstancedStaticMeshComponent> RallyVisual;

	// 当前基地是否被选中
	bool bIsRTSSelected = false;

	// 刷新集结点可视化
	void RefreshRallyVisual();
};
