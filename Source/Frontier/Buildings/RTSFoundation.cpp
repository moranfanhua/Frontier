#include "RTSFoundation.h"
#include "RTSBuildingModel.h"
#include "World/RTSSpace.h"
#include "Match/RTSResearchComponent.h"
#include "Match/RTSOwnershipComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Match/RTSPlayerState.h"
#include "Units/RTSUnit.h"
#include "Units/RTSUnitDefinition.h"
#include "RTSIncomeComponent.h"
#include "World/RTSWorldMap.h"
#include "EngineUtils.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ArrowComponent.h"
#include "Engine/World.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Components/CapsuleComponent.h"
#include "CollisionShape.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Components/InstancedStaticMeshComponent.h"

ARTSFoundation::ARTSFoundation()
{
	// 基地暂时不需要每帧更新
	PrimaryActorTick.bCanEverTick = false;
	Production = CreateDefaultSubobject<URTSUnitProductionComponent>(TEXT("Training"));
	Health = CreateDefaultSubobject<URTSHealthComponent>(TEXT("Health"));
	Health->SetDefaultHealth(600);

	// 创建资源收入组件
	IncomeComponent = CreateDefaultSubobject<URTSIncomeComponent>(TEXT("IncomeComponent"));

	// 创建根组件
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));

	SetRootComponent(SceneRoot);

	// 创建基地模型组件
	FoundationMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FoundationMesh"));

	FoundationMesh->SetupAttachment(SceneRoot);

	// 设置模型位置
	FoundationMesh->SetRelativeLocation(FVector(0.f, 0.f, 150.f));

	// 设置模型大小
	FoundationMesh->SetRelativeScale3D(FVector(5.f, 5.f, 3.f));

	// 设置碰撞
	FoundationMesh->SetCollisionProfileName(TEXT("BlockAll"));

	// 允许基地影响导航网格
	FoundationMesh->SetCanEverAffectNavigation(true);

	// 创建单位出生点
	UnitSpawnPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("UnitSpawnPoint"));

	UnitSpawnPoint->SetupAttachment(SceneRoot);

	// 出生点位于基地前方
	UnitSpawnPoint->SetRelativeLocation(FVector(400.f, 0.f, 100.f));

	// 游戏运行时隐藏箭头
	UnitSpawnPoint->SetHiddenInGame(true);

	// 创建基地选中圆环
	SelectionRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SelectionRing"));

	SelectionRing->SetupAttachment(SceneRoot);

	// 位于地面上方 3 cm
	SelectionRing->SetRelativeLocation(FVector(0.f, 0.f, 3.f));

	// 基地使用更大的圆环
	SelectionRing->SetRelativeScale3D(FVector(10.f, 10.f, 1.f));

	// 禁用碰撞
	SelectionRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 不影响导航网格
	SelectionRing->SetCanEverAffectNavigation(false);

	// 关闭阴影
	SelectionRing->SetCastShadow(false);

	// 默认隐藏
	SelectionRing->SetHiddenInGame(true);

	// ==================== 集结点可视化 ====================

	// 创建实例化静态网格体组件
	RallyVisual = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RallyVisual"));

	// 挂接到基地根组件
	RallyVisual->SetupAttachment(SceneRoot);

	// 允许运行时更新实例
	RallyVisual->SetMobility(EComponentMobility::Movable);

	// 禁止碰撞
	RallyVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 不生成重叠事件
	RallyVisual->SetGenerateOverlapEvents(false);

	// 不影响导航网格
	RallyVisual->SetCanEverAffectNavigation(false);

	// 不投射阴影
	RallyVisual->SetCastShadow(false);

	// 默认隐藏
	RallyVisual->SetHiddenInGame(true);
}

void ARTSFoundation::BeginPlay()
{
	Super::BeginPlay();
	FRTSBuildingModel::Attach(this, FoundationMesh);
	Health->OnDeath.AddUObject(this, &ARTSFoundation::HandleDeath);
	UE_LOG(LogTemp, Display, TEXT("RTS Foundation initialized: %s"), *GetName());

	UE_LOG(LogTemp, Display, TEXT("Unit Spawn Location: %s"), *GetUnitSpawnLocation().ToString());

	if (GetNetMode() != NM_Standalone || !TActorIterator<ARTSWorldMap>(GetWorld()))
		StartBaseIncome();
}
void ARTSFoundation::StartBaseIncome()
{
	IncomeComponent->StartIncome(IncomeAmount, IncomeInterval);
}

FVector ARTSFoundation::GetUnitSpawnLocation() const
{
	return UnitSpawnPoint->GetComponentLocation();
}

void ARTSFoundation::SetRTSSelected(bool bSelected)
{
	// 保存基地选中状态
	bIsRTSSelected = bSelected;

	// 更新选择圆环
	if (SelectionRing)
	{
		SelectionRing->SetHiddenInGame(!bSelected);
	}

	// 更新集结点显示
	RefreshRallyVisual();

	UE_LOG(LogTemp, Display, TEXT("RTS Foundation Selected: %s"), bSelected ? TEXT("True") : TEXT("False"));
}

void ARTSFoundation::HandleDeath()
{
	// 复用 EndPlay 的队列退款与人口解锁，避免重复结算。
	Destroy();
}

void ARTSFoundation::RefreshRallyVisual()
{
	// 检查组件是否有效
	if (!IsValid(RallyVisual))
	{
		return;
	}

	// 清除上一次生成的所有实例
	RallyVisual->ClearInstances();

	// 默认隐藏
	RallyVisual->SetHiddenInGame(true);

	// 未选中基地或者没有集结点
	if (!bIsRTSSelected || !Production->bHasRallyPoint)
	{
		return;
	}

	// 确认集结点设置者仍然拥有基地
	const URTSOwnershipComponent* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	if (!Ownership || !Ownership->IsOwnedByPlayer(Production->RallyPointPlayer.Get()))
	{
		return;
	}

	// 检查蓝图中是否配置了静态网格体
	if (!RallyVisual->GetStaticMesh())
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Rally Visual: Static mesh missing"));

		return;
	}

	// 保存所有实例的变换信息
	TArray<FTransform> Instances;

	// ==================== 计算起点和终点 ====================

	// 出生点作为虚线起点
	FVector StartLocation = GetUnitSpawnLocation();

	// 集结点作为虚线终点
	FVector EndLocation = RTSWorld::Near(GetWorld(), StartLocation, Production->RallyPointLocation);

	// 当前测试地图为平地
	// 让标记略高于地面，避免闪烁
	const double VisualHeight = GetActorLocation().Z + 6.0;

	StartLocation.Z = VisualHeight;
	EndLocation.Z = VisualHeight;

	// ==================== 创建旗杆 ====================

	const FVector PoleLocation = EndLocation + FVector(0.f, 0.f, 90.f);

	const FVector PoleScale(0.08f, 0.08f, 1.8f);

	Instances.Emplace(FRotator::ZeroRotator, PoleLocation, PoleScale);

	// ==================== 创建旗面 ====================

	const FVector FlagLocation = EndLocation + FVector(0.f, 50.f, 145.f);

	const FVector FlagScale(0.06f, 1.f, 0.65f);

	Instances.Emplace(FRotator::ZeroRotator, FlagLocation, FlagScale);

	// ==================== 创建旗帜底座 ====================

	const FVector BaseScale(0.45f, 0.45f, 0.06f);

	Instances.Emplace(FRotator(0.f, 45.f, 0.f), EndLocation, BaseScale);

	// ==================== 创建集结虚线 ====================

	// 起点指向终点的向量
	const FVector Delta = EndLocation - StartLocation;

	// 两点之间的距离
	const double Distance = Delta.Size();

	// 距离太近时仅显示旗帜
	if (Distance > 30.0)
	{
		// 计算单位方向向量
		const FVector Direction = Delta.GetSafeNormal();

		// 计算虚线的旋转方向
		const FRotator DashRotation = Direction.Rotation();

		// 每段虚线的目标间距
		constexpr double DashSpacing = 85.0;

		// 计算虚线数量，限制最大实例数
		const int32 DashCount = FMath::Clamp(FMath::RoundToInt(Distance / DashSpacing), 1, 128);

		// 根据实际距离重新分配间距
		const double ActualSpacing = Distance / DashCount;

		// 每段虚线占间距的 55%
		const double DashLength = ActualSpacing * 0.55;

		// 生成所有虚线实例
		for (int32 Index = 0; Index < DashCount; ++Index)
		{
			// 当前虚线中心距离起点的距离
			const double Offset = (Index + 0.5) * ActualSpacing;

			// 当前虚线世界位置
			const FVector DashLocation = StartLocation + Direction * Offset;

			// Cube 默认边长为 100 cm
			const FVector DashScale(DashLength / 100.0, 0.09f, 0.035f);

			Instances.Emplace(DashRotation, DashLocation, DashScale);
		}
	}

	// ==================== 批量创建实例 ====================

	if (RTSWorld::Map(GetWorld()))
	{
		const int32 OriginalCount = Instances.Num();
		for (int32 I = 0; I < OriginalCount; ++I)
		{
			const FTransform Marker = Instances[I];
			for (int32 X = -1; X <= 1; ++X)
				for (int32 Y = -1; Y <= 1; ++Y)
				{
					if (!X && !Y)
						continue;
					FTransform Copy = Marker;
					Copy.AddToTranslation({X * RTSWorld::Side, Y * RTSWorld::Side, 0});
					if (Copy.GetLocation().GetAbsMax() <= RTSWorld::DrawLimit)
						Instances.Add(Copy);
				}
		}
	}
	RallyVisual->AddInstances(Instances,
	                          false,  // 不需要返回实例索引
	                          true,   // 使用世界坐标
	                          false); // 不更新导航

	// 显示集结点
	RallyVisual->SetHiddenInGame(false);
}

ARTSUnit* ARTSFoundation::SpawnCivilian(ARTSPlayerState* Player)
{
	auto* OwnerInfo = FindComponentByClass<URTSOwnershipComponent>();
	if (!HasAuthority() || GetNetMode() == NM_Client || IsActorBeingDestroyed() || Health->IsDead() ||
	    !IsValid(Player) || !OwnerInfo || !OwnerInfo->IsOwnedByPlayer(Player))
		return nullptr;
	auto* CivilianDefinition = URTSUnitCatalog::Find(ERTSUnitType::Civilian);
	if (!CivilianDefinition)
		return nullptr;
	bool bBlocked = false;
	auto* Person = Production->SpawnUnitNearExit(CivilianDefinition->UnitClass, bBlocked);
	if (!Person)
		return nullptr;
	auto* Info = Person->FindComponentByClass<URTSOwnershipComponent>();
	if (Info && Person->ApplyUnitDefinition(CivilianDefinition) && Cast<AAIController>(Person->GetController()))
	{
		Info->AssignToPlayer(Player);
		if (Info->IsOwnedByPlayer(Player))
		{
			Person->RefreshAppearance();
			return Person;
		}
	}
	Person->Destroy();
	return nullptr;
}

bool ARTSFoundation::AddCivilian(ARTSPlayerState* Player)
{
	if (!IsValid(Player) || !Player->HasPopulationSpace(1))
		return false;
	auto* Person = SpawnCivilian(Player);
	if (!Person)
		return false;
	if (Player->RegisterPopulationUnit(Person))
		return true;
	Person->Destroy();
	return false;
}

bool ARTSFoundation::TryRetire(ARTSPlayerState* Player, ARTSUnit* Unit)
{
	if (!IsValid(Player) || !IsValid(Unit) || Unit->IsDead() || Unit->IsHidden() || Unit->IsConstructing() ||
	    RTSWorld::Distance(GetWorld(), Unit->GetActorLocation(), GetUnitSpawnLocation()) > 450.f)
		return false;
	auto* Info = Unit->FindComponentByClass<URTSOwnershipComponent>();
	if (!Info || !Info->IsOwnedByPlayer(Player))
		return false;
	const int32 Count = Player->GetServiceCost(Unit);
	if (Count == 0 && Unit->GetDefinition() && Unit->GetDefinition()->Mechanical() && Player->HasAuthority())
	{
		Unit->OnCommandInterrupted.Broadcast();
		return Unit->Destroy();
	}
	if (Count <= 0)
		return false;
	// 所有出口位置都可用才完成退役，失败时保留原单位。
	TArray<ARTSUnit*> People;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		auto* Person = SpawnCivilian(Player);
		if (!Person)
			break;
		People.Add(Person);
	}
	if (People.Num() == Count && Player->ReplaceWithCivilians(Unit, People))
		return true;
	for (auto* Person : People)
		Person->Destroy();
	return false;
}

FRTSBundle ARTSFoundation::TrainingBill(const URTSUnitDefinition* Def)
{
	if (!Def)
		return {};
	auto Cost = Def->Materials;
	Cost.Ore = Def->TrainingCost;
	return Cost;
}
