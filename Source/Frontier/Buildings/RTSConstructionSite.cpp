#include "RTSConstructionSite.h"
#include "RTSBuildingModel.h"
#include "World/RTSSpace.h"
#include "RTSResearchLab.h"
#include "Match/RTSPopulationGrowthComponent.h"
#include "Components/BoxComponent.h"
#include "RTSBuilderComponent.h"
#include "RTSIncomeComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"
#include "Units/RTSUnit.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "UObject/ConstructorHelpers.h"

namespace SiteVisual
{
static void Setup(UStaticMeshComponent* Mesh)
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(
	    TEXT("/Game/RTS/Materials/M_UnitState.M_UnitState"));
	Mesh->SetStaticMesh(Cube.Object);
	Mesh->SetMaterial(0, Surface.Object);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
static void Tint(UStaticMeshComponent* Mesh, FLinearColor Color)
{
	Mesh->SetVectorParameterValueOnMaterials(TEXT("StateColor"), FVector(Color.R, Color.G, Color.B));
}
} // namespace SiteVisual

ARTSConstructionSite::ARTSConstructionSite()
{
	Ownership = CreateDefaultSubobject<URTSOwnershipComponent>(TEXT("Ownership"));
	Health = CreateDefaultSubobject<URTSHealthComponent>(TEXT("Health"));
	Income = CreateDefaultSubobject<URTSIncomeComponent>(TEXT("Income"));
	Marker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Selection"));
	Marker->SetupAttachment(SceneRoot);
	SiteVisual::Setup(Marker);
	SiteVisual::Setup(NodeMesh);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Footprint"));
	Blocker->SetupAttachment(SceneRoot);
	Blocker->SetCanEverAffectNavigation(false);
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->SetHiddenInGame(true);
}
void ARTSConstructionSite::Part(FName Id, FVector Position, FVector Dimensions, FLinearColor Color)
{
	auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Id);
	Mesh->SetupAttachment(SceneRoot);
	SiteVisual::Setup(Mesh);
	Mesh->SetRelativeTransform(FTransform(FRotator::ZeroRotator, Position, Dimensions / 100));
	Parts.Add(Mesh);
	Palette.Add(Color);
}
void ARTSConstructionSite::BeginPlay()
{
	Super::BeginPlay();
	Health->OnDeath.AddUObject(this, &ARTSConstructionSite::Killed);
	Marker->SetRelativeTransform(
	    FTransform(FRotator::ZeroRotator, {0, 0, 3}, {(Size.X + 22) / 100, (Size.Y + 22) / 100, .05}));
	SiteVisual::Tint(Marker, {.04f, .96f, .65f});
	Paint();
}
void ARTSConstructionSite::SetRTSSelected(bool Selected)
{
	Marker->SetHiddenInGame(!Selected);
}
void ARTSConstructionSite::SetPreview(bool Allowed, bool Affordable)
{
	const FLinearColor Color = !Allowed      ? FLinearColor(.96f, .035f, .04f)
	                           : !Affordable ? FLinearColor(1, .57f, .01f)
	                                         : FLinearColor(.02f, .8f, .21f);
	SiteVisual::Tint(NodeMesh, Color);
	for (auto& Mesh : Parts)
	{
		Mesh->SetHiddenInGame(false);
		SiteVisual::Tint(Mesh, Color * .72f);
	}
}
void ARTSConstructionSite::Paint()
{
	if (bComplete && !FinishedModel)
		FinishedModel = FRTSBuildingModel::Attach(this, NodeMesh);
	if (FinishedModel)
	{
		FinishedModel->SetHiddenInGame(!bComplete);
		NodeMesh->SetHiddenInGame(bComplete);
	}
	const double Height = bComplete ? 10 : bPaid ? 45 : 12;
	NodeMesh->SetRelativeTransform(
	    FTransform(FRotator::ZeroRotator, {0, 0, Height / 2}, {Size.X / 100, Size.Y / 100, Height / 100}));
	SiteVisual::Tint(NodeMesh, bComplete          ? FLinearColor(.04f, .09f, .125f)
	                           : Worker.IsValid() ? FLinearColor(.96f, .36f, .04f)
	                                              : FLinearColor(.055f, .47f, .89f));
	for (int32 i = 0; i < Parts.Num(); ++i)
	{
		Parts[i]->SetHiddenInGame(!bComplete || FinishedModel != nullptr);
		if (bComplete)
		{
			SiteVisual::Tint(Parts[i], Palette[i]);
			Parts[i]->SetCollisionResponseToAllChannels(ECR_Ignore);
			Parts[i]->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Parts[i]->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		}
	}
}
bool ARTSConstructionSite::BelongsTo(const ARTSPlayerState* Account) const
{
	return Ownership->IsOwnedByPlayer(Account);
}
bool ARTSConstructionSite::Plan(ARTSPlayerState* Account)
{
	if (!HasAuthority() || GetNetMode() == NM_Client || Ownership->HasValidPlayer() || !IsValid(Account))
		return false;
	if (!Account->GetResearch()->Has(Unlock))
		return false;
	if (Account->GetResearch()->Has(ERTSTech::Construction))
		BuildSeconds *= .75f;
	BuildCost = Price(Account->GetResearch());
	Ownership->AssignToPlayer(Account);
	if (!Account->ReserveConstruction(this))
		return false;
	NodeMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	NodeMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	NodeMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	return true;
}
void ARTSConstructionSite::Killed()
{
	Destroy();
}
void ARTSConstructionSite::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(WorkTimer);
	Income->StopIncome();
	if (auto* P = Ownership->GetOwningPlayerState())
		P->RemoveConstruction(this);
	Super::EndPlay(Reason);
}

// 在局部坐标中测量到建筑外轮廓的距离，长方形旋转后仍适用。
bool ARTSConstructionSite::InReach(FVector Feet) const
{
	Feet = RTSWorld::Near(GetWorld(), GetActorLocation(), Feet);
	const FVector Local = GetActorTransform().InverseTransformPosition(Feet);
	const FVector Gap = Local.GetAbs() - HalfSize();
	const double Edge = FMath::Max(Gap.X, Gap.Y);
	if (Edge < 42 || Edge > 150 || FMath::Abs(Local.Z) > 80)
		return false;
	FCollisionQueryParams Params;
	RTSWorld::Ignore(Params, this);
	const FVector Up(0, 0, 55);
	return !GetWorld()->LineTraceTestByObjectType(Feet + Up, GetActorLocation() + Up,
	                                              FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

bool ARTSConstructionSite::FindStand(ARTSUnit* Unit, FVector Center, FRotator Rotation, FVector Half, FVector& Out)
{
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Unit->GetWorld());
	if (!Nav)
		return false;
	const FVector Feet = RTSWorld::Near(Unit->GetWorld(), Center, Unit->GetCharacterMovement()->GetFeetLocation());
	TArray<FVector> Options;
	for (int32 i = -1; i <= 1; ++i)
		for (double Sign : {-1., 1.})
		{
			Options.Add(Center + Rotation.RotateVector({Sign * (Half.X + 96), i * Half.Y * .75, 0}));
			Options.Add(Center + Rotation.RotateVector({i * Half.X * .75, Sign * (Half.Y + 96), 0}));
		}
	Options.Sort([Feet](const FVector& A, const FVector& B)
	             { return FVector::DistSquared2D(A, Feet) < FVector::DistSquared2D(B, Feet); });
	for (const FVector& Point : Options)
	{
		FNavLocation Goal;
		if (!Nav->ProjectPointToNavigation(Point, Goal, FVector(20, 20, 80)) ||
		    FVector::Dist2D(Goal.Location, Point) > 20)
			continue;
		auto* Route = UNavigationSystemV1::FindPathToLocationSynchronously(Unit, Feet, Goal.Location, Unit);
		if (Route && Route->IsValid() && !Route->IsPartial())
		{
			Out = Goal.Location;
			return true;
		}
	}
	return false;
}

// 蓝图阶段只预占空间。友军撤离后才启用实体碰撞。
bool ARTSConstructionSite::ClearFootprint()
{
	bool Clear = true;
	const double Now = GetWorld()->GetTimeSeconds();
	for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || It->IsHidden())
			continue;
		const FVector Gap =
		    GetActorTransform()
		        .InverseTransformPosition(RTSWorld::Near(GetWorld(), GetActorLocation(), It->GetActorLocation()))
		        .GetAbs() -
		    HalfSize();
		if (Gap.X > 40 || Gap.Y > 40 || Gap.Z > 170)
			continue;
		Clear = false;
		auto* Info = It->FindComponentByClass<URTSOwnershipComponent>();
		if (Now < NextClear || !Info || !Info->IsOwnedByPlayer(Ownership->GetOwningPlayerState()) ||
		    It->IsConstructing())
			continue;
		FVector Goal;
		if (FindStand(*It, GetActorLocation(), GetActorRotation(), HalfSize(), Goal))
			It->MoveToLocationCommand(Goal);
	}
	if (!Clear && Now >= NextClear)
		NextClear = Now + 1.5;
	return Clear;
}

void ARTSConstructionSite::BeginWork(URTSBuilderComponent* Builder)
{
	if (!IsReservedBy(Builder) || bComplete)
		return;
	Worker = Builder;
	Paint();
	GetWorldTimerManager().SetTimer(WorkTimer, this, &ARTSConstructionSite::Work, .1f, true);
}
void ARTSConstructionSite::DetachWorker(const URTSBuilderComponent* Builder)
{
	if (Worker.Get(true) != Builder)
		return;
	Worker.Reset();
	GetWorldTimerManager().ClearTimer(WorkTimer);
	if (!IsActorBeingDestroyed())
		Paint();
}
void ARTSConstructionSite::Work()
{
	auto* Builder = Worker.Get();
	auto* Unit = Builder ? Builder->GetOwner<ARTSUnit>() : nullptr;
	auto* P = Ownership->GetOwningPlayerState();
	auto* Info = Unit ? Unit->FindComponentByClass<URTSOwnershipComponent>() : nullptr;
	if (!IsValid(P) || !Info || !Info->IsOwnedByPlayer(P) || !IsReservedBy(Builder) || Unit->IsDead() ||
	    !Unit->IsConstructing() || !InReach(Unit->GetCharacterMovement()->GetFeetLocation()))
	{
		if (Builder)
			Builder->CancelBuildOrder();
		else
			GetWorldTimerManager().ClearTimer(WorkTimer);
		return;
	}
	if (!bPaid)
	{
		if (!ClearFootprint())
			return;
		bPaid = true;
		if (!P->CommitConstruction(this))
		{
			Destroy();
			return;
		}
		if (!IsValid(this) || !Worker.IsValid())
			return;
		Blocker->SetBoxExtent(HalfSize());
		Blocker->SetRelativeLocation({0, 0, HalfSize().Z});
		Blocker->SetCollisionProfileName(TEXT("BlockAll"));
		Blocker->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		Blocker->SetCanEverAffectNavigation(true);
		Paint();
	}
	Elapsed = FMath::Min(BuildSeconds, Elapsed + .1f * Unit->GetDefinition()->BuildRate);
	if (Elapsed + 0.0001f < BuildSeconds)
		return;
	Elapsed = BuildSeconds;
	bComplete = true;
	Paint();
	Builder->CancelBuildOrder();
	P->RegisterFacility(this);
	Completed(P);
	P->OnBuildFeedback.Broadcast(FText::FromString(NameText + TEXT("已完工")));
}
void ARTSConstructionSite::Completed(ARTSPlayerState* P)
{
	if (Housing > 0)
	{
		if (P->GetResearch()->Has(ERTSTech::Habitat))
			Housing += 2;
		P->RegisterHousing(this);
	}
	else
		Income->StartIncome(IncomeAmount, IncomeInterval, ERTSIncomeType::Food);
}

bool ARTSConstructionSite::Upgrade(ARTSPlayerState* P)
{
	if (!HasAuthority() || !IsValid(P) || !BelongsTo(P) || !IsBuilt() || !CanUpgrade(P->GetResearch()) ||
	    !P->Spend(UpgradeBill(P->GetResearch())))
		return false;
	if (bUpgraded)
	{
		Automated = true;
		Watts = 35;
		CastChecked<ARTSWorkplace>(this)->Withdraw();
		NameText = TEXT("自动配件机");
		return true;
	}
	bUpgraded = true;
	if (UpgradeTech == ERTSTech::Calibration)
		Watts = Process == ERTSProcess::Workshop ? 22 : Watts + 4;
	if (UpgradeTech == ERTSTech::Housing)
	{
		Housing += 4;
		P->ExpandHouse(this);
	}
	if (UpgradeTech == ERTSTech::Ecology)
		P->GetGrowth()->ChangeStorage(150);
	if (IsPlanterSite())
	{
		bool Paused = Income->IsPaused();
		IncomeAmount += 2;
		Income->StartIncome(IncomeAmount, IncomeInterval, ERTSIncomeType::Food);
		if (Paused)
			Income->TogglePaused();
	}
	NameText += TEXT(" II");
	if (Parts.Num())
	{
		Palette.Last() = FLinearColor(1, .55f, .06f);
		Paint();
	}
	return true;
}
