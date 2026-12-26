#include "RTSUnit.h"
#include "RTSUnitDefinition.h"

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