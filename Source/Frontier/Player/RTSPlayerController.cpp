#include "RTSPlayerController.h"
#include "UI/RTSResearchUI.h"
#include "Buildings/RTSResearchLab.h"
#include "RTSPlacementComponent.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSIncomeComponent.h"
#include "EngineUtils.h"
#include "Match/RTSRelic.h"
#include "UI/RTSMatchUI.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SWidget.h"
#include "RTSSelectionComponent.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"
#include "UI/RTSResourceWidget.h"
#include "Buildings/RTSFoundation.h"
#include "UI/RTSFoundationWidget.h"
#include "UI/RTSSelectionWidget.h"
#include "RTSCommandComponent.h"
#include "Buildings/RTSBuilderComponent.h"
#include "Units/RTSUnit.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Engine/LocalPlayer.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "InputCoreTypes.h"
#include "Math/Box2D.h"

ARTSPlayerController::ARTSPlayerController()
{
	Placement = CreateDefaultSubobject<URTSPlacementComponent>(TEXT("Placement"));
	// 创建玩家指令组件
	CommandComponent = CreateDefaultSubobject<URTSCommandComponent>(TEXT("CommandComponent"));

	// 创建玩家选择组件
	SelectionComponent = CreateDefaultSubobject<URTSSelectionComponent>(TEXT("SelectionComponent"));
}

void ARTSPlayerController::StopObservingFoundation()
{
	if (auto* Foundation = ObservedFoundation.Get())
	{
		Foundation->OnProductionChanged.RemoveAll(this);
	}
	ObservedFoundation.Reset();
}

ARTSRelic* ARTSPlayerController::GetRelic() const
{
	return Objective.Get();
}

void ARTSPlayerController::TrackRelic(ARTSRelic* Relic)
{
	RemoveObjective();
	if (!IsLocalController() || !IsValid(Relic))
		return;
	Objective = Relic;
	if (auto* Viewport = GetWorld()->GetGameViewport())
	{
		ObjectiveWidget = RTSMatchUI::MakeObjective(Relic);
		Viewport->AddViewportWidgetContent(ObjectiveWidget.ToSharedRef(), 2);
		FoodWidget = RTSMatchUI::MakeFood(GetPlayerState<ARTSPlayerState>(), SelectionComponent);
		Viewport->AddViewportWidgetContent(FoodWidget.ToSharedRef(), 2);
		ResearchBar = RTSResearchUI::Bar(this);
		Viewport->AddViewportWidgetContent(ResearchBar.ToSharedRef(), 9);
	}
}

void ARTSPlayerController::LockBattlefield(ERTSBattleResult Result)
{
	if (bBattlefieldLocked)
		return;
	bBattlefieldLocked = true;
	Placement->Cancel();
	SelectionComponent->CancelDrag();
	SelectionComponent->ClearSelection();
	StopObservingFoundation();
	RemoveObjective();
	if (IsValid(FoundationWidget))
		FoundationWidget->SetVisibility(ESlateVisibility::Collapsed);
	if (IsValid(SelectionWidget))
		SelectionWidget->SetVisibility(ESlateVisibility::Collapsed);
	if (IsValid(ResourceWidget))
		ResourceWidget->SetVisibility(ESlateVisibility::Collapsed);
	SetInputMode(FInputModeUIOnly());
	auto* Viewport = GetWorld()->GetGameViewport();
	auto* LocalState = GetPlayerState<ARTSPlayerState>();
	if (Viewport && LocalState)
	{
		ResultWidget = RTSMatchUI::MakeResult(Result, *LocalState, GetWorld()->GetTimeSeconds(),
		                                      FOnClicked::CreateUObject(this, &ARTSPlayerController::HandleRestart),
		                                      RestartButton);
		Viewport->AddViewportWidgetContent(ResultWidget.ToSharedRef(), 100);
		SetInputMode(FInputModeUIOnly().SetWidgetToFocus(RestartButton));
	}
}

FReply ARTSPlayerController::HandleRestart()
{
	if (!bBattlefieldLocked || bRestartRequested || GetNetMode() != NM_Standalone)
		return FReply::Handled();
	bRestartRequested = true;
	RestartButton->SetEnabled(false);
	// 重载当前地图，移除 PIE 前缀。保持旧世界暂停至切换，防止再结算一帧。
	const FString Map = UGameplayStatics::GetCurrentLevelName(this, true);
	UGameplayStatics::OpenLevel(this, FName(*Map), true);
	return FReply::Handled();
}

void ARTSPlayerController::RemoveObjective()
{
	CloseResearch();
	if (ResearchBar.IsValid())
	{
		if (auto* V = GetWorld()->GetGameViewport())
			V->RemoveViewportWidgetContent(ResearchBar.ToSharedRef());
		ResearchBar.Reset();
	}
	Objective.Reset();
	if (FoodWidget.IsValid())
	{
		if (auto* Viewport = GetWorld()->GetGameViewport())
			Viewport->RemoveViewportWidgetContent(FoodWidget.ToSharedRef());
		FoodWidget.Reset();
	}
	if (ObjectiveWidget.IsValid())
	{
		if (auto* Viewport = GetWorld()->GetGameViewport())
			Viewport->RemoveViewportWidgetContent(ObjectiveWidget.ToSharedRef());
		ObjectiveWidget.Reset();
	}
}

void ARTSPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ResultWidget.IsValid())
	{
		if (auto* Viewport = GetWorld()->GetGameViewport())
			Viewport->RemoveViewportWidgetContent(ResultWidget.ToSharedRef());
		ResultWidget.Reset();
		RestartButton.Reset();
	}
	RemoveObjective();
	// 解除选择变化监听
	SelectionComponent->OnSelectionChanged.RemoveAll(this);

	// 停止观察基地
	StopObservingFoundation();

	// 停止观察工人
	if (IsValid(SelectionWidget))
	{
		SelectionWidget->ObserveBuilder(nullptr);
	}

	Super::EndPlay(Reason);
}

bool ARTSPlayerController::IsFoundationWindowOpen() const
{
	return IsValid(FoundationWidget) && FoundationWidget->IsVisible();
}

void ARTSPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (Placement->IsActive())
		Placement->UpdateCursor();

	// 只检查本地玩家当前选择的非单位对象
	if (IsLocalController() && SelectionComponent->GetNonUnit())
	{
		SelectionComponent->CleanupInvalidUnits();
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
	SelectionComponent->OnSelectionChanged.AddUObject(this, &ARTSPlayerController::RefreshSelectionPanel);
	CreateResourceWidget();
}

void ARTSPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::K, IE_Pressed, this, &ARTSPlayerController::ToggleResearch);
	InputComponent->BindKey(EKeys::U, IE_Pressed, this, &ARTSPlayerController::UpgradeSelected);
	InputComponent->BindKey(EKeys::J, IE_Pressed, this, &ARTSPlayerController::WithdrawResearcher);
	InputComponent->BindKey(EKeys::Delete, IE_Pressed, this, &ARTSPlayerController::DemolishSelected);
	const FKey Keys[] = {EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six};
	for (int32 i = 0; i < 4; ++i)
	{
		FInputKeyBinding KeyBinding(FInputChord(Keys[i]), IE_Pressed);
		KeyBinding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this,
		                                                                [this, i]() { Placement->Choose(i + 2); });
		InputComponent->KeyBindings.Add(MoveTemp(KeyBinding));
	}
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ARTSPlayerController::ChooseHouse);
	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ARTSPlayerController::ChooseFarm);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ARTSPlayerController::CancelPlacement);
	InputComponent->BindKey(EKeys::B, IE_Pressed, this, &ARTSPlayerController::OpenBuildMenu);
	InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ARTSPlayerController::TogglePlanter);
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ARTSPlayerController::RetireSelected);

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
	SelectionComponent->SelectActor(HitActor, bShiftPressed);
}

void ARTSPlayerController::OnRightClick()
{
	if (Placement->IsActive())
	{
		Placement->Cancel();
		return;
	}
	// 管理窗口打开时禁止战场指令
	if (ResearchPanel.IsValid() || IsFoundationWindowOpen())
	{
		return;
	}

	// 清理失效选择
	SelectionComponent->CleanupInvalidUnits();

	// 没有选择任何对象
	if (SelectionComponent->GetUnits().IsEmpty() && !SelectionComponent->GetNonUnit())
	{
		return;
	}

	// 鼠标射线检测
	FHitResult Hit;

	const ETraceTypeQuery Channel = UEngineTypes::ConvertToTraceType(ECC_Visibility);

	if (!GetHitResultUnderCursorByChannel(Channel, false, Hit))
	{
		return;
	}

	// 保存处理指令之前的反馈版本号
	const uint32 Before = IsValid(ResourceWidget) ? ResourceWidget->GetFeedbackRevision() : 0;

	// 将指令交给指令组件
	const auto Result = CommandComponent->HandleContextCommand(Hit.GetActor(), Hit.ImpactPoint, *SelectionComponent);

	// 指令执行期间已经产生了更具体的反馈
	if (!IsValid(ResourceWidget) || ResourceWidget->GetFeedbackRevision() != Before)
	{
		return;
	}

	// 根据指令执行结果显示反馈
	switch (Result)
	{
	case ERTSContextResult::NeedsAttacker:
		ResourceWidget->ShowTrainingFeedback(NSLOCTEXT("RTS", "AttackRejected", "请选中能够到达目标的士兵"));
		break;

	case ERTSContextResult::NeedsBuilder:

		ResourceWidget->ShowTrainingFeedback(NSLOCTEXT("RTS", "BuildNeedsBuilder", "请选择能建造设施的工人"));

		break;

	case ERTSContextResult::BuildRejected:

		ResourceWidget->ShowTrainingFeedback(NSLOCTEXT("RTS", "BuilderRejected", "该单位暂时无法接单"));

		break;

	case ERTSContextResult::BuildAssigned:

		ResourceWidget->ShowTrainingFeedback(NSLOCTEXT("RTS", "BuildAssigned", "已指定建造目标"));

		break;

	case ERTSContextResult::NodeReserved:

		ResourceWidget->ShowTrainingFeedback(NSLOCTEXT("RTS", "NodeReserved", "该工地已有工人接单"));

		break;

	case ERTSContextResult::NodeBuilt:

		ResourceWidget->ShowTrainingFeedback(NSLOCTEXT("RTS", "NodeBuilt", "该设施已完工"));

		break;

	default:
		break;
	}
}

void ARTSPlayerController::OnLeftMousePressed()
{
	if (Placement->IsActive())
	{
		return;
	}
	// 管理窗口打开时禁止开始选择
	if (ResearchPanel.IsValid() || IsFoundationWindowOpen())
	{
		return;
	}

	// 获取鼠标按下时的屏幕坐标
	SelectionComponent->BeginDrag();
}

bool ARTSPlayerController::GetSelectionBox(FBox2D& OutBox) const
{
	return SelectionComponent->GetSelectionBox(OutBox);
}

void ARTSPlayerController::OnLeftMouseReleased()
{
	if (Placement->IsActive())
	{
		Placement->UpdateCursor(true);
		return;
	}
	// 管理窗口打开时取消选择
	if (ResearchPanel.IsValid() || IsFoundationWindowOpen())
	{
		CancelSelectionDrag();
		return;
	}

	FBox2D SelectionBox(ForceInit);

	// 读取最终矩形
	const bool bHasBox = GetSelectionBox(SelectionBox);

	// 结束拖拽状态
	SelectionComponent->CancelDrag();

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
	SelectionComponent->BoxSelectUnits(SelectionBox, bShiftPressed);
}

void ARTSPlayerController::CancelSelectionDrag()
{
	SelectionComponent->CancelDrag();
}

bool ARTSPlayerController::CanControlActor(const AActor* TargetActor) const
{
	if (bBattlefieldLocked)
		return false;
	// 检查目标对象是否有效
	if (!IsValid(TargetActor))
	{
		return false;
	}

	if (const auto* Unit = Cast<ARTSUnit>(TargetActor); Unit && (Unit->IsDead() || Unit->IsHidden()))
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
	if (ResearchPanel.IsValid())
		return;
	if (Placement->IsActive())
		return;
	// 清理失效或已经失去控制权的选择
	SelectionComponent->CleanupInvalidUnits();

	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectionComponent->GetNonUnit());

	// 向指令组件提交训练请求
	const ERTSTrainResult Result = CommandComponent->IssueTrainCommand(Foundation, UnitType);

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

	case ERTSTrainResult::NotEnoughCivilians:
		Message = NSLOCTEXT("RTS", "TrainNoCivilians", "平民不足，无法训练");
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
	if (IsResearchOpen())
		return;
	// 只有本地玩家需要显示UI
	if (!IsLocalController())
	{
		return;
	}

	// 停止观察之前选中的基地
	StopObservingFoundation();

	// 选择变化时收起基地管理窗口
	if (IsValid(FoundationWidget))
	{
		FoundationWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	// 停止观察之前选中的工人
	if (IsValid(SelectionWidget))
	{
		SelectionWidget->ObserveBuilder(nullptr);
	}

	// 获取当前选中的单位
	const auto& Units = SelectionComponent->GetUnits();

	// 当前只选中了一个单位
	ARTSUnit* Unit = Units.Num() == 1 ? Units[0].Get() : nullptr;

	// 获取该单位的建造组件
	auto* Builder = CanControlActor(Unit) ? Unit->FindComponentByClass<URTSBuilderComponent>() : nullptr;

	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectionComponent->GetNonUnit());

	// 没有选中可建造单位或己方基地
	if (!Builder && !CanControlActor(Foundation))
	{
		if (IsValid(SelectionWidget))
		{
			SelectionWidget->SetVisibility(ESlateVisibility::Collapsed);
		}

		return;
	}

	// 第一次使用时创建快捷面板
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

	// ==================== 工人快捷面板 ====================

	if (Builder)
	{
		// 设置当前观察的建造组件
		SelectionWidget->ObserveBuilder(Builder);

		// 显示快捷面板
		SelectionWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

		return;
	}

	// ==================== 基地快捷面板 ====================

	// 保存当前观察的基地
	ObservedFoundation = Foundation;

	// 监听基地生产状态
	Foundation->OnProductionChanged.AddUObject(this, &ARTSPlayerController::RefreshProductionSummary);

	// 初始化生产摘要
	RefreshProductionSummary();

	// 显示快捷面板
	SelectionWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void ARTSPlayerController::RefreshProductionSummary()
{
	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectionComponent->GetNonUnit());

	// 基地已经失效或失去控制权
	if (!CanControlActor(Foundation))
	{
		SelectionComponent->ClearSelection();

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
	if (Placement->IsActive())
	{
		return;
	}
	// 管理窗口已经打开
	if (ResearchPanel.IsValid() || IsFoundationWindowOpen())
	{
		return;
	}

	// 只允许本地玩家打开 UI
	if (!IsLocalController())
	{
		return;
	}

	// 清理失效选择
	SelectionComponent->CleanupInvalidUnits();

	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectionComponent->GetNonUnit());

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
	SelectionComponent->CleanupInvalidUnits();

	// 隐藏管理窗口，并恢复快捷面板
	RefreshSelectionPanel();
}

void ARTSPlayerController::OnCancelTraining(FGuid OrderId)
{
	// 检查请求来源和订单编号
	if (!IsLocalController() || !IsFoundationWindowOpen() || !OrderId.IsValid())
	{
		return;
	}

	// 清理失效选择
	SelectionComponent->CleanupInvalidUnits();

	// 获取当前选中的基地
	ARTSFoundation* Foundation = Cast<ARTSFoundation>(SelectionComponent->GetNonUnit());

	// 向指令组件提交取消请求
	if (!CommandComponent->IssueCancelTrainingCommand(Foundation, OrderId))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Cancel rejected: %s"), *OrderId.ToString());
	}
}

void ARTSPlayerController::TogglePlanter()
{
	if (Placement->IsActive())
	{
		return;
	}
	if (ResearchPanel.IsValid() || !HasAuthority() || bBattlefieldLocked || IsFoundationWindowOpen())
		return;
	auto* Farm = Cast<ARTSPlanter>(SelectionComponent->GetNonUnit());
	if (Farm && Farm->IsBuilt() && CanControlActor(Farm))
		Farm->GetProduction()->TogglePaused();
}

void ARTSPlayerController::RetireSelected()
{
	if (Placement->IsActive())
	{
		Placement->Rotate();
		return;
	}
	if (ResearchPanel.IsValid() || !HasAuthority() || bBattlefieldLocked || IsFoundationWindowOpen())
		return;
	auto* Account = GetPlayerState<ARTSPlayerState>();
	const auto Selected = SelectionComponent->GetUnits();
	if (!Account || Selected.IsEmpty())
		return;
	int32 Retired = 0;
	for (auto Ref : Selected)
	{
		if (!CanControlActor(Ref.Get()))
			continue;
		for (TActorIterator<ARTSFoundation> It(GetWorld()); It; ++It)
		{
			if (CanControlActor(*It) && It->TryRetire(Account, Ref.Get()))
			{
				++Retired;
				break;
			}
		}
	}
	if (ResourceWidget)
		ResourceWidget->ShowTrainingFeedback(
		    FText::Format(NSLOCTEXT("RTS", "Retired", "退役 {0}/{1}（需靠近己方基地出口，非施工中）"),
		                  FText::AsNumber(Retired), FText::AsNumber(Selected.Num())));
}

void ARTSPlayerController::OpenBuildMenu()
{
	if (ResearchPanel.IsValid())
		return;
	Placement->Open();
}
void ARTSPlayerController::CancelPlacement()
{
	if (IsResearchOpen())
		ToggleResearch();
	Placement->Cancel();
}
void ARTSPlayerController::ChooseFarm()
{
	Placement->Choose(0);
}
void ARTSPlayerController::ChooseHouse()
{
	Placement->Choose(1);
}
void ARTSPlayerController::DemolishSelected()
{
	if (ResearchPanel.IsValid())
		return;
	Placement->Demolish();
}

void ARTSPlayerController::CloseResearch()
{
	if (!ResearchPanel.IsValid())
		return;
	if (auto* V = GetWorld()->GetGameViewport())
		V->RemoveViewportWidgetContent(ResearchPanel.ToSharedRef());
	ResearchPanel.Reset();
}
void ARTSPlayerController::ToggleResearch()
{
	if (ResearchPanel.IsValid())
	{
		CloseResearch();
		RefreshSelectionPanel();
		return;
	}
	if (!IsLocalController() || !HasAuthority() || bBattlefieldLocked || IsFoundationWindowOpen() ||
	    !GetPlayerState<ARTSPlayerState>())
		return;
	if (auto* V = GetWorld()->GetGameViewport())
	{
		Placement->Cancel();
		SelectionComponent->CancelDrag();
		if (IsValid(SelectionWidget))
			SelectionWidget->SetVisibility(ESlateVisibility::Collapsed);
		ResearchPanel = RTSResearchUI::Panel(this);
		V->AddViewportWidgetContent(ResearchPanel.ToSharedRef(), 25);
	}
}
void ARTSPlayerController::UpgradeSelected()
{
	if (ResearchPanel.IsValid() || Placement->IsActive() || bBattlefieldLocked || IsFoundationWindowOpen())
		return;
	auto* Site = Cast<ARTSConstructionSite>(SelectionComponent->GetNonUnit());
	auto* P = GetPlayerState<ARTSPlayerState>();
	if (P && Site && CanControlActor(Site))
	{
		bool Ok = Site->Upgrade(P);
		P->OnBuildFeedback.Broadcast(
		    FText::FromString(Ok ? TEXT("建筑升级完成") : TEXT("请检查科技、建筑等级及可用资源")));
	}
}
void ARTSPlayerController::WithdrawResearcher()
{
	if (ResearchPanel.IsValid() || Placement->IsActive() || bBattlefieldLocked || IsFoundationWindowOpen())
		return;
	auto* Lab = Cast<ARTSResearchLab>(SelectionComponent->GetNonUnit());
	if (Lab && CanControlActor(Lab))
		Lab->Withdraw();
}
