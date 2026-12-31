#include "RTSTrainingWidget.h"
#include "Buildings/RTSFoundation.h"
#include "RTSUnitCardWidget.h"

#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Input/Reply.h"
#include "Components/Button.h"

void URTSTrainingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 绑定开始训练按钮
	ConfirmTrainButton->OnClicked.AddUniqueDynamic(this, &URTSTrainingWidget::HandleConfirmTrain);

	// 初始化时没有选择任何兵种
	ShowDetails(nullptr);
}

void URTSTrainingWidget::RefreshOptions(const ARTSFoundation* Foundation)
{
	// 清除上一次生成的卡片
	CardList->ClearChildren();

	// 保存当前基地
	CurrentFoundation = Foundation;

	// 每次打开管理窗口时清空兵种选择
	ShowDetails(nullptr);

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
	// 获取当前基地
	const ARTSFoundation* Foundation = CurrentFoundation.Get();

	// 查询对应兵种并显示详情
	ShowDetails(Foundation ? Foundation->FindTrainableUnit(Type) : nullptr);
}

void URTSTrainingWidget::ShowDetails(const URTSUnitDefinition* Def)
{
	// 先清空旧的选择
	SelectedType.Reset();

	// 检查兵种数据是否合法
	if (IsValid(Def))
	{
		// 保存选中的兵种
		SelectedType = Def->UnitType;

		// 更新兵种名称
		DetailNameText->SetText(Def->DisplayName);

		// 更新兵种职责说明
		DetailRoleText->SetText(Def->RoleDescription.IsEmpty() ? NSLOCTEXT("RTS", "NoUnitRole", "暂无职责说明")
		                                                       : Def->RoleDescription);

		// 更新生产信息
		DetailStatsText->SetText(FText::Format(NSLOCTEXT("RTS", "UnitDetails", "资源 {0}   人口 {1}   训练 {2} 秒"),
		                                       FText::AsNumber(Def->TrainingCost), FText::AsNumber(Def->PopulationCost),
		                                       FText::AsNumber(Def->TrainingTime)));
	}
	else
	{
		// 没有选择兵种
		DetailNameText->SetText(NSLOCTEXT("RTS", "PickUnit", "请选择兵种"));

		// 清空详情内容
		DetailRoleText->SetText(FText::GetEmpty());

		DetailStatsText->SetText(FText::GetEmpty());
	}

	// 只有选择兵种后才能点击开始训练
	ConfirmTrainButton->SetIsEnabled(SelectedType.IsSet());

	// 刷新所有卡片的选中高亮
	for (int32 i = 0; i < CardList->GetChildrenCount(); ++i)
	{
		if (auto* Card = Cast<URTSUnitCardWidget>(CardList->GetChildAt(i)))
		{
			Card->RefreshHighlight(SelectedType);
		}
	}
}

void URTSTrainingWidget::HandleConfirmTrain()
{
	// 获取当前基地
	const ARTSFoundation* Foundation = CurrentFoundation.Get();

	// 检查基地、当前选择和兵种配置
	if (!Foundation || !SelectedType.IsSet() || !Foundation->FindTrainableUnit(SelectedType.GetValue()))
	{
		// 当前选择已经失效
		ShowDetails(nullptr);

		return;
	}

	// 正式提交训练请求
	OnTrainRequested.ExecuteIfBound(SelectedType.GetValue());
}

FReply URTSTrainingWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 消耗训练页面内部的鼠标按下事件
	return FReply::Handled();
}