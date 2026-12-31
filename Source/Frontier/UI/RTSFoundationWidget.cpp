#include "RTSFoundationWidget.h"
#include "Buildings/RTSFoundation.h"
#include "RTSQueueEntryWidget.h"
#include "RTSPanelProgress.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Input/Reply.h"
#include "Components/VerticalBox.h"
#include "Engine/World.h"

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

void URTSFoundationWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);

	// 当前没有需要显示的进度
	if (!ProgressView->IsVisible())
	{
		return;
	}

	// 更新进度刷新倒计时
	UntilProgressRefresh -= GetWorld()->GetDeltaSeconds();

	// 到达刷新时间
	if (UntilProgressRefresh <= 0.f)
	{
		// 重置刷新间隔
		UntilProgressRefresh = RTSPanelProgress::RefreshInterval;

		// 更新训练进度
		RTSPanelProgress::ShowTraining(*ProgressView, ObservedFoundation.Get());
	}
}

void URTSFoundationWidget::RefreshSummary(const ARTSFoundation* Foundation)
{
	// 保存当前观察的基地
	ObservedFoundation = Foundation;

	// 重置刷新时间
	UntilProgressRefresh = RTSPanelProgress::RefreshInterval;

	// 立即刷新训练进度
	RTSPanelProgress::ShowTraining(*ProgressView, Foundation);

	// 根据当前生产队列重建订单列表
	RebuildQueue(Foundation);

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

void URTSFoundationWidget::RebuildQueue(const ARTSFoundation* Foundation)
{
	// 清除旧的订单控件
	QueueList->ClearChildren();

	// 基地失效或当前没有订单
	if (!IsValid(Foundation) || Foundation->GetTrainingCount() == 0)
	{
		return;
	}

	// 检查订单控件蓝图是否配置
	if (!QueueEntryClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Queue UI: QueueEntryClass missing"));

		return;
	}

	// 获取当前生产队列快照
	const TArray<FRTSQueueEntry> Entries = Foundation->GetQueueSnapshot();

	// 按顺序创建订单控件
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		URTSQueueEntryWidget* Row = CreateWidget<URTSQueueEntryWidget>(GetOwningPlayer(), QueueEntryClass);

		// 检查创建结果
		if (!Row)
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS Queue UI: CreateWidget failed"));

			break;
		}

		// 初始化订单内容
		Row->SetEntry(Entries[i], i);

		// 监听当前订单行的取消请求
		Row->OnCancelRequested.BindUObject(this, &URTSFoundationWidget::ForwardCancelRequest);

		// 加入垂直列表
		QueueList->AddChildToVerticalBox(Row);
	}
}

void URTSFoundationWidget::ForwardCancelRequest(FGuid OrderId)
{
	// 将取消请求继续转发给玩家控制器
	OnCancelRequested.ExecuteIfBound(OrderId);
}
