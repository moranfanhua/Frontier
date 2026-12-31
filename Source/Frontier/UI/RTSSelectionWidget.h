#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "RTSSelectionWidget.generated.h"

class UButton;
class UBorder;
class UTextBlock;
class ARTSFoundation;
class URTSBuilderComponent;
class URTSProductionProgressWidget;

UCLASS(Abstract)
class FRONTIER_API URTSSelectionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 玩家请求打开或收起基地管理界面
	FSimpleDelegate OnManageRequested;

	// 刷新基地生产摘要
	void RefreshSummary(const ARTSFoundation* Foundation);

	// 设置当前观察的建造组件
	void ObserveBuilder(URTSBuilderComponent* Builder);

protected:
	virtual void NativeOnInitialized() override;

	// 定期更新当前观察对象的进度
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	// ==================== 进度观察目标 ====================

	// 当前观察的基地
	TWeakObjectPtr<const ARTSFoundation> ObservedFoundation;

	// 距离下次刷新进度的时间
	float UntilProgressRefresh = 0.f;

	// 刷新施工进度，返回当前是否正在施工
	bool RefreshBuildProgress();

	// 当前观察的建造组件
	TWeakObjectPtr<URTSBuilderComponent> ObservedBuilder;

	// 刷新工人建造摘要
	void RefreshBuildSummary();

	// ==================== 快捷面板 ====================

	// 面板标题
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> FoundationNameText;

	// 保存基地原始标题
	FText FoundationTitle;

	// 面板背景
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> SelectionPanel;

	// 保存基地原始面板尺寸
	FVector2D FoundationPanelSize;

	// 训练和施工共用的进度控件
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<URTSProductionProgressWidget> ProgressView;

	// 当前状态文本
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