#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTSQueueEntryWidget.generated.h"

class UButton;
class UTextBlock;

struct FRTSQueueEntry;

// 取消生产订单请求委托
DECLARE_DELEGATE_OneParam(FRTSCancelRequested, FGuid);

UCLASS(Abstract)
class FRONTIER_API URTSQueueEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 通知基地管理窗口取消指定订单
	FRTSCancelRequested OnCancelRequested;

	// 使用订单快照初始化当前行
	void SetEntry(const FRTSQueueEntry& Entry, int32 Index);

protected:
	// 控件初始化
	virtual void NativeOnInitialized() override;

private:
	// 当前行对应的真实订单编号
	FGuid OrderId;

	// 订单序号及兵种名称
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> OrderNameText;

	// 订单生产状态
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> OrderStateText;

	// 取消订单按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CancelButton;

	// 处理取消按钮点击事件
	UFUNCTION()
	void HandleCancelClicked();
};