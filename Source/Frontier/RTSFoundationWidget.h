#pragma once

#include "CoreMinimal.h"
#include "RTSTrainingWidget.h"
#include "RTSQueueEntryWidget.h"
#include "RTSFoundationWidget.generated.h"

class ARTSFoundation;
class UButton;
class UTextBlock;
class UWidgetSwitcher;
class URTSProductionProgressWidget;
class UVerticalBox;

UCLASS(Abstract)
class FRONTIER_API URTSFoundationWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 请求关闭基地管理窗口
	FSimpleDelegate OnCloseRequested;

	// 向玩家控制器转发训练请求
	FRTSTrainRequested OnTrainRequested;

	// 向玩家控制器转发取消订单请求
	FRTSCancelRequested OnCancelRequested;

	// 打开指定基地的管理界面
	void ShowFoundation(const ARTSFoundation* Foundation);

	// 刷新生产摘要
	void RefreshSummary(const ARTSFoundation* Foundation);

protected:
	// 控件初始化
	virtual void NativeOnInitialized() override;

	// 定期更新训练进度
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

	// 处理管理窗口内部的鼠标事件
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	// ==================== 顶部区域 ====================

	// 关闭窗口按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CloseButton;

	// ==================== 左侧导航栏 ====================

	// 单位训练分页按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> TrainingTabButton;

	// ==================== 中间功能区 ====================

	// 页面切换容器
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidgetSwitcher> PageSwitcher;

	// 已有的训练页面
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<URTSTrainingWidget> TrainingPage;

	// ==================== 右侧生产信息 ====================

	// 当前观察的基地
	TWeakObjectPtr<const ARTSFoundation> ObservedFoundation;

	// 距离下次刷新进度条的时间
	float UntilProgressRefresh = 0.f;

	// 当前生产摘要
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> QueueSummaryText;

	// 当前生产进度控件
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<URTSProductionProgressWidget> ProgressView;

	// ==================== 生产队列列表 ====================

	// 单笔订单控件的蓝图类
	UPROPERTY(EditDefaultsOnly, Category = "RTS|UI")
	TSubclassOf<URTSQueueEntryWidget> QueueEntryClass;

	// 存放所有订单的垂直容器
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> QueueList;

	// 根据基地真实订单重建列表
	void RebuildQueue(const ARTSFoundation* Foundation);

	// ==================== 按钮回调 ====================

	UFUNCTION()
	void HandleClose();

	UFUNCTION()
	void ShowTrainingPage();

	// 转发子页面的训练请求
	void ForwardTrainRequest(ERTSUnitType UnitType);

	// 转发订单行的取消请求
	void ForwardCancelRequest(FGuid OrderId);
};