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
    UEnhancedInputLocalPlayerSubsystem *Subsystem =
        ULocalPlayer::GetSubsystem<
            UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());

    if (Subsystem && CommandMappingContext)
    {
        Subsystem->AddMappingContext(
            CommandMappingContext,
            1);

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

    UEnhancedInputComponent *EnhancedInput =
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
        &ARTSPlayerController::OnLeftClick);

    // 绑定鼠标右键
    if (MoveCommandAction)
    {
        EnhancedInput->BindAction(
            MoveCommandAction,
            ETriggerEvent::Started,
            this,
            &ARTSPlayerController::OnRightClick);
    }
    else
    {
        UE_LOG(LogTemp, Warning,
               TEXT("RTS MoveCommandAction missing!"));
    }
}

void ARTSPlayerController::OnLeftClick()
{
    FHitResult HitResult;

    const ETraceTypeQuery TraceChannel =
        UEngineTypes::ConvertToTraceType(ECC_Visibility);

    const bool bHit = GetHitResultUnderCursorByChannel(
        TraceChannel,
        false,
        HitResult);

    // 没有命中任何物体
    if (!bHit)
    {
        SelectUnit(nullptr);
        return;
    }

    // 获取命中的单位
    ARTSUnit *HitUnit =
        Cast<ARTSUnit>(HitResult.GetActor());

    // 单位则选中，其他物体则取消选择
    SelectUnit(HitUnit);
}

void ARTSPlayerController::SelectUnit(ARTSUnit *NewUnit)
{
    // 获取之前选中的单位
    ARTSUnit *OldUnit = SelectedUnit.Get();

    // 重复点击同一个有效单位
    if (OldUnit && OldUnit == NewUnit)
    {
        return;
    }

    // 取消旧单位的选中状态
    if (OldUnit)
    {
        OldUnit->SetUnitSelected(false);
    }

    // 清空旧引用
    SelectedUnit.Reset();

    // 选中新单位
    if (IsValid(NewUnit))
    {
        SelectedUnit = NewUnit;

        NewUnit->SetUnitSelected(true);

        UE_LOG(LogTemp, Display,
               TEXT("RTS Selected: %s"),
               *NewUnit->GetName());
    }
    else
    {
        UE_LOG(LogTemp, Display,
               TEXT("RTS Selection Cleared"));
    }
}

void ARTSPlayerController::OnRightClick()
{
    // 获取当前选中的单位
    ARTSUnit *Unit = SelectedUnit.Get();

    // 没有选中单位或单位已经失效
    if (!Unit)
    {
        return;
    }

    // 保存射线检测结果
    FHitResult HitResult;

    const ETraceTypeQuery TraceChannel =
        UEngineTypes::ConvertToTraceType(ECC_Visibility);

    const bool bHit = GetHitResultUnderCursorByChannel(
        TraceChannel,
        false,
        HitResult);

    // 没有命中物体
    if (!bHit)
    {
        return;
    }

    // 获取命中的 Actor
    AActor *HitActor = HitResult.GetActor();

    // 只有点击地面时才允许移动
    if (!IsValid(HitActor) ||
        !HitActor->ActorHasTag(TEXT("RTSGround")))
    {
        return;
    }

    // 获取鼠标点击的世界坐标
    const FVector TargetLocation =
        HitResult.ImpactPoint;

    // 向选中的单位发送移动指令
    Unit->MoveToLocationCommand(TargetLocation);
}