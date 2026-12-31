#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Units/RTSUnitDefinition.h"
#include "RTSTrainingWidget.generated.h"

class ARTSFoundation;
class URTSUnitCardWidget;
class UWrapBox;
class UTextBlock;
class UButton;

// 训练请求委托
DECLARE_DELEGATE_OneParam(FRTSTrainRequested, ERTSUnitType);

UCLASS(Abstract)
class FRONTIER_API URTSTrainingWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 通知基地管理窗口提交训练请求
	FRTSTrainRequested OnTrainRequested;

	// 根据当前基地刷新训练选项
	void RefreshOptions(const ARTSFoundation* Foundation);

protected:
	// 控件初始化
	virtual void NativeOnInitialized() override;

	// 处理训练页面内部的鼠标事件
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	// ==================== 卡片配置 ====================

	// 兵种卡片蓝图类
	UPROPERTY(EditDefaultsOnly, Category = "RTS|UI")
	TSubclassOf<URTSUnitCardWidget> UnitCardClass;

	// ==================== 页面控件 ====================

	// 自动换行的兵种卡片容器
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWrapBox> CardList;

	// 没有可训练兵种时显示的提示
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> EmptyText;

	// ==================== 点击回调 ====================

	// 统一处理所有兵种卡片的点击
	void HandleCardClicked(ERTSUnitType Type);

	// ==================== 当前选择状态 ====================

	// 当前训练页面对应的基地
	TWeakObjectPtr<const ARTSFoundation> CurrentFoundation;

	// 当前选中的兵种
	TOptional<ERTSUnitType> SelectedType;

	// ==================== 兵种详情 ====================

	// 当前选中的兵种名称
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailNameText;

	// 兵种职责说明
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailRoleText;

	// 资源、人口及训练时间
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailStatsText;

	// 开始训练按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ConfirmTrainButton;

	// ==================== 详情逻辑 ====================

	// 显示兵种详情，传入空指针时清空选择
	void ShowDetails(const URTSUnitDefinition* Def);

	// 确认训练
	UFUNCTION()
	void HandleConfirmTrain();
};