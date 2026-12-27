#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ResourceNode.generated.h"

class USceneComponent;
class UStaticMeshComponent;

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

private:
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