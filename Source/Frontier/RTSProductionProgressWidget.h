#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "RTSProductionProgressWidget.generated.h"

class ARTSFoundation;
class URTSBuilderComponent;
class UProgressBar;
class UTextBlock;

UCLASS(Abstract)
class FRONTIER_API URTSProductionProgressWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 设置当前观察的基地
	void Observe(const ARTSFoundation* Foundation);

	// 设置当前观察的建造组件
	void ObserveBuilder(const URTSBuilderComponent* Builder);

protected:
	// 更新界面显示
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
	// ==================== 进度控件 ====================

	// 训练和施工共用的进度条
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> TrainingBar;

	// 百分比及剩余时间
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ProgressText;

	// ==================== 观察目标 ====================

	// 当前观察的基地
	TWeakObjectPtr<const ARTSFoundation> ObservedFoundation;

	// 当前观察的建造组件
	TWeakObjectPtr<const URTSBuilderComponent> ObservedBuilder;

	// 距离下次刷新界面的时间
	float UntilRefresh = 0.f;

	// 刷新进度
	void RefreshProgress();
};