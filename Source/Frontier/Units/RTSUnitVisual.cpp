#include "RTSUnitVisual.h"
#include "RTSUnit.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Combat/RTSRaiderComponent.h"
#include "Combat/RTSGuardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "SpineSkeletonAnimationComponent.h"
#include "SpineAtlasAsset.h"
#include "SpineSkeletonDataAsset.h"

void URTSUnitRenderer::Configure(ARTSUnit* Unit, URTSUnitVisual* Config)
{
	auto* Body = Unit->FindComponentByTag<UStaticMeshComponent>(TEXT("UnitBody"));
	auto* Attack = Unit->FindComponentByClass<URTSAttackComponent>();
	if (auto* Old = Unit->FindComponentByClass<URTSUnitRenderer>())
	{
		Unit->OnUnitStateChanged.RemoveAll(Old);
		Unit->GetHealthComponent()->OnSurvivedHit.RemoveAll(Old);
		if (Attack)
			Attack->OnAttackStarted.RemoveAll(Old);
		if (Old->FootShadow)
			Old->FootShadow->DestroyComponent();
		Old->Animation->DestroyComponent();
		Old->DestroyComponent();
		if (Body)
			Body->SetHiddenInGame(false);
	}
	if (!Config || !Config->Atlas || !Config->SkeletonData || Config->Atlas->atlasPages.IsEmpty() ||
	    Config->Atlas->atlasPages.Contains(nullptr) || Config->Scale <= 0.f)
		return;

	auto* Anim = NewObject<USpineSkeletonAnimationComponent>(Unit);
	Anim->Atlas = Config->Atlas;
	Anim->SkeletonData = Config->SkeletonData;
	Anim->RegisterComponent();
	if (!Anim->HasAnimation(Config->Idle))
	{
		UE_LOG(LogTemp, Warning, TEXT("Spine: missing idle clip '%s' in %s"), *Config->Idle, *Config->GetName());
		Anim->DestroyComponent();
		return;
	}

	auto* View = NewObject<URTSUnitRenderer>(Unit);
	View->Visual = Config;
	View->Animation = Anim;
	View->SetupAttachment(Unit->GetCapsuleComponent());
	View->SetAbsolute(false, true, false);
	View->SetRelativeLocation(
	    FVector(0, 0, Config->HeightOffset - Unit->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	// Keep the foot pivot fixed while tilting the Spine XZ plane.
	View->SetRelativeRotation(FRotator(0, 90, -Config->Tilt));
	View->bCreateCollision = false;
	View->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	View->SetCanEverAffectNavigation(false);
	View->SetCastShadow(false);
	View->RegisterComponent();
	View->AddTickPrerequisiteComponent(Anim);

	if (Config->ShadowPlane && Config->ShadowMaterial && Config->ShadowSize.X > 0 && Config->ShadowSize.Y > 0)
	{
		// A sibling of the sprite so tilt and facing never rotate the ground shadow.
		auto* Shadow = NewObject<UStaticMeshComponent>(Unit);
		View->FootShadow = Shadow;
		Shadow->SetupAttachment(Unit->GetCapsuleComponent());
		Shadow->SetAbsolute(false, true, false);
		Shadow->SetRelativeLocation(FVector(0, 0, 1.5f - Unit->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
		Shadow->SetRelativeScale3D(FVector(Config->ShadowSize / 100., 1.));
		Shadow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shadow->SetCanEverAffectNavigation(false);
		Shadow->SetCastShadow(false);
		Shadow->SetTranslucentSortPriority(-1);
		Shadow->SetStaticMesh(Config->ShadowPlane);
		Shadow->SetMaterial(0, Config->ShadowMaterial);
		Shadow->RegisterComponent();
	}

	Unit->OnUnitStateChanged.AddUObject(View, &URTSUnitRenderer::StateChanged);
	Unit->GetHealthComponent()->OnSurvivedHit.AddUObject(View, &URTSUnitRenderer::Hit);
	if (Attack)
		Attack->OnAttackStarted.AddUObject(View, &URTSUnitRenderer::AttackStarted);
	View->StateChanged(Unit->GetUnitState());
	if (Body)
		Body->SetHiddenInGame(true);
}

void URTSUnitRenderer::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	if (!Visual || !Animation)
		return;
	const double Side = GetOwner()->GetActorForwardVector().Y;
	FVector Size = GetRelativeScale3D();
	if (!GetOwner<ARTSUnit>()->IsDead() && FMath::Abs(Side) > .05 && (Side < 0) != (Size.X < 0))
	{
		Size.X = -Size.X;
		SetRelativeScale3D(Size);
	}
	const bool Enemy = GetOwner()->FindComponentByClass<URTSRaiderComponent>() ||
	                   GetOwner()->FindComponentByClass<URTSGuardComponent>();
	Color = Enemy ? FLinearColor(1.f, .45f, .45f) : FLinearColor::White;
	Super::TickComponent(DeltaTime, TickType, TickFunction);
}

const FString& URTSUnitRenderer::Loop(ERTSUnitState State) const
{
	if (State == ERTSUnitState::Moving && Animation->HasAnimation(Visual->Walk))
		return Visual->Walk;
	if (State == ERTSUnitState::Constructing && Animation->HasAnimation(Visual->Build))
		return Visual->Build;
	return Visual->Idle;
}

void URTSUnitRenderer::StateChanged(ERTSUnitState State)
{
	const bool Moving = State == ERTSUnitState::Moving;
	const bool Dead = State == ERTSUnitState::Dead;
	auto* Atlas = Moving ? Visual->WalkAtlas.Get() : Dead ? Visual->DeathAtlas.Get() : nullptr;
	auto* Data = Moving ? Visual->WalkSkeletonData.Get() : Dead ? Visual->DeathSkeletonData.Get() : nullptr;
	float Scale = Visual->Scale;
	bool UseAlternate = false;
	if (Atlas && Data && !Atlas->atlasPages.IsEmpty() && !Atlas->atlasPages.Contains(nullptr))
	{
		Animation->Atlas = Atlas;
		Animation->SkeletonData = Data;
		// HasAnimation rebuilds the native skeleton when the atlas/data pair changes.
		UseAlternate = Animation->HasAnimation(Moving ? Visual->Walk : Visual->Death);
	}
	if (UseAlternate)
		Scale *= Moving ? Visual->WalkScaleMultiplier : Visual->DeathScaleMultiplier;
	else
	{
		Animation->Atlas = Visual->Atlas;
		Animation->SkeletonData = Visual->SkeletonData;
	}
	// Recompute from the asset so repeated transitions never accumulate scale.
	SetRelativeScale3D(FVector(GetRelativeScale3D().X < 0 ? -Scale : Scale, Scale, Scale * Visual->VerticalScale));
	if (Dead)
	{
		if (FootShadow)
			FootShadow->SetHiddenInGame(true);
		Animation->SetAnimation(0, Animation->HasAnimation(Visual->Death) ? Visual->Death : Visual->Idle, false);
		return;
	}
	Animation->SetAnimation(0, Loop(State), true);
}

void URTSUnitRenderer::PlayOnce(const FString& Clip)
{
	const auto State = GetOwner<ARTSUnit>()->GetUnitState();
	if (State != ERTSUnitState::Dead && Animation->HasAnimation(Clip))
	{
		auto* Entry = Animation->SetAnimation(0, Clip, false);
		// A faster unit must finish the swing before the next attack restarts the track.
		const auto* Def = GetOwner<ARTSUnit>()->GetDefinition();
		if (Entry && Clip == Visual->Attack && Def && Def->AttackInterval > 0.f)
			Entry->SetTimeScale(FMath::Max(1.f, Animation->GetAnimationDuration(Clip) / Def->AttackInterval));
		Animation->AddAnimation(0, Loop(State), true, 0.f);
	}
}

void URTSUnitRenderer::AttackStarted()
{
	PlayOnce(Visual->Attack);
}

void URTSUnitRenderer::Hit()
{
	PlayOnce(Visual->Hit);
}
