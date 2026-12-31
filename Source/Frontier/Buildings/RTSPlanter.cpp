#include "RTSPlanter.h"
#include "Combat/RTSHealthComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace PlanterVisual
{
static void SetSurface(UStaticMeshComponent* Mesh)
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
	    TEXT("/Game/RTS/Materials/M_UnitState.M_UnitState"));
	if (Material.Succeeded())
		Mesh->SetMaterial(0, Material.Object);
}

static void Tint(UStaticMeshComponent* Mesh, FLinearColor Color)
{
	if (auto* Mat = Mesh->CreateDynamicMaterialInstance(0))
		Mat->SetVectorParameterValue(TEXT("StateColor"), Color);
}
} // namespace PlanterVisual

ARTSPlanterSite::ARTSPlanterSite()
{
	ExtractorClass = ARTSPlanter::StaticClass();
	BuildCost = 40;
	BuildSeconds = 15;
	IncomeAmount = 2;
	IncomeInterval = 5;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	NodeMesh->SetStaticMesh(Cube.Object);
	PlanterVisual::SetSurface(NodeMesh);
	NodeMesh->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0, 0, 6), FVector(1.6, 1.6, .12)));
	NodeMesh->SetCanEverAffectNavigation(false);
	NodeMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	NodeMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	NodeMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	for (int32 i = 0; i < 2; ++i)
	{
		auto* Bar = CreateDefaultSubobject<UStaticMeshComponent>(i ? TEXT("Across") : TEXT("Along"));
		Bar->SetupAttachment(SceneRoot);
		Bar->ComponentTags.Add(TEXT("Cross"));
		Bar->SetStaticMesh(Cube.Object);
		PlanterVisual::SetSurface(Bar);
		Bar->SetRelativeTransform(FTransform(FRotator(0, i ? 90 : 0, 0), FVector(0, 0, 13), FVector(.98, .23, .02)));
		Bar->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}
void ARTSPlanterSite::BeginPlay()
{
	Super::BeginPlay();
	PlanterVisual::Tint(NodeMesh, FLinearColor(.008f, .25f, .07f));
	TInlineComponentArray<UStaticMeshComponent*> Parts(this);
	for (auto* Part : Parts)
		if (Part->ComponentHasTag(TEXT("Cross")))
			PlanterVisual::Tint(Part, FLinearColor(1, 1, 1));
}

ARTSPlanter::ARTSPlanter()
{
	bProducesFood = true;
	Health->SetDefaultHealth(300);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ExtractorMesh->SetStaticMesh(Cube.Object);
	PlanterVisual::SetSurface(ExtractorMesh);
	ExtractorMesh->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0, 0, 22), FVector(1.6, 1.6, .44)));
	for (int32 i = 0; i < 4; ++i)
	{
		auto* Row = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Row%d"), i));
		Row->SetupAttachment(SceneRoot);
		Row->SetStaticMesh(Cube.Object);
		PlanterVisual::SetSurface(Row);
		Row->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Row->SetRelativeTransform(
		    FTransform(FRotator::ZeroRotator, FVector(0, 36 * i - 54, 53), FVector(1.4, .26, .2)));
		Row->ComponentTags.Add(TEXT("Crop"));
	}
	Marker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Selection"));
	Marker->SetupAttachment(SceneRoot);
	Marker->SetStaticMesh(Cube.Object);
	PlanterVisual::SetSurface(Marker);
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0, 0, 1), FVector(1.8, 1.8, .04)));
	Marker->SetHiddenInGame(true);
}
void ARTSPlanter::BeginPlay()
{
	Super::BeginPlay();
	PlanterVisual::Tint(ExtractorMesh, FLinearColor(.06f, .11f, .16f));
	PlanterVisual::Tint(Marker, FLinearColor(.03f, 1, .78f));
	TInlineComponentArray<UStaticMeshComponent*> Parts(this);
	for (auto* Part : Parts)
		if (Part->ComponentHasTag(TEXT("Crop")))
			PlanterVisual::Tint(Part, FLinearColor(.22f, .82f, .08f));
}
void ARTSPlanter::SetRTSSelected(bool bSelected)
{
	Marker->SetHiddenInGame(!bSelected);
}
