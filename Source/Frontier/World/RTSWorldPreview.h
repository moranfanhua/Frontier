#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSWorldPreview.generated.h"

class UInstancedStaticMeshComponent;

// 仅用于在独立关卡里验证环绕与地貌。所有实例都是无碰撞的显示层。
UCLASS()
class FRONTIER_API ARTSWorldPreview : public AActor
{
	GENERATED_BODY()

public:
	ARTSWorldPreview();

	UPROPERTY(EditInstanceOnly, Category = "RTS|World")
	int32 Seed = 20270101;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> TerrainLayers;
};
