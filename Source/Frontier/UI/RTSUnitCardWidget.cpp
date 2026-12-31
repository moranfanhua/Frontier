#include "RTSUnitCardWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"

void URTSUnitCardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 绑定卡片点击事件
	CardButton->OnClicked.AddUniqueDynamic(this, &URTSUnitCardWidget::HandleClick);
}

void URTSUnitCardWidget::SetDefinition(const URTSUnitDefinition& Def)
{
	// 保存当前卡片对应的兵种
	CardType = Def.UnitType;

	// 设置兵种名称
	NameText->SetText(Def.DisplayName);

	// 设置训练费用、人口消耗和训练时间
	StatsText->SetText(FText::Format(NSLOCTEXT("RTS", "CardStats", "资源 {0}\n平民 {1}\n训练 {2} 秒"),
	                                 FText::AsNumber(Def.TrainingCost), FText::AsNumber(Def.PopulationCost),
	                                 FText::AsNumber(Def.TrainingTime)));
}

void URTSUnitCardWidget::RefreshHighlight(const TOptional<ERTSUnitType>& SelectedType)
{
	// 判断当前卡片是否被选中
	const bool bChosen = CardType.IsSet() && CardType == SelectedType;

	// 选中时为金黄色，未选中时为白色
	const FLinearColor Color = bChosen ? FLinearColor(1.f, 0.72f, 0.18f) : FLinearColor::White;

	// 更新兵种名称颜色
	NameText->SetColorAndOpacity(FSlateColor(Color));
}

void URTSUnitCardWidget::HandleClick()
{
	// 检查卡片是否已经初始化
	if (CardType.IsSet())
	{
		// 通知训练页面当前点击的兵种
		OnCardClicked.ExecuteIfBound(CardType.GetValue());
	}
}