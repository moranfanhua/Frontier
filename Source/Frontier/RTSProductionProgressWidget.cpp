#include "RTSProductionProgressWidget.h"

#include "RTSFoundation.h"
#include "RTSBuilderComponent.h"

#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"

void URTSProductionProgressWidget::Observe(const ARTSFoundation* Foundation)
{
	// 保存基地观察目标
	ObservedFoundation = Foundation;

	// 清除工人观察目标
	ObservedBuilder.Reset();

	// 立即刷新进度
	RefreshProgress();
}

void URTSProductionProgressWidget::ObserveBuilder(const URTSBuilderComponent* Builder)
{
	// 清除基地观察目标
	ObservedFoundation.Reset();

	// 保存工人观察目标
	ObservedBuilder = Builder;

	// 立即刷新进度
	RefreshProgress();
}

void URTSProductionProgressWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);

	// 施工使用游戏世界时间，训练沿用原有刷新方式
	UntilRefresh -= ObservedBuilder.IsValid() ? GetWorld()->GetDeltaSeconds() : DeltaTime;

	if (UntilRefresh <= 0.f)
	{
		RefreshProgress();
	}
}

void URTSProductionProgressWidget::RefreshProgress()
{
	// 每隔约0.1秒刷新一次
	UntilRefresh = 0.1f;

	// 获取当前观察目标
	const auto* Foundation = ObservedFoundation.Get();

	const auto* Builder = ObservedBuilder.Get();

	// 进度比例
	float Fraction = 0.f;

	// 剩余时间
	float Remaining = 0.f;

	// 根据当前观察目标查询进度
	const bool bVisible = Builder ? Builder->TryGetBuildProgress(Fraction, Remaining)
	                              : Foundation && Foundation->TryGetFrontProgress(Fraction, Remaining);

	// 当前没有有效进度
	if (!bVisible)
	{
		SetVisibility(ESlateVisibility::Collapsed);

		return;
	}

	// 显示进度控件
	SetVisibility(ESlateVisibility::HitTestInvisible);

	// 更新进度条
	TrainingBar->SetPercent(Fraction);

	// 基地训练已经完成，正在等待出生位置
	if (!Builder && Remaining <= 0.f)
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

	// 根据观察目标选择文字格式
	const FText Pattern = Builder ? NSLOCTEXT("RTS", "BuildProgress", "施工 {0}% · {1} 秒")
	                              : NSLOCTEXT("RTS", "FrontProgress", "{0}% · 剩余 {1} 秒");

	// 更新进度文字
	ProgressText->SetText(FText::Format(Pattern, FText::AsNumber(Percent), FText::AsNumber(Tenths / 10.f, &Format)));
}