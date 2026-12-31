#include "RTSResourceWidget.h"
#include "Match/RTSPlayerState.h"

#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

void URTSResourceWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 临时资源栏固定宽度，给双位数和满员标记留出空间。
	if (PopulationText)
	{
		auto Font = PopulationText->GetFont();
		Font.Size = 16;
		PopulationText->SetFont(Font);
	}

	// 原反馈与中央食物栏重叠，移到科研收支下方。
	if (TrainingFeedbackText)
		TrainingFeedbackText->SetRenderTranslation(FVector2D(0, 115));
	// 初始状态隐藏训练反馈
	HideTrainingFeedback();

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

		OldPlayerState->OnBuildFeedback.RemoveAll(this);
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

	// 监听建造反馈
	NewPlayerState->OnBuildFeedback.AddUObject(this, &URTSResourceWidget::ShowTrainingFeedback);

	// 初始化资源显示
	HandleResourcesChanged(NewPlayerState->GetResources());

	// 初始化人口显示
	HandlePopulationChanged(NewPlayerState->GetCurrentPopulation(), NewPlayerState->GetReservedPopulation(),
	                        NewPlayerState->GetPopulationCap());

	UE_LOG(LogTemp, Display, TEXT("RTS Resource Widget bound to %s"), *NewPlayerState->GetName());
}

void URTSResourceWidget::NativeDestruct()
{
	// 清理训练反馈定时器
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FeedbackTimer);
	}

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
	ResourcesText->SetText(FText::Format(
	    NSLOCTEXT("RTS", "Resources", "资源 {0}"),
	    FText::AsNumber(ObservedPlayerState.IsValid() ? ObservedPlayerState->GetSpendable() : NewResources)));
}

void URTSResourceWidget::HandlePopulationChanged(int32 Current, int32 Reserved, int32 Cap)
{
	if (!PopulationText)
	{
		return;
	}

	// 更新人口文本
	const int32 Free = ObservedPlayerState.IsValid() ? ObservedPlayerState->AvailableCivilians() : 0;
	const int32 Total =
	    ObservedPlayerState.IsValid() ? ObservedPlayerState->GetTotalPopulation() : Current + Reserved + Free;
	PopulationText->SetText(FText::Format(NSLOCTEXT("RTS", "Population10", "平民{0}  人口{1}/{2}{4}  训练{3}"),
	                                      FText::AsNumber(Free), FText::AsNumber(Total), FText::AsNumber(Cap),
	                                      FText::AsNumber(Reserved),
	                                      Total >= Cap ? NSLOCTEXT("RTS", "NoHousing", "满") : FText::GetEmpty()));
}

void URTSResourceWidget::ShowTrainingFeedback(const FText& Message)
{
	UWorld* World = GetWorld();

	// 检查世界和提示控件
	if (!World || !TrainingFeedbackText)
	{
		return;
	}

	// 获取定时器管理器
	auto& Timers = World->GetTimerManager();

	// 清除上一条提示的定时器
	Timers.ClearTimer(FeedbackTimer);

	// 空消息表示清除提示
	if (Message.IsEmpty())
	{
		HideTrainingFeedback();
		return;
	}

	++FeedbackRevision;

	// 更新提示内容
	TrainingFeedbackText->SetText(Message);

	// 显示提示，并允许鼠标穿透
	TrainingFeedbackText->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 两秒后自动隐藏
	Timers.SetTimer(FeedbackTimer, this, &URTSResourceWidget::HideTrainingFeedback, 2.f, false);
}

void URTSResourceWidget::HideTrainingFeedback()
{
	if (TrainingFeedbackText)
	{
		TrainingFeedbackText->SetVisibility(ESlateVisibility::Collapsed);
	}
}
