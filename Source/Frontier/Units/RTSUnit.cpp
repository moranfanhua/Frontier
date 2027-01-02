#include "RTSUnit.h"
#include "RTSUnitVisual.h"
#include "World/RTSSpace.h"
#include "RTSUnitDefinition.h"
#include "Buildings/RTSBuilderComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSGuardComponent.h"
#include "Combat/RTSRaiderComponent.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavFilters/NavigationQueryFilter.h"

ARTSUnit::ARTSUnit()
{
	// 暂时关闭单位自身的 Tick
	PrimaryActorTick.bCanEverTick = false;
	Health = CreateDefaultSubobject<URTSHealthComponent>(TEXT("Health"));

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
	if (IsDead() || !IsValid(InDefinition) || !InDefinition->IsConfigured() || !IsA(InDefinition->UnitClass.Get()))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Definition invalid: Unit=%s"), *GetName());
		return false;
	}

	// 保存当前兵种配置
	const bool NewType = GetUnitType() != InDefinition->UnitType;
	UnitDefinition = InDefinition;
	if (auto* Body = FindComponentByTag<UStaticMeshComponent>(TEXT("UnitBody"));
	    Body && NewType && (GetUnitType() == ERTSUnitType::Heavy || GetUnitType() == ERTSUnitType::Sniper))
	{
		const bool Heavy = GetUnitType() == ERTSUnitType::Heavy;
		Body->SetRelativeScale3D(Body->GetRelativeScale3D() *
		                         (Heavy ? FVector(1.32, 1.32, 1.05) : FVector(.8, .8, 1.12)));
		Body->SetVectorParameterValueOnMaterials(TEXT("StateColor"),
		                                         Heavy ? FVector(.18, .26, .55) : FVector(.52, .16, .94));
	}
	Health->Configure(UnitDefinition->MaxHealth);

	// 应用移动速度
	GetCharacterMovement()->MaxWalkSpeed = UnitDefinition->MoveSpeed;

	// 根据兵种能力动态装配组件
	RefreshAbilityComponents();
	RefreshVisual();

	// 输出调试信息
	UE_LOG(LogTemp, Display, TEXT("RTS Definition: Unit=%s Asset=%s Speed=%.0f"), *GetName(),
	       *UnitDefinition->GetName(), UnitDefinition->MoveSpeed);
	return true;
}

void ARTSUnit::BeginPlay()
{
	Super::BeginPlay();
	OnCommandInterrupted.AddUObject(this, &ARTSUnit::ClearSupport);
	GetWorldTimerManager().SetTimer(DecisionTimer, this, &ARTSUnit::Think, .4f, true,
	                                .1f + (GetUniqueID() % 11) * .03f);
	Health->OnDeath.AddUObject(this, &ARTSUnit::HandleDeath);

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

bool ARTSUnit::IsDead() const
{
	return Health->IsDead() || UnitState == ERTSUnitState::Dead;
}

void ARTSUnit::HandleDeath()
{
	SetUnitState(ERTSUnitState::Dead);
	OnCommandInterrupted.Broadcast();
	if (auto* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	SetRTSSelected(false);
	// 灰盒与 Spine 共用死亡清理时间。
	SetLifeSpan(1.2f);
}

void ARTSUnit::SetRTSSelected(bool bSelected)
{
	if (SelectionRing)
	{
		SelectionRing->SetHiddenInGame(!bSelected || IsDead());
	}
}

void ARTSUnit::MoveToLocationCommand(const FVector& TargetLocation)
{
	// 自由建筑保存进度，移动可交还工位；固定矿场沿用旧规则。
	const auto* Builder = FindComponentByClass<URTSBuilderComponent>();
	if (IsHidden() || (IsConstructing() && (!Builder || !Builder->CanLeaveSite())) || IsDead())
	{
		return;
	}

	// 获取当前单位的 AI 控制器
	AAIController* AIController = Cast<AAIController>(GetController());

	if (!AIController)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Move: %s has no AIController"), *GetName());

		return;
	}

	// 新移动接管前，通知当前任务退出
	OnCommandInterrupted.Broadcast();

	// 发起寻路请求
	const EPathFollowingRequestResult::Type Result =
	    AIController->MoveToLocation(RTSWorld::Prepare(this, TargetLocation),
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

void ARTSUnit::SetAttacking(bool bActive)
{
	if (IsDead() || IsConstructing())
		return;
	if (bActive || UnitState == ERTSUnitState::Attacking)
	{
		StationarySeconds = 0.f;
		SetUnitState(bActive ? ERTSUnitState::Attacking : ERTSUnitState::Idle);
	}
}

void ARTSUnit::SetConstructing(bool bActive)
{
	// 清空之前的静止计时
	StationarySeconds = 0.f;

	// 更新单位行为状态
	SetUnitState(bActive ? ERTSUnitState::Constructing : ERTSUnitState::Idle);
}

void ARTSUnit::SetUnitState(ERTSUnitState NewState)
{
	// 状态没有变化，无需重复处理
	if (UnitState == NewState || UnitState == ERTSUnitState::Dead)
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
	// 施工期间由建造系统管理状态
	if (IsDead() || IsConstructing() || UnitState == ERTSUnitState::Attacking || DeltaSeconds <= 0.f)
	{
		return;
	}

	// 判定为移动状态的最低速度，单位 cm/s
	constexpr float MinSpeed = 5.f;

	// 连续静止多久后恢复待机
	constexpr float StopDelay = 0.12f;

	// 计算本次移动更新产生的水平位移
	const double Distance = RTSWorld::Distance(GetWorld(), GetActorLocation(), OldLocation);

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

	// 默认使用待机状态颜色
	auto* Raider = FindComponentByClass<URTSRaiderComponent>();
	const bool bGuard = Raider || FindComponentByClass<URTSGuardComponent>() != nullptr;
	FVector Color = bGuard ? FVector(0.85f, 0.018f, 0.025f) : FVector(0.06, 0.38, 1.0);

	if (GetUnitType() == ERTSUnitType::Civilian)
		Color = FVector(0.08, 0.93, 0.58);
	if (GetUnitType() == ERTSUnitType::Heavy)
		Color = FVector(.18, .26, .55);
	if (GetUnitType() == ERTSUnitType::Sniper)
		Color = FVector(.52, .16, .94);
	// 移动状态使用橙色
	if (NewState == ERTSUnitState::Moving)
	{
		Color = bGuard ? FVector(0.96f, 0.025f, 0.16f) : FVector(1.0, 0.32, 0.04);
	}
	// 施工状态使用绿色
	else if (NewState == ERTSUnitState::Constructing)
	{
		Color = FVector(0.1, 0.9, 0.25);
	}

	if (NewState == ERTSUnitState::Attacking)
	{
		Color = bGuard ? FVector(1.f, 0.012f, 0.005f) : FVector(1.f, 0.62f, 0.03f);
	}
	if (Raider)
		Color = FVector(Raider->Color.R, Raider->Color.G, Raider->Color.B) *
		        (NewState == ERTSUnitState::Attacking ? 1.5 : 1.);
	if (NewState == ERTSUnitState::Dead)
	{
		Color = FVector(0.03, 0.03, 0.035);
	}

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

void ARTSUnit::RefreshAbilityComponents()
{
	// 只有单机或服务器负责装配建造组件
	if (GetNetMode() == NM_Client || !HasAuthority())
	{
		return;
	}

	auto* Attack = FindComponentByClass<URTSAttackComponent>();
	if (HasAbility(ERTSUnitAbility::Attack))
	{
		if (!Attack)
			NewObject<URTSAttackComponent>(this)->RegisterComponent();
	}
	else if (Attack)
	{
		Attack->DestroyComponent();
	}

	// 查找单位当前是否已经拥有建造组件
	auto* Builder = FindComponentByClass<URTSBuilderComponent>();

	// 检查当前单位是否拥有建造能力
	if (!HasAbility(ERTSUnitAbility::BuildExtractor))
	{
		// 失去建造能力时移除已有组件
		if (IsValid(Builder))
		{
			Builder->DestroyComponent();

			UE_LOG(LogTemp, Display, TEXT("RTS Builder removed: %s"), *GetName());
		}

		return;
	}

	// 拥有建造能力且尚未创建组件
	if (!IsValid(Builder))
	{
		// 动态创建建造组件
		Builder = NewObject<URTSBuilderComponent>(this);

		// 注册组件
		Builder->RegisterComponent();

		UE_LOG(LogTemp, Display, TEXT("RTS Builder attached: %s"), *GetName());
	}
}

void ARTSUnit::RefreshVisual()
{
	URTSUnitRenderer::Configure(this, UnitDefinition ? UnitDefinition->VisualConfig.LoadSynchronous() : nullptr);
	RebuildKit();
}
