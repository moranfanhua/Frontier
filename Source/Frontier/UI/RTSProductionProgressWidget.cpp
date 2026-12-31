#include "RTSProductionProgressWidget.h"

#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

void URTSProductionProgressWidget::SetProgress(float Fraction, float Remaining, const FText& Label)
{
	// 将进度比例限制在0到1之间
	const float Value = FMath::Clamp(Fraction, 0.f, 1.f);

	// 进行中的任务最多显示99%
	const int32 Percent = FMath::Min(99, FMath::FloorToInt(Value * 100.f));

	// 剩余时间向上保留一位小数
	const int32 Tenths = FMath::Max(1, FMath::CeilToInt(Remaining * 10.f));

	// 设置数字显示格式
	FNumberFormattingOptions Format;

	Format.SetMinimumFractionalDigits(1);
	Format.SetMaximumFractionalDigits(1);

	// 将百分比转换为文本
	const FText PercentText = FText::AsNumber(Percent);

	// 将剩余时间转换为文本
	const FText TimeText = FText::AsNumber(Tenths / 10.f, &Format);

	// 更新进度条
	TrainingBar->SetPercent(Value);

	// 根据是否提供标签选择显示格式
	ProgressText->SetText(
	    Label.IsEmpty()
	        ? FText::Format(NSLOCTEXT("RTS", "FrontProgress", "{0}% · 剩余 {1} 秒"), PercentText, TimeText)
	        : FText::Format(NSLOCTEXT("RTS", "LabeledProgress", "{0} {1}% · {2} 秒"), Label, PercentText, TimeText));

	// 显示进度控件
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void URTSProductionProgressWidget::SetCompleted(const FText& Message)
{
	// 进度条填满
	TrainingBar->SetPercent(1.f);

	// 显示完成文字
	ProgressText->SetText(FText::Format(NSLOCTEXT("RTS", "CompletedProgress", "100% · {0}"), Message));

	// 显示进度控件
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void URTSProductionProgressWidget::HideProgress()
{
	// 隐藏进度控件
	SetVisibility(ESlateVisibility::Collapsed);
}