#include "RTSPlayerController.h"
#include "RTSUnit.h"
#include "RTSSelectable.h"
#include "RTSOwnershipComponent.h"
#include "RTSPlayerState.h"
#include "RTSResourceWidget.h"
#include "RTSFoundation.h"
#include "RTSFoundationWidget.h"
#include "RTSTrainingWidget.h"
#include "RTSSelectionWidget.h"
#include "ResourceNode.h"
#include "RTSBuilderComponent.h"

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

bool ARTSPlayerController::IsFoundationWindowOpen() const
{
	return IsValid(FoundationWidget) && FoundationWidget->IsVisible();
}

void ARTSPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	// 只检查本地玩家当前选择的非单位对象
	if (IsLocalController() && !SelectedNonUnit.IsExplicitlyNull() && !CanControlActor(SelectedNonUnit.Get()))
	{
		ClearSelection();
	}
}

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
	    ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());

	if (Subsystem && CommandMappingContext)
	{
		Subsystem->AddMappingContext(CommandMappingContext, 1);

		UE_LOG(LogTemp, Display, TEXT("RTS Command Mapping Context added"));
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Command Mapping Context missing!"));
	}

	// 创建玩家资源界面
	CreateResourceWidget();
}

void ARTSPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);

	if (!EnhancedInput || !SelectUnitAction)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS SelectUnitAction setup failed!"));

		return;
	}

	// 打开基地管理窗口
	if (OpenFoundationAction)
	{
		EnhancedInput->BindAction(OpenFoundationAction, ETriggerEvent::Started, this,
		                          &ARTSPlayerController::OpenFoundationWindow);
	}

	// 关闭基地管理窗口
	if (CloseFoundationAction)
	{
		EnhancedInput->BindAction(CloseFoundationAction, ETriggerEvent::Started, this,
		                          &ARTSPlayerController::CloseFoundationWindow);
	}

	// 左键按下
	EnhancedInput->BindAction(SelectUnitAction, ETriggerEvent::Started, this,
	                          &ARTSPlayerController::OnLeftMousePressed);

	// 左键松开
	EnhancedInput->BindAction(SelectUnitAction, ETriggerEvent::Completed, this,
	                          &ARTSPlayerController::OnLeftMouseReleased);

	// 输入被取消
	EnhancedInput->BindAction(SelectUnitAction, ETriggerEvent::Canceled, this,
	                          &ARTSPlayerController::CancelSelectionDrag);

	// 绑定鼠标右键
	if (MoveCommandAction)
	{
		EnhancedInput->BindAction(MoveCommandAction, ETriggerEvent::Started, this, &ARTSPlayerController::OnRightClick);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS MoveCommandAction missing!"));
	}

	// 创建统一的训练输入绑定逻辑
	auto BindTraining = [this, EnhancedInput](UInputAction* Action, ERTSUnitType Type)
	{
		if (!Action)
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS Train: Missing action for %s"), *UEnum::GetValueAsString(Type));
			return;
		}

		EnhancedInput->BindAction(Action, ETriggerEvent::Started, this, &ARTSPlayerController::OnTrainUnit, Type);
	};

	// 绑定三个兵种的训练快捷键
	BindTraining(TrainWorkerAction.Get(), ERTSUnitType::Worker);

	BindTraining(TrainScoutAction.Get(), ERTSUnitType::Scout);

	BindTraining(TrainSoldierAction.Get(), ERTSUnitType::Soldier);
}

void ARTSPlayerController::OnLeftClick()
{
	const bool bShiftPressed = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);

	FHitResult HitResult;

	const ETraceTypeQuery TraceChannel = UEngineTypes::ConvertToTraceType(ECC_Visibility);

	const bool bHit = GetHitResultUnderCursorByChannel(TraceChannel, false, HitResult);

	// 获取鼠标点击的 Actor
	AActor* HitActor = bHit ? HitResult.GetActor() : nullptr;

	// 交给统一选择函数处理
	SelectActor(HitActor, bShiftPressed);
}

void ARTSPlayerController::SelectActor(AActor* NewActor, bool bShiftPressed)
{
	// 清理失效单位
	CleanupInvalidUnits();

	// 检查目标是否实现选择接口
	IRTSSelectable* Selectable = IsValid(NewActor) ? Cast<IRTSSelectable>(NewActor) : nullptr;

	// 点击空地或不可选择对象
	if (!Selectable)
	{
		if (!bShiftPressed)
		{
			ClearSelection();
			UE_LOG(LogTemp, Display, TEXT("RTS Selection Cleared"));
		}

		return;
	}

	// 检查当前玩家是否具有控制权
	if (!CanControlActor(NewActor))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Selection Denied: %s"), *GetNameSafe(NewActor));

		// 普通点击不可控制对象时清空选择
		if (!bShiftPressed)
		{
			ClearSelection();
		}

		return;
	}

	// 判断是否属于可编队移动的单位
	ARTSUnit* Unit = Cast<ARTSUnit>(NewActor);

	// Shift 仅处理士兵之间的多选
	if (bShiftPressed)
	{
		if (!Unit || SelectedNonUnit.IsValid())
		{
			return;
		}

		const TWeakObjectPtr<ARTSUnit> UnitPtr(Unit);

		if (SelectedUnits.Contains(UnitPtr))
		{
			SelectedUnits.Remove(UnitPtr);

			Selectable->SetRTSSelected(false);
		}
		else
		{
			SelectedUnits.Add(UnitPtr);

			Selectable->SetRTSSelected(true);
		}
	}
	else
	{
		// 普通左键替换当前选择
		ClearSelection();

		if (Unit)
		{
			SelectedUnits.Add(TWeakObjectPtr<ARTSUnit>(Unit));
		}
		else
		{
			SelectedNonUnit = NewActor;

			// 选中基地时刷新训练面板
			RefreshSelectionPanel();
		}

		// 通过接口通知对象被选中
		Selectable->SetRTSSelected(true);
	}

	UE_LOG(LogTemp, Display, TEXT("RTS Selected Units: %d, Other: %s"), SelectedUnits.Num(),
	       *GetNameSafe(SelectedNonUnit.Get()));
}

void ARTSPlayerController::OnRightClick()
{
	// 管理窗口打开时禁止下达战场指令
	if (IsFoundationWindowOpen())
	{
		return;
	}

	// 清理失效或失去控制权的选择
	CleanupInvalidUnits();

	// 获取当前选中的基地
	ARTSFoundation* SelectedFoundation = Cast<ARTSFoundation>(SelectedNonUnit.Get());

	// 既没有选中士兵，也没有选中基地
	if (SelectedUnits.IsEmpty() && !IsValid(SelectedFoundation))
	{
		return;
	}

	FHitResult HitResult;

	const ETraceTypeQuery TraceChannel = UEngineTypes::ConvertToTraceType(ECC_Visibility);

	const bool bHit = GetHitResultUnderCursorByChannel(TraceChannel, false, HitResult);

	if (!bHit)
	{
		return;
	}

	// 获取鼠标命中的对象
	AActor* HitActor = HitResult.GetActor();

	// ==================== 矿点交互 ====================

	if (AResourceNode* Node = Cast<AResourceNode>(HitActor))
	{
		// 输出当前矿点的资源配置
		UE_LOG(LogTemp, Display, TEXT("RTS Node: %s | +%d every %.1fs"), *Node->GetName(), Node->GetIncomeAmount(),
		       Node->GetIncomeInterval());

		// 只有选中了单位，才尝试发送建造指令
		if (SelectedUnits.Num() > 0)
		{
			HandleResourceNodeCommand(Node);
		}

		return;
	}

	// ==================== 地面移动 ====================

	// 只允许向地面下达移动命令
	if (!IsValid(HitActor) || !HitActor->ActorHasTag(TEXT("RTSGround")))
	{
		return;
	}

	// 获取点击位置
	const FVector TargetLocation = HitResult.ImpactPoint;

	// 如果当前选中的是基地，设置集结点
	if (IsValid(SelectedFoundation))
	{
		// 检查控制权限
		if (!CanControlActor(SelectedFoundation))
		{
			return;
		}

		// 获取当前玩家状态
		ARTSPlayerState* RequestingPlayer = GetPlayerState<ARTSPlayerState>();

		if (!IsValid(RequestingPlayer))
		{
			return;
		}

		// 向基地发送设置集结点的请求
		SelectedFoundation->TrySetRallyPoint(RequestingPlayer, TargetLocation);

		// 基地指令处理结束
		return;
	}

	// 获取选中的单位数量
	const int32 UnitCount = SelectedUnits.Num();

	// 单位之间的间距，单位为厘米
	const float Spacing = 150.f;

	// 计算编队列数
	const int32 Columns = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(UnitCount)));

	// 计算编队行数
	const int32 Rows = (UnitCount + Columns - 1) / Columns;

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
		const int32 UnitsInRow = FMath::Min(Columns, UnitCount - Row * Columns);

		// 计算编队偏移
		const float OffsetX = (Row - (Rows - 1) * 0.5f) * Spacing;

		const float OffsetY = (Column - (UnitsInRow - 1) * 0.5f) * Spacing;

		// 计算目标世界坐标
		const FVector UnitTargetLocation = TargetLocation + FVector(OffsetX, OffsetY, 0.f);

		// 保存目标位置
		FormationLocations.Add(UnitTargetLocation);
	}
	// 获取当前世界的导航系统
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());

	if (!NavSystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Navigation System missing!"));

		return;
	}

	// 编队整体平移的候选偏移
	const TArray<FVector> CandidateOffsets = {FVector::ZeroVector,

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
	for (const FVector& Offset : CandidateOffsets)
	{
		// 清空上一次尝试的结果
		ValidLocations.Reset();

		bool bAllValid = true;

		// 检查每一个单位的目标位置
		for (const FVector& Location : FormationLocations)
		{
			// 应用整个编队的平移偏移
			const FVector CandidateLocation = Location + Offset;

			FNavLocation ProjectedLocation;

			// 尝试投影到导航网格
			const bool bSuccess =
			    NavSystem->ProjectPointToNavigation(CandidateLocation, ProjectedLocation, QueryExtent);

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
			UE_LOG(LogTemp, Display, TEXT("RTS Formation Valid: Offset = %s"), *Offset.ToString());

			break;
		}
	}

	// 所有候选编队都无法完整放下
	if (ValidLocations.Num() != UnitCount)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Formation: No valid formation found!"));

		return;
	}

	// 向所有选中的单位下达移动指令
	for (int32 i = 0; i < UnitCount; ++i)
	{
		ARTSUnit* Unit = SelectedUnits[i].Get();

		// 再次检查单位及控制权限
		if (!CanControlActor(Unit))
		{
			continue;
		}

		Unit->MoveToLocationCommand(ValidLocations[i]);
	}
}

void ARTSPlayerController::ClearSelection()
{
	// 取消所有单位的选中状态
	for (const TWeakObjectPtr<ARTSUnit>& UnitPtr : SelectedUnits)
	{
		if (ARTSUnit* Unit = UnitPtr.Get())
		{
			Unit->SetRTSSelected(false);
		}
	}

	SelectedUnits.Reset();

	// 取消非单位对象的选中状态
	if (AActor* Actor = SelectedNonUnit.Get())
	{
		// 解除生产状态监听
		if (ARTSFoundation* Foundation = Cast<ARTSFoundation>(Actor))
		{
			Foundation->OnProductionChanged.RemoveAll(this);
		}

		// 解除基地退出事件监听
		Actor->OnEndPlay.RemoveDynamic(this, &ARTSPlayerController::OnSelectedFoundationEnded);

		if (IRTSSelectable* Selectable = Cast<IRTSSelectable>(Actor))
		{
			Selectable->SetRTSSelected(false);
		}
	}

	SelectedNonUnit.Reset();

	// 隐藏训练面板
	RefreshSelectionPanel();
}

void ARTSPlayerController::CleanupInvalidUnits()
{
	// 倒序遍历，允许安全移除数组元素
	for (int32 i = SelectedUnits.Num() - 1; i >= 0; --i)
	{
		ARTSUnit* Unit = SelectedUnits[i].Get();

		// 移除已经销毁的单位
		if (!Unit)
		{
			SelectedUnits.RemoveAt(i);
			continue;
		}

		// 移除已经失去控制权的单位
		if (!CanControlActor(Unit))
		{
			Unit->SetRTSSelected(false);

			SelectedUnits.RemoveAt(i);
		}
	}

	// 检查基地等非单位对象
	if (AActor* Actor = SelectedNonUnit.Get())
	{
		if (!CanControlActor(Actor))
		{
			ClearSelection();
		}
	}
	else
	{
		SelectedNonUnit.Reset();
		RefreshSelectionPanel();
	}
}

void ARTSPlayerController::OnLeftMousePressed()
{
	// 管理窗口打开时禁止开始选择
	if (IsFoundationWindowOpen())
	{
		return;
	}

	// 获取鼠标按下时的屏幕坐标
	bIsSelecting = GetMousePosition(SelectionStart.X, SelectionStart.Y);
}

bool ARTSPlayerController::GetSelectionBox(FBox2D& OutBox) const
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
	// 管理窗口打开时取消选择
	if (IsFoundationWindowOpen())
	{
		CancelSelectionDrag();
		return;
	}

	FBox2D SelectionBox(ForceInit);

	// 读取最终矩形
	const bool bHasBox = GetSelectionBox(SelectionBox);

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
	const bool bShiftPressed = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);

	// 执行框选
	BoxSelectUnits(SelectionBox, bShiftPressed);
}

void ARTSPlayerController::CancelSelectionDrag()
{
	bIsSelecting = false;
}

void ARTSPlayerController::BoxSelectUnits(const FBox2D& SelectionBox, bool bShiftPressed)
{
	// 清除失效引用
	CleanupInvalidUnits();

	// 选中基地时禁止 Shift 追加框选
	if (bShiftPressed && SelectedNonUnit.IsValid())
	{
		return;
	}

	// 普通框选替换已有选择
	if (!bShiftPressed)
	{
		ClearSelection();
	}

	// 遍历当前世界中所有 RTS 单位
	for (TActorIterator<ARTSUnit> It(GetWorld()); It; ++It)
	{
		ARTSUnit* Unit = *It;

		// 只允许框选自己拥有的单位
		if (!CanControlActor(Unit))
		{
			continue;
		}

		// 获取单位的世界坐标
		const FVector WorldLocation = Unit->GetActorLocation();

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
		Unit->SetRTSSelected(true);
	}

	UE_LOG(LogTemp, Display, TEXT("RTS Box Selected Count: %d"), SelectedUnits.Num());
}

bool ARTSPlayerController::CanControlActor(const AActor* TargetActor) const
{
	// 检查目标对象是否有效
	if (!IsValid(TargetActor))
	{
		return false;
	}

	// 获取当前玩家自己的 PlayerState
	const ARTSPlayerState* MyPlayerState = GetPlayerState<ARTSPlayerState>();

	if (!IsValid(MyPlayerState) || !MyPlayerState->HasValidIdentity())
	{
		return false;
	}

	// 查找目标对象的归属组件
	const URTSOwnershipComponent* Ownership = TargetActor->FindComponentByClass<URTSOwnershipComponent>();

	// 没有归属组件的对象不可控制
	if (!Ownership)
	{
		return false;
	}

	// 判断对象是否属于当前玩家
	return Ownership->IsOwnedByPlayer(MyPlayerState);
}

void ARTSPlayerController::CreateResourceWidget()
{
	// 只为本地玩家创建 UI
	if (!IsLocalController())
	{
		return;
	}

	// 防止重复创建
	if (IsValid(ResourceWidget))
	{
		return;
	}

	// 检查蓝图类是否已经配置
	if (!ResourceWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS ResourceWidgetClass missing!"));

		return;
	}

	// 创建资源界面实例
	ResourceWidget = CreateWidget<URTSResourceWidget>(this, ResourceWidgetClass);

	if (!IsValid(ResourceWidget))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Resource Widget creation failed!"));

		return;
	}

	// 允许鼠标穿透资源栏及其子控件
	ResourceWidget->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 添加到当前玩家的屏幕
	if (!ResourceWidget->AddToPlayerScreen(0))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Resource Widget display failed!"));

		ResourceWidget = nullptr;

		return;
	}

	UE_LOG(LogTemp, Display, TEXT("RTS Resource Widget added to screen"));
}

void ARTSPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	// 玩家状态更新后重新绑定资源界面
	if (IsLocalController() && IsValid(ResourceWidget))
	{
		ResourceWidget->SetObservedPlayerState(GetPlayerState<ARTSPlayerState>());
	}
}

void ARTSPlayerController::OnTrainUnit(ERTSUnitType UnitType)
{
	// 清理失效或已经失去控制权的选择
	CleanupInvalidUnits();

	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectedNonUnit.Get());

	// 检查是否选中了基地
	if (!IsValid(Foundation))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS Train: No foundation selected"));

		return;
	}

	// 检查当前玩家是否拥有该基地
	if (!CanControlActor(Foundation))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: Permission denied"));

		return;
	}

	// 获取发出指令的玩家状态
	ARTSPlayerState* RequestingPlayer = GetPlayerState<ARTSPlayerState>();

	if (!IsValid(RequestingPlayer))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Train: Invalid PlayerState"));

		return;
	}

	// 向基地提交训练请求，获取执行结果
	const ERTSTrainResult Result = Foundation->TryTrainUnit(RequestingPlayer, UnitType);

	// 检查反馈界面
	if (!IsValid(ResourceWidget))
	{
		return;
	}

	// 根据训练结果生成提示内容
	FText Message;

	switch (Result)
	{
	case ERTSTrainResult::Success:
		// 成功时保持空文本，清除旧提示
		break;

	case ERTSTrainResult::QueueFull:
		Message = NSLOCTEXT("RTS", "TrainQueueFull", "生产队列已满");
		break;

	case ERTSTrainResult::NotEnoughResources:
		Message = NSLOCTEXT("RTS", "TrainNoFunds", "资源不足");
		break;

	case ERTSTrainResult::PopulationFull:
		Message = NSLOCTEXT("RTS", "TrainNoSpace", "人口已满（含预留）");
		break;

	default:
		Message = NSLOCTEXT("RTS", "TrainRejected", "当前无法训练该单位");
		break;
	}

	// 将反馈交给 UI 显示
	ResourceWidget->ShowTrainingFeedback(Message);
}

void ARTSPlayerController::RefreshSelectionPanel()
{
	// 只有本地玩家需要显示 UI
	if (!IsLocalController())
	{
		return;
	}

	// 选择发生变化时，先收起管理窗口
	if (IsValid(FoundationWidget))
	{
		FoundationWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectedNonUnit.Get());

	// 没有选中己方基地
	if (!CanControlActor(Foundation))
	{
		if (IsValid(SelectionWidget))
		{
			SelectionWidget->SetVisibility(ESlateVisibility::Collapsed);
		}

		return;
	}

	// 监听基地退出事件
	Foundation->OnEndPlay.AddUniqueDynamic(this, &ARTSPlayerController::OnSelectedFoundationEnded);

	// 第一次选中基地时创建快捷面板
	if (!IsValid(SelectionWidget))
	{
		if (!SelectionWidgetClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS SelectionWidgetClass missing"));

			return;
		}

		SelectionWidget = CreateWidget<URTSSelectionWidget>(this, SelectionWidgetClass);

		if (!SelectionWidget || !SelectionWidget->AddToPlayerScreen(5))
		{
			SelectionWidget = nullptr;

			return;
		}

		// 绑定管理基地按钮
		SelectionWidget->OnManageRequested.BindUObject(this, &ARTSPlayerController::OpenFoundationWindow);
	}

	// 防止重复监听生产事件
	Foundation->OnProductionChanged.RemoveAll(this);

	// 监听当前基地的生产状态
	Foundation->OnProductionChanged.AddUObject(this, &ARTSPlayerController::RefreshProductionSummary);

	// 初始化生产摘要
	RefreshProductionSummary();

	// 显示快捷面板
	SelectionWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void ARTSPlayerController::RefreshProductionSummary()
{
	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectedNonUnit.Get());

	// 基地已经失效或失去控制权
	if (!CanControlActor(Foundation))
	{
		ClearSelection();

		return;
	}

	// 刷新战场快捷面板
	if (IsValid(SelectionWidget))
	{
		SelectionWidget->RefreshSummary(Foundation);
	}

	// 管理窗口打开时，同步刷新生产摘要
	if (IsValid(FoundationWidget) && FoundationWidget->IsVisible())
	{
		FoundationWidget->RefreshSummary(Foundation);
	}
}

void ARTSPlayerController::OpenFoundationWindow()
{
	// 管理窗口已经打开
	if (IsFoundationWindowOpen())
	{
		return;
	}

	// 只允许本地玩家打开 UI
	if (!IsLocalController())
	{
		return;
	}

	// 清理失效选择
	CleanupInvalidUnits();

	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectedNonUnit.Get());

	// 检查基地归属和快捷面板
	if (!CanControlActor(Foundation) || !IsValid(SelectionWidget))
	{
		return;
	}

	// 第一次打开时创建管理窗口
	if (!IsValid(FoundationWidget))
	{
		// 检查蓝图类是否已经配置
		if (!FoundationWidgetClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS FoundationWidgetClass missing"));

			return;
		}

		// 创建基地管理窗口
		FoundationWidget = CreateWidget<URTSFoundationWidget>(this, FoundationWidgetClass);

		// 添加到当前玩家的屏幕
		if (!FoundationWidget || !FoundationWidget->AddToPlayerScreen(10))
		{
			FoundationWidget = nullptr;

			UE_LOG(LogTemp, Warning, TEXT("RTS Foundation window creation failed"));

			return;
		}

		// 绑定关闭请求
		FoundationWidget->OnCloseRequested.BindUObject(this, &ARTSPlayerController::CloseFoundationWindow);

		// 绑定训练请求
		FoundationWidget->OnTrainRequested.BindUObject(this, &ARTSPlayerController::OnTrainUnit);

		// 绑定取消订单请求
		FoundationWidget->OnCancelRequested.BindUObject(this, &ARTSPlayerController::OnCancelTraining);
	}

	// 初始化当前基地的数据
	FoundationWidget->ShowFoundation(Foundation);

	// 隐藏右下角快捷面板
	SelectionWidget->SetVisibility(ESlateVisibility::Collapsed);

	// 取消正在进行的框选
	CancelSelectionDrag();

	// 显示基地管理窗口并允许接收鼠标事件
	FoundationWidget->SetVisibility(ESlateVisibility::Visible);
}

void ARTSPlayerController::CloseFoundationWindow()
{
	// 管理窗口没有打开
	if (!IsFoundationWindowOpen())
	{
		return;
	}

	// 检查当前选择是否仍然有效
	CleanupInvalidUnits();

	// 隐藏管理窗口，并恢复快捷面板
	RefreshSelectionPanel();
}

void ARTSPlayerController::OnSelectedFoundationEnded(AActor* Actor, EEndPlayReason::Type Reason)
{
	// 确认退出的是当前选中的基地
	if (!SelectedNonUnit.IsValid() || SelectedNonUnit.Get() == Actor)
	{
		SelectedNonUnit.Reset();

		RefreshSelectionPanel();
	}
}

void ARTSPlayerController::OnCancelTraining(FGuid OrderId)
{
	// 检查请求来源和订单编号
	if (!IsLocalController() || !IsFoundationWindowOpen() || !OrderId.IsValid())
	{
		return;
	}

	// 清理失效或已经失去控制权的选择
	CleanupInvalidUnits();

	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectedNonUnit.Get());

	// 获取当前玩家状态
	ARTSPlayerState* RequestingPlayer = GetPlayerState<ARTSPlayerState>();

	// 检查玩家有效性以及基地控制权
	if (!IsValid(RequestingPlayer) || !CanControlActor(Foundation))
	{
		return;
	}

	// 向基地提交取消请求
	if (!Foundation->TryCancelTraining(RequestingPlayer, OrderId))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Cancel rejected: %s"), *OrderId.ToString());
	}
}

void ARTSPlayerController::HandleResourceNodeCommand(AResourceNode* Node)
{
	// 检查矿点是否有效
	if (!IsValid(Node))
	{
		return;
	}

	// 当前最合适的建造组件
	URTSBuilderComponent* BestBuilder = nullptr;

	// 当前最短距离的平方
	double BestDistanceSq = 0.0;

	// 遍历当前选中的所有单位
	for (const TWeakObjectPtr<ARTSUnit>& Entry : SelectedUnits)
	{
		ARTSUnit* Unit = Entry.Get();

		// 筛选拥有控制权且具备建造能力的单位
		if (!CanControlActor(Unit) || !Unit->HasAbility(ERTSUnitAbility::BuildExtractor))
		{
			continue;
		}

		// 获取当前单位的建造组件
		auto* Builder = Unit->FindComponentByClass<URTSBuilderComponent>();

		// 检查组件是否有效且已经注册
		if (!IsValid(Builder) || !Builder->IsRegistered())
		{
			continue;
		}

		// 计算单位与矿点之间的水平距离平方
		const double DistanceSq = FVector::DistSquared2D(Unit->GetActorLocation(), Node->GetActorLocation());

		// 选择距离矿点最近的建造单位
		if (!BestBuilder || DistanceSq < BestDistanceSq)
		{
			BestBuilder = Builder;

			BestDistanceSq = DistanceSq;
		}
	}

	// 准备指令反馈
	FText Message;

	// 当前选择中没有具备建造能力的单位
	if (!BestBuilder)
	{
		Message = NSLOCTEXT("RTS", "BuildNeedsBuilder", "请选择能建设采集设施的单位");
	}
	// 尝试提交建造指令
	else if (!BestBuilder->TryBuildExtractorCommand(GetPlayerState<ARTSPlayerState>(), Node))
	{
		Message = NSLOCTEXT("RTS", "BuilderRejected", "该单位暂时无法接单");
	}
	else
	{
		Message = NSLOCTEXT("RTS", "BuildAssigned", "已指定建造目标");
	}

	// 显示操作反馈
	if (IsValid(ResourceWidget))
	{
		ResourceWidget->ShowTrainingFeedback(Message);
	}
}
