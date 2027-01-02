#pragma once
#include "CoreMinimal.h"
#include "RTSBuildingModel.generated.h"

USTRUCT(BlueprintType)
struct FRTSBuildingModel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere)
	FTransform Offset = FTransform::Identity;

	static const FRTSBuildingModel* Find(const AActor* Building);
	static UStaticMeshComponent* Attach(AActor* Building, UStaticMeshComponent* Placeholder);
};
