#include "RTSUnit.h"
#include "RTSUnitDefinition.h"
#include "RTSOwnershipComponent.h"
#include "RTSPlayerState.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "ResourceNode.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "CollisionQueryParams.h"

ARTSUnit::ARTSUnit()
{
	// 暂时关闭单位自身的 Tick
	PrimaryActorTick.bCanEverTick = false;

	// 设置 AI 控制器
	AIControllerClass = AAIController::StaticClass();

	// 无论手动放置还是运行时生成，都自动由 AI 控制
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	// 禁止玩家自动接管这个单位
	AutoPossessPlayer = EAutoReceiveInput::Disabled;

	// 设置胶囊体碰撞
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	// 关闭控制器直接控制角色朝向
	bUseControllerRotationYaw = false;

	// 设置角色移动参数
	GetCharacterMovement()->MaxWalkSpeed = 400.f;

	// 让角色朝向移动方向
	GetCharacterMovement()->bOrientRotationToMovement = true;

	// 设置旋转速度
	GetCharacterMovement()->RotationRate = FRotator(0.f, 540.f, 0.f);

	// 开启 RVO 动态避让
	GetCharacterMovement()->bUseRVOAvoidance = true;

	// 设置避让检测范围
	GetCharacterMovement()->AvoidanceConsiderationRadius = 300.f;

	// 设置避让权重
	GetCharacterMovement()->AvoidanceWeight = 0.5f;

	// 创建选中圆环组件
	SelectionRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SelectionRing"));

	// 挂接到胶囊体
	SelectionRing->SetupAttachment(GetCapsuleComponent());

	// 设置在单位脚下
	SelectionRing->SetRelativeLocation(FVector(0.f, 0.f, -85.f));

	// 设置圆环大小
	SelectionRing->SetRelativeScale3D(FVector(1.3f, 1.3f, 1.f));

	// 禁用碰撞
	SelectionRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 不影响导航网格
	SelectionRing->SetCanEverAffectNavigation(false);

	// 关闭阴影
	SelectionRing->SetCastShadow(false);

	// 游戏开始时默认隐藏
	SelectionRing->SetHiddenInGame(true);
}

bool ARTSUnit::ApplyUnitDefinition(URTSUnitDefinition* InDefinition)
{
	// 检查数据资产是否合法
	if (!IsValid(InDefinition) || !InDefinition->IsConfigured() || !IsA(InDefinition->UnitClass.Get()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Definition invalid: Unit=%s"), *GetName());
		return false;
	}

	// 保存当前兵种配置
	UnitDefinition = InDefinition;

	// 应用移动速度
	GetCharacterMovement()->MaxWalkSpeed = UnitDefinition->MoveSpeed;

	// 输出调试信息
	UE_LOG(LogTemp, Display, TEXT("RTS Definition: Unit=%s Asset=%s Speed=%.0f"), *GetName(),
	       *UnitDefinition->GetName(), UnitDefinition->MoveSpeed);
	return true;
}

void ARTSUnit::BeginPlay()
{
	Super::BeginPlay();

	// 监听单位状态变化，刷新模型颜色
	OnUnitStateChanged.AddUObject(this, &ARTSUnit::RefreshStateColor);

	// 初始化单位颜色
	RefreshStateColor(UnitState);

	// 监听角色移动组件更新
	OnCharacterMovementUpdated.AddUniqueDynamic(this, &ARTSUnit::HandleMovementUpdated);

	// 应用关卡中预先配置的兵种数据
	if (UnitDefinition)
	{
		ApplyUnitDefinition(UnitDefinition);
	}

	// 检查 AIController 是否正常接管单位
	if (AAIController* AIController = Cast<AAIController>(GetController()))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Unit [%s] controlled by [%s]"), *GetName(), *AIController->GetName());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Unit [%s] has no AIController!"), *GetName());
	}
}

void ARTSUnit::SetRTSSelected(bool bSelected)
{
	if (SelectionRing)
	{
		SelectionRing->SetHiddenInGame(!bSelected);
	}
}

void ARTSUnit::MoveToLocationCommand(const FVector& TargetLocation)
{
	// 获取当前单位的 AI 控制器
	AAIController* AIController = Cast<AAIController>(GetController());

	if (!AIController)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Move: %s has no AIController"), *GetName());

		return;
	}

	// 普通移动指令会取消尚未开始施工的建造任务
	if (PendingBuildNode.IsValid())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Build cleared: %s"), *GetName());
	}

	ClearBuildOrder();

	// 发起寻路请求
	const EPathFollowingRequestResult::Type Result = AIController->MoveToLocation(TargetLocation,
	                                                                              30.f,    // 接受半径
	                                                                              false,   // 不额外计入单位碰撞半径
	                                                                              true,    // 使用寻路
	                                                                              true,    // 将目标投影到导航网格
	                                                                              false,   // 不允许侧向移动
	                                                                              nullptr, // 使用默认导航过滤器
	                                                                              false    // 不接受不完整路径
	);

	// 检查移动请求结果
	switch (Result)
	{
	case EPathFollowingRequestResult::Failed:

		UE_LOG(LogTemp, Warning, TEXT("RTS Move Failed: %s"), *GetName());

		break;

	case EPathFollowingRequestResult::AlreadyAtGoal:

		UE_LOG(LogTemp, Display, TEXT("RTS Already At Goal: %s"), *GetName());

		break;

	case EPathFollowingRequestResult::RequestSuccessful:

		UE_LOG(LogTemp, Display, TEXT("RTS Move Requested: %s -> %s"), *GetName(), *TargetLocation.ToString());

		break;
	}
}

void ARTSUnit::SetUnitState(ERTSUnitState NewState)
{
	// 状态没有变化，无需重复处理
	if (UnitState == NewState)
	{
		return;
	}

	// 更新当前状态
	UnitState = NewState;

	// 输出状态变化日志
	UE_LOG(LogTemp, Display, TEXT("RTS State: %s -> %s"), *GetName(), *UEnum::GetValueAsString(UnitState));

	// 通知所有状态监听者
	OnUnitStateChanged.Broadcast(UnitState);
}

void ARTSUnit::HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	// 防止无效的时间间隔
	if (DeltaSeconds <= 0.f)
	{
		return;
	}

	// 判定为移动状态的最低速度，单位 cm/s
	constexpr float MinSpeed = 5.f;

	// 连续静止多久后恢复待机
	constexpr float StopDelay = 0.12f;

	// 计算本次移动更新产生的水平位移
	const double Distance = FVector::Dist2D(GetActorLocation(), OldLocation);

	// 实际水平移动速度超过阈值
	if (Distance > MinSpeed * DeltaSeconds)
	{
		// 清空静止时间
		StationarySeconds = 0.f;

		// 切换到移动状态
		SetUnitState(ERTSUnitState::Moving);
	}
	else if (UnitState == ERTSUnitState::Moving)
	{
		// 累计连续静止时间
		StationarySeconds += DeltaSeconds;

		// 静止时间达到阈值，恢复待机
		if (StationarySeconds >= StopDelay)
		{
			SetUnitState(ERTSUnitState::Idle);
		}
	}
}

void ARTSUnit::RefreshStateColor(ERTSUnitState NewState)
{
	// 查找拥有 UnitBody 标签的单位模型组件
	auto* Body = FindComponentByTag<UStaticMeshComponent>(TEXT("UnitBody"));

	// 未配置模型时跳过
	if (!Body)
	{
		return;
	}

	// 根据单位状态选择颜色
	const FVector Color = NewState == ERTSUnitState::Moving ? FVector(1.0, 0.32, 0.04) : FVector(0.06, 0.38, 1.0);

	// 修改材质中的颜色参数
	Body->SetVectorParameterValueOnMaterials(TEXT("StateColor"), Color);
}

ERTSUnitType ARTSUnit::GetUnitType() const
{
	// 检查兵种配置以及单位类是否合法
	if (!IsValid(UnitDefinition) || !UnitDefinition->IsConfigured() || !IsA(UnitDefinition->UnitClass.Get()))
	{
		return ERTSUnitType::None;
	}

	// 返回当前单位的兵种类型
	return UnitDefinition->UnitType;
}

bool ARTSUnit::HasAbility(ERTSUnitAbility Ability) const
{
	// 只有具备合法兵种配置的单位才能使用能力
	return GetUnitType() != ERTSUnitType::None && UnitDefinition->Abilities.Contains(Ability);
}

bool ARTSUnit::TryBuildExtractorCommand(ARTSPlayerState* RequestingPlayer, AResourceNode* Node)
{
	// 检查权威、请求玩家、矿点以及建造能力
	if (GetNetMode() == NM_Client || !HasAuthority() || IsActorBeingDestroyed() || !IsValid(RequestingPlayer) ||
	    !IsValid(Node) || Node->IsActorBeingDestroyed() || !HasAbility(ERTSUnitAbility::BuildExtractor))
	{
		return false;
	}

	// 检查当前单位的归属
	const auto* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	if (!Ownership || !Ownership->IsOwnedByPlayer(RequestingPlayer))
	{
		return false;
	}

	// 获取单位的 AI 控制器
	AAIController* AI = Cast<AAIController>(GetController());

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

	// 先解除旧任务的导航监听
	ClearBuildOrder();

	// 停止之前的移动任务
	AI->StopMovement();

	// 保存新建造任务的信息
	PendingBuildNode = Node;

	BuildRequester = RequestingPlayer;

	// 获取单位脚底位置
	const FVector Feet = GetCharacterMovement()->GetFeetLocation();

	// 已经位于建造范围内
	if (IsInBuildRange(Feet, Node))
	{
		return FinishBuildApproach(true);
	}

	// 获取矿点中心位置
	const FVector Center = Node->GetActorLocation();

	// 计算从矿点指向工人的水平单位方向
	FVector Direction = (Feet - Center).GetSafeNormal2D();

	// 防止方向向量长度为零
	if (Direction.IsNearlyZero())
	{
		Direction = FVector::ForwardVector;
	}

	// 按照距离工人较近的方向优先寻找候选站位
	for (float Angle : {0.f, 45.f, -45.f, 90.f, -90.f, 135.f, -135.f, 180.f})
	{
		// 绕世界 Z 轴旋转方向向量
		const FVector Offset = Direction.RotateAngleAxis(Angle, FVector::UpVector);

		// 计算距离矿点中心 190 cm 的候选站位
		const FVector Candidate = Center + Offset * 190.f;

		// 将候选位置投影到导航网格
		FNavLocation Goal;

		if (!Nav->ProjectPointToNavigation(Candidate, Goal, FVector(30.f, 30.f, 100.f),
		                                   &GetCharacterMovement()->GetNavAgentPropertiesRef()) ||
		    !IsInBuildRange(Goal.Location, Node) || FVector::Dist2D(Goal.Location, Center) > 210.f)
		{
			// 当前候选点不可用，尝试下一个方向
			continue;
		}

		// 创建移动请求
		FAIMoveRequest Request(Goal.Location);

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
			BuildFinishedHandle = Path->OnRequestFinished.AddUObject(this, &ARTSUnit::OnBuildMoveFinished);

			UE_LOG(LogTemp, Display, TEXT("RTS Build: Moving %s -> %s Id=%u"), *GetName(), *Node->GetName(),
			       BuildMoveId.GetID());

			return true;
		}
	}

	// 所有候选位置均不可用
	return FinishBuildApproach(false);
}

bool ARTSUnit::IsInBuildRange(const FVector& Feet, const AResourceNode* Node) const
{
	// 检查矿点是否有效
	if (!IsValid(Node))
	{
		return false;
	}

	// 获取矿点中心位置
	const FVector Center = Node->GetActorLocation();

	// 检查水平距离和高度差
	if (FVector::Dist2D(Feet, Center) > 230.f || FMath::Abs(Feet.Z - Center.Z) > 80.f)
	{
		return false;
	}

	// 创建碰撞查询参数
	FCollisionQueryParams Params;

	// 忽略工人自身
	Params.AddIgnoredActor(this);

	// 忽略目标矿点
	Params.AddIgnoredActor(Node);

	// 抬高射线，避免直接检测地面
	const FVector Up(0.f, 0.f, 45.f);

	// 检查工人与矿点之间是否存在静态障碍物
	return !GetWorld()->LineTraceTestByObjectType(Feet + Up, Center + Up, FCollisionObjectQueryParams(ECC_WorldStatic),
	                                              Params);
}

void ARTSUnit::ClearBuildOrder()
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

	// 清除请求玩家引用
	BuildRequester.Reset();

	// 清除建造目标
	PendingBuildNode.Reset();
}

bool ARTSUnit::FinishBuildApproach(bool bMoveSucceeded)
{
	// 保存当前任务信息
	AResourceNode* Node = PendingBuildNode.Get();

	ARTSPlayerState* Requester = BuildRequester.Get();

	// 清除导航事件和任务记录
	ClearBuildOrder();

	// 获取单位归属组件
	const auto* Ownership = FindComponentByClass<URTSOwnershipComponent>();

	// 再次验证当前是否满足建造条件
	if (!bMoveSucceeded || !IsValid(Node) || Node->IsActorBeingDestroyed() || !IsValid(Requester) || !Ownership ||
	    !Ownership->IsOwnedByPlayer(Requester) || !HasAbility(ERTSUnitAbility::BuildExtractor) ||
	    !IsInBuildRange(GetCharacterMovement()->GetFeetLocation(), Node))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Build: Approach failed %s"), *GetName());

		return false;
	}

	// 已经成功抵达矿点附近
	UE_LOG(LogTemp, Display, TEXT("RTS Build: Arrived %s -> %s Dist=%.1f"), *GetName(), *Node->GetName(),
	       FVector::Dist2D(GetActorLocation(), Node->GetActorLocation()));

	// 下一节在这里接入正式施工逻辑

	return true;
}

void ARTSUnit::OnBuildMoveFinished(FAIRequestID Id, const FPathFollowingResult& Result)
{
	// 忽略已经失效的请求和其他移动请求
	if (!BuildMoveId.IsValid() || Id.GetID() != BuildMoveId.GetID())
	{
		return;
	}

	// 处理当前建造寻路的执行结果
	FinishBuildApproach(Result.IsSuccess());
}
