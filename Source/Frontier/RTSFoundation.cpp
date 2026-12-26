#include "RTSFoundation.h"
#include "RTSOwnershipComponent.h"
#include "RTSPlayerState.h"
#include "RTSUnit.h"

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

	UE_LOG(LogTemp, Display, TEXT("RTS Foundation initialized: %s"), *GetName());

	UE_LOG(LogTemp, Display, TEXT("Unit Spawn Location: %s"), *GetUnitSpawnLocation().ToString());

	// 仅允许权威端启动资源生产
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	// 检查生产参数是否合法
	if (IncomeAmount <= 0 || IncomeInterval <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Foundation: Invalid income settings!"));

		return;
	}

	// 启动循环定时器
	GetWorldTimerManager().SetTimer(IncomeTimerHandle, this, &ARTSFoundation::GenerateIncome, IncomeInterval, true);

	UE_LOG(LogTemp, Display, TEXT("RTS Foundation income timer started: +%d every %.1fs"), IncomeAmount,
	       IncomeInterval);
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

void ARTSFoundation::GenerateIncome()
{
	// 仅允许权威端生产资源
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	// 获取基地的归属组件
	const URTSOwnershipComponent* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	// 无归属基地不生产资源
	if (!Ownership || !Ownership->HasValidPlayer())
	{
		return;
	}

	// 获取基地当前所属的玩家
	ARTSPlayerState* OwningPlayer = Ownership->GetOwningPlayerState();

	if (!IsValid(OwningPlayer))
	{
		return;
	}

	// 向所属玩家发放资源
	OwningPlayer->AddResources(IncomeAmount);
}

void ARTSFoundation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 清除资源生产定时器
	GetWorldTimerManager().ClearTimer(IncomeTimerHandle);

	// 基地被明确摧毁时取消训练并退款
	if (EndPlayReason == EEndPlayReason::Destroyed && bIsTraining)
	{
		CancelTrainingAndRefund();
	}
	else
	{
		// 退出游戏、切换关卡等情况只清理状态
		ResetTrainingState();
	}

	Super::EndPlay(EndPlayReason);
}

bool ARTSFoundation::TryTrainSoldier(ARTSPlayerState* RequestingPlayer)
{
	// 只允许权威端处理生产请求
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return false;
	}

	// 检查请求者是否有效
	if (!IsValid(RequestingPlayer))
	{
		return false;
	}

	// 获取基地归属组件
	const URTSOwnershipComponent* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	// 检查基地是否属于请求者
	if (!Ownership || !Ownership->IsOwnedByPlayer(RequestingPlayer))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: Invalid ownership"));

		return false;
	}

	// 检查基地是否正在训练
	if (bIsTraining)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Train: Already training"));

		return false;
	}

	// 检查士兵蓝图是否配置
	if (!SoldierClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: SoldierClass missing!"));

		return false;
	}

	// 检查生产参数
	if (SoldierCost <= 0 || SoldierTrainingTime <= 0.f)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: Invalid production settings"));

		return false;
	}

	// 检查资源是否足够
	if (!RequestingPlayer->CanAfford(SoldierCost))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Train: Not enough resources"));

		return false;
	}

	// 锁定训练状态
	bIsTraining = true;

	// 保存本次训练玩家
	TrainingPlayer = RequestingPlayer;

	// 尝试预留人口
	if (!RequestingPlayer->TryReservePopulation(this))
	{
		// 本次没有成功取得预留名额
		TrainingPlayer.Reset();
		bIsTraining = false;

		UE_LOG(LogTemp, Display, TEXT("RTS Train: Population reservation failed"));

		return false;
	}

	// 正式扣除训练费用
	if (!RequestingPlayer->TrySpendResources(SoldierCost))
	{
		// 清理训练状态并释放预留人口
		ResetTrainingState();

		UE_LOG(LogTemp, Display, TEXT("RTS Train: Resource payment failed"));

		return false;
	}

	// 保存实际支付费用
	PaidTrainingCost = SoldierCost;

	// 启动一次性训练定时器
	GetWorldTimerManager().SetTimer(TrainingTimerHandle, this, &ARTSFoundation::FinishTrainSoldier, SoldierTrainingTime,
	                                false);

	UE_LOG(LogTemp, Display,
	       TEXT("RTS Train Started: Foundation=%s, "
	            "Player=%s, Cost=%d, Time=%.1f"),
	       *GetName(), *RequestingPlayer->GetName(), PaidTrainingCost, SoldierTrainingTime);

	return true;
}

void ARTSFoundation::FinishTrainSoldier()
{
	// 检查是否正在训练
	if (!bIsTraining)
	{
		return;
	}

	// 检查权威端
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		ResetTrainingState();

		return;
	}

	// 获取本次训练的原付款玩家
	ARTSPlayerState* RequestingPlayer = TrainingPlayer.Get();

	if (!IsValid(RequestingPlayer))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: Training player invalid"));

		ResetTrainingState();

		return;
	}

	// 重新获取基地归属组件
	const URTSOwnershipComponent* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	// 检查训练期间基地归属是否发生变化
	if (!Ownership || !Ownership->IsOwnedByPlayer(RequestingPlayer))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: Foundation ownership changed"));

		CancelTrainingAndRefund();

		return;
	}

	// 尝试生成士兵
	if (!TrySpawnTrainedSoldier(RequestingPlayer))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: Spawn failed, refunding"));

		CancelTrainingAndRefund();

		return;
	}

	// 训练成功
	UE_LOG(LogTemp, Display, TEXT("RTS Train Completed: Foundation=%s, Player=%s"), *GetName(),
	       *RequestingPlayer->GetName());

	// 恢复空闲状态
	ResetTrainingState();
}

void ARTSFoundation::ResetTrainingState()
{
	// 清除训练定时器
	GetWorldTimerManager().ClearTimer(TrainingTimerHandle);

	// 保存原训练玩家
	ARTSPlayerState* PreviousPlayer = TrainingPlayer.Get();

	// 恢复空闲状态
	bIsTraining = false;

	// 清除训练玩家引用
	TrainingPlayer.Reset();

	// 清除已支付费用记录
	PaidTrainingCost = 0;

	// 释放尚未使用的预留人口
	if (IsValid(PreviousPlayer))
	{
		PreviousPlayer->ReleasePopulationReservation(this);
	}
}

bool ARTSFoundation::TrySpawnTrainedSoldier(ARTSPlayerState* RequestingPlayer)
{
	// 只允许权威端生成单位
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return false;
	}

	// 检查玩家状态
	if (!IsValid(RequestingPlayer))
	{
		return false;
	}

	// 检查士兵类和出生点
	if (!SoldierClass || !IsValid(UnitSpawnPoint))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spawn: Invalid class or spawn point"));

		return false;
	}

	// 在出生点附近搜索合法位置并生成士兵
	ARTSUnit* NewUnit = SpawnSoldierNearExit();

	if (!IsValid(NewUnit))
	{
		return false;
	}

	// 获取新士兵的归属组件
	URTSOwnershipComponent* UnitOwnership = NewUnit->FindComponentByClass<URTSOwnershipComponent>();

	if (!UnitOwnership)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spawn: Ownership component missing"));

		NewUnit->Destroy();

		return false;
	}

	// 分配士兵归属
	UnitOwnership->AssignToPlayer(RequestingPlayer);

	// 确认归属分配成功
	if (!UnitOwnership->IsOwnedByPlayer(RequestingPlayer))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spawn: Ownership assignment failed"));

		NewUnit->Destroy();

		return false;
	}

	// 确认 AIController 已经接管士兵
	if (!IsValid(Cast<AAIController>(NewUnit->GetController())))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spawn: AIController missing"));

		NewUnit->Destroy();

		return false;
	}

	// 登记新生成单位的人口
	if (!RequestingPlayer->RegisterPopulationUnit(NewUnit, this))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spawn: Population registration failed"));

		NewUnit->Destroy();

		return false;
	}

	UE_LOG(LogTemp, Display,
	       TEXT("RTS Spawn Success: Unit=%s, "
	            "Player=%s, Location=%s"),
	       *NewUnit->GetName(), *RequestingPlayer->GetName(), *NewUnit->GetActorLocation().ToString());

	// 向新兵下达集结命令
	SendUnitToRallyPoint(NewUnit, RequestingPlayer);

	return true;
}

void ARTSFoundation::CancelTrainingAndRefund()
{
	// 没有正在进行的训练
	if (!bIsTraining)
	{
		return;
	}

	// 保存原付款玩家和实际支付费用
	ARTSPlayerState* PayingPlayer = TrainingPlayer.Get();

	const int32 RefundAmount = PaidTrainingCost;

	// 清理训练状态，防止重复退款
	ResetTrainingState();

	// 只允许权威端退款
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	// 检查退款条件
	if (!IsValid(PayingPlayer) || RefundAmount <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: Unable to refund"));

		return;
	}

	// 将资源退还给原付款玩家
	PayingPlayer->AddResources(RefundAmount);

	UE_LOG(LogTemp, Display, TEXT("RTS Train Refund Requested: Player=%s, Amount=%d"), *PayingPlayer->GetName(),
	       RefundAmount);
}

ARTSUnit* ARTSFoundation::SpawnSoldierNearExit()
{
	// 只允许权威端生成士兵
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return nullptr;
	}

	UWorld* World = GetWorld();

	if (!World || !SoldierClass || !IsValid(UnitSpawnPoint))
	{
		return nullptr;
	}

	// 获取导航系统
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

	if (!NavSystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spawn: Navigation system missing"));

		return nullptr;
	}

	// 获取士兵类默认对象
	const ARTSUnit* DefaultUnit = SoldierClass.GetDefaultObject();

	if (!DefaultUnit)
	{
		return nullptr;
	}

	// 获取士兵默认胶囊体
	const UCapsuleComponent* Capsule = DefaultUnit->GetCapsuleComponent();

	if (!Capsule)
	{
		return nullptr;
	}

	// 获取胶囊体尺寸
	float CapsuleRadius = 0.f;
	float CapsuleHalfHeight = 0.f;

	Capsule->GetScaledCapsuleSize(CapsuleRadius, CapsuleHalfHeight);

	// 创建用于碰撞检测的胶囊体
	const FCollisionShape CapsuleShape = FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight);

	// 使用士兵自身的碰撞响应配置
	const FCollisionResponseParams ResponseParams(Capsule->GetCollisionResponseToChannels());

	// 获取出生点位置和朝向
	FVector SearchCenter = GetUnitSpawnLocation();

	const FRotator SpawnRotation(0.f, UnitSpawnPoint->GetComponentRotation().Yaw, 0.f);

	// 当前测试地图中，基地原点位于地面
	SearchCenter.Z = GetActorLocation().Z;

	// 搜索参数
	constexpr int32 MaxRings = 3;
	constexpr int32 PointsPerRing = 8;
	constexpr float RingSpacing = 100.f;

	// 导航投影范围
	const FVector QueryExtent(25.f, 25.f, 60.f);

	// 配置生成参数
	FActorSpawnParameters SpawnParams;

	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;

	// ==================== 出生点搜索统计 ====================

	// 总尝试次数
	int32 AttemptCount = 0;

	// 导航投影失败次数
	int32 NavigationFailedCount = 0;

	// 导航投影偏移过远次数
	int32 ProjectionTooFarCount = 0;

	// 地面射线检测失败次数
	int32 GroundTraceFailedCount = 0;

	// 地面对象不合法次数
	int32 InvalidGroundCount = 0;

	// 存在碰撞阻挡次数
	int32 CollisionBlockedCount = 0;

	// 实际生成失败次数
	int32 SpawnFailedCount = 0;

	// 从中心开始，逐层向外搜索
	for (int32 Ring = 0; Ring <= MaxRings; ++Ring)
	{
		const int32 PointCount = Ring == 0 ? 1 : Ring * PointsPerRing;

		const float SearchRadius = Ring * RingSpacing;

		// 遍历当前层的所有候选位置
		for (int32 Index = 0; Index < PointCount; ++Index)
		{
			// 记录本次位置尝试
			++AttemptCount;

			// 计算当前候选点的角度
			const float Angle = SpawnRotation.Yaw + 360.f * Index / PointCount;

			// 将角度转换成方向向量
			const FVector Direction = FRotator(0.f, Angle, 0.f).Vector();

			// 计算候选位置
			const FVector CandidateLocation = SearchCenter + Direction * SearchRadius;

			// 第一步：检查导航网格
			FNavLocation ProjectedLocation;

			if (!NavSystem->ProjectPointToNavigation(CandidateLocation, ProjectedLocation, QueryExtent))
			{
				++NavigationFailedCount;
				continue;
			}

			// 防止导航投影偏离候选位置太远
			if (FVector::Dist2D(CandidateLocation, ProjectedLocation.Location) > 20.f)
			{
				++ProjectionTooFarCount;
				continue;
			}

			// 第二步：向下检测实际地面
			FHitResult GroundHit;

			const FVector TraceStart = ProjectedLocation.Location + FVector(0.f, 0.f, 50.f);

			const FVector TraceEnd = ProjectedLocation.Location - FVector(0.f, 0.f, 100.f);

			if (!World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility))
			{
				++GroundTraceFailedCount;
				continue;
			}

			AActor* GroundActor = GroundHit.GetActor();

			// 必须命中带有地面标签的对象
			if (!IsValid(GroundActor) || !GroundActor->ActorHasTag(TEXT("RTSGround")))
			{
				++InvalidGroundCount;
				continue;
			}

			// 第三步：计算士兵胶囊体中心位置
			const FVector SpawnLocation = GroundHit.ImpactPoint + FVector(0.f, 0.f, CapsuleHalfHeight + 2.f);

			// 第四步：检查该位置是否存在阻挡
			const bool bBlocked = World->OverlapBlockingTestByChannel(
			    SpawnLocation, FQuat::Identity, Capsule->GetCollisionObjectType(), CapsuleShape,
			    FCollisionQueryParams::DefaultQueryParam, ResponseParams);

			if (bBlocked)
			{
				++CollisionBlockedCount;
				continue;
			}

			// 第五步：尝试实际生成士兵
			ARTSUnit* NewUnit = World->SpawnActor<ARTSUnit>(SoldierClass, SpawnLocation, SpawnRotation, SpawnParams);

			if (!IsValid(NewUnit))
			{
				++SpawnFailedCount;
				continue;
			}

			UE_LOG(LogTemp, Display,
			       TEXT("RTS Spawn Search Success: "
			            "Attempts=%d, Ring=%d, Index=%d, Location=%s"),
			       AttemptCount, Ring, Index, *SpawnLocation.ToString());

			// 已成功生成士兵，结束搜索
			return NewUnit;
		}
	}

	// 所有候选位置都失败
	// 所有候选位置都失败
	// 所有候选位置都失败，输出详细统计
	UE_LOG(LogTemp, Warning,
	       TEXT("RTS Spawn Search Failed: "
	            "Foundation=%s, "
	            "Attempts=%d, "
	            "NavigationFailed=%d, "
	            "ProjectionTooFar=%d, "
	            "GroundTraceFailed=%d, "
	            "InvalidGround=%d, "
	            "CollisionBlocked=%d, "
	            "SpawnFailed=%d"),
	       *GetName(), AttemptCount, NavigationFailedCount, ProjectionTooFarCount, GroundTraceFailedCount,
	       InvalidGroundCount, CollisionBlockedCount, SpawnFailedCount);

	return nullptr;
}

bool ARTSFoundation::TrySetRallyPoint(ARTSPlayerState* RequestingPlayer, const FVector& TargetLocation)
{
	// 只允许权威端修改基地集结点
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return false;
	}

	// 检查请求玩家
	if (!IsValid(RequestingPlayer))
	{
		return false;
	}

	// 检查目标坐标是否合法
	if (TargetLocation.ContainsNaN())
	{
		return false;
	}

	// 获取基地归属组件
	const URTSOwnershipComponent* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	// 检查玩家是否拥有该基地
	if (!Ownership || !Ownership->IsOwnedByPlayer(RequestingPlayer))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Rally: Permission denied"));

		return false;
	}

	// 获取导航系统
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());

	if (!NavSystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Rally: Navigation system missing"));

		return false;
	}

	// 将集结位置投影到导航网格
	FNavLocation ProjectedLocation;

	const FVector QueryExtent(25.f, 25.f, 100.f);

	if (!NavSystem->ProjectPointToNavigation(TargetLocation, ProjectedLocation, QueryExtent))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Rally: Invalid navigation location"));

		return false;
	}

	// 保存集结点信息
	RallyPointLocation = ProjectedLocation.Location;

	RallyPointPlayer = RequestingPlayer;

	bHasRallyPoint = true;

	UE_LOG(LogTemp, Display,
	       TEXT("RTS Rally Point Set: "
	            "Foundation=%s, Player=%s, Location=%s"),
	       *GetName(), *RequestingPlayer->GetName(), *RallyPointLocation.ToString());

	// 更新集结点可视化
	RefreshRallyVisual();

	return true;
}

void ARTSFoundation::SendUnitToRallyPoint(ARTSUnit* Unit, ARTSPlayerState* RequestingPlayer)
{
	// 只允许权威端下达集结指令
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	// 没有设置集结点
	if (!bHasRallyPoint)
	{
		return;
	}

	// 检查单位和玩家
	if (!IsValid(Unit) || !IsValid(RequestingPlayer))
	{
		return;
	}

	// 防止执行其他玩家设置的集结命令
	if (RallyPointPlayer.Get() != RequestingPlayer)
	{
		return;
	}

	// 检查基地归属
	const URTSOwnershipComponent* FoundationOwnership = FindComponentByClass<URTSOwnershipComponent>();

	if (!FoundationOwnership || !FoundationOwnership->IsOwnedByPlayer(RequestingPlayer))
	{
		return;
	}

	// 检查士兵归属
	const URTSOwnershipComponent* UnitOwnership = Unit->FindComponentByClass<URTSOwnershipComponent>();

	if (!UnitOwnership || !UnitOwnership->IsOwnedByPlayer(RequestingPlayer))
	{
		return;
	}

	UE_LOG(LogTemp, Display,
	       TEXT("RTS Rally Command: "
	            "Unit=%s, Location=%s"),
	       *Unit->GetName(), *RallyPointLocation.ToString());

	// 复用现有单位移动接口
	Unit->MoveToLocationCommand(RallyPointLocation);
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
	if (!bIsRTSSelected || !bHasRallyPoint)
	{
		return;
	}

	// 确认集结点设置者仍然拥有基地
	const URTSOwnershipComponent* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	if (!Ownership || !Ownership->IsOwnedByPlayer(RallyPointPlayer.Get()))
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
	FVector EndLocation = RallyPointLocation;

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

	RallyVisual->AddInstances(Instances,
	                          false,  // 不需要返回实例索引
	                          true,   // 使用世界坐标
	                          false); // 不更新导航

	// 显示集结点
	RallyVisual->SetHiddenInGame(false);
}