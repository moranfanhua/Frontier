#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Extractor.generated.h"

class ARTSPlayerState;
class URTSIncomeComponent;
class URTSOwnershipComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class FRONTIER_API AExtractor : public AActor
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	AExtractor();
	bool Electric = false;
	bool UpgradeDrive(ARTSPlayerState* P);

	// 初始化采集设施的归属和资源生产
	bool InitializeExtractor(ARTSPlayerState* Player, int32 Amount, float Interval);

protected:
	bool bProducesFood = false;
	UPROPERTY(VisibleAnywhere, Category = "RTS|Health")
	TObjectPtr<class URTSHealthComponent> Health;

	virtual void BeginPlay() override;
	void HandleDeath();

	// ==================== 场景组件 ====================

	// 根组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Extractor")
	TObjectPtr<USceneComponent> SceneRoot;

	// 采集设施模型
	UPROPERTY(VisibleAnywhere, Category = "RTS|Extractor")
	TObjectPtr<UStaticMeshComponent> ExtractorMesh;

	// ==================== 功能组件 ====================

	// 归属组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Extractor")
	TObjectPtr<URTSOwnershipComponent> Ownership;

	// 资源收入组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Extractor")
	TObjectPtr<URTSIncomeComponent> Income;
};
