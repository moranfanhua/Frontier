#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Async/Future.h"
#include "World/RTSWorldLayout.h"
#include "RTSWorldMap.generated.h"

class UInstancedStaticMeshComponent;
struct FCollisionQueryParams;

// 逻辑地貌、显示和阻挡分别管理。
UCLASS()
class FRONTIER_API ARTSWorldMap : public AActor
{
	GENERATED_BODY()
	friend struct FRTSSnapshotCodec;

public:
	ARTSWorldMap();
	UPROPERTY(EditAnywhere, Category = "RTS|World")
	TObjectPtr<URTSWorldGeneration> Generation;
	UPROPERTY(EditAnywhere, Category = "RTS|World")
	TObjectPtr<URTSBuildingVision> Vision;
	friend struct FRTSVictoryCheck;

	UPROPERTY(EditInstanceOnly, Category = "RTS|World")
	int32 Seed = 0;
	UPROPERTY(EditInstanceOnly, Category = "RTS|World")
	ERTSMapType MapType = ERTSMapType::Auto;
	int32 ActiveSeed = 0;
	RTSWorld::FLayout Layout;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Barriers;

	void Tick(float DeltaSeconds) override;
	bool Visible(FVector P) const
	{
		return Sight.IsValidIndex(RTSWorld::Index(P)) && Sight[RTSWorld::Index(P)] == 2;
	}
	bool Known(FVector P) const
	{
		return Sight.IsValidIndex(RTSWorld::Index(P)) && Sight[RTSWorld::Index(P)] > 0;
	}
	TArray<uint8> Sight;
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> FogTexture;
	bool GroundReady() const
	{
		return bGroundReady;
	}
	TArray<TWeakObjectPtr<AActor>> Objects;
	bool Concealed(const AActor* Actor) const;
	void IgnoreImages(FCollisionQueryParams& Query, const AActor* Actor) const;

protected:
	virtual void BeginPlay() override;

private:
	friend struct FRTSWorldCheck;
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> SurfaceMaterial;
	void Survey(APlayerController* PC);
	void UpdateImages(APlayerController* PC, bool bRefreshStatic);
	void UploadFog();
	void FinishGround();
	TFuture<TArray<FColor>> GroundJob;
	bool bGroundReady = false;
	TArray<uint8> UploadedSight;
	float NextSurvey = 0;
	TMap<TWeakObjectPtr<AActor>, TArray<TWeakObjectPtr<class ARTSWorldImage>>> Images;
	// 数组由构造函数按枚举顺序建立，关卡中旧版本的组件列表不能覆盖它。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> TerrainLayers;
};
