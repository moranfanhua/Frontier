#include "RTSBuilderComponent.h"
#include "World/RTSSpace.h"
#include "Match/RTSResearchComponent.h"

#include "Units/RTSUnit.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"
#include "ResourceNode.h"
#include "RTSConstructionSite.h"

#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

URTSBuilderComponent::URTSBuilderComponent()
{
	// 建造逻辑由指令和事件驱动，无需每帧更新
	PrimaryComponentTick.bCanEverTick = false;
}

void URTSBuilderComponent::BeginPlay()
{
	Super::BeginPlay();

	// 获取组件所属单位
	if (auto* Unit = GetOwner<ARTSUnit>())
	{
		// 监听单位指令中断事件
		Unit->OnCommandInterrupted.AddUObject(this, &URTSBuilderComponent::CancelBuildOrder);
	}
}

void URTSBuilderComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 获取组件所属单位
	if (auto* Unit = GetOwner<ARTSUnit>())
	{
		// 解除当前组件注册的中断事件
		Unit->OnCommandInterrupted.RemoveAll(this);
	}

	// 取消尚未结束的建造任务
	CancelBuildOrder();

	Super::EndPlay(EndPlayReason);
}

bool URTSBuilderComponent::CanLeaveSite() const
{
	return Cast<ARTSConstructionSite>(PendingBuildNode.Get()) != nullptr;
}

bool URTSBuilderComponent::IsInBuildRange(const FVector& Feet, const AResourceNode* Node) const
{
	// 检查矿点是否有效
	if (!IsValid(Node))
	{
		return false;
	}

	if (auto* Site = Cast<ARTSConstructionSite>(Node))
		return Site->InReach(Feet);
	// 获取矿点中心位置
	const FVector Center = RTSWorld::Near(GetWorld(), Feet, Node->GetActorLocation());

	// 检查水平距离和高度差
	if (FVector::Dist2D(Feet, Center) > 230.f || FMath::Abs(Feet.Z - Center.Z) > 80.f)
	{
		return false;
	}

	// 创建碰撞查询参数
	FCollisionQueryParams Params;

	// 忽略组件所属的工人
	Params.AddIgnoredActor(GetOwner());

	// 忽略目标矿点
	RTSWorld::Ignore(Params, Node);

	// 抬高射线，避免检测地面
	const FVector Up(0.f, 0.f, 45.f);

	// 检查工人与矿点之间是否存在静态障碍物
	return !GetWorld()->LineTraceTestByObjectType(Feet + Up, Center + Up, FCollisionObjectQueryParams(ECC_WorldStatic),
	                                              Params);
}

void URTSBuilderComponent::ClearBuildMove()
{
	// 如果之前绑定过导航完成事件，则解除绑定
	if (UPathFollowingComponent* Path = BuildPath.Get())
	{
		Path->OnRequestFinished.Remove(BuildFinishedHandle);
	}

	// 重置事件句柄
	BuildFinishedHandle.Reset();

	// 清除移动请求编号
	BuildMoveId = FAIRequestID::InvalidRequest;

	// 清除路径跟随组件引用
	BuildPath.Reset();
}

void URTSBuilderComponent::ClearBuildOrder()
{
	// 记录清理之前是否存在建造目标
	const bool bHadOrder = !PendingBuildNode.IsExplicitlyNull();

	// 清理施工定时器
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ConstructionTimer);
	}

	// 清理建造导航数据
	ClearBuildMove();

	// 获取当前建造目标
	if (AResourceNode* Node = PendingBuildNode.Get())
	{
		// 解除矿点结束事件绑定
		Node->OnEndPlay.RemoveDynamic(this, &URTSBuilderComponent::OnBuildNodeEnded);

		// 释放当前矿点预占
		if (auto* Site = Cast<ARTSConstructionSite>(Node))
			Site->DetachWorker(this);
		Node->ReleaseReservation(this);
	}

	// 清除请求玩家引用
	BuildRequester.Reset();

	// 清除建造目标
	PendingBuildNode.Reset();

	// 恢复工人的待机状态
	if (auto* Unit = GetOwner<ARTSUnit>(); IsValid(Unit) && !Unit->IsActorBeingDestroyed() && Unit->IsConstructing())
	{
		Unit->SetConstructing(false);
	}

	// 原本存在任务时才通知界面
	if (bHadOrder)
	{
		OnBuildOrderChanged.Broadcast();
	}
}

void URTSBuilderComponent::OnBuildNodeEnded(AActor* Actor, EEndPlayReason::Type Reason)
{
	// 检查退出游戏世界的矿点是否为当前目标
	if (Actor == PendingBuildNode.Get(true))
	{
		CancelBuildOrder();
	}
}

void URTSBuilderComponent::CancelBuildOrder()
{
	// 暂时保存当前导航任务信息
	UPathFollowingComponent* Path = BuildPath.Get();

	const FAIRequestID Id = BuildMoveId;

	// 先解除事件绑定并清理建造数据
	ClearBuildOrder();

	// 检查当前执行的导航是否仍属于本次建造任务
	if (Path && Id.IsValid() && Path->GetCurrentRequestId().GetID() == Id.GetID())
	{
		// 中止对应的导航任务
		Path->AbortMove(*this, FPathFollowingResultFlags::ForcedScript, Id);

		UE_LOG(LogTemp, Display, TEXT("RTS Build cleared: %s"), *GetNameSafe(GetOwner()));
	}
}

bool URTSBuilderComponent::TryGetBuildProgress(float& OutFraction, float& OutRemaining) const
{
	// 初始化输出参数
	OutFraction = OutRemaining = 0.f;

	// 获取当前游戏世界
	auto* World = GetWorld();

	// 获取当前建造目标
	auto* Node = PendingBuildNode.Get();

	// 检查游戏世界、矿点及预占关系
	if (!World || !Node || !Node->IsReservedBy(this))
	{
		return false;
	}

	if (auto* Site = Cast<ARTSConstructionSite>(Node))
	{
		OutFraction = Site->Fraction();
		OutRemaining = (1 - OutFraction) * Site->GetBuildSeconds();
		return GetOwner<ARTSUnit>()->IsConstructing();
	}
	// 获取施工定时器的剩余时间
	const float Left = World->GetTimerManager().GetTimerRemaining(ConstructionTimer);

	// 当前没有有效的施工定时器
	if (Left < 0.f)
	{
		return false;
	}

	// 限制剩余时间的范围
	OutRemaining = FMath::Clamp(Left, 0.f, BuildSeconds);

	// 计算施工完成比例
	OutFraction = 1.f - OutRemaining / BuildSeconds;

	// 成功获取施工进度
	return true;
}

bool URTSBuilderComponent::FinishBuildApproach(bool bMoveSucceeded)
{
	// 清理已经结束的导航数据
	ClearBuildMove();

	// 检查导航结果和施工条件
	if (!bMoveSucceeded || !CanConstruct())
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Build: Approach failed %s"), *GetNameSafe(GetOwner()));

		// 清理之前保存请求玩家
		auto* Player = BuildRequester.Get();

		// 清理建造任务
		ClearBuildOrder();

		// 通知玩家
		if (IsValid(Player))
		{
			Player->OnBuildFeedback.Broadcast(NSLOCTEXT("RTS", "ApproachFailed", "未能到达建造位置"));
		}

		return false;
	}

	// 获取当前工人
	auto* Unit = GetOwner<ARTSUnit>();

	// 获取当前矿点
	auto* Node = PendingBuildNode.Get();

	// 获取下达建造指令的玩家
	auto* Requester = BuildRequester.Get();

	// 输出抵达日志
	UE_LOG(LogTemp, Display, TEXT("RTS Build: Arrived %s -> %s Dist=%.1f"), *Unit->GetName(), *Node->GetName(),
	       RTSWorld::Distance(GetWorld(), Unit->GetActorLocation(), Node->GetActorLocation()));

	if (auto* Site = Cast<ARTSConstructionSite>(Node))
	{
		Unit->SetConstructing(true);
		if (!CanConstruct())
		{
			ClearBuildOrder();
			return false;
		}
		Site->BeginWork(this);
		OnBuildOrderChanged.Broadcast();
		return true;
	}
	// 检查资源是否充足
	BuildCost = Node->GetBuildCost();
	BuildSeconds = Node->GetBuildSeconds();
	if (!Requester->CanAfford(BuildCost))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Build: Need %d resources"), BuildCost);

		// 清理建造任务并释放预占
		ClearBuildOrder();

		// 显示资源不足提示
		if (IsValid(Requester))
		{
			Requester->OnBuildFeedback.Broadcast(FText::Format(
			    NSLOCTEXT("RTS", "BuildCost", "资源不足，建造需要 {0} 矿石"), FText::AsNumber(BuildCost)));
		}

		return false;
	}

	// 进入施工状态，禁止移动和重复接单
	Unit->SetConstructing(true);

	// 状态变化事件可能导致组件结束
	if (!IsValid(this) || !HasBegunPlay())
	{
		return false;
	}

	// 再次检查施工条件并正式扣费
	if (!CanConstruct() || !Requester->TrySpendResources(BuildCost))
	{
		ClearBuildOrder();

		return false;
	}

	// 资源变化事件可能导致工人或矿点被销毁
	if (!IsValid(this) || !HasBegunPlay() || PendingBuildNode.Get() != Node)
	{
		return false;
	}

	// 启动施工定时器
	GetWorld()->GetTimerManager().SetTimer(ConstructionTimer, this, &URTSBuilderComponent::FinishConstruction,
	                                       BuildSeconds, false);

	UE_LOG(LogTemp, Display, TEXT("RTS Build: Started %s %.1fs"), *Node->GetName(), BuildSeconds);

	// 显示开工反馈
	Requester->OnBuildFeedback.Broadcast(Node->IsPlanterSite() ? NSLOCTEXT("RTS", "FarmStarted", "种植机开始施工")
	                                                           : NSLOCTEXT("RTS", "BuildStarted", "采集设施开始施工"));

	// 刷新右下角快捷面板
	OnBuildOrderChanged.Broadcast();

	return true;
}

void URTSBuilderComponent::OnBuildMoveFinished(FAIRequestID Id, const FPathFollowingResult& Result)
{
	// 忽略已经失效的请求和其他移动请求
	if (!BuildMoveId.IsValid() || Id.GetID() != BuildMoveId.GetID())
	{
		return;
	}

	// 处理当前建造寻路的执行结果
	FinishBuildApproach(Result.IsSuccess());
}

bool URTSBuilderComponent::TryBuildExtractorCommand(ARTSPlayerState* RequestingPlayer, AResourceNode* Node)
{
	// 获取组件所属单位
	ARTSUnit* Unit = GetOwner<ARTSUnit>();

	// 检查单位、施工状态、权限和建造能力
	if (!IsValid(Unit) || Unit->IsDead() || Unit->IsConstructing() || !HasBegunPlay() || GetNetMode() == NM_Client ||
	    !Unit->HasAuthority() || Unit->IsActorBeingDestroyed() || !IsValid(RequestingPlayer) || !IsValid(Node) ||
	    Node->IsActorBeingDestroyed() || !Unit->HasAbility(ERTSUnitAbility::BuildExtractor))
	{
		return false;
	}

	// 检查当前单位的归属
	const auto* Ownership = Unit->FindComponentByClass<URTSOwnershipComponent>();

	if (!Ownership || !Ownership->IsOwnedByPlayer(RequestingPlayer))
	{
		return false;
	}

	// 获取单位的 AI 控制器
	AAIController* AI = Cast<AAIController>(Unit->GetController());

	if (!AI)
	{
		return false;
	}

	// 获取路径跟随组件
	UPathFollowingComponent* Path = AI->GetPathFollowingComponent();

	// 获取导航系统
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());

	if (!Path || !Nav)
	{
		return false;
	}

	auto* Site = Cast<ARTSConstructionSite>(Node);
	if (Site && !Site->BelongsTo(RequestingPlayer))
		return false;
	// 重复点击当前目标时，保留原导航请求和预占
	if (PendingBuildNode.Get() == Node && Node->IsReservedBy(this))
	{
		return true;
	}

	if (Node->IsA<ARTSCrystalNode>() && !RequestingPlayer->GetResearch()->Has(ERTSTech::Prospect))
	{
		RequestingPlayer->OnBuildFeedback.Broadcast(FText::FromString(TEXT("需要晶矿勘探")));
		return false;
	}
	// 尝试预占新的矿点
	if (!Node->TryReserve(this))
	{
		return false;
	}

	// 新矿点申请成功，让旧任务退出
	Unit->OnCommandInterrupted.Broadcast();

	// 停止之前的移动任务
	AI->StopMovement();

	// 保存新建造任务的信息
	PendingBuildNode = Node;

	BuildRequester = RequestingPlayer;

	// 监听当前矿点退出游戏世界的事件
	Node->OnEndPlay.AddUniqueDynamic(this, &URTSBuilderComponent::OnBuildNodeEnded);

	// 获取单位脚底位置
	const FVector Feet = Unit->GetCharacterMovement()->GetFeetLocation();

	// 已经位于建造范围内
	if (IsInBuildRange(Feet, Node))
	{
		return FinishBuildApproach(true);
	}

	// 获取矿点中心位置
	const FVector Center = Node->GetActorLocation();

	// 计算从矿点指向工人的水平单位方向
	FVector Direction = RTSWorld::Delta(GetWorld(), Center, Feet).GetSafeNormal2D();

	// 防止方向向量长度为零
	if (Direction.IsNearlyZero())
	{
		Direction = FVector::ForwardVector;
	}

	FVector Stand = FVector::ZeroVector;
	if (Site && !ARTSConstructionSite::FindStand(Unit, Center, Site->GetActorRotation(), Site->HalfSize(), Stand))
		return FinishBuildApproach(false);
	// 优先搜索距离工人较近的候选站位
	for (float Angle : {0.f, 45.f, -45.f, 90.f, -90.f, 135.f, -135.f, 180.f})
	{
		// 绕世界 Z 轴旋转方向向量
		const FVector Offset = Direction.RotateAngleAxis(Angle, FVector::UpVector);

		// 计算候选站位
		if (Site && Angle != 0)
			break;
		const FVector Candidate = Site ? Stand : Center + Offset * 190.f;

		FNavLocation Goal;

		// 投影到导航网格并检查候选位置
		if (!Nav->ProjectPointToNavigation(Candidate, Goal, FVector(30.f, 30.f, 100.f),
		                                   &Unit->GetCharacterMovement()->GetNavAgentPropertiesRef()) ||
		    !IsInBuildRange(Goal.Location, Node) || (!Site && FVector::Dist2D(Goal.Location, Center) > 210.f))
		{
			continue;
		}

		// 创建移动请求
		FAIMoveRequest Request(RTSWorld::Prepare(Unit, Goal.Location));

		// 启用导航寻路
		Request.SetUsePathfinding(true);

		// 禁止使用不完整路径
		Request.SetAllowPartialPath(false);

		// 已经手动完成导航投影
		Request.SetProjectGoalLocation(false);

		// 设置抵达容差
		Request.SetAcceptanceRadius(20.f);

		// 不额外计入角色胶囊体半径
		Request.SetReachTestIncludesAgentRadius(false);

		// 正式提交移动请求
		const FPathFollowingRequestResult Move = AI->MoveTo(Request);

		// 已经位于目标附近
		if (Move.Code == EPathFollowingRequestResult::AlreadyAtGoal)
		{
			return FinishBuildApproach(true);
		}

		// 导航请求提交成功
		if (Move.Code == EPathFollowingRequestResult::RequestSuccessful)
		{
			// 保存当前请求编号
			BuildMoveId = Move.MoveId;

			// 保存路径跟随组件
			BuildPath = Path;

			// 绑定移动完成事件
			BuildFinishedHandle = Path->OnRequestFinished.AddUObject(this, &URTSBuilderComponent::OnBuildMoveFinished);

			UE_LOG(LogTemp, Display, TEXT("RTS Build: Moving %s -> %s Id=%u"), *Unit->GetName(), *Node->GetName(),
			       BuildMoveId.GetID());

			// 通知界面，工人正在前往矿点
			OnBuildOrderChanged.Broadcast();

			return true;
		}
	}

	// 所有候选位置均不可用
	return FinishBuildApproach(false);
}

bool URTSBuilderComponent::CanConstruct() const
{
	// 获取当前工人
	auto* Unit = GetOwner<ARTSUnit>();

	// 获取当前建造目标
	auto* Node = PendingBuildNode.Get();

	// 检查单位、权限和矿点状态
	if (!IsValid(Unit) || Unit->IsDead() || Unit->IsActorBeingDestroyed() || !Unit->HasAuthority() ||
	    GetNetMode() == NM_Client || !Node || Node->IsActorBeingDestroyed() || Node->IsBuilt() ||
	    !Node->IsReservedBy(this))
	{
		return false;
	}

	// 获取单位归属组件
	const auto* Ownership = Unit->FindComponentByClass<URTSOwnershipComponent>();

	// 检查归属、建造能力和建造范围
	return Ownership && Ownership->IsOwnedByPlayer(BuildRequester.Get()) &&
	       Unit->HasAbility(ERTSUnitAbility::BuildExtractor) &&
	       IsInBuildRange(Unit->GetCharacterMovement()->GetFeetLocation(), Node);
}

void URTSBuilderComponent::FinishConstruction()
{
	// 获取建造费用的支付玩家
	auto* Player = BuildRequester.Get();

	// 默认反馈
	FText Message = NSLOCTEXT("RTS", "BuildInterrupted", "施工中断");

	// 再次检查施工条件
	if (CanConstruct())
	{
		// 获取当前矿点
		auto* Node = PendingBuildNode.Get();

		// 尝试创建采集设施
		if (Node->TryCreateExtractor(this, Player))
		{
			UE_LOG(LogTemp, Display, TEXT("RTS Build: Completed %s"), *Node->GetName());

			// 设置建造成功反馈
			Message = Node->IsPlanterSite() ? NSLOCTEXT("RTS", "FarmFinished", "种植机已完工，开始生产食物")
			                                : NSLOCTEXT("RTS", "BuildFinished", "采集设施已完工，开始生产资源");
		}
		else if (IsValid(Player))
		{
			// 设施生成或初始化失败
			UE_LOG(LogTemp, Warning, TEXT("RTS Build: Extractor failed, refund %d"), BuildCost);

			// 退还建造费用
			Player->Refund(FRTSBundle(BuildCost));

			// 设置退款反馈
			Message = FText::Format(NSLOCTEXT("RTS", "BuildRefund", "设施创建失败，已退还 {0} 矿石"),
			                        FText::AsNumber(BuildCost));
		}
	}

	// 清理施工任务并释放矿点预占
	ClearBuildOrder();

	// 显示最终反馈
	if (IsValid(Player))
	{
		Player->OnBuildFeedback.Broadcast(Message);
	}
}
