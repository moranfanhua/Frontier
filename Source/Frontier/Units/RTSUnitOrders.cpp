#include "RTSUnit.h"
#include "RTSUnitVisual.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "EngineUtils.h"
#include "World/RTSSpace.h"
#include "Buildings/RTSBuilderComponent.h"
#include "Buildings/RTSConstructionSite.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/Extractor.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSThreatDirector.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

void ARTSUnit::SetStance(ERTSStance Mode)
{
	Stance = Mode;
	if (auto* Attack = FindComponentByClass<URTSAttackComponent>(); Attack && Attack->AutoOrder)
		Attack->StopAttack();
}
bool ARTSUnit::CanSupport(AActor* Target) const
{
	if (!IsValid(Target) || Target == this || Target->IsHidden() || IsHidden() || IsDead() || IsConstructing() ||
	    !UnitDefinition || UnitDefinition->SupportAmount <= 0)
		return false;
	auto* Team = FindComponentByClass<URTSOwnershipComponent>();
	auto* Other = Target->FindComponentByClass<URTSOwnershipComponent>();
	auto* HP = Target->FindComponentByClass<URTSHealthComponent>();
	if (!Team || !Other || !Other->IsFriendlyTo(Team->GetOwningPlayerState()) || !HP || HP->IsDead() ||
	    HP->GetHealth() >= HP->GetMaxHealth())
		return false;
	if (auto* U = Cast<ARTSUnit>(Target))
		return U->GetDefinition() &&
		       HasAbility(U->GetDefinition()->Mechanical() ? ERTSUnitAbility::RepairVehicle : ERTSUnitAbility::Heal);
	auto* Site = Cast<ARTSConstructionSite>(Target);
	return HasAbility(ERTSUnitAbility::Repair) &&
	       ((Site && Site->IsBuilt()) || Target->IsA<ARTSFoundation>() || Target->IsA<AExtractor>());
}
void ARTSUnit::ClearSupport()
{
	if (SupportTarget.IsValid())
		if (auto* AI = Cast<AAIController>(GetController()))
			AI->StopMovement();
	SupportTarget.Reset();
	NextApproach = 0;
}
bool ARTSUnit::OrderSupport(AActor* Target)
{
	if (!HasAuthority() || !CanSupport(Target))
		return false;
	OnCommandInterrupted.Broadcast();
	if (auto* AI = Cast<AAIController>(GetController()))
		AI->StopMovement();
	SupportTarget = Target;
	Think();
	return true;
}
void ARTSUnit::Think()
{
	if (!HasAuthority() || !UnitDefinition || IsDead() || IsHidden() || IsConstructing())
		return;
	auto* Attack = FindComponentByClass<URTSAttackComponent>();
	if ((!Attack && !UnitDefinition->SupportAmount) || (Attack && Attack->GetTarget()))
		return;
	auto* Team = FindComponentByClass<URTSOwnershipComponent>();
	auto* PC = GetWorld()->GetFirstPlayerController();
	auto* AI = Cast<AAIController>(GetController());
	if (!AI || !Team || !PC || !Team->IsOwnedByPlayer(PC->GetPlayerState<ARTSPlayerState>()))
		return;
	if (auto* Builder = FindComponentByClass<URTSBuilderComponent>(); Builder && Builder->HasBuildOrder())
		return;
	const float Now = GetWorld()->GetTimeSeconds();
	auto Distance = [this](AActor* A)
	{ return RTSWorld::Distance(GetWorld(), GetActorLocation(), A->GetActorLocation()); };
	if (!SupportTarget.IsExplicitlyNull())
	{
		auto* T = SupportTarget.Get();
		if (!CanSupport(T))
		{
			ClearSupport();
			return;
		}
		if (Distance(T) > UnitDefinition->SupportRange)
		{
			if (Now >= NextApproach)
			{
				NextApproach = Now + 1;
				const FVector Goal = RTSWorld::Near(GetWorld(), GetActorLocation(), T->GetActorLocation());
				if (AI->MoveToLocation(RTSWorld::Prepare(this, Goal), UnitDefinition->SupportRange * .83f, false, true,
				                       true, false, nullptr, false) == EPathFollowingRequestResult::Failed)
					ClearSupport();
			}
			return;
		}
		AI->StopMovement();
		if (Now >= NextSupport)
		{
			NextSupport = Now + 1.2f;
			T->FindComponentByClass<URTSHealthComponent>()->Heal(UnitDefinition->SupportAmount, this);
		}
		return;
	}
	if (Stance == ERTSStance::Passive || AI->GetMoveStatus() != EPathFollowingStatus::Idle ||
	    GetUnitState() != ERTSUnitState::Idle)
		return;
	AActor* Best = nullptr;
	double Score = -DBL_MAX;
	if (Attack)
	{
		auto Assess = [&](AActor* T)
		{
			if (T == this || Distance(T) > UnitDefinition->AttackRange * 1.2 + 1100 || !Attack->CanAcquire(T))
				return;
			auto* HP = T->FindComponentByClass<URTSHealthComponent>();
			double Value = URTSAttackComponent::AdjustDamage(this, T, 100) * 10. - Distance(T) * .18 -
			               100. * HP->GetHealth() / HP->GetMaxHealth();
			if (T->IsA<ARTSEnemyCamp>())
				Value += HasAbility(ERTSUnitAbility::Siege) ? 400 : -350;
			if (Value > Score)
			{
				Score = Value;
				Best = T;
			}
		};
		for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
			Assess(*It);
		for (TActorIterator<ARTSEnemyCamp> It(GetWorld()); It; ++It)
			Assess(*It);
		if (Best)
			Attack->TryAttack(Best, true);
	}
	else if (Now >= NextSupport)
	{
		auto Assess = [&](AActor* T)
		{
			if (Distance(T) > UnitDefinition->SupportRange || !CanSupport(T))
				return;
			auto* HP = T->FindComponentByClass<URTSHealthComponent>();
			double Value = 1. - double(HP->GetHealth()) / HP->GetMaxHealth();
			if (Value > Score)
			{
				Score = Value;
				Best = T;
			}
		};
		if (HasAbility(ERTSUnitAbility::Heal) || HasAbility(ERTSUnitAbility::RepairVehicle))
			for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
				Assess(*It);
		if (HasAbility(ERTSUnitAbility::Repair))
		{
			for (TActorIterator<ARTSFoundation> It(GetWorld()); It; ++It)
				Assess(*It);
			for (TActorIterator<ARTSConstructionSite> It(GetWorld()); It; ++It)
				Assess(*It);
			for (TActorIterator<AExtractor> It(GetWorld()); It; ++It)
				Assess(*It);
		}
		if (Best)
		{
			NextSupport = Now + 1.2f;
			Best->FindComponentByClass<URTSHealthComponent>()->Heal(UnitDefinition->SupportAmount, this);
		}
	}
}
void ARTSUnit::RebuildKit()
{
	auto* Body = FindComponentByTag<UStaticMeshComponent>(TEXT("UnitBody"));
	if (!Body)
		return;
	for (auto* C : GetComponentsByTag(UStaticMeshComponent::StaticClass(), TEXT("FieldKit")))
		C->DestroyComponent();
	// Only build placeholder geometry when a usable rig was not loaded.
	if (!UnitDefinition || FindComponentByClass<URTSUnitRenderer>())
		return;
	Body->SetVisibility(!UnitDefinition->Mechanical());
	auto Part = [&](FVector At, FVector Size, FVector Color, float Slope = 0.f)
	{
		auto* Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->ComponentTags.Add(TEXT("FieldKit"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetRelativeLocation(At);
		Mesh->SetRelativeRotation(FRotator(Slope, 0, 0));
		Mesh->SetRelativeScale3D(Size / 100.);
		Mesh->SetMaterial(0, Body->GetMaterial(0));
		Mesh->RegisterComponent();
		Mesh->SetVectorParameterValueOnMaterials(TEXT("StateColor"), Color);
	};
	using T = ERTSUnitType;
	const auto Type = GetUnitType();
	const FVector Steel(.08, .14, .22), Amber(1, .48, .02), Mint(.05, 1, .68), Ice(.36, .72, 1);
	if (UnitDefinition->Mechanical())
	{
		bool Car = Type == T::ArmoredCar, Art = Type == T::Howitzer;
		Part({0, 0, -41}, {106, 66, 42}, Steel);
		for (int Side : {-1, 1})
			for (int i = 0; i < (Car ? 2 : 1); ++i)
				Part({Car ? i * 68. - 34. : 0., Side * 35., -60}, {Car ? 28. : 114., 16, 34}, {.035, .055, .08});
		Part({-10, 0, -10}, {Car ? 36. : 66., 50, 28}, Art ? Amber : Ice);
		Part({45, 0, Art ? 22. : 0.}, {Car ? 58. : Art ? 134. : 102., 14, 14}, Steel, Art ? 29 : 0);
		Part({-39, 0, -14}, {12, 58, 10}, Mint);
		return;
	}
	switch (Type)
	{
	case T::Medic:
		Part({0, 0, 87}, {62, 16, 9}, Mint);
		Part({0, 0, 87}, {16, 62, 9}, Mint);
		break;
	case T::Engineer:
	case T::Worker:
		Part({-32, 0, 12}, {24, 54, 68}, Amber);
		if (Type == T::Engineer)
			Part({0, 0, 80}, {58, 58, 12}, Amber);
		break;
	case T::Scout:
		Part({-20, 18, 63}, {6, 6, 72}, Mint);
		Part({-20, 18, 99}, {15, 15, 12}, Ice);
		break;
	case T::Civilian:
		break;
	case T::Heavy:
		Part({41, 0, 2}, {12, 96, 108}, Ice);
		break;
	case T::Mortar:
		Part({42, 0, 15}, {104, 25, 25}, Amber, 60);
		break;
	case T::Assault:
		for (int Side : {-1, 1})
			Part({21, Side * 31., 24}, {56, 16, 16}, Amber);
		break;
	default:
		Part({34, 28, 30}, {Type == T::Sniper ? 126. : 78., Type == T::AntiArmor ? 25. : 12., 16},
		     Type == T::AntiArmor ? Mint : Steel);
		break;
	}
}
