#include "RTSPlayerController.h"
#include "RTSUnit.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Engine/LocalPlayer.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "InputCoreTypes.h"
#include "EngineUtils.h"
#include "Math/Box2D.h"
#include "NavigationSystem.h"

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

    // 左键按下
    EnhancedInput->BindAction(
        SelectUnitAction,
        ETriggerEvent::Started,
        this,
        &ARTSPlayerController::OnLeftMousePressed);

    // 左键松开
    EnhancedInput->BindAction(
        SelectUnitAction,
        ETriggerEvent::Completed,
        this,
        &ARTSPlayerController::OnLeftMouseReleased);

    // 输入被取消
    EnhancedInput->BindAction(
        SelectUnitAction,
        ETriggerEvent::Canceled,
        this,
        &ARTSPlayerController::CancelSelectionDrag);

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
    // 检查左右 Shift 是否按下
    const bool bShiftPressed =
        IsInputKeyDown(EKeys::LeftShift) ||
        IsInputKeyDown(EKeys::RightShift);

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
        SelectUnit(nullptr, bShiftPressed);
        return;
    }

    // 获取被点击的单位
    ARTSUnit *HitUnit =
        Cast<ARTSUnit>(HitResult.GetActor());

    // 根据 Shift 状态进行选择
    SelectUnit(HitUnit, bShiftPressed);
}

void ARTSPlayerController::SelectUnit(ARTSUnit *NewUnit, bool bShiftPressed)
{
    // 清理失效单位
    CleanupInvalidUnits();

    // 点击空地或其他非单位物体
    if (!IsValid(NewUnit))
    {
        if (!bShiftPressed)
        {
            ClearSelection();

            UE_LOG(LogTemp, Display,
                   TEXT("RTS Selection Cleared"));
        }

        return;
    }

    // 将目标转换为弱指针
    const TWeakObjectPtr<ARTSUnit> UnitPtr(NewUnit);

    // 普通左键：替换当前选择
    if (!bShiftPressed)
    {
        ClearSelection();

        SelectedUnits.Add(UnitPtr);

        NewUnit->SetUnitSelected(true);
    }
    else
    {
        // Shift + 左键：切换该单位的选择状态
        if (SelectedUnits.Contains(UnitPtr))
        {
            SelectedUnits.Remove(UnitPtr);

            NewUnit->SetUnitSelected(false);
        }
        else
        {
            SelectedUnits.Add(UnitPtr);

            NewUnit->SetUnitSelected(true);
        }
    }

    // 输出当前选择数量
    UE_LOG(LogTemp, Display,
           TEXT("RTS Selected Count: %d"),
           SelectedUnits.Num());
}

void ARTSPlayerController::OnRightClick()
{
    // 清理失效单位
    CleanupInvalidUnits();

    // 没有选中任何单位
    if (SelectedUnits.IsEmpty())
    {
        return;
    }

    FHitResult HitResult;

    const ETraceTypeQuery TraceChannel =
        UEngineTypes::ConvertToTraceType(ECC_Visibility);

    const bool bHit = GetHitResultUnderCursorByChannel(
        TraceChannel,
        false,
        HitResult);

    if (!bHit)
    {
        return;
    }

    AActor *HitActor = HitResult.GetActor();

    // 只允许向地面下达移动命令
    if (!IsValid(HitActor) ||
        !HitActor->ActorHasTag(TEXT("RTSGround")))
    {
        return;
    }

    // 获取点击位置
    const FVector TargetLocation =
        HitResult.ImpactPoint;

    // 获取选中的单位数量
    const int32 UnitCount = SelectedUnits.Num();

    // 单位之间的间距，单位为厘米
    const float Spacing = 150.f;

    // 计算编队列数
    const int32 Columns = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(UnitCount)));

    // 计算编队行数
    const int32 Rows =
        (UnitCount + Columns - 1) / Columns;

    TArray<FVector> FormationLocations;
    FormationLocations.Reserve(UnitCount);

    // 遍历所有选中的单位
    // 计算所有单位的编队目标位置
    for (int32 i = 0; i < UnitCount; ++i)
    {
        // 计算行列索引
        const int32 Row = i / Columns;
        const int32 Column = i % Columns;

        // 当前行的实际单位数量
        const int32 UnitsInRow =
            FMath::Min(Columns, UnitCount - Row * Columns);

        // 计算编队偏移
        const float OffsetX =
            (Row - (Rows - 1) * 0.5f) * Spacing;

        const float OffsetY =
            (Column - (UnitsInRow - 1) * 0.5f) * Spacing;

        // 计算目标世界坐标
        const FVector UnitTargetLocation =
            TargetLocation + FVector(OffsetX, OffsetY, 0.f);

        // 保存目标位置
        FormationLocations.Add(UnitTargetLocation);
    }
    // 获取当前世界的导航系统
    UNavigationSystemV1 *NavSystem =
        FNavigationSystem::GetCurrent<UNavigationSystemV1>(
            GetWorld());

    if (!NavSystem)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("RTS Navigation System missing!"));

        return;
    }

    // 编队整体平移的候选偏移
    const TArray<FVector> CandidateOffsets =
        {
            FVector::ZeroVector,

            FVector(Spacing, 0.f, 0.f),
            FVector(-Spacing, 0.f, 0.f),

            FVector(0.f, Spacing, 0.f),
            FVector(0.f, -Spacing, 0.f),

            FVector(Spacing, Spacing, 0.f),
            FVector(Spacing, -Spacing, 0.f),

            FVector(-Spacing, Spacing, 0.f),
            FVector(-Spacing, -Spacing, 0.f)};

    // 保存最终合法的导航位置
    TArray<FVector> ValidLocations;

    // 导航投影搜索范围
    const FVector QueryExtent(25.f, 25.f, 100.f);

    // 依次尝试不同的编队中心
    for (const FVector &Offset : CandidateOffsets)
    {
        // 清空上一次尝试的结果
        ValidLocations.Reset();

        bool bAllValid = true;

        // 检查每一个单位的目标位置
        for (const FVector &Location : FormationLocations)
        {
            // 应用整个编队的平移偏移
            const FVector CandidateLocation =
                Location + Offset;

            FNavLocation ProjectedLocation;

            // 尝试投影到导航网格
            const bool bSuccess =
                NavSystem->ProjectPointToNavigation(
                    CandidateLocation,
                    ProjectedLocation,
                    QueryExtent);

            // 有一个位置不合法，放弃本次候选方案
            if (!bSuccess)
            {
                bAllValid = false;
                break;
            }

            // 保存成功投影的位置
            ValidLocations.Add(ProjectedLocation.Location);
        }

        // 所有位置均投影成功
        if (bAllValid)
        {
            UE_LOG(
                LogTemp,
                Display,
                TEXT("RTS Formation Valid: Offset = %s"),
                *Offset.ToString());

            break;
        }
    }

    // 所有候选编队都无法完整放下
    if (ValidLocations.Num() != UnitCount)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("RTS Formation: No valid formation found!"));

        return;
    }

    // 向所有选中的单位下达移动指令
    for (int32 i = 0; i < UnitCount; ++i)
    {
        ARTSUnit *Unit = SelectedUnits[i].Get();

        if (!Unit)
        {
            continue;
        }

        Unit->MoveToLocationCommand(
            ValidLocations[i]);
    }
}

void ARTSPlayerController::ClearSelection()
{
    // 遍历所有已选中的单位
    for (const TWeakObjectPtr<ARTSUnit> &UnitPtr : SelectedUnits)
    {
        if (ARTSUnit *Unit = UnitPtr.Get())
        {
            Unit->SetUnitSelected(false);
        }
    }

    // 清空选择集合
    SelectedUnits.Reset();
}

void ARTSPlayerController::CleanupInvalidUnits()
{
    SelectedUnits.RemoveAll(
        [](const TWeakObjectPtr<ARTSUnit> &UnitPtr)
        {
            return !UnitPtr.IsValid();
        });
}

void ARTSPlayerController::OnLeftMousePressed()
{
    // 获取鼠标按下时的屏幕坐标
    bIsSelecting = GetMousePosition(
        SelectionStart.X,
        SelectionStart.Y);
}

bool ARTSPlayerController::GetSelectionBox(FBox2D &OutBox) const
{
    if (!bIsSelecting)
    {
        return false;
    }

    // 当前鼠标位置
    FVector2D CurrentMousePosition;

    if (!GetMousePosition(CurrentMousePosition.X, CurrentMousePosition.Y))
    {
        return false;
    }

    // 创建一个空的二维包围盒
    OutBox = FBox2D(ForceInit);

    // 将起点和终点加入包围盒
    OutBox += SelectionStart;
    OutBox += CurrentMousePosition;

    return true;
}

void ARTSPlayerController::OnLeftMouseReleased()
{
    FBox2D SelectionBox(ForceInit);

    // 读取最终矩形
    const bool bHasBox =
        GetSelectionBox(SelectionBox);

    // 结束拖拽状态
    bIsSelecting = false;

    if (!bHasBox)
    {
        return;
    }

    // 获取矩形对角线长度
    const double DragDistance = SelectionBox.GetSize().Size();

    // 移动距离较小，按普通单击处理
    if (DragDistance < DragThreshold)
    {
        OnLeftClick();
        return;
    }

    // 判断松开时是否按住 Shift
    const bool bShiftPressed =
        IsInputKeyDown(EKeys::LeftShift) ||
        IsInputKeyDown(EKeys::RightShift);

    // 执行框选
    BoxSelectUnits(SelectionBox, bShiftPressed);
}

void ARTSPlayerController::CancelSelectionDrag()
{
    bIsSelecting = false;
}

void ARTSPlayerController::BoxSelectUnits(const FBox2D &SelectionBox, bool bShiftPressed)
{
    // 清除失效引用
    CleanupInvalidUnits();

    // 普通框选替换已有选择
    if (!bShiftPressed)
    {
        ClearSelection();
    }

    // 遍历当前世界中所有 RTS 单位
    for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
    {
        ARTSUnit *Unit = *It;

        if (!IsValid(Unit))
        {
            continue;
        }

        // 获取单位的世界坐标
        const FVector WorldLocation =
            Unit->GetActorLocation();

        // 保存投影后的屏幕坐标
        FVector2D ScreenLocation;

        const bool bProjected = ProjectWorldLocationToScreen(WorldLocation, ScreenLocation, false);

        // 投影失败时跳过
        if (!bProjected)
        {
            continue;
        }

        // 判断单位中心是否在矩形内
        if (!SelectionBox.IsInsideOrOn(ScreenLocation))
        {
            continue;
        }

        // 加入选择集合，避免重复
        const TWeakObjectPtr<ARTSUnit> UnitPtr(Unit);

        SelectedUnits.AddUnique(UnitPtr);

        // 显示选中圆环
        Unit->SetUnitSelected(true);
    }

    UE_LOG(LogTemp, Display,
           TEXT("RTS Box Selected Count: %d"),
           SelectedUnits.Num());
}