#include "RTSPlayerController.h"
#include "RTSUnit.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Engine/LocalPlayer.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"

void ARTSPlayerController::BeginPlay()
{
    Super::BeginPlay();

    // 只初始化本地玩家的输入
    if (!IsLocalController())
    {
        return;
    }

    // 显示鼠标
    SetShowMouseCursor(true);

    // 同时允许游戏和 UI 接收输入
    FInputModeGameAndUI InputMode;

    // 鼠标按下时保持光标可见
    InputMode.SetHideCursorDuringCapture(false);

    SetInputMode(InputMode);

    // 获取增强输入子系统
    UEnhancedInputLocalPlayerSubsystem* Subsystem =
        ULocalPlayer::GetSubsystem<
            UEnhancedInputLocalPlayerSubsystem
        >(GetLocalPlayer());

    if (Subsystem && CommandMappingContext)
    {
        Subsystem->AddMappingContext(
            CommandMappingContext,
            1
        );

        UE_LOG(LogTemp, Display,
            TEXT("RTS Command Mapping Context added"));
    }
    else
    {
        UE_LOG(LogTemp, Warning,
            TEXT("RTS Command Mapping Context missing!"));
    }
}

void ARTSPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();

    UEnhancedInputComponent* EnhancedInput =
        Cast<UEnhancedInputComponent>(InputComponent);

    if (!EnhancedInput || !SelectUnitAction)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("RTS SelectUnitAction setup failed!"));

        return;
    }

    // 绑定鼠标左键
    EnhancedInput->BindAction(
        SelectUnitAction,
        ETriggerEvent::Started,
        this,
        &ARTSPlayerController::OnLeftClick
    );
}

void ARTSPlayerController::OnLeftClick()
{
    // 保存射线检测结果
    FHitResult HitResult;

    // 将碰撞通道转换为射线检测通道
    const ETraceTypeQuery TraceChannel =
        UEngineTypes::ConvertToTraceType(ECC_Visibility);

    // 从鼠标位置执行射线检测
    const bool bHit = GetHitResultUnderCursorByChannel(
        TraceChannel,
        false,
        HitResult
    );

    // 没有命中任何阻挡物体
    if (!bHit)
    {
        UE_LOG(LogTemp, Display,
            TEXT("RTS Click: Nothing"));

        return;
    }

    // 获取命中的 Actor
    AActor* HitActor = HitResult.GetActor();

    // 尝试转换为 RTS 单位
    ARTSUnit* HitUnit = Cast<ARTSUnit>(HitActor);

    if (HitUnit)
    {
        UE_LOG(LogTemp, Display,
            TEXT("RTS Click: Unit [%s]"),
            *HitUnit->GetName()
        );
    }
    else
    {
        UE_LOG(LogTemp, Display,
            TEXT("RTS Click: Other Actor [%s]"),
            *GetNameSafe(HitActor)
        );
    }
}