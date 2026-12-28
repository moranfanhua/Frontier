#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"

#include "RTSResourceWidget.generated.h"

class UTextBlock;
class ARTSPlayerState;

UCLASS()
class FRONTIER_API URTSResourceWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 设置当前监听的玩家状态
	void SetObservedPlayerState(ARTSPlayerState* NewPlayerState);

	// 显示训练操作反馈
	void ShowTrainingFeedback(const FText& Message);

	// 获取当前反馈消息版本号
	uint32 GetFeedbackRevision() const
	{
		return FeedbackRevision;
	}

protected:
	// 控件构建完成
	virtual void NativeConstruct() override;

	// 控件销毁
	virtual void NativeDestruct() override;

private:
	// 当前正在监听的玩家状态
	TWeakObjectPtr<ARTSPlayerState> ObservedPlayerState;

	// ==================== UI 控件 ====================

	// 资源文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ResourcesText;

	// 人口文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PopulationText;

	// ==================== UI 刷新 ====================

	// 更新资源显示
	void HandleResourcesChanged(int32 NewResources);

	// 更新人口显示
	void HandlePopulationChanged(int32 Current, int32 Reserved, int32 Cap);

	// ==================== 训练反馈系统 ====================

	// 训练失败提示文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TrainingFeedbackText;

	// 提示自动隐藏定时器
	FTimerHandle FeedbackTimer;

	// 每次显示新反馈时递增
	uint32 FeedbackRevision = 0;

	// 隐藏训练提示
	void HideTrainingFeedback();
};