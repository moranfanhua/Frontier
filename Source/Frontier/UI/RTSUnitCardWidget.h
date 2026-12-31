#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Units/RTSUnitDefinition.h"
#include "RTSUnitCardWidget.generated.h"

class UButton;
class UTextBlock;

// 兵种卡片点击事件
DECLARE_DELEGATE_OneParam(FRTSUnitCardClicked, ERTSUnitType);

UCLASS(Abstract)
class FRONTIER_API URTSUnitCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 卡片被点击时通知训练页面
	FRTSUnitCardClicked OnCardClicked;

	// 根据兵种数据初始化卡片
	void SetDefinition(const URTSUnitDefinition& Def);

	// 根据训练页面的选择状态刷新高亮
	void RefreshHighlight(const TOptional<ERTSUnitType>& SelectedType);

protected:
	// 控件初始化
	virtual void NativeOnInitialized() override;

private:
	// ==================== 卡片控件 ====================

	// 整张卡片按钮
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CardButton;

	// 兵种名称
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> NameText;

	// 兵种生产信息
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatsText;

	// ==================== 卡片数据 ====================

	// 当前卡片代表的兵种
	TOptional<ERTSUnitType> CardType;

	// ==================== 点击事件 ====================

	UFUNCTION()
	void HandleClick();
};