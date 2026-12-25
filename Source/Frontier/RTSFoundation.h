#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSSelectable.h"
#include "RTSFoundation.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UArrowComponent;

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

protected:
	virtual void BeginPlay() override;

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
};