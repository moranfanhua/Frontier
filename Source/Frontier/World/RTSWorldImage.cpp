#include "World/RTSWorldImage.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Units/RTSUnit.h"

ARTSWorldImage::ARTSWorldImage()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
}

void ARTSWorldImage::Sync(AActor* Source, FVector Offset)
{
	const bool Unit = Source->IsA<ARTSUnit>();
	SetActorHiddenInGame(Source->IsHidden());
	SetActorEnableCollision(Source->GetActorEnableCollision());
	TInlineComponentArray<UPrimitiveComponent*> Components(Source);
	for (auto* Original : Components)
	{
		auto* Mesh = Cast<UStaticMeshComponent>(Original);
		auto* Box = Cast<UBoxComponent>(Original);
		auto* Capsule = Cast<UCapsuleComponent>(Original);
		if ((!Mesh && !Box && !Capsule) || Original->IsA<UInstancedStaticMeshComponent>())
			continue;
		auto& Ref = Parts.FindOrAdd(Original);
		auto* Copy = Ref.Get();
		const bool Fresh = !Copy;
		if (Fresh)
		{
			if (Mesh)
				Copy = NewObject<UStaticMeshComponent>(this);
			else if (Box)
				Copy = NewObject<UBoxComponent>(this);
			else
				Copy = NewObject<UCapsuleComponent>(this);
			Copy->SetupAttachment(GetRootComponent());
			Copy->SetGenerateOverlapEvents(false);
			Copy->SetCanEverAffectNavigation(false);
			Ref = Copy;
		}
		if (Mesh)
		{
			auto* Model = CastChecked<UStaticMeshComponent>(Copy);
			if (Model->GetStaticMesh() != Mesh->GetStaticMesh())
				Model->SetStaticMesh(Mesh->GetStaticMesh());
			for (int32 I = 0; I < Mesh->GetNumMaterials(); ++I)
				if (Model->GetMaterial(I) != Mesh->GetMaterial(I))
					Model->SetMaterial(I, Mesh->GetMaterial(I));
		}
		else if (Box)
		{
			auto* Shape = CastChecked<UBoxComponent>(Copy);
			if (Shape->GetUnscaledBoxExtent() != Box->GetUnscaledBoxExtent())
				Shape->SetBoxExtent(Box->GetUnscaledBoxExtent());
		}
		else if (Fresh)
			CastChecked<UCapsuleComponent>(Copy)->SetCapsuleSize(Capsule->GetUnscaledCapsuleRadius(),
			                                                     Capsule->GetUnscaledCapsuleHalfHeight());
		FTransform At = Original->GetComponentTransform();
		At.AddToTranslation(Offset);
		if (!Copy->GetComponentTransform().Equals(At))
			Copy->SetWorldTransform(At);
		Copy->SetVisibility(Original->IsVisible());
		Copy->SetHiddenInGame(Original->bHiddenInGame);
		Copy->SetCastShadow(Original->CastShadow);
		if (Unit)
		{
			if (Fresh)
			{
				Copy->SetCollisionResponseToAllChannels(ECR_Ignore);
				Copy->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
				Copy->SetCollisionEnabled(Capsule ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
			}
		}
		else
		{
			if (Copy->GetCollisionObjectType() != Original->GetCollisionObjectType())
				Copy->SetCollisionObjectType(Original->GetCollisionObjectType());
			if (Copy->GetCollisionResponseToChannels() != Original->GetCollisionResponseToChannels())
				Copy->SetCollisionResponseToChannels(Original->GetCollisionResponseToChannels());
			if (Copy->GetCollisionEnabled() != Original->GetCollisionEnabled())
				Copy->SetCollisionEnabled(Original->GetCollisionEnabled());
			Copy->SetCanEverAffectNavigation(Original->CanEverAffectNavigation());
		}
		if (Fresh)
			Copy->RegisterComponent();
	}
	for (auto It = Parts.CreateIterator(); It; ++It)
		if (!It.Key().IsValid())
		{
			if (It.Value().IsValid())
				It.Value()->DestroyComponent();
			It.RemoveCurrent();
		}
}
