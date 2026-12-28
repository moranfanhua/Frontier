#include "RTSSelectionWidget.h"
#include "RTSFoundation.h"
#include "RTSBuilderComponent.h"
#include "RTSProductionProgressWidget.h"

#include "Components/Button.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Input/Reply.h"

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

	// 保存新的观察目标
	ObservedBuilder = Builder;

	// 当前没有工人需要观察
	if (!Builder)
	{
		ProgressView->ObserveBuilder(nullptr);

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

	// 更新进度控件的观察目标
	ProgressView->Observe(Foundation);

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

void URTSSelectionWidget::RefreshBuildSummary()
{
	// 获取当前观察的建造组件
	const auto* Builder = ObservedBuilder.Get();

	// 刷新施工进度
	ProgressView->ObserveBuilder(Builder);

	// 检查当前是否正在显示施工进度
	const bool bBuilding = ProgressView->IsVisible();

	// 根据施工状态调整面板高度
	if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(SelectionPanel->Slot))
	{
		CanvasSlot->SetSize(FVector2D(FoundationPanelSize.X, bBuilding ? 180.f : 120.f));
	}

	// 当前没有建造任务
	if (!Builder || !Builder->HasBuildOrder())
	{
		StatusText->SetText(NSLOCTEXT("RTS", "BuilderHint", "右键矿点建造采集设施"));

		return;
	}

	// 根据施工状态设置文字
	StatusText->SetText(bBuilding ? NSLOCTEXT("RTS", "BuildingExtractor", "正在建造采集设施")
	                              : NSLOCTEXT("RTS", "ApproachingNode", "正在前往矿点"));
}
