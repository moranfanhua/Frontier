#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTSResourceWidget.generated.h"

class UTextBlock;
class ARTSPlayerState;

UCLASS()
class FRONTIER_API URTSResourceWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 设置当前监听的玩家状态
	void SetObservedPlayerState(ARTSPlayerState* NewPlayerState);

protected:
	// 控件构建完成
	virtual void NativeConstruct() override;

	// 控件销毁
	virtual void NativeDestruct() override;

private:
	// 当前正在监听的玩家状态
	TWeakObjectPtr<ARTSPlayerState> ObservedPlayerState;

	// ==================== UI 控件 ====================

	// 资源文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ResourcesText;

	// 人口文本
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PopulationText;

	// ==================== UI 刷新 ====================

	// 更新资源显示
	void HandleResourcesChanged(int32 NewResources);

	// 更新人口显示
	void HandlePopulationChanged(int32 Current, int32 Reserved, int32 Cap);
};