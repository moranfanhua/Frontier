#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTSUnitDefinition.h"
#include "RTSTrainingWidget.generated.h"

class ARTSFoundation;
class URTSUnitCardWidget;
class UWrapBox;
class UTextBlock;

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
};