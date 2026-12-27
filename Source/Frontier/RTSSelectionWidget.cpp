#include "RTSSelectionWidget.h"
#include "RTSFoundation.h"
#include "RTSProductionProgressWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Input/Reply.h"

void URTSSelectionWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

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

void URTSSelectionWidget::RefreshSummary(const ARTSFoundation* Foundation)
{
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
