#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "RTSProductionProgressWidget.generated.h"

class UProgressBar;
class UTextBlock;

UCLASS(Abstract)
class FRONTIER_API URTSProductionProgressWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 显示进行中的任务
	void SetProgress(float Fraction, float Remaining, const FText& Label = FText::GetEmpty());

	// 显示已经完成的任务
	void SetCompleted(const FText& Message);

	// 隐藏进度控件
	void HideProgress();

private:
	// 进度条
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> TrainingBar;

	// 进度文字
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ProgressText;
};