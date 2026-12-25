#include "RTSUnit.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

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
}

void ARTSUnit::BeginPlay()
{
    Super::BeginPlay();

    // 检查 AIController 是否正常接管单位
    if (AAIController* AIController =
        Cast<AAIController>(GetController()))
    {
        UE_LOG(
            LogTemp,
            Display,
            TEXT("RTS Unit [%s] controlled by [%s]"),
            *GetName(),
            *AIController->GetName()
        );
    }
    else
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("RTS Unit [%s] has no AIController!"),
            *GetName()
        );
    }
}