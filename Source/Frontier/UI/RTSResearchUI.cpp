#include "RTSResearchUI.h"
#include "Player/RTSPlayerController.h"
#include "Buildings/RTSIncomeComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSConstructionSite.h"
#include "Match/RTSResearchComponent.h"
#include "Match/RTSPlayerState.h"
#include "EngineUtils.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Brushes/SlateColorBrush.h"

namespace RTSResearchUI
{
using Id = ERTSTech;
using Research = TWeakObjectPtr<URTSResearchComponent>;
static const FLinearColor Ink(.008f, .017f, .037f, .99f), Slate(.028f, .06f, .096f), Mint(.12f, .88f, .73f),
    Muted(.55f, .69f, .79f), Amber(1, .65f, .2f);
static const FSlateBrush* White()
{
	return FCoreStyle::Get().GetBrush("WhiteBrush");
}
static FSlateFontInfo Font(int32 N, bool Bold = false)
{
	return FCoreStyle::GetDefaultFontStyle(Bold ? "Bold" : "Regular", N);
}
static FText Txt(const FString& S)
{
	return FText::FromString(S);
}
static FText Summary(Research R)
{
	if (!R.IsValid())
		return FText::GetEmpty();
	auto Current = R->Current();
	FString Name = Current == Id::None ? TEXT("待选项目")
	                                   : FString::Printf(TEXT("%s %.0f%%"), *R->Row(Current).Title,
	                                                     100 * R->Points(Current) / R->Row(Current).Cost);
	return Txt(FString::Printf(TEXT("科技 [K]    %.2f /秒    %s"), R->Rate(), *Name));
}
struct FSupply
{
	double Base = 0, Mines = 0, Farms = 0;
	int32 People = 0;
	double Next = 0;
	void Sample(ARTSPlayerState* P)
	{
		auto* World = P->GetWorld();
		if (!World || World->GetTimeSeconds() < Next)
			return;
		Next = World->GetTimeSeconds() + .5;
		Base = Mines = Farms = 0;
		People = P->GetTotalPopulation();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			auto* Income = It->FindComponentByClass<URTSIncomeComponent>();
			if (!Income || Income->PerMinute() <= 0 || URTSResearchComponent::For(*It) != P->GetResearch())
				continue;
			if (Income->Kind() == ERTSIncomeType::Food)
				Farms += Income->PerMinute();
			else if (It->IsA<ARTSFoundation>())
				Base += Income->PerMinute();
			else
				Mines += Income->PerMinute();
		}
	}
};
TSharedRef<SWidget> Bar(ARTSPlayerController* Controller)
{
	TWeakObjectPtr<ARTSPlayerController> PC(Controller);
	TWeakObjectPtr<ARTSPlayerState> P(Controller->GetPlayerState<ARTSPlayerState>());
	auto Data = MakeShared<FSupply>();
	auto Rate = [P, Data]()
	{
		if (!P.IsValid())
			return FText::GetEmpty();
		Data->Sample(P.Get());
		return Txt(FString::Printf(TEXT("资源 %+.1f   食物 %+.1f  /分"), Data->Base + Data->Mines,
		                           Data->Farms - Data->People));
	};
	auto Tip = [P, Data]()
	{
		if (!P.IsValid())
			return FText::GetEmpty();
		Data->Sample(P.Get());
		return Txt(FString::Printf(TEXT("每分钟持续收支\n基地 +%.1f    矿场 +%.1f\n农场 +%.1f    口粮 "
		                                "−%d\n不含出生、建造、升级和训练的一次性支出"),
		                           Data->Base, Data->Mines, Data->Farms, Data->People));
	};
	// clang-format off
 return SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,136,0,0)
 [
  SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Ink).Padding(4)
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0)
   [SNew(STextBlock).Text_Lambda(Rate).ToolTipText_Lambda(Tip).Font(Font(15)).ColorAndOpacity(Muted)]
   +SHorizontalBox::Slot().AutoWidth()
   [SNew(SButton).IsFocusable(false).ButtonColorAndOpacity(Slate).ContentPadding(FMargin(12,4))
    .ToolTipText_Lambda([P](){return P.IsValid()?Txt(FString::Printf(TEXT("在岗 %d 人 · 每人基础 1 点/秒\n多所效率递减 · 点击管理研究"),P->GetResearch()->Staff())):FText::GetEmpty();})
    .OnClicked_Lambda([PC](){if(PC.IsValid())PC->ToggleResearch();return FReply::Handled();})
    [SNew(STextBlock).Text_Lambda([P](){return P.IsValid()?Summary(P->GetResearch()):FText::GetEmpty();}).Font(Font(14,true)).ColorAndOpacity(Mint)]]
  ]
 ];
	// clang-format on
}
static TSharedRef<SWidget> Card(Research R, Id Key, FLinearColor Tint)
{
	const auto& Row = R->Row(Key);
	const Id Parent = Row.Requires;
	const FText Tip = Txt(Parent == Id::None ? TEXT("基础研究") : TEXT("前置 · ") + R->Row(Parent).Title);
	auto Status = [R, Key, Parent]()
	{
		if (!R.IsValid())
			return FText::GetEmpty();
		if (R->Has(Key))
			return Txt(TEXT("已完成"));
		int32 Pos = R->Position(Key);
		if (Pos == 0)
			return Txt(R->Rate() > 0 ? TEXT("研究中") : TEXT("等待人员"));
		if (Pos > 0)
			return Txt(FString::Printf(TEXT("队列 %d"), Pos + 1));
		if (!R->Has(Parent) && R->Position(Parent) < 0)
			return Txt(TEXT("需要 ") + R->Row(Parent).Title);
		return Txt(TEXT("加入队列"));
	};
	auto CanQueue = [R, Parent, Key]()
	{ return R.IsValid() && !R->Has(Key) && (R->Has(Parent) || R->Position(Parent) >= 0); };
	auto Progress = [R, Key]() -> TOptional<float> { return R.IsValid() ? R->Points(Key) / R->Row(Key).Cost : 0.f; };
	auto Action = [R, Key]()
	{
		if (R.IsValid())
		{
			if (R->Position(Key) >= 0)
				R->Remove(Key);
			else
				R->Request(Key);
		}
		return FReply::Handled();
	};
	static const FProgressBarStyle Style = FProgressBarStyle()
	                                           .SetBackgroundImage(FSlateColorBrush(FLinearColor(.01f, .02f, .034f)))
	                                           .SetFillImage(FSlateColorBrush(FLinearColor::White));
	// clang-format off
 return SNew(SBorder).BorderImage(White()).Padding(14,9).ToolTipText(Tip)
 .BorderBackgroundColor_Lambda([R,Key,Tint](){return FSlateColor(R.IsValid()&&R->Current()==Key?Tint*.20f+Ink:Slate);})
 [
  SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight()
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(Txt(Parent==Id::None?Row.Title:TEXT("└  ")+Row.Title)).Font(Font(18,true)).ColorAndOpacity(Tint)]
   +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Muted).Text_Lambda([R,Key](){
    return R.IsValid()?Txt(FString::Printf(TEXT("%.0f / %d"),R->Points(Key),R->Row(Key).Cost)):FText::GetEmpty();})]
  ]
  +SVerticalBox::Slot().AutoHeight().Padding(0,2)[SNew(STextBlock).Text(Txt(Row.Effect)).Font(Font(15)).ColorAndOpacity(FLinearColor::White)]
  +SVerticalBox::Slot().AutoHeight().Padding(0,3)[SNew(SBox).HeightOverride(3)[SNew(SProgressBar).Style(&Style).Percent_Lambda(Progress).FillColorAndOpacity(Tint)]]
  +SVerticalBox::Slot().AutoHeight()
  [
   SNew(SHorizontalBox)
   +SHorizontalBox::Slot().FillWidth(1)
   [SNew(SButton).IsFocusable(false).ButtonColorAndOpacity(Ink).ContentPadding(FMargin(5,2)).HAlign(HAlign_Center).IsEnabled_Lambda(CanQueue)
    .ToolTipText(Txt(TEXT("再次点击可移出队列，并移除依赖此项的排队项目。进度保留。"))).OnClicked_Lambda(Action)
    [SNew(STextBlock).Text_Lambda(Status).Font(Font(14,true)).ColorAndOpacity(Tint)]]
   +SHorizontalBox::Slot().AutoWidth().Padding(5,0,0,0)
   [SNew(SButton).IsFocusable(false).ButtonColorAndOpacity(Ink).ContentPadding(FMargin(12,2))
    .IsEnabled_Lambda([R,Key,Parent](){return R.IsValid()&&!R->Has(Key)&&R->Has(Parent)&&R->Current()!=Key;})
    .OnClicked_Lambda([R,Key](){if(R.IsValid())R->Request(Key,true);return FReply::Handled();})
    [SNew(STextBlock).Text(Txt(TEXT("优先"))).Font(Font(14)).ColorAndOpacity(Muted)]]
  ]
 ];
	// clang-format on
}
TSharedRef<SWidget> Panel(ARTSPlayerController* Controller)
{
	TWeakObjectPtr<ARTSPlayerController> PC(Controller);
	Research R = Controller->GetPlayerState<ARTSPlayerState>()->GetResearch();
	auto Columns = SNew(SHorizontalBox);
	const FLinearColor Colors[] = {Mint, FLinearColor(.27f, .67f, 1), Amber};
	const TCHAR* Names[] = {TEXT("01    农业"), TEXT("02    工业"), TEXT("03    军事")};
	// clang-format off
 for(int32 i=0;i<3;++i){
 auto Column=SNew(SVerticalBox);
 Column->AddSlot().AutoHeight().Padding(0,6)[SNew(STextBlock).Font(Font(18,true)).ColorAndOpacity(Colors[i]).Text(Txt(Names[i]))];
 for(int32 j=0;j<4;++j){
 Column->AddSlot().AutoHeight().Padding(0,j==2?10:3,0,0)[Card(R.Get(),Id(4*i+j),Colors[i])];
 }
 Columns->AddSlot().FillWidth(1).Padding(5,0)[Column];
 }
 return SNew(SBox).Padding(16,184,16,12).Visibility(EVisibility::SelfHitTestInvisible)
 [
 SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
 [
 SNew(SBox).WidthOverride(1140)
 [
 SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Ink).Padding(20,15)
 [
 SNew(SVerticalBox)
 +SVerticalBox::Slot().AutoHeight()
 [
 SNew(SHorizontalBox)
 +SHorizontalBox::Slot().AutoWidth().Padding(5,0,26,0)[SNew(STextBlock).Text(Txt(TEXT("科技研究"))).Font(Font(23,true)).ColorAndOpacity(FLinearColor::White)]
 +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Text_Lambda([R](){return Summary(R);}).Font(Font(15)).ColorAndOpacity(Mint)]
 +SHorizontalBox::Slot().AutoWidth()[SNew(SButton).IsFocusable(false).ButtonColorAndOpacity(Slate).ContentPadding(FMargin(15,5))
 .OnClicked_Lambda([PC](){if(PC.IsValid())PC->ToggleResearch();return FReply::Handled();})
 [SNew(STextBlock).Text(Txt(TEXT("关闭  K"))).Font(Font(15)).ColorAndOpacity(Muted)]]
 ]
 +SVerticalBox::Slot().AutoHeight()[Columns]
 +SVerticalBox::Slot().AutoHeight().Padding(5,12,5,0)[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Muted)
 .Text(Txt(TEXT("平民右键入驻研究所    /    J 撤出一人    /    再点移出队列，进度保留    /    优先项目插至队首    /    对局继续运行")))]
 ]
 ]
 ]
 ];
	// clang-format on
}
} // namespace RTSResearchUI
