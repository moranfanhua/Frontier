#include "RTSMatchUI.h"
#include "RTSRelic.h"
#include "RTSGameMode.h"
#include "Engine/World.h"
#include "Styling/CoreStyle.h"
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
							SNew(SProgressBar).BorderPadding(FVector2D::ZeroVector)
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
} // namespace RTSMatchUI
#undef LOCTEXT_NAMESPACE
