#include "RTSRelic.h"
#include "World/RTSSpace.h"
#include "EngineUtils.h"
#include "RTSOwnershipComponent.h"
#include "RTSPlayerState.h"
#include "Units/RTSUnit.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ARTSRelic::ARTSRelic()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.1f;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
	    TEXT("/Game/RTS/Materials/M_UnitState.M_UnitState"));

	// 让射线穿过石台落到地面，圈内任意位置都能下达移动指令。
	auto AddStone = [&](FName Name, FVector At, FVector Size, FRotator Rotation)
	{
		auto* Block = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Block->SetupAttachment(GetRootComponent());
		Block->SetStaticMesh(Cube.Object);
		Block->SetMaterial(0, Material.Object);
		Block->SetRelativeLocationAndRotation(At, Rotation);
		Block->SetRelativeScale3D(Size / 100.);
		Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Block->SetCanEverAffectNavigation(false);
	};
	const FRotator Diagonal(0, 45, 0);
	AddStone(TEXT("Plinth"), FVector(0, 0, 8), FVector(145, 145, 16), Diagonal);
	AddStone(TEXT("Inlay"), FVector(0, 0, 18), FVector(118, 118, 4), Diagonal);
	AddStone(TEXT("Crown"), FVector(0, 0, 26), FVector(100, 100, 12), Diagonal);
	AddStone(TEXT("Crystal"), FVector(0, 0, 119), FVector(73), FRotator(35.264, 0, 45));
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector Axis = FVector::ForwardVector.RotateAngleAxis(Index * 90.f, FVector::UpVector);
		AddStone(*FString::Printf(TEXT("Pillar%d"), Index), Axis * 112 + FVector(0, 0, 39), FVector(24, 24, 78),
		         Diagonal);
	}
}

void ARTSRelic::BeginPlay()
{
	Super::BeginPlay();
	TInlineComponentArray<UStaticMeshComponent*> Blocks(this);
	for (auto* Block : Blocks)
	{
		const bool bLit = Block->GetFName() == TEXT("Crystal") || Block->GetFName() == TEXT("Inlay");
		Block->SetVectorParameterValueOnMaterials(TEXT("StateColor"),
		                                          bLit ? FVector(0.01, 0.68, 0.85) : FVector(0.022, 0.05, 0.095));
	}
}

bool ARTSRelic::ContainsPoint(const FVector& Point) const
{
	return RTSWorld::Squared(GetWorld(), GetActorLocation(), Point) <= FMath::Square(CaptureRadius);
}

FRTSRelicOccupants ARTSRelic::CountOccupants(const ARTSPlayerState* Player) const
{
	FRTSRelicOccupants Result;
	if (!IsValid(Player) || !Player->HasValidIdentity())
		return Result;
	// 每次重算，死亡、改归属或传送都不依赖 EndOverlap 清账。
	for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || It->IsHidden() || It->IsActorBeingDestroyed() || !ContainsPoint(It->GetActorLocation()))
			continue;
		const auto* OwnerInfo = It->FindComponentByClass<URTSOwnershipComponent>();
		if (!OwnerInfo || !OwnerInfo->HasValidPlayer())
			continue;
		if (!OwnerInfo->IsFriendlyTo(Player))
			++Result.Enemies;
		else if ((It->GetUnitType() == ERTSUnitType::Soldier || It->GetUnitType() == ERTSUnitType::Heavy ||
		          It->GetUnitType() == ERTSUnitType::Sniper) &&
		         It->HasAbility(ERTSUnitAbility::Capture))
			++Result.Soldiers;
	}
	return Result;
}

void ARTSRelic::StartCapture(ARTSPlayerState* Player)
{
	if (!HasAuthority() || !IsValid(Player) || !Player->HasValidIdentity())
		return;
	CapturingPlayer = Player;
	SetActorTickEnabled(true);
}

void ARTSRelic::StopCapture()
{
	SetActorTickEnabled(false);
	CapturingPlayer.Reset();
}

void ARTSRelic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!CapturingPlayer.IsValid())
		return;
	const FRTSRelicOccupants Inside = CountOccupants(CapturingPlayer.Get());
	if (Controlled)
	{
		if (Inside.Enemies == 0)
		{
			State = ERTSRelicState::Captured;
			Elapsed = Duration;
			return;
		}
		if (Inside.Soldiers > 0)
		{
			State = ERTSRelicState::Contested;
			return;
		}
		Elapsed = FMath::Max(0.f, Elapsed - DeltaSeconds);
		State = ERTSRelicState::Receding;
		if (Elapsed <= 0)
		{
			Controlled = false;
			State = ERTSRelicState::Guarded;
		}
		return;
	}
	if (Inside.Enemies > 0)
	{
		State = Inside.Soldiers > 0 ? ERTSRelicState::Contested : ERTSRelicState::Guarded;
		return;
	}
	if (Inside.Soldiers == 0)
	{
		Elapsed = FMath::Max(0.f, Elapsed - DeltaSeconds * DecayRate);
		State = Elapsed > 0.f ? ERTSRelicState::Receding : ERTSRelicState::Vacant;
		return;
	}
	// 有一名士兵即可推进，多人不会叠加速度。
	State = ERTSRelicState::Capturing;
	Elapsed = FMath::Min(Duration, Elapsed + DeltaSeconds);
	if (Elapsed >= Duration)
	{
		State = ERTSRelicState::Captured;
		Controlled = true;
		OnCaptured.Broadcast();
	}
}
