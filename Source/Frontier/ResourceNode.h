#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ResourceNode.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class URTSBuilderComponent;

UCLASS()
class FRONTIER_API AResourceNode : public AActor
{
	GENERATED_BODY()

public:
	AResourceNode();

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

	// 判断矿点是否已经完成建设
	bool IsBuilt() const
	{
		return bBuilt;
	}

	// 将矿点标记为已完成建设
	bool MarkBuilt(const URTSBuilderComponent* Builder);

private:
	// ==================== 矿点预占 ====================

	// 当前预占矿点的建造组件
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|Build")
	TWeakObjectPtr<URTSBuilderComponent> ReservedBy;

	// 矿点是否已经完成建设
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "RTS|Build")
	bool bBuilt = false;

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