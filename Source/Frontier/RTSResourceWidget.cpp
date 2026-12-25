#include "RTSResourceWidget.h"
#include "RTSPlayerState.h"

#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"

void URTSResourceWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 获取拥有当前 UI 的玩家状态
	ARTSPlayerState* RTSPlayerState = GetOwningPlayerState<ARTSPlayerState>();

	// 监听玩家数据变化
	SetObservedPlayerState(RTSPlayerState);

	UE_LOG(LogTemp, Display, TEXT("RTS Resource Widget constructed"));
}

void URTSResourceWidget::SetObservedPlayerState(ARTSPlayerState* NewPlayerState)
{
	// 解除旧玩家状态上的委托绑定
	if (ARTSPlayerState* OldPlayerState = ObservedPlayerState.Get())
	{
		OldPlayerState->OnResourcesChanged.RemoveAll(this);

		OldPlayerState->OnPopulationChanged.RemoveAll(this);
	}

	// 清除旧引用
	ObservedPlayerState.Reset();

	// 检查新的玩家状态
	if (!IsValid(NewPlayerState))
	{
		return;
	}

	// 保存新的玩家状态
	ObservedPlayerState = NewPlayerState;

	// 监听资源变化
	NewPlayerState->OnResourcesChanged.AddUObject(this, &URTSResourceWidget::HandleResourcesChanged);

	// 监听人口变化
	NewPlayerState->OnPopulationChanged.AddUObject(this, &URTSResourceWidget::HandlePopulationChanged);

	// 初始化资源显示
	HandleResourcesChanged(NewPlayerState->GetResources());

	// 初始化人口显示
	HandlePopulationChanged(NewPlayerState->GetCurrentPopulation(), NewPlayerState->GetReservedPopulation(),
	                        NewPlayerState->GetPopulationCap());

	UE_LOG(LogTemp, Display, TEXT("RTS Resource Widget bound to %s"), *NewPlayerState->GetName());
}

void URTSResourceWidget::NativeDestruct()
{
	// 解除委托绑定并清除玩家状态引用
	SetObservedPlayerState(nullptr);

	Super::NativeDestruct();
}

void URTSResourceWidget::HandleResourcesChanged(int32 NewResources)
{
	if (!ResourcesText)
	{
		return;
	}

	// 更新资源文本
	ResourcesText->SetText(FText::Format(NSLOCTEXT("RTS", "Resources", "资源 {0}"), FText::AsNumber(NewResources)));
}

void URTSResourceWidget::HandlePopulationChanged(int32 Current, int32 Reserved, int32 Cap)
{
	if (!PopulationText)
	{
		return;
	}

	// 更新人口文本
	PopulationText->SetText(FText::Format(NSLOCTEXT("RTS", "Population", "人口 {0} / {1}（预留 {2}）"),
	                                      FText::AsNumber(Current), FText::AsNumber(Cap), FText::AsNumber(Reserved)));
}