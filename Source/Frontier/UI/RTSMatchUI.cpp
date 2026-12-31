#include "RTSMatchUI.h"
#include "Match/RTSRelic.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSPlayerState.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Engine/World.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "FrontierMatch"

namespace RTSMatchUI
{
static const FLinearColor Panel(0.012f, 0.026f, 0.047f, 0.95f);
static const FLinearColor Aqua(0.055f, 0.87f, 0.72f);
static const FLinearColor Gold(1.f, 0.66f, 0.16f);
static const FLinearColor Mist(0.68f, 0.79f, 0.87f);
static const FSlateBrush* White()
{
	return FCoreStyle::Get().GetBrush("WhiteBrush");
}

static FText Describe(const ARTSRelic& Relic)
{
	const auto* Mode = Relic.GetWorld()->GetAuthGameMode<ARTSGameMode>();
	if (Mode && Mode->IsBaseUnderAttack())
		return LOCTEXT("Assault", "敌军正向基地进攻 · 请回防");
	switch (Relic.GetCaptureState())
	{
	case ERTSRelicState::Capturing:
		return LOCTEXT("Claim", "占领中 · 保持士兵在圈内");
	case ERTSRelicState::Guarded:
		return LOCTEXT("Enemy", "敌军驻守 · 清除圈内敌军");
	case ERTSRelicState::Contested:
		return LOCTEXT("Contest", "双方争夺 · 进度暂停");
	case ERTSRelicState::Receding:
		return LOCTEXT("Decay", "进度回退 · 派士兵返回");
	case ERTSRelicState::Captured:
		return LOCTEXT("Done", "已占领遗迹");
	default:
		return LOCTEXT("Empty", "派士兵进入遗迹范围");
	}
}

TSharedRef<SWidget> MakeObjective(ARTSRelic* Relic)
{
	static const FProgressBarStyle Meter = FProgressBarStyle()
	                                           .SetBackgroundImage(FSlateColorBrush(FLinearColor(0.06f, 0.11f, 0.15f)))
	                                           .SetFillImage(FSlateColorBrush(FLinearColor::White));
	TWeakObjectPtr<ARTSRelic> Target(Relic);
	auto Accent = [Target]()
	{
		if (!Target.IsValid())
			return FSlateColor(Mist);
		const auto* Mode = Target->GetWorld()->GetAuthGameMode<ARTSGameMode>();
		if (Mode && Mode->IsBaseUnderAttack())
			return FSlateColor(FLinearColor(1.f, 0.2f, 0.12f));
		const auto State = Target->GetCaptureState();
		return FSlateColor(State == ERTSRelicState::Contested || State == ERTSRelicState::Guarded ||
		                           State == ERTSRelicState::Receding
		                       ? Gold
		                       : Aqua);
	};
	// clang-format off
	return SNew(SBox).Visibility(EVisibility::HitTestInvisible)
		.HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(20)
		[
			SNew(SBox).WidthOverride(326)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Panel).Padding(FMargin(18,13))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1)
						[
							SNew(STextBlock).Text(LOCTEXT("Objective","占领遗迹"))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold",16)).ColorAndOpacity(FLinearColor::White)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",14)).ColorAndOpacity_Lambda(Accent)
							.Text_Lambda([Target](){
								if(!Target.IsValid()) return FText::GetEmpty();
								return FText::FromString(FString::Printf(TEXT("%02d / %02d s"),
									FMath::FloorToInt(Target->GetElapsed()), FMath::CeilToInt(Target->GetDuration())));
							})
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0,9,0,8)
					[
						SNew(SBox).HeightOverride(6)
						[
							SNew(SProgressBar).Style(&Meter).BorderPadding(FVector2D::ZeroVector)
							.FillColorAndOpacity_Lambda(Accent)
							.Percent_Lambda([Target](){ return TOptional<float>(Target.IsValid()?Target->GetFraction():0.f); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",12)).ColorAndOpacity(Mist)
						.Text_Lambda([Target](){ return Target.IsValid()?Describe(*Target.Get()):FText::GetEmpty(); })
					]
				]
			]
		];
	// clang-format on
}

TSharedRef<SWidget> MakeResult(ERTSBattleResult Result, const ARTSPlayerState& Player, float Time, FOnClicked Restart,
                               TSharedPtr<SButton>& Button)
{
	const bool bWon = Result == ERTSBattleResult::Victory;
	// 使用独立画刷，避免编辑器主题色与按钮颜色相乘后文字难以辨认。
	static const FButtonStyle Replay = FButtonStyle()
	                                       .SetNormal(FSlateColorBrush(Aqua))
	                                       .SetHovered(FSlateColorBrush(FLinearColor(0.29f, 1.f, 0.87f)))
	                                       .SetPressed(FSlateColorBrush(FLinearColor(0.03f, 0.58f, 0.45f)))
	                                       .SetPressedPadding(FMargin(0, 2, 0, 0));
	const auto Accent = bWon ? Aqua : FLinearColor(1.f, 0.22f, 0.16f);
	const int32 Seconds = FMath::Max(0, FMath::FloorToInt(Time));
	const FText Clock = FText::FromString(FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60));
	auto Stat = [](const FText& Label, const FText& Value)
	{
		// clang-format off
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[ SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Regular",12)).ColorAndOpacity(Mist) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,5,0,0)
			[ SNew(STextBlock).Text(Value).Font(FCoreStyle::GetDefaultFontStyle("Bold",20)).ColorAndOpacity(FLinearColor::White) ];
		// clang-format on
	};
	// 结算数值在进入时取快照，界面无须持有世界中的单位或基地引用。
	// clang-format off
	return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.003f,0.009f,0.02f,0.68f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(20)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			[
				SNew(SBox).WidthOverride(488)
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Panel).Padding(0)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[ SNew(SBox).HeightOverride(4)[ SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Accent) ] ]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,30,0,4)
						[
							SNew(STextBlock).Text(bWon ? LOCTEXT("Win","胜利") : LOCTEXT("Loss","战败"))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold",36)).ColorAndOpacity(Accent)
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(STextBlock).Text(bWon ? LOCTEXT("WinReason","已成功占领遗迹") : LOCTEXT("LossReason","我方基地已被摧毁"))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular",15)).ColorAndOpacity(FLinearColor::White)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(32,28)
						[
							SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.06f,0.10f,0.15f,0.7f)).Padding(15)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot()[ Stat(LOCTEXT("Time","对局用时"),Clock) ]
								+ SHorizontalBox::Slot()[ Stat(LOCTEXT("Units","存活单位"),FText::AsNumber(Player.GetCurrentPopulation())) ]
								+ SHorizontalBox::Slot()[ Stat(LOCTEXT("Resources","剩余资源"),FText::AsNumber(Player.GetResources())) ]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(32,0,32,32)
						[
							SNew(SBox).HeightOverride(50)
							[
								SAssignNew(Button,SButton).HAlign(HAlign_Center).VAlign(VAlign_Center)
								.ButtonStyle(&Replay).OnClicked(Restart)
								[
									SNew(STextBlock).Text(LOCTEXT("Restart","重新开局"))
									.Font(FCoreStyle::GetDefaultFontStyle("Bold",16)).ColorAndOpacity(FLinearColor(0.004f,0.02f,0.025f))
								]
							]
						]
					]
				]
			]
		];
	// clang-format on
}
} // namespace RTSMatchUI
#undef LOCTEXT_NAMESPACE
