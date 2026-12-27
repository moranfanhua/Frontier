#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTSQueueEntryWidget.generated.h"

class UTextBlock;
struct FRTSQueueEntry;

UCLASS(Abstract)
class FRONTIER_API URTSQueueEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 使用订单快照初始化当前行
	void SetEntry(const FRTSQueueEntry& Entry, int32 Index);

private:
	// 当前行对应的真实订单编号
	FGuid OrderId;

	// 订单序号及兵种名称
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> OrderNameText;

	// 订单生产状态
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> OrderStateText;
};