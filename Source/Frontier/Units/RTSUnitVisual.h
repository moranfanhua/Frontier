#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SpineSkeletonRendererComponent.h"
#include "RTSUnitVisual.generated.h"

class ARTSUnit;
enum class ERTSUnitState : uint8;

UCLASS(BlueprintType)
class FRONTIER_API URTSUnitVisual : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Spine")
	TObjectPtr<class USpineAtlasAsset> Atlas;
	UPROPERTY(EditAnywhere, Category = "Spine")
	TObjectPtr<class USpineSkeletonDataAsset> SkeletonData;
	UPROPERTY(EditAnywhere, Category = "Spine", meta = (ClampMin = "0.001"))
	float Scale = 1.f;
	UPROPERTY(EditAnywhere, Category = "Spine")
	float HeightOffset = 0.f;
	// Degrees away from vertical toward the ground, independent of unit yaw.
	UPROPERTY(EditAnywhere, Category = "Spine", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float Tilt = 60.f;
	UPROPERTY(EditAnywhere, Category = "Spine", meta = (ClampMin = "0.01"))
	float VerticalScale = 1.f;

	UPROPERTY(EditAnywhere, Category = "Spine|Shadow")
	TObjectPtr<UStaticMesh> ShadowPlane;
	UPROPERTY(EditAnywhere, Category = "Spine|Shadow")
	TObjectPtr<UMaterialInterface> ShadowMaterial;
	// World X and Y diameters in cm for a 100 cm plane.
	UPROPERTY(EditAnywhere, Category = "Spine|Shadow")
	FVector2D ShadowSize = FVector2D(72, 128);

	// Empty defaults preserve case-sensitive Spine clip names during UE delta serialization.
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Idle;
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Walk;
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Build;
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Attack;
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Hit;
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Death;

	// Optional locomotion rig for combat skeletons without a walk cycle.
	UPROPERTY(EditAnywhere, Category = "Spine|Movement")
	TObjectPtr<USpineAtlasAsset> WalkAtlas;
	UPROPERTY(EditAnywhere, Category = "Spine|Movement")
	TObjectPtr<USpineSkeletonDataAsset> WalkSkeletonData;
	UPROPERTY(EditAnywhere, Category = "Spine|Movement", meta = (ClampMin = "0.001"))
	float WalkScaleMultiplier = 1.f;

	// Optional separate rig for units whose locomotion skeleton lacks a death animation.
	UPROPERTY(EditAnywhere, Category = "Spine|Death")
	TObjectPtr<USpineAtlasAsset> DeathAtlas;
	UPROPERTY(EditAnywhere, Category = "Spine|Death")
	TObjectPtr<USpineSkeletonDataAsset> DeathSkeletonData;
	UPROPERTY(EditAnywhere, Category = "Spine|Death", meta = (ClampMin = "0.001"))
	float DeathScaleMultiplier = 1.f;
};

UCLASS()
class URTSUnitRenderer : public USpineSkeletonRendererComponent
{
	GENERATED_BODY()
public:
	static void Configure(ARTSUnit* Unit, URTSUnitVisual* Config);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* TickFunction) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<URTSUnitVisual> Visual;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> FootShadow;
	UPROPERTY(Transient)
	TObjectPtr<class USpineSkeletonAnimationComponent> Animation;

	void StateChanged(ERTSUnitState State);
	void AttackStarted();
	void Hit();
	void PlayOnce(const FString& Clip);
	const FString& Loop(ERTSUnitState State) const;
};
