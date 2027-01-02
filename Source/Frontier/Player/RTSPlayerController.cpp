#include "RTSPlayerController.h"
#include "Match/RTSSession.h"
#include "InputAction.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "World/RTSSpace.h"
#include "Buildings/Extractor.h"
#include "UI/RTSBattleHUD.h"
#include "UI/RTSResearchUI.h"
#include "Buildings/RTSResearchLab.h"
#include "RTSPlacementComponent.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSIncomeComponent.h"
#include "EngineUtils.h"
#include "Match/RTSRelic.h"
#include "Match/RTSGameMode.h"
#include "UI/RTSMatchUI.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SWidget.h"
#include "RTSSelectionComponent.h"
#include "Match/RTSOwnershipComponent.h"
#include "Match/RTSPlayerState.h"
#include "Buildings/RTSFoundation.h"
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

ARTSRelic* ARTSPlayerController::GetRelic() const
{
	return Objective.Get();
}

void ARTSPlayerController::TrackRelic(ARTSRelic* Relic)
{
	if (!IsLocalController() || bBattlefieldLocked)
		return;
	Objective = Relic;
	InstallHUD();
}
void ARTSPlayerController::InstallHUD()
{
	if (!IsLocalController() || bBattlefieldLocked || ObjectiveWidget.IsValid())
		return;
	if (auto* Viewport = GetWorld()->GetGameViewport())
	{
		ObjectiveWidget = MakeRTSBattleHUD(this);
		Viewport->AddViewportWidgetContent(ObjectiveWidget.ToSharedRef(), 9);
	}
}
void ARTSPlayerController::BindFeedback()
{
	if (auto* Old = FeedbackSource.Get())
		Old->OnBuildFeedback.RemoveAll(this);
	FeedbackSource = GetPlayerState<ARTSPlayerState>();
	if (auto* P = FeedbackSource.Get())
		P->OnBuildFeedback.AddUObject(this, &ARTSPlayerController::ShowFeedback);
}
void ARTSPlayerController::ShowFeedback(const FText& Message)
{
	++FeedbackRevision;
	Feedback = Message;
	FeedbackUntilRealTime = GetWorld()->GetRealTimeSeconds() + 3.5;
}
bool ARTSPlayerController::HasActiveFeedback() const
{
	return !Feedback.IsEmpty() && GetWorld()->GetRealTimeSeconds() < FeedbackUntilRealTime;
}
void ARTSPlayerController::LockBattlefield(ERTSBattleResult Result)
{
	if (bBattlefieldLocked)
		return;
	bBattlefieldLocked = true;
	bEconomyOpen = false;
	Placement->Cancel();
	SelectionComponent->CancelDrag();
	SelectionComponent->ClearSelection();
	bTrainingOpen = false;
	RemoveObjective();
	SetInputMode(FInputModeUIOnly());
	auto* Viewport = GetWorld()->GetGameViewport();
	auto* LocalState = GetPlayerState<ARTSPlayerState>();
	if (Viewport && LocalState)
	{
		auto* Session = URTSGameInstance::Get(GetWorld());
		ResultWidget = RTSMatchUI::MakeResult(
		    Result, *LocalState, Session && Session->Running ? Session->Time() : GetWorld()->GetTimeSeconds(),
		    FOnClicked::CreateUObject(this, &ARTSPlayerController::HandleRestart),
		    FOnClicked::CreateUObject(this, &ARTSPlayerController::HandleContinue), RestartButton);
		Viewport->AddViewportWidgetContent(ResultWidget.ToSharedRef(), 100);
		SetInputMode(FInputModeUIOnly().SetWidgetToFocus(RestartButton));
	}
}

FReply ARTSPlayerController::HandleContinue()
{
	auto* Mode = GetWorld()->GetAuthGameMode<ARTSGameMode>();
	if (!Mode || !bBattlefieldLocked || bRestartRequested || Mode->GetBattleResult() != ERTSBattleResult::Victory)
		return FReply::Handled();
	Mode->ContinueGame();
	if (Mode->GetBattleResult() != ERTSBattleResult::InProgress)
		return FReply::Handled();
	if (ResultWidget.IsValid() && GetWorld()->GetGameViewport())
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(ResultWidget.ToSharedRef());
	ResultWidget.Reset();
	RestartButton.Reset();
	bBattlefieldLocked = false;
	SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
	TrackRelic(Mode->GetRelic());
	return FReply::Handled();
}
void ARTSPlayerController::SetWorldLoading(bool Loading, bool Failure)
{
	bBattlefieldLocked = Loading;
	auto* Viewport = GetWorld()->GetGameViewport();
	if (ResultWidget && Viewport)
		Viewport->RemoveViewportWidgetContent(ResultWidget.ToSharedRef());
	ResultWidget.Reset();
	if (!Loading)
	{
		SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
		return;
	}
	SetInputMode(FInputModeUIOnly());
	if (!Viewport)
		return;
	TSharedRef<SWidget> Message = SNew(STextBlock).Text(FText::FromString(TEXT("正在生成地图…")));
	if (Failure)
	{
		Message = SAssignNew(RestartButton, SButton)
		              .Text(FText::FromString(TEXT("地图生成失败，点击重试")))
		              .OnClicked(FOnClicked::CreateUObject(this, &ARTSPlayerController::HandleRestart));
	}
	ResultWidget = SNew(SBorder).HAlign(HAlign_Center).VAlign(VAlign_Center)[Message];
	Viewport->AddViewportWidgetContent(ResultWidget.ToSharedRef(), 100);
	if (Failure)
		SetInputMode(FInputModeUIOnly().SetWidgetToFocus(RestartButton));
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
	Objective.Reset();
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

	if (auto* Old = FeedbackSource.Get())
		Old->OnBuildFeedback.RemoveAll(this);
	if (auto* S = URTSGameInstance::Get(GetWorld()))
		S->Detach();
	Super::EndPlay(Reason);
}

bool ARTSPlayerController::IsFoundationWindowOpen() const
{
	return bTrainingOpen;
}

void ARTSPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (auto* S = URTSGameInstance::Get(GetWorld()); S && S->Running && !bBattlefieldLocked && !S->Open && !S->Tactical)
	{
		S->CheckEvents();
		S->Saves()->Tick(DeltaTime);
	}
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
	if (GetWorld()->GetMapName().EndsWith(TEXT("RTSMenu")))
		return;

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
	BindFeedback();
	InstallHUD();
}

void ARTSPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	BindSessionKeys();
	for (UInputAction* A :
	     {SelectUnitAction.Get(), MoveCommandAction.Get(), OpenFoundationAction.Get(), CloseFoundationAction.Get(),
	      TrainWorkerAction.Get(), TrainScoutAction.Get(), TrainSoldierAction.Get()})
		if (A)
			A->bTriggerWhenPaused = true;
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
	AActor* HitActor = bHit ? RTSWorld::Pick(HitResult.GetActor()) : nullptr;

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
	const uint32 Before = FeedbackRevision;

	// 将指令交给指令组件
	const auto Result = CommandComponent->HandleContextCommand(
	    RTSWorld::Pick(Hit.GetActor()), RTSWorld::Canonical(GetWorld(), Hit.ImpactPoint), *SelectionComponent);

	// 指令执行期间已经产生了更具体的反馈
	if (FeedbackRevision != Before)
	{
		return;
	}

	// 根据指令执行结果显示反馈
	switch (Result)
	{
	case ERTSContextResult::NeedsAttacker:
		ShowFeedback(NSLOCTEXT("RTS", "AttackRejected", "请选中能够到达目标的士兵"));
		break;

	case ERTSContextResult::NeedsBuilder:

		ShowFeedback(NSLOCTEXT("RTS", "BuildNeedsBuilder", "请选择能建造设施的工人"));

		break;

	case ERTSContextResult::BuildRejected:

		ShowFeedback(NSLOCTEXT("RTS", "BuilderRejected", "该单位暂时无法接单"));

		break;

	case ERTSContextResult::BuildAssigned:

		ShowFeedback(NSLOCTEXT("RTS", "BuildAssigned", "已指定建造目标"));

		break;

	case ERTSContextResult::NodeReserved:

		ShowFeedback(NSLOCTEXT("RTS", "NodeReserved", "该工地已有工人接单"));

		break;

	case ERTSContextResult::NodeBuilt:

		ShowFeedback(NSLOCTEXT("RTS", "NodeBuilt", "该设施已完工"));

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

void ARTSPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	if (IsLocalController())
		BindFeedback();
}

void ARTSPlayerController::OnTrainUnit(ERTSUnitType UnitType)
{
	if (ResearchPanel.IsValid())
		return;
	if (Placement->IsActive())
		return;
	// 清理失效或已经失去控制权的选择
	SelectionComponent->CleanupInvalidUnits();

	auto* SelectedProducer = SelectionComponent->GetNonUnit();
	if (!SelectedProducer || !CanControlActor(SelectedProducer) || bBattlefieldLocked)
		return;
	auto* Queue = SelectedProducer->FindComponentByClass<URTSUnitProductionComponent>();
	if (!Queue)
		return;

	// 向指令组件提交训练请求
	ERTSTrainResult Result = ERTSTrainResult::Rejected;
	const int Limit =
	    IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift) ? Queue->GetQueueCapacity() : 1;
	for (int i = 0; i < Limit; ++i)
	{
		Result = Queue->TryTrainUnit(GetPlayerState<ARTSPlayerState>(), UnitType);
		if (Result != ERTSTrainResult::Success || Queue->GetTrainingCount() == Queue->GetQueueCapacity())
			break;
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
		Message = FText::FromString(TEXT("缺 ") +
		                            GetPlayerState<ARTSPlayerState>()
		                                ->Missing(ARTSFoundation::TrainingBill(Queue->FindTrainableUnit(UnitType)))
		                                .Describe());
		break;

	case ERTSTrainResult::NotEnoughCivilians:
		Message = NSLOCTEXT("RTS", "TrainNoCivilians", "平民不足，无法训练");
		break;

	default:
		Message = NSLOCTEXT("RTS", "TrainRejected", "当前无法训练该单位");
		break;
	}

	// 将反馈交给 UI 显示
	ShowFeedback(Message);
}

void ARTSPlayerController::RefreshSelectionPanel()
{
	bTrainingOpen = false;
}
void ARTSPlayerController::OpenFoundationWindow()
{
	bEconomyOpen = false;
	if (!IsLocalController() || IsResearchOpen() || bBattlefieldLocked || Placement->IsActive())
		return;
	SelectionComponent->CleanupInvalidUnits();
	auto* Base = SelectionComponent->GetNonUnit();
	auto* Site = Cast<ARTSConstructionSite>(Base);
	if (Base && Base->FindComponentByClass<URTSUnitProductionComponent>() && (!Site || Site->IsBuilt()) &&
	    CanControlActor(Base))
	{
		CancelSelectionDrag();
		bTrainingOpen = true;
	}
}
void ARTSPlayerController::CloseFoundationWindow()
{
	bTrainingOpen = false;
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

	auto* SelectedProducer = SelectionComponent->GetNonUnit();
	if (!SelectedProducer || !CanControlActor(SelectedProducer) || bBattlefieldLocked)
		return;
	auto* Queue = SelectedProducer->FindComponentByClass<URTSUnitProductionComponent>();
	if (!Queue)
		return;

	// 向指令组件提交取消请求
	if (!Queue->TryCancelTraining(GetPlayerState<ARTSPlayerState>(), OrderId))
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
	ShowFeedback(FText::Format(NSLOCTEXT("RTS", "Retired", "退役 {0}/{1}（需靠近己方基地出口，非施工中）"),
	                           FText::AsNumber(Retired), FText::AsNumber(Selected.Num())));
}

void ARTSPlayerController::OpenBuildMenu()
{
	bEconomyOpen = false;
	if (ResearchPanel.IsValid())
		return;
	if (bBattlefieldLocked || IsFoundationWindowOpen())
		return;
	bool active = Placement->IsActive();
	Placement->Open();
	if (!active && !Placement->IsActive())
		ShowFeedback(FText::FromString(TEXT("需要空闲工人")));
}
void ARTSPlayerController::CancelPlacement()
{
	bEconomyOpen = false;
	if (IsResearchOpen())
		ToggleResearch();
	CloseFoundationWindow();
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
	bEconomyOpen = false;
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
	if (auto* Mine = Cast<AExtractor>(SelectionComponent->GetNonUnit()); P && Mine && CanControlActor(Mine))
	{
		P->OnBuildFeedback.Broadcast(
		    FText::FromString(Mine->UpgradeDrive(P) ? TEXT("矿机已升级") : TEXT("需要电驱采掘及20矿石、3金属、2零件")));
		return;
	}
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
	auto* Lab = Cast<ARTSWorkplace>(SelectionComponent->GetNonUnit());
	if (Lab && CanControlActor(Lab))
		Lab->Withdraw();
}

void ARTSPlayerController::BindSessionKeys()
{
	if (!InputComponent)
		return;
	if (SessionKeyBase < 0)
		SessionKeyBase = InputComponent->KeyBindings.Num();
	else
		InputComponent->KeyBindings.SetNum(SessionKeyBase);
	auto* Session = URTSGameInstance::Get(GetWorld());
	auto Remap = [Session](FKey K) { return Session ? Session->Settings()->Key(K) : K; };
	InputComponent->BindKey(Remap(EKeys::K), IE_Pressed, this, &ARTSPlayerController::ToggleResearch);
	InputComponent->BindKey(Remap(EKeys::U), IE_Pressed, this, &ARTSPlayerController::UpgradeSelected);
	InputComponent->BindKey(Remap(EKeys::J), IE_Pressed, this, &ARTSPlayerController::WithdrawResearcher);
	InputComponent->BindKey(Remap(EKeys::Delete), IE_Pressed, this, &ARTSPlayerController::DemolishSelected);
	const FKey Keys[] = {EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six};
	for (int32 i = 0; i < 4; ++i)
	{
		FInputKeyBinding KeyBinding(FInputChord(Remap(Keys[i])), IE_Pressed);
		KeyBinding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this,
		                                                                [this, i]() { Placement->Choose(i + 2); });
		InputComponent->KeyBindings.Add(MoveTemp(KeyBinding));
	}
	InputComponent->BindKey(Remap(EKeys::Two), IE_Pressed, this, &ARTSPlayerController::ChooseHouse);
	InputComponent->BindKey(Remap(EKeys::One), IE_Pressed, this, &ARTSPlayerController::ChooseFarm);
	InputComponent->BindKey(Remap(EKeys::Escape), IE_Pressed, this, &ARTSPlayerController::SessionEscape);
	InputComponent->BindKey(Remap(EKeys::B), IE_Pressed, this, &ARTSPlayerController::OpenBuildMenu);
	InputComponent->BindKey(Remap(EKeys::P), IE_Pressed, this, &ARTSPlayerController::TogglePlanter);
	InputComponent->BindKey(Remap(EKeys::R), IE_Pressed, this, &ARTSPlayerController::RetireSelected);

	InputComponent->BindKey(Remap(EKeys::SpaceBar), IE_Pressed, this, &ARTSPlayerController::SessionPause);
	InputComponent->BindKey(Remap(EKeys::F5), IE_Pressed, this, &ARTSPlayerController::SessionSave);
	InputComponent->BindKey(Remap(EKeys::F9), IE_Pressed, this, &ARTSPlayerController::SessionLoad);
	for (int I = SessionKeyBase; I < InputComponent->KeyBindings.Num(); I++)
		InputComponent->KeyBindings[I].bExecuteWhenPaused = true;
}
void ARTSPlayerController::SessionEscape()
{
	if (bBattlefieldLocked)
		return;
	auto* S = URTSGameInstance::Get(GetWorld());
	if (!S || !S->Running || bEconomyOpen || IsResearchOpen() || IsFoundationWindowOpen() || Placement->IsActive())
		CancelPlacement();
	else
		S->Escape();
}
void ARTSPlayerController::SessionSave()
{
	if (auto* S = URTSGameInstance::Get(GetWorld()); S && S->Running && !bBattlefieldLocked)
		S->SaveNow(TEXT("Quick"));
}
void ARTSPlayerController::SessionLoad()
{
	if (auto* S = URTSGameInstance::Get(GetWorld()); S && S->Running && !bBattlefieldLocked)
		S->QuickLoad();
}
void ARTSPlayerController::SessionPause()
{
	if (auto* S = URTSGameInstance::Get(GetWorld()); S && S->Running && !bBattlefieldLocked)
		S->Rate(S->Tactical ? S->Speed : 0);
}
