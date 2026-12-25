#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSFoundation.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UArrowComponent;

UCLASS()
class FRONTIER_API ARTSFoundation : public AActor
{
    GENERATED_BODY()

public:
    ARTSFoundation();

    // 获取单位出生位置
    FVector GetUnitSpawnLocation() const;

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
};