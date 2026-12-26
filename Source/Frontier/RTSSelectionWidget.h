#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTSSelectionWidget.generated.h"

class UButton;
class UTextBlock;
class ARTSFoundation;

UCLASS(Abstract)
class FRONTIER_API URTSSelectionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 玩家请求打开或收起管理界面
	FSimpleDelegate OnManageRequested;

	// 刷新基地生产摘要
	void RefreshSummary(const ARTSFoundation* Foundation);

	// 更新管理按钮的文字
	void SetExpanded(bool bExpanded);

protected:
	virtual void NativeOnInitialized() override;

	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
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