#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTSSelectionWidget.generated.h"

class UButton;
class UTextBlock;
class ARTSFoundation;
class URTSProductionProgressWidget;

UCLASS(Abstract)
class FRONTIER_API URTSSelectionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 玩家请求打开或收起管理界面
	FSimpleDelegate OnManageRequested;

	// 刷新基地生产摘要
	void RefreshSummary(const ARTSFoundation* Foundation);

protected:
	virtual void NativeOnInitialized() override;

	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	// 训练进度控件
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<URTSProductionProgressWidget> ProgressView;

	// 当前生产状态文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText;

	// 管理基地按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ManageButton;

	// 管理按钮文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ManageLabel;

	// 点击管理基地
	UFUNCTION()
	void HandleManageClicked();
};