#include "RTSUnit.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "Components/StaticMeshComponent.h"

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
    GetCharacterMovement()->RotationRate =
        FRotator(0.f, 540.f, 0.f);

    // 创建选中圆环组件
    SelectionRing = CreateDefaultSubobject<UStaticMeshComponent>(
        TEXT("SelectionRing"));

    // 挂接到胶囊体
    SelectionRing->SetupAttachment(GetCapsuleComponent());

    // 设置在单位脚下
    SelectionRing->SetRelativeLocation(
        FVector(0.f, 0.f, -85.f));

    // 设置圆环大小
    SelectionRing->SetRelativeScale3D(
        FVector(1.3f, 1.3f, 1.f));

    // 禁用碰撞
    SelectionRing->SetCollisionEnabled(
        ECollisionEnabled::NoCollision);

    // 不影响导航网格
    SelectionRing->SetCanEverAffectNavigation(false);

    // 关闭阴影
    SelectionRing->SetCastShadow(false);

    // 游戏开始时默认隐藏
    SelectionRing->SetHiddenInGame(true);
}

void ARTSUnit::BeginPlay()
{
    Super::BeginPlay();

    // 检查 AIController 是否正常接管单位
    if (AAIController *AIController =
            Cast<AAIController>(GetController()))
    {
        UE_LOG(
            LogTemp,
            Display,
            TEXT("RTS Unit [%s] controlled by [%s]"),
            *GetName(),
            *AIController->GetName());
    }
    else
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("RTS Unit [%s] has no AIController!"),
            *GetName());
    }
}

void ARTSUnit::SetUnitSelected(bool bSelected)
{
    if (SelectionRing)
    {
        SelectionRing->SetHiddenInGame(!bSelected);
    }
}