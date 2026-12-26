#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTSUnitDefinition.h"
#include "RTSTrainingWidget.generated.h"

class UButton;
class UTextBlock;
class ARTSFoundation;

// 训练请求委托
DECLARE_DELEGATE_OneParam(FRTSTrainRequested, ERTSUnitType);

UCLASS(Abstract)
class FRONTIER_API URTSTrainingWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 玩家点击训练按钮时触发
	FRTSTrainRequested OnTrainRequested;

	// 根据当前基地刷新训练选项
	void RefreshOptions(const ARTSFoundation* Foundation);

protected:
	// 控件初始化
	virtual void NativeOnInitialized() override;

	// 处理面板区域内的鼠标点击
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	// ==================== 训练按钮 ====================

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> WorkerButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ScoutButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SoldierButton;

	// ==================== 按钮文本 ====================

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> WorkerLabel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ScoutLabel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SoldierLabel;

	// ==================== 点击回调 ====================

	UFUNCTION()
	void ClickWorker();

	UFUNCTION()
	void ClickScout();

	UFUNCTION()
	void ClickSoldier();
};