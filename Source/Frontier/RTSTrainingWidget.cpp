#include "RTSTrainingWidget.h"
#include "RTSFoundation.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Input/Reply.h"

void URTSTrainingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 绑定三个训练按钮
	WorkerButton->OnClicked.AddUniqueDynamic(this, &URTSTrainingWidget::ClickWorker);

	ScoutButton->OnClicked.AddUniqueDynamic(this, &URTSTrainingWidget::ClickScout);

	SoldierButton->OnClicked.AddUniqueDynamic(this, &URTSTrainingWidget::ClickSoldier);
}

void URTSTrainingWidget::ClickWorker()
{
	OnTrainRequested.ExecuteIfBound(ERTSUnitType::Worker);
}

void URTSTrainingWidget::ClickScout()
{
	OnTrainRequested.ExecuteIfBound(ERTSUnitType::Scout);
}

void URTSTrainingWidget::ClickSoldier()
{
	OnTrainRequested.ExecuteIfBound(ERTSUnitType::Soldier);
}

void URTSTrainingWidget::RefreshOptions(const ARTSFoundation* Foundation)
{
	// 统一刷新按钮和文本
	auto Fill = [Foundation](UButton* Button, UTextBlock* Label, ERTSUnitType Type)
	{
		// 查询兵种配置
		const URTSUnitDefinition* Def = Foundation->FindTrainableUnit(Type);

		// 根据配置决定按钮能否使用
		Button->SetIsEnabled(Def != nullptr);

		if (!Def)
		{
			Label->SetText(NSLOCTEXT("RTS", "Unavailable", "不可训练"));
			return;
		}

		// 显示兵种名称、训练费用和时间
		Label->SetText(FText::Format(NSLOCTEXT("RTS", "TrainOption", "{0}\n{1} 资源 · {2} 秒"), Def->DisplayName,
		                             FText::AsNumber(Def->TrainingCost), FText::AsNumber(Def->TrainingTime)));
	};

	// 刷新三个训练按钮
	Fill(WorkerButton, WorkerLabel, ERTSUnitType::Worker);

	Fill(ScoutButton, ScoutLabel, ERTSUnitType::Scout);

	Fill(SoldierButton, SoldierLabel, ERTSUnitType::Soldier);
}

FReply URTSTrainingWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 消耗面板区域内未被按钮处理的鼠标按下事件
	return FReply::Handled();
}