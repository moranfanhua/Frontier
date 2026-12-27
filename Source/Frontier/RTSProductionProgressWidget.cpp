#include "RTSProductionProgressWidget.h"
#include "RTSFoundation.h"

#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

void URTSProductionProgressWidget::Observe(const ARTSFoundation* Foundation)
{
	// 保存当前观察目标
	ObservedFoundation = Foundation;

	// 切换基地或生产状态变化时立即刷新
	RefreshProgress();
}

void URTSProductionProgressWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);

	// 控制界面刷新频率
	UntilRefresh -= DeltaTime;

	if (UntilRefresh <= 0.f)
	{
		RefreshProgress();
	}
}

void URTSProductionProgressWidget::RefreshProgress()
{
	// 每隔约 0.1 秒刷新一次
	UntilRefresh = 0.1f;

	// 获取当前观察的基地
	const ARTSFoundation* Foundation = ObservedFoundation.Get();

	float Fraction = 0.f;
	float Remaining = 0.f;

	// 基地失效或没有生产任务
	if (!Foundation || !Foundation->TryGetFrontProgress(Fraction, Remaining))
	{
		SetVisibility(ESlateVisibility::Collapsed);

		return;
	}

	// 显示进度控件，不拦截鼠标
	SetVisibility(ESlateVisibility::HitTestInvisible);

	// 更新进度条
	TrainingBar->SetPercent(Fraction);

	// 训练时间已经结束
	if (Remaining <= 0.f)
	{
		ProgressText->SetText(NSLOCTEXT("RTS", "DeliveryReady", "100% · 训练完成"));

		return;
	}

	// 计算整数百分比
	const int32 Percent = FMath::Min(99, FMath::FloorToInt(Fraction * 100.f));

	// 剩余时间向上保留一位小数
	const int32 Tenths = FMath::Max(1, FMath::CeilToInt(Remaining * 10.f));

	// 设置小数显示格式
	FNumberFormattingOptions Format;

	Format.SetMinimumFractionalDigits(1);
	Format.SetMaximumFractionalDigits(1);

	// 更新进度文字
	ProgressText->SetText(FText::Format(NSLOCTEXT("RTS", "FrontProgress", "{0}% · 剩余 {1} 秒"),
	                                    FText::AsNumber(Percent), FText::AsNumber(Tenths / 10.f, &Format)));
}