#include "RTSTrainingWidget.h"
#include "RTSFoundation.h"
#include "RTSUnitCardWidget.h"

#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Input/Reply.h"

void URTSTrainingWidget::RefreshOptions(const ARTSFoundation* Foundation)
{
	// 清除上一次生成的卡片
	CardList->ClearChildren();

	// 默认显示空列表提示
	EmptyText->SetVisibility(ESlateVisibility::Visible);

	// 检查基地和卡片蓝图类
	if (!IsValid(Foundation) || !UnitCardClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Cards: Missing foundation or UnitCardClass"));

		return;
	}

	// 遍历当前基地所有合法的兵种配置
	for (const URTSUnitDefinition* Def : Foundation->GetTrainableDefinitions())
	{
		// 动态创建一张兵种卡片
		URTSUnitCardWidget* Card = CreateWidget<URTSUnitCardWidget>(GetOwningPlayer(), UnitCardClass);

		// 创建失败时跳过当前卡片
		if (!Card)
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS Cards: CreateWidget failed"));

			continue;
		}

		// 使用兵种数据初始化卡片
		Card->SetDefinition(*Def);

		// 绑定卡片点击事件
		Card->OnCardClicked.BindUObject(this, &URTSTrainingWidget::HandleCardClicked);

		// 将卡片加入自动换行容器
		if (UWrapBoxSlot* SlotData = CardList->AddChildToWrapBox(Card))
		{
			// 可用空间过小时尝试独占一行
			SlotData->SetFillSpanWhenLessThan(160.f);

			// 至少成功创建一张卡片
			EmptyText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void URTSTrainingWidget::HandleCardClicked(ERTSUnitType Type)
{
	// 将训练请求转发给基地管理窗口
	OnTrainRequested.ExecuteIfBound(Type);
}

FReply URTSTrainingWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 消耗训练页面内部的鼠标按下事件
	return FReply::Handled();
}