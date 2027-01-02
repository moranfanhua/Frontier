#include "Buildings/RTSBuildingModel.h"
#include "Match/RTSGameMode.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

const FRTSBuildingModel* FRTSBuildingModel::Find(const AActor* Building)
{
	const auto* Mode = Building->GetWorld()->GetAuthGameMode<ARTSGameMode>();
	if (!Mode)
		return nullptr;
	for (auto* Type = Building->GetClass(); Type; Type = Type->GetSuperClass())
		if (const auto* Model = Mode->BuildingModels.Find(Type))
			return Model->Mesh ? Model : nullptr;
	return nullptr;
}

UStaticMeshComponent* FRTSBuildingModel::Attach(AActor* Building, UStaticMeshComponent* Placeholder)
{
	const auto* Model = Find(Building);
	if (!Model)
		return nullptr;

	auto* Visual = NewObject<UStaticMeshComponent>(Building);
	Visual->SetupAttachment(Building->GetRootComponent());
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetCanEverAffectNavigation(false);
	Visual->SetStaticMesh(Model->Mesh);
	Visual->SetRelativeTransform(Model->Offset);
	Visual->RegisterComponent();
	// Keep the existing collision, navigation and selection geometry.
	Placeholder->SetHiddenInGame(true);
	return Visual;
}
