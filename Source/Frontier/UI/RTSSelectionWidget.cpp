#include "RTSSelectionWidget.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSBuilderComponent.h"
#include "RTSPanelProgress.h"

#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Input/Reply.h"
#include "Engine/World.h"

void URTSSelectionWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 保存基地原始标题
	FoundationTitle = FoundationNameText->GetText();

	// 保存基地原始面板尺寸
	if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(SelectionPanel->Slot))
	{
		FoundationPanelSize = CanvasSlot->GetSize();
	}

	// 设置管理按钮文字
	ManageLabel->SetText(NSLOCTEXT("RTS", "ManageFoundation", "管理基地"));

	// 绑定管理按钮
	ManageButton->OnClicked.AddUniqueDynamic(this, &URTSSelectionWidget::HandleManageClicked);
}

void URTSSelectionWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);

	// 没有正在显示的进度条
	if (!ProgressView->IsVisible())
	{
		return;
	}

	// 更新刷新倒计时
	UntilProgressRefresh -= GetWorld()->GetDeltaSeconds();

	// 尚未到达刷新时间
	if (UntilProgressRefresh > 0.f)
	{
		return;
	}

	// 重置刷新间隔
	UntilProgressRefresh = RTSPanelProgress::RefreshInterval;

	// 当前观察的是建造组件
	if (ObservedBuilder.IsValid())
	{
		RefreshBuildProgress();
	}
	else
	{
		// 更新基地训练进度
		RTSPanelProgress::ShowTraining(*ProgressView, ObservedFoundation.Get());
	}
}

void URTSSelectionWidget::HandleManageClicked()
{
	// 通知玩家控制器
	OnManageRequested.ExecuteIfBound();
}

void URTSSelectionWidget::ObserveBuilder(URTSBuilderComponent* Builder)
{
	// 解除之前观察的建造组件
	if (auto* Previous = ObservedBuilder.Get())
	{
		Previous->OnBuildOrderChanged.RemoveAll(this);
	}

	// 清除基地观察目标
	ObservedFoundation.Reset();

	// 保存新的建造组件
	ObservedBuilder = Builder;

	// 当前没有需要观察的工人
	if (!Builder)
	{
		ProgressView->HideProgress();

		return;
	}

	// 监听建造任务变化
	Builder->OnBuildOrderChanged.AddUObject(this, &URTSSelectionWidget::RefreshBuildSummary);

	// 设置工人标题
	FoundationNameText->SetText(NSLOCTEXT("RTS", "BuilderTitle", "工人"));

	// 隐藏基地管理按钮
	ManageButton->SetVisibility(ESlateVisibility::Collapsed);

	// 立即刷新工人状态
	RefreshBuildSummary();
}

void URTSSelectionWidget::RefreshSummary(const ARTSFoundation* Foundation)
{
	// 恢复基地原始标题
	FoundationNameText->SetText(FoundationTitle);

	// 恢复基地原始面板尺寸
	if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(SelectionPanel->Slot))
	{
		CanvasSlot->SetSize(FoundationPanelSize);
	}

	// 恢复管理基地按钮
	ManageButton->SetVisibility(ESlateVisibility::Visible);

	// 保存当前观察的基地
	ObservedFoundation = Foundation;

	// 重置刷新时间
	UntilProgressRefresh = RTSPanelProgress::RefreshInterval;

	// 立即刷新训练进度
	RTSPanelProgress::ShowTraining(*ProgressView, Foundation);

	// 获取当前训练的兵种
	const URTSUnitDefinition* Def = Foundation->GetFrontDefinition();

	// 当前没有训练任务
	if (!IsValid(Def))
	{
		StatusText->SetText(NSLOCTEXT("RTS", "Idle", "空闲 · 暂无训练"));

		return;
	}

	// 判断是否正在等待出生点
	const bool bWaiting = Foundation->GetProductionState() == ERTSProductionState::WaitingForSpace;

	// 更新生产状态与队列容量
	StatusText->SetText(FText::Format(bWaiting ? NSLOCTEXT("RTS", "WaitForSpace", "{0} 等待空位 · 队列 {1}/{2}")
	                                           : NSLOCTEXT("RTS", "TrainingNow", "正在训练 {0} · 队列 {1}/{2}"),
	                                  Def->DisplayName, FText::AsNumber(Foundation->GetTrainingCount()),
	                                  FText::AsNumber(Foundation->GetQueueCapacity())));
}

FReply URTSSelectionWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return FReply::Handled();
}

bool URTSSelectionWidget::RefreshBuildProgress()
{
	// 获取当前观察的建造组件
	const auto* Builder = ObservedBuilder.Get();

	// 当前施工比例
	float Fraction = 0.f;

	// 当前剩余时间
	float Remaining = 0.f;

	// 建造组件失效或者当前没有施工任务
	if (!Builder || !Builder->TryGetBuildProgress(Fraction, Remaining))
	{
		ProgressView->HideProgress();

		return false;
	}

	// 显示施工进度
	ProgressView->SetProgress(Fraction, Remaining, NSLOCTEXT("RTS", "ConstructionLabel", "施工"));

	return true;
}

void URTSSelectionWidget::RefreshBuildSummary()
{
	// 获取当前观察的建造组件
	const auto* Builder = ObservedBuilder.Get();

	// 重置刷新时间
	UntilProgressRefresh = RTSPanelProgress::RefreshInterval;

	// 根据真实施工数据判断当前状态
	const bool bBuilding = RefreshBuildProgress();

	// 根据施工状态调整面板高度
	if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(SelectionPanel->Slot))
	{
		CanvasSlot->SetSize(FVector2D(FoundationPanelSize.X, bBuilding ? 180.f : 120.f));
	}

	// 当前没有建造任务
	if (!Builder || !Builder->HasBuildOrder())
	{
		StatusText->SetText(NSLOCTEXT("RTS", "BuilderHint", "B 建造 · 右键矿点或工地"));

		return;
	}

	// 根据施工状态设置文字
	StatusText->SetText(bBuilding ? NSLOCTEXT("RTS", "BuildingExtractor", "正在建造设施")
	                              : NSLOCTEXT("RTS", "ApproachingNode", "正在前往工地"));
}
