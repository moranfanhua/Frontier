#include "RTSFoundation.h"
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

#include "RTSConstructionSite.h"
void URTSUnitProductionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	bUpdatingQueue = true;
	ClearTrainingQueue(Reason == EEndPlayReason::Destroyed);
	Super::EndPlay(Reason);
}
FVector URTSUnitProductionComponent::GetUnitSpawnLocation() const
{
	if (auto* Base = Cast<ARTSFoundation>(GetOwner()))
		return Base->GetUnitSpawnLocation();
	return GetOwner()->GetActorLocation() + GetOwner()->GetActorForwardVector() * 320 + FVector(0, 0, 100);
}
float URTSUnitProductionComponent::Duration(const URTSUnitDefinition* Def, ARTSPlayerState* P) const
{
	float Scale = Channel == ERTSProducer::Headquarters && Def->UnitType == ERTSUnitType::Soldier ? 1.5f : 1.f;
	return Def->TrainingTime * Scale * (P->GetResearch()->Has(ERTSTech::Drill) ? .75f : 1.f);
}
URTSUnitDefinition* URTSUnitProductionComponent::FindTrainableUnit(ERTSUnitType Type) const
{
	auto* Site = Cast<ARTSConstructionSite>(GetOwner());
	if (Site && !Site->IsBuilt())
		return nullptr;
	auto* D = URTSUnitCatalog::Find(Type);
	if (!D || !D->IsConfigured() || !D->Producers.Contains(Channel))
		return nullptr;
	auto* R = URTSResearchComponent::For(GetOwner());
	for (auto T : D->RequiresTech)
		if (!R || !R->Has(T))
			return nullptr;
	return D;
}
TArray<const URTSUnitDefinition*> URTSUnitProductionComponent::GetTrainableDefinitions() const
{
	TArray<const URTSUnitDefinition*> Result;
	if (auto* C = URTSUnitCatalog::Get())
		for (auto& D : C->Units)
			if (D && FindTrainableUnit(D->UnitType))
				Result.Add(D.Get());
	return Result;
}
ERTSTrainResult URTSUnitProductionComponent::TryTrainUnit(ARTSPlayerState* RequestingPlayer, ERTSUnitType UnitType)
{
	if (GetOwner()->GetNetMode() == NM_Client || !GetOwner()->HasAuthority() || bUpdatingQueue ||
	    GetOwner()->IsActorBeingDestroyed() || !IsValid(RequestingPlayer))
	{
		return ERTSTrainResult::Rejected;
	}

	const auto* Ownership = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();
	if (!Ownership || !Ownership->IsOwnedByPlayer(RequestingPlayer))
	{
		return ERTSTrainResult::Rejected;
	}

	// 资源和人口通知是同步的，防止回调中再次下单
	TGuardValue<bool> Guard(bUpdatingQueue, true);
	if (!TrainingQueue.IsEmpty() && TrainingQueue[0].Payer.Get() != RequestingPlayer)
	{
		ClearTrainingQueue(true);
	}

	if (TrainingQueue.Num() >= MaxQueueSize)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Queue: Full"));
		return ERTSTrainResult::QueueFull;
	}

	// 获取合法的兵种配置
	URTSUnitDefinition* Definition = FindTrainableUnit(UnitType);

	if (!Definition)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Queue: Invalid definition for %s"), *UEnum::GetValueAsString(UnitType));
		return ERTSTrainResult::Rejected;
	}

	// 检查资源是否充足
	if (!RequestingPlayer->CanPay(ARTSFoundation::TrainingBill(Definition)))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Queue: Not enough resources"));
		return ERTSTrainResult::NotEnoughResources;
	}

	// 检查剩余人口是否满足训练需求
	if (RequestingPlayer->AvailableCivilians() < Definition->Crew(RequestingPlayer->GetResearch()))
	{
		return ERTSTrainResult::NotEnoughCivilians;
	}

	// 创建生产订单
	FRTSTrainingOrder Order;

	Order.OrderId = FGuid::NewGuid();
	Order.Payer = RequestingPlayer;

	// 保存兵种配置
	Order.Definition = Definition;

	// 保存下单时的数据快照
	Order.UnitClass = Definition->UnitClass;
	Order.Duration = Duration(Definition, RequestingPlayer);
	Order.PaidCost = ARTSFoundation::TrainingBill(Definition);
	Order.ReservedPopulation = Definition->Crew(RequestingPlayer->GetResearch());

	if (!RequestingPlayer->TryReservePopulation(GetOwner(), Order.OrderId, Order.ReservedPopulation))
	{
		return ERTSTrainResult::Rejected;
	}
	if (!IsValid(GetOwner()) || !IsValid(RequestingPlayer) || !RequestingPlayer->Spend(Order.PaidCost))
	{
		if (IsValid(RequestingPlayer))
		{
			RequestingPlayer->ReleasePopulationReservation(GetOwner(), Order.OrderId);
		}
		return ERTSTrainResult::Rejected;
	}

	// 支付通知期间若发生销毁或换主，本单还没进队，单独退回
	if (!IsValid(GetOwner()) || !IsValid(Ownership) || !Ownership->IsOwnedByPlayer(RequestingPlayer))
	{
		if (IsValid(RequestingPlayer) && RequestingPlayer->ReleasePopulationReservation(GetOwner(), Order.OrderId))
		{
			RequestingPlayer->Refund(Order.PaidCost);
		}
		return ERTSTrainResult::Rejected;
	}

	TrainingQueue.Add(Order);

	UE_LOG(LogTemp, Display, TEXT("RTS Queue Added: Foundation=%s Id=%s Asset=%s Cost=%d Count=%d"), *GetName(),
	       *Order.OrderId.ToString(), *GetNameSafe(Order.Definition.Get()), Order.PaidCost.Ore, TrainingQueue.Num());

	// 第一张订单需要启动计时器
	if (TrainingQueue.Num() == 1)
	{
		StartFrontOrder();
	}
	else
	{
		// 后续订单入队，只需要通知 UI 刷新
		OnProductionChanged.Broadcast();
	}

	return ERTSTrainResult::Success;
}

void URTSUnitProductionComponent::StartFrontOrder()
{
	// 队列为空，恢复空闲
	if (TrainingQueue.IsEmpty())
	{
		ProductionState = ERTSProductionState::Idle;

		// 通知 UI 当前已经空闲
		OnProductionChanged.Broadcast();

		return;
	}

	// 获取队首订单
	const FRTSTrainingOrder& Front = TrainingQueue[0];

	// 设置训练状态
	ProductionState = ERTSProductionState::Training;

	// 启动训练计时器
	GetWorld()->GetTimerManager().SetTimer(TrainingTimerHandle, this, &URTSUnitProductionComponent::FinishFrontOrder,
	                                       Front.Duration, false);

	UE_LOG(LogTemp, Display, TEXT("RTS Queue Started: Id=%s Duration=%.1f"), *Front.OrderId.ToString(), Front.Duration);

	// 通知 UI 当前训练项目发生变化
	OnProductionChanged.Broadcast();
}

void URTSUnitProductionComponent::FinishFrontOrder()
{
	if (GetOwner()->GetNetMode() == NM_Client || !GetOwner()->HasAuthority() || TrainingQueue.IsEmpty())
	{
		return;
	}

	TGuardValue<bool> Guard(bUpdatingQueue, true);
	// 生成和登记会触发回调，保留副本，避免数组变化导致引用失效
	const FRTSTrainingOrder Front = TrainingQueue[0];
	const auto* Ownership = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();
	if (!Ownership || !Ownership->IsOwnedByPlayer(Front.Payer.Get()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Queue: Owner changed or payer lost"));
		ClearTrainingQueue(true);
		return;
	}

	bool bNoSpace = false;
	const bool bDelivered = TrySpawnTrainedUnit(Front, bNoSpace);
	if (!IsValid(GetOwner()) || TrainingQueue.IsEmpty() || TrainingQueue[0].OrderId != Front.OrderId)
	{
		return;
	}

	if (!bDelivered && bNoSpace)
	{
		// 首次进入等待状态
		if (ProductionState != ERTSProductionState::WaitingForSpace)
		{
			ProductionState = ERTSProductionState::WaitingForSpace;

			// 通知 UI 出口被堵塞
			OnProductionChanged.Broadcast();

			UE_LOG(LogTemp, Display, TEXT("RTS Queue Waiting: Id=%s"), *Front.OrderId.ToString());
		}

		// 只重试交付，不重复训练或扣费
		GetWorld()->GetTimerManager().SetTimer(TrainingTimerHandle, this,
		                                       &URTSUnitProductionComponent::FinishFrontOrder, 1.f, false);

		return;
	}

	if (!bDelivered)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Queue: Delivery failed, cancelling remaining orders"));
		ClearTrainingQueue(true);
		return;
	}

	TrainingQueue.RemoveAt(0);
	UE_LOG(LogTemp, Display, TEXT("RTS Queue Delivered: Id=%s Remaining=%d"), *Front.OrderId.ToString(),
	       TrainingQueue.Num());
	StartFrontOrder();
}

void URTSUnitProductionComponent::ClearTrainingQueue(bool bRefund)
{
	GetWorld()->GetTimerManager().ClearTimer(TrainingTimerHandle);
	ProductionState = ERTSProductionState::Idle;
	TArray<FRTSTrainingOrder> Pending = MoveTemp(TrainingQueue);

	for (const FRTSTrainingOrder& Order : Pending)
	{
		ARTSPlayerState* Payer = Order.Payer.Get();
		if (!IsValid(Payer))
		{
			continue;
		}

		// 已经转为正式人口的订单不会再次释放或退款
		const bool bReleased = Payer->ReleasePopulationReservation(GetOwner(), Order.OrderId);
		if (bReleased && bRefund && IsValid(Payer))
		{
			Payer->Refund(Order.PaidCost);
			UE_LOG(LogTemp, Display, TEXT("RTS Queue Refunded: Id=%s Amount=%d"), *Order.OrderId.ToString(),
			       Order.PaidCost.Ore);
		}
	}
	OnProductionChanged.Broadcast();
}

bool URTSUnitProductionComponent::TrySpawnTrainedUnit(const FRTSTrainingOrder& Order, bool& bOutNoSpace)
{
	bOutNoSpace = false;
	if (GetOwner()->GetNetMode() == NM_Client || !GetOwner()->HasAuthority())
	{
		return false;
	}

	ARTSPlayerState* RequestingPlayer = Order.Payer.Get();

	// 检查玩家状态
	if (!IsValid(RequestingPlayer))
	{
		return false;
	}

	// 检查士兵类和出生点
	if (!Order.UnitClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spawn: Invalid class or spawn point"));
		return false;
	}

	ARTSUnit* NewUnit = SpawnUnitNearExit(Order.UnitClass, bOutNoSpace);
	if (!IsValid(NewUnit))
	{
		return false;
	}

	// 应用兵种数据资产
	if (!NewUnit->ApplyUnitDefinition(Order.Definition.Get()))
	{
		NewUnit->Destroy();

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
	const auto* CurrentOwner = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();
	if (!IsValid(GetOwner()) || !IsValid(RequestingPlayer) || !CurrentOwner ||
	    !CurrentOwner->IsOwnedByPlayer(RequestingPlayer) ||
	    !RequestingPlayer->RegisterPopulationUnit(NewUnit, GetOwner(), Order.OrderId))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Spawn: Ownership or population registration failed"));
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

ARTSUnit* URTSUnitProductionComponent::SpawnUnitNearExit(TSubclassOf<ARTSUnit> UnitClass, bool& bOutNoSpace)
{
	bOutNoSpace = false;
	UWorld* World = GetWorld();
	if (GetOwner()->GetNetMode() == NM_Client || !GetOwner()->HasAuthority() || !World || !UnitClass)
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
	const ARTSUnit* DefaultUnit = UnitClass.GetDefaultObject();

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

	const FRotator SpawnRotation(0.f, GetOwner()->GetActorRotation().Yaw, 0.f);

	// 当前测试地图中，基地原点位于地面
	SearchCenter.Z = GetOwner()->GetActorLocation().Z;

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
			ARTSUnit* NewUnit = World->SpawnActor<ARTSUnit>(UnitClass, SpawnLocation, SpawnRotation, SpawnParams);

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

	// 未找到合适的落点时等待。若已有通过预检的点但实际生成全失败，按生成异常处理。
	bOutNoSpace = (SpawnFailedCount == 0);

	if (ProductionState != ERTSProductionState::WaitingForSpace || !bOutNoSpace)
	{
		UE_LOG(LogTemp, Warning,
		       TEXT("RTS Spawn Search Failed: Foundation=%s, Attempts=%d, NavigationFailed=%d, ")
		           TEXT("ProjectionTooFar=%d, GroundTraceFailed=%d, InvalidGround=%d, ")
		               TEXT("CollisionBlocked=%d, SpawnFailed=%d"),
		       *GetName(), AttemptCount, NavigationFailedCount, ProjectionTooFarCount, GroundTraceFailedCount,
		       InvalidGroundCount, CollisionBlockedCount, SpawnFailedCount);
	}
	return nullptr;
}

bool URTSUnitProductionComponent::TrySetRallyPoint(ARTSPlayerState* RequestingPlayer, const FVector& TargetLocation)
{
	// 只允许权威端修改基地集结点
	if (GetOwner()->GetNetMode() == NM_Client || !GetOwner()->HasAuthority())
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
	const URTSOwnershipComponent* Ownership = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();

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
	RallyPointLocation = RTSWorld::Canonical(GetWorld(), ProjectedLocation.Location);

	RallyPointPlayer = RequestingPlayer;

	bHasRallyPoint = true;

	UE_LOG(LogTemp, Display,
	       TEXT("RTS Rally Point Set: "
	            "Foundation=%s, Player=%s, Location=%s"),
	       *GetName(), *RequestingPlayer->GetName(), *RallyPointLocation.ToString());

	// 更新集结点可视化
	if (auto* Base = Cast<ARTSFoundation>(GetOwner()))
		Base->RefreshRallyVisual();

	return true;
}

void URTSUnitProductionComponent::SendUnitToRallyPoint(ARTSUnit* Unit, ARTSPlayerState* RequestingPlayer)
{
	// 只允许权威端下达集结指令
	if (GetOwner()->GetNetMode() == NM_Client || !GetOwner()->HasAuthority())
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
	const URTSOwnershipComponent* FoundationOwnership = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();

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

bool URTSUnitProductionComponent::TryGetFrontProgress(float& OutFraction, float& OutRemaining) const
{
	// 初始化输出参数
	OutFraction = 0.f;
	OutRemaining = 0.f;

	// 当前没有生产订单
	if (TrainingQueue.IsEmpty())
	{
		return false;
	}

	// 训练已经完成，正在等待出生空位
	if (ProductionState == ERTSProductionState::WaitingForSpace)
	{
		OutFraction = 1.f;

		return true;
	}

	// 获取队首订单下单时保存的训练时长
	const float Duration = TrainingQueue[0].Duration;

	// 检查生产状态和训练时长
	if (ProductionState != ERTSProductionState::Training || Duration <= 0.f)
	{
		return false;
	}

	// 获取计时器管理器
	const FTimerManager& Timers = GetWorld()->GetTimerManager();

	// 检查训练计时器是否仍然存在
	if (!Timers.TimerExists(TrainingTimerHandle))
	{
		return false;
	}

	// 查询真实剩余时间
	const float Seconds = Timers.GetTimerRemaining(TrainingTimerHandle);

	// 限制剩余时间范围
	OutRemaining = FMath::Clamp(Seconds, 0.f, Duration);

	// 计算实际训练进度
	OutFraction = FMath::Clamp(1.f - OutRemaining / Duration, 0.f, 1.f);

	return true;
}

TArray<FRTSQueueEntry> URTSUnitProductionComponent::GetQueueSnapshot() const
{
	// 创建用于 UI 展示的数组
	TArray<FRTSQueueEntry> Result;

	// 提前分配数组容量
	Result.Reserve(TrainingQueue.Num());

	// 按真实生产顺序遍历队列
	for (int32 i = 0; i < TrainingQueue.Num(); ++i)
	{
		// 获取当前订单
		const FRTSTrainingOrder& Order = TrainingQueue[i];

		// 获取订单对应的兵种定义
		const URTSUnitDefinition* Def = Order.Definition.Get();

		// 创建一条展示数据
		FRTSQueueEntry& Entry = Result.AddDefaulted_GetRef();

		// 保存真实订单编号
		Entry.OrderId = Order.OrderId;

		// 保存兵种名称
		Entry.UnitName = IsValid(Def) ? Def->DisplayName : NSLOCTEXT("RTS", "UnknownQueueUnit", "未知兵种");

		// 保存训练时长
		Entry.Duration = Order.Duration;

		// 只有队首订单可能正在等待出生空位
		Entry.bWaitingForSpace = i == 0 && ProductionState == ERTSProductionState::WaitingForSpace;
	}

	return Result;
}

bool URTSUnitProductionComponent::TryCancelTraining(ARTSPlayerState* RequestingPlayer, FGuid OrderId)
{
	// 只允许权威端修改生产队列
	if (GetOwner()->GetNetMode() == NM_Client || !GetOwner()->HasAuthority() || bUpdatingQueue ||
	    GetOwner()->IsActorBeingDestroyed() || !IsValid(RequestingPlayer) || !OrderId.IsValid())
	{
		return false;
	}

	// 检查基地归属
	const auto* Ownership = GetOwner()->FindComponentByClass<URTSOwnershipComponent>();

	if (!Ownership || !Ownership->IsOwnedByPlayer(RequestingPlayer))
	{
		return false;
	}

	// 根据唯一订单编号查找订单
	const int32 Index = TrainingQueue.IndexOfByPredicate([OrderId](const FRTSTrainingOrder& Order)
	                                                     { return Order.OrderId == OrderId; });

	// 订单不存在，或者付款玩家不匹配
	if (Index == INDEX_NONE || TrainingQueue[Index].Payer.Get() != RequestingPlayer)
	{
		return false;
	}

	// 获取下单时的实际支付金额
	const auto Refund = TrainingQueue[Index].PaidCost;

	// 防止非法退款金额和整数溢出
	if (!Refund.Valid() || Refund.Empty())
	{
		return false;
	}

	// 防止同步事件回调期间重复修改生产队列
	TGuardValue<bool> Guard(bUpdatingQueue, true);

	// 释放该订单对应的预留人口
	if (!RequestingPlayer->ReleasePopulationReservation(GetOwner(), OrderId))
	{
		return false;
	}

	// 返还实际支付的资源
	if (IsValid(RequestingPlayer))
	{
		RequestingPlayer->Refund(Refund);
	}

	// 人口或资源通知期间，基地可能已经被销毁
	if (!IsValid(GetOwner()) || !TrainingQueue.IsValidIndex(Index) || TrainingQueue[Index].OrderId != OrderId)
	{
		return true;
	}

	// 移除指定订单
	TrainingQueue.RemoveAt(Index);

	// 判断取消的是否为队首订单
	if (Index == 0)
	{
		// 停止当前训练或出生重试计时器
		GetWorld()->GetTimerManager().ClearTimer(TrainingTimerHandle);

		// 启动下一笔订单，队列为空时恢复空闲
		StartFrontOrder();
	}
	else
	{
		// 取消排队订单时，仅通知 UI 刷新
		OnProductionChanged.Broadcast();
	}

	return true;
}

// 复用工人的单位蓝图和基地出口检测，平民不继承工人的建造能力。
