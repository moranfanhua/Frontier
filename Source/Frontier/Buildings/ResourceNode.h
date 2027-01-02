#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ResourceNode.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class URTSBuilderComponent;
class AExtractor;
class ARTSPlayerState;

UCLASS()
class FRONTIER_API AResourceNode : public AActor
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	AResourceNode();
	// -1 根据开采速度判断，0 无限，正数为可采总量。
	UPROPERTY(EditAnywhere, Category = "RTS|Economy", meta = (ClampMin = "-1"))
	int32 Deposit = -1;
	int32 RemainingOre() const
	{
		int32 limit = Deposit < 0 ? (IncomeAmount * 60.f > 15.f * IncomeInterval ? 300 : 0) : Deposit;
		return limit ? FMath::Max(0, limit - Extracted) : -1;
	}
	void RecordExtraction(int Amount)
	{
		if (HasAuthority() && Amount > 0 && RemainingOre() > 0)
			Extracted += FMath::Min(RemainingOre(), Amount);
	}
	int32 GetBuildCost() const
	{
		return BuildCost;
	}
	float GetBuildSeconds() const
	{
		return BuildSeconds;
	}
	AExtractor* GetFacility() const
	{
		return ActiveExtractor.Get();
	}
	virtual bool IsPlanterSite() const
	{
		return false;
	}

	// ==================== 资源收益查询 ====================

	// 获取每次产生的资源数量
	int32 GetIncomeAmount() const
	{
		return IncomeAmount;
	}

	// 获取资源生产间隔
	float GetIncomeInterval() const
	{
		return IncomeInterval;
	}

	// ==================== 矿点预占管理 ====================

	// 判断矿点是否已经被预占
	bool IsReserved() const;

	// 判断矿点是否由指定建造组件预占
	bool IsReservedBy(const URTSBuilderComponent* Builder) const;

	// 尝试预占矿点
	bool TryReserve(URTSBuilderComponent* Builder);

	// 释放矿点预占
	void ReleaseReservation(const URTSBuilderComponent* Builder);

	// 判断当前矿点是否存在有效的采集设施
	virtual bool IsBuilt() const
	{
		return ActiveExtractor.IsValid();
	}

	// 尝试创建采集设施
	bool TryCreateExtractor(const URTSBuilderComponent* Builder, ARTSPlayerState* Player);

protected:
	// 矿点退出游戏世界时清理关联设施
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Build", meta = (ClampMin = "1"))
	int32 BuildCost = 20;
	int32 Extracted = 0;
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Build", meta = (ClampMin = "0.1"))
	float BuildSeconds = 12.f;

private:
	// ==================== 矿点预占 ====================

	// 当前预占矿点的建造组件
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|Build")
	TWeakObjectPtr<URTSBuilderComponent> ReservedBy;

protected:
	// 采集设施生成时使用的建筑类
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Build")
	TSubclassOf<AExtractor> ExtractorClass;

	// 当前矿点上已经建成的采集设施
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|Build")
	TWeakObjectPtr<AExtractor> ActiveExtractor;

	// ==================== 场景组件 ====================

	// 根组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Node")
	TObjectPtr<USceneComponent> SceneRoot;

	// 矿点模型
	UPROPERTY(VisibleAnywhere, Category = "RTS|Node")
	TObjectPtr<UStaticMeshComponent> NodeMesh;

	// ==================== 资源配置 ====================

	// 每次产生的资源数量
	UPROPERTY(EditAnywhere, Category = "RTS|Economy", meta = (ClampMin = "1"))
	int32 IncomeAmount = 1;

	// 资源生产间隔，单位为秒
	UPROPERTY(EditAnywhere, Category = "RTS|Economy", meta = (ClampMin = "0.1"))
	float IncomeInterval = 4.f;
};
UCLASS()
class FRONTIER_API ARTSCrystalNode : public AResourceNode
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSCrystalNode();
	void BeginPlay() override;
};
