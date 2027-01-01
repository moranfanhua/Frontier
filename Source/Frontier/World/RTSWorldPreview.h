#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/RTSWorldLayout.h"
#include "RTSWorldPreview.generated.h"

class UInstancedStaticMeshComponent;

// 保留原关卡的序列化类名。逻辑地貌、显示和阻挡分别管理。
UCLASS()
class FRONTIER_API ARTSWorldPreview : public AActor
{
	GENERATED_BODY()

public:
	ARTSWorldPreview();

	UPROPERTY(EditInstanceOnly, Category = "RTS|World")
	int32 Seed = 0;
	int32 ActiveSeed = 0;
	RTSWorld::FLayout Layout;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Barriers;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> TerrainLayers;
};
