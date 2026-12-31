#include "RTSQueueEntryWidget.h"
#include "Buildings/RTSFoundation.h"

#include "Components/TextBlock.h"
#include "Components/Button.h"

void URTSQueueEntryWidget::SetEntry(const FRTSQueueEntry& Entry, int32 Index)
{
	// 保存真实订单编号
	OrderId = Entry.OrderId;

	// 判断是否属于队首
	const bool bFront = Index == 0;

	// 设置订单序号至少显示两位
	FNumberFormattingOptions Format;

	Format.SetMinimumIntegralDigits(2);

	// 更新序号及兵种名称
	OrderNameText->SetText(FText::Format(NSLOCTEXT("RTS", "QueueEntryName", "{0}  {1}"),
	                                     FText::AsNumber(Index + 1, &Format), Entry.UnitName));

	// 队首使用金黄色高亮
	const FLinearColor Color = bFront ? FLinearColor(1.f, 0.72f, 0.18f) : FLinearColor::White;

	OrderNameText->SetColorAndOpacity(FSlateColor(Color));

	// 队首订单
	if (bFront)
	{
		OrderStateText->SetText(Entry.bWaitingForSpace ? NSLOCTEXT("RTS", "EntryBlocked", "等待空位")
		                                               : NSLOCTEXT("RTS", "EntryTraining", "训练中"));
	}
	else
	{
		// 后续排队订单
		OrderStateText->SetText(
		    FText::Format(NSLOCTEXT("RTS", "EntryQueued", "排队中 · 需 {0} 秒"), FText::AsNumber(Entry.Duration)));
	}
}

void URTSQueueEntryWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 绑定取消按钮点击事件
	CancelButton->OnClicked.AddUniqueDynamic(this, &URTSQueueEntryWidget::HandleCancelClicked);
}

void URTSQueueEntryWidget::HandleCancelClicked()
{
	// 检查订单编号是否合法
	if (OrderId.IsValid())
	{
		// 将取消请求发送给基地管理窗口
		OnCancelRequested.ExecuteIfBound(OrderId);
	}
}
