#include "RTSFoundationWidget.h"
#include "RTSFoundation.h"
#include "RTSProductionProgressWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Input/Reply.h"

void URTSFoundationWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 绑定关闭按钮
	CloseButton->OnClicked.AddUniqueDynamic(this, &URTSFoundationWidget::HandleClose);

	// 绑定单位训练分页按钮
	TrainingTabButton->OnClicked.AddUniqueDynamic(this, &URTSFoundationWidget::ShowTrainingPage);

	// 监听训练子页面的训练请求
	TrainingPage->OnTrainRequested.BindUObject(this, &URTSFoundationWidget::ForwardTrainRequest);
}

void URTSFoundationWidget::HandleClose()
{
	// 通知玩家控制器关闭管理窗口
	OnCloseRequested.ExecuteIfBound();
}

void URTSFoundationWidget::ShowTrainingPage()
{
	// 切换到单位训练页面
	PageSwitcher->SetActiveWidget(TrainingPage);
}

void URTSFoundationWidget::ForwardTrainRequest(ERTSUnitType UnitType)
{
	// 将请求继续转发给玩家控制器
	OnTrainRequested.ExecuteIfBound(UnitType);
}

void URTSFoundationWidget::ShowFoundation(const ARTSFoundation* Foundation)
{
	if (!IsValid(Foundation))
	{
		return;
	}

	// 默认打开单位训练页
	ShowTrainingPage();

	// 根据基地配置刷新训练按钮
	TrainingPage->RefreshOptions(Foundation);

	// 刷新右侧生产摘要
	RefreshSummary(Foundation);
}

void URTSFoundationWidget::RefreshSummary(const ARTSFoundation* Foundation)
{
	// 更新进度控件的观察目标
	ProgressView->Observe(Foundation);

	if (!IsValid(Foundation))
	{
		return;
	}

	// 获取当前训练兵种
	const URTSUnitDefinition* Def = Foundation->GetFrontDefinition();

	// 当前没有训练订单
	if (!IsValid(Def))
	{
		QueueSummaryText->SetText(NSLOCTEXT("RTS", "QueueIdle", "暂无训练"));

		return;
	}

	// 检查是否正在等待出生点
	const bool bWaiting = Foundation->GetProductionState() == ERTSProductionState::WaitingForSpace;

	// 更新右侧生产摘要
	QueueSummaryText->SetText(FText::Format(bWaiting ? NSLOCTEXT("RTS", "WindowWaiting", "{0} · 等待空位\n队列 {1}/{2}")
	                                                 : NSLOCTEXT("RTS", "WindowTraining", "正在训练 {0}\n队列 {1}/{2}"),
	                                        Def->DisplayName, FText::AsNumber(Foundation->GetTrainingCount()),
	                                        FText::AsNumber(Foundation->GetQueueCapacity())));
}

FReply URTSFoundationWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 消耗管理窗口内部的鼠标按下事件
	return FReply::Handled();
}