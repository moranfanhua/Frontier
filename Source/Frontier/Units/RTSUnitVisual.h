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
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Idle = TEXT("idle");
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Walk = TEXT("walk");
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Build = TEXT("build");
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Attack = TEXT("attack");
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Hit = TEXT("hit");
	UPROPERTY(EditAnywhere, Category = "Animations")
	FString Death = TEXT("death");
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
	TObjectPtr<class USpineSkeletonAnimationComponent> Animation;

	void StateChanged(ERTSUnitState State);
	void AttackStarted();
	void Hit();
	void PlayOnce(const FString& Clip);
	const FString& Loop(ERTSUnitState State) const;
};
