#include "RTSUnitVisual.h"
#include "RTSUnit.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Combat/RTSRaiderComponent.h"
#include "Combat/RTSGuardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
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
	// Local X points screen-right, local Z points up the fixed RTS camera plane.
	View->SetRelativeRotation(FRotator(0, 90, -60));
	View->SetRelativeScale3D(FVector(Config->Scale));
	View->bCreateCollision = false;
	View->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	View->SetCanEverAffectNavigation(false);
	View->SetCastShadow(false);
	View->RegisterComponent();
	View->AddTickPrerequisiteComponent(Anim);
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
	if (!GetOwner<ARTSUnit>()->IsDead() && FMath::Abs(Side) > .05)
		SetRelativeScale3D(FVector(Side < 0 ? -Visual->Scale : Visual->Scale, Visual->Scale, Visual->Scale));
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
	if (State == ERTSUnitState::Dead)
	{
		if (Visual->DeathAtlas && Visual->DeathSkeletonData && !Visual->DeathAtlas->atlasPages.IsEmpty() &&
		    !Visual->DeathAtlas->atlasPages.Contains(nullptr))
		{
			Animation->Atlas = Visual->DeathAtlas;
			Animation->SkeletonData = Visual->DeathSkeletonData;
			// HasAnimation refreshes the native skeleton after an asset change.
			if (Animation->HasAnimation(Visual->Death))
				SetRelativeScale3D(GetRelativeScale3D() * Visual->DeathScaleMultiplier);
			else
			{
				Animation->Atlas = Visual->Atlas;
				Animation->SkeletonData = Visual->SkeletonData;
			}
		}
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
		Animation->SetAnimation(0, Clip, false);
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
