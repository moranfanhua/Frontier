#pragma once

#include "Buildings/RTSFoundation.h"
#include "RTSProductionProgressWidget.h"

// 两个父面板共用的进度显示规则
namespace RTSPanelProgress
{
// 界面刷新间隔
inline constexpr float RefreshInterval = 0.1f;

// 更新训练进度
inline void ShowTraining(URTSProductionProgressWidget& View, const ARTSFoundation* Foundation)
{
	// 当前进度比例
	float Fraction = 0.f;

	// 当前剩余时间
	float Remaining = 0.f;

	// 基地失效或者没有训练任务
	if (!IsValid(Foundation) || !Foundation->TryGetFrontProgress(Fraction, Remaining))
	{
		View.HideProgress();

		return;
	}

	// 训练已经完成，正在等待出生空位
	if (Remaining <= 0.f)
	{
		View.SetCompleted(NSLOCTEXT("RTS", "TrainingDone", "训练完成"));

		return;
	}

	// 正常显示训练进度
	View.SetProgress(Fraction, Remaining);
}
} // namespace RTSPanelProgress