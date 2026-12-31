#include "RTSResearchUI.h"
#include "RTSStarfield.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SLeafWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Brushes/SlateRoundedBoxBrush.h"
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
	return Txt(FString::Printf(TEXT("科技    %.2f /秒    %s"), R->Rate(), *Name));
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
    .ToolTipText_Lambda([P](){return P.IsValid()?Txt(FString::Printf(TEXT("在岗 %d 人"),P->GetResearch()->Staff())):FText::GetEmpty();})
    .OnClicked_Lambda([PC](){if(PC.IsValid())PC->ToggleResearch();return FReply::Handled();})
    [SNew(STextBlock).Text_Lambda([P](){return P.IsValid()?Summary(P->GetResearch()):FText::GetEmpty();}).Font(Font(14,true)).ColorAndOpacity(Mint)]]
  ]
 ];
	// clang-format on
}
using Vec = FVector2f;
static const FLinearColor Palette[] = {{.14f, .94f, .57f}, {1.f, .56f, .12f}, {.19f, .7f, 1.f}, {1.f, .28f, .23f}};
static FLinearColor Hue(Id Key)
{
	int32 B = URTSResearchComponent::Branch(Key);
	return B < 0 ? FLinearColor::White : Palette[B];
}
struct FMapState
{
	Research R;
	Id Selected = Id::Origin;
	bool Inspect = false;
	bool ShowQueue = false;
	void Focus(Id Key)
	{
		Selected = Key;
		Inspect = true;
		ShowQueue = false;
	}
	float Zoom = 1;
	Vec Offset = Vec::ZeroVector;
	void Reset()
	{
		Zoom = 1;
		Offset = Vec::ZeroVector;
	}
	void Clamp()
	{
		Offset.X = FMath::Clamp(Offset.X, -960.f * (Zoom - 1), 960.f * (Zoom - 1));
		Offset.Y = FMath::Clamp(Offset.Y, -540.f * (Zoom - 1), 540.f * (Zoom - 1));
	}
};
using State = TSharedPtr<FMapState>;
static Vec Location(Id Key)
{
	if (Key == Id::Origin)
		return Vec::ZeroVector;
	const int B = URTSResearchComponent::Branch(Key);
	// 星团分布有意错开，仅用局部序号决定位置，依赖始终来自数据行。
	static const Vec Stars[4][8] = {
	    {{-160, -120}, {-362, -73}, {-132, -270}, {-554, -125}, {-318, -358}, {-766, -214}, {-529, -328}, {-700, -401}},
	    {{184, -88}, {390, -130}, {110, -231}, {569, -54}, {276, -349}, {756, -188}, {476, -294}, {665, -375}},
	    {{-198, 82}, {-364, 176}, {-113, 239}, {-579, 56}, {-290, 344}, {-764, 178}, {-497, 291}, {-693, 345}},
	    {{144, 129}, {356, 66}, {114, 262}, {582, 129}, {307, 339}, {753, 236}, {494, 387}, {682, 365}}};
	Vec P = Stars[B][(int(Key) - 1) % 8];
	return P;
}
class SResearchMap final : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SResearchMap)
	{
	}
	SLATE_END_ARGS()
	void Construct(const FArguments&, State In)
	{
		Model = In;
		SetClipping(EWidgetClipping::ClipToBounds);
		ForceVolatile(true);
		SetCursor(EMouseCursor::Hand);
	}
#if WITH_DEV_AUTOMATION_TESTS
	bool CheckSelection()
	{
		const auto& G = GetCachedGeometry();
		const auto Pixel = G.LocalToAbsolute(Center(G) + Location(Id::Radar) * Scale(G));
		TSet<FKey> Down;
		FPointerEvent E(0, Pixel, Pixel, Down, EKeys::LeftMouseButton, 1.f, FModifierKeysState());
		OnMouseWheel(G, E);
		OnMouseButtonDown(G, E);
		bool Ok = Model->Selected == Id::Radar && Model->Zoom > 1;
		Model->Reset();
		return Ok;
	}
#endif
	FVector2D ComputeDesiredSize(float) const override
	{
		return {1920, 1080};
	}
	Vec Center(const FGeometry& G) const
	{
		return Vec(G.GetLocalSize()) * .5f - Vec(Model->Inspect ? 182.f : 0.f, 0);
	}
	float Scale(const FGeometry& G) const
	{
		const Vec View = Vec(G.GetLocalSize());
		return FMath::Max(.2f, FMath::Min((View.X - (Model->Inspect ? 364 : 0)) / 1850.f, View.Y / 1080.f));
	}
	Vec Local(const FGeometry& G, const FPointerEvent& E) const
	{
		return (Vec(G.AbsoluteToLocal(E.GetScreenSpacePosition())) - Center(G)) / Scale(G);
	}
	bool Named(Id Key) const
	{
		const auto* R = Model->R.Get();
		return R && (Key == Id::Origin || Key == Hover || Model->Zoom >= 1.32f ||
		             (!Model->Inspect && (R->Ready(Key) || R->Position(Key) >= 0)) ||
		             (Model->Inspect && (Model->Selected == Key || R->Row(Model->Selected).Parents.Contains(Key))));
	}
	Id Hit(Vec P) const
	{
		P = (P - Model->Offset) / Model->Zoom;
		for (int i = 0; i < int(Id::None); i++)
		{
			Vec D = P - Location(Id(i));
			if (D.Size() < 37 || (Named(Id(i)) && FMath::Abs(D.X) < 57 && D.Y > 26 && D.Y < 61))
				return Id(i);
		}
		return Id::None;
	}
	FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton)
			return FReply::Unhandled();
		Last = Local(G, E);
		auto Key = Hit(Last);
		if (Key != Id::None)
		{
			Model->Focus(Key);
			Hover = Id::None;
			return FReply::Handled();
		}
		Start = Last;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& E) override
	{
		if (HasMouseCapture() && (Last - Start).Size() < 5)
		{
			Model->Inspect = false;
			Model->ShowQueue = false;
			Hover = Id::None;
		}
		return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
	}
	FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override
	{
		Vec P = Local(G, E);
		if (HasMouseCapture())
		{
			Model->Offset += P - Last;
			Model->Clamp();
		}
		Last = P;
		Hover = Hit(P);
		return FReply::Handled();
	}
	void OnMouseLeave(const FPointerEvent& E) override
	{
		Hover = Id::None;
		SLeafWidget::OnMouseLeave(E);
	}
	FReply OnMouseWheel(const FGeometry& G, const FPointerEvent& E) override
	{
		Vec P = Local(G, E);
		float Old = Model->Zoom;
		Model->Zoom = FMath::Clamp(Old + E.GetWheelDelta() * .15f, 1.f, 2.2f);
		Model->Offset = P - (P - Model->Offset) * (Model->Zoom / Old);
		Model->Clamp();
		return FReply::Handled();
	}
	int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 L,
	              const FWidgetStyle&, bool) const override
	{
		auto* R = Model->R.Get();
		if (!R)
			return L;
		const Vec Mid = Center(G) + Model->Offset * Scale(G);
		const float Z = Model->Zoom * Scale(G);
		const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		auto Box = [&](int Layer, Vec Center, Vec Size, FLinearColor C, const FSlateBrush* Brush = White())
		{
			FSlateDrawElement::MakeBox(
			    Out, L + Layer, G.ToPaintGeometry(Size * Z, FSlateLayoutTransform(Mid + (Center - Size * .5f) * Z)),
			    Brush, ESlateDrawEffect::None, C);
		};
		auto Label = [&](Vec Center, const FString& S, int Size, FLinearColor Color)
		{
			auto F = Font(FMath::RoundToInt(Size * Z), true);
			Vec D = Vec(Measure->Measure(FStringView(S), F));
			FSlateDrawElement::MakeText(Out, L + 10,
			                            G.ToPaintGeometry(D, FSlateLayoutTransform(Mid + Center * Z - D * .5f)), S, F,
			                            ESlateDrawEffect::None, Color);
		};
		auto Line = [&](int Layer, TArray<Vec> Pts, FLinearColor Color, float Width = 1.f)
		{
			for (auto& P : Pts)
				P = Mid + P * Z;
			FSlateDrawElement::MakeLines(Out, L + Layer, G.ToPaintGeometry(), MoveTemp(Pts), ESlateDrawEffect::None,
			                             Color, true, Width * Z);
		};
		auto Ring = [&](Vec P, float Radius, FLinearColor C, float W, int Layer, float Part = 1.f)
		{
			TArray<Vec> Arc;
			int N = Radius > 60 ? 144 : 48;
			for (int i = 0; i <= N; ++i)
			{
				float A = 2 * PI * i / N * Part;
				Arc.Add(P + Vec(FMath::Sin(A), -FMath::Cos(A)) * Radius);
			}
			Line(Layer, MoveTemp(Arc), C, W);
		};
		static const FSlateRoundedBoxBrush Disc(FLinearColor::White, 22.f);
		const FLinearColor Night(.006f, .016f, .034f);
		const float Time = float(FMath::Fmod(FSlateApplication::Get().GetCurrentTime(), 3600.));
		const Vec View = Vec(G.GetLocalSize());
		const float Cover = FMath::Max(View.X / 1920.f, View.Y / 1080.f) * (1.02f + .12f * (Model->Zoom - 1));
		Vec SkySize = Vec(1920, 1080) * Cover;
		FSlateDrawElement::MakeBox(
		    Out, L,
		    G.ToPaintGeometry(SkySize, FSlateLayoutTransform((View - SkySize) * .5f + Model->Offset * .09f * Scale(G))),
		    &Stars.Sky);
		FRandomStream Sky(917);
		for (int i = 0; i < 163; ++i)
		{
			const Vec P(Sky.FRandRange(-960, 960), Sky.FRandRange(-540, 540));
			const float K = .5f + .5f * FMath::Sin(Time * Sky.FRandRange(.4f, 1.1f) + i);
			Box(0, P, Vec(12.f + 20.f * K), FLinearColor(.6f, .83f, 1.f, .18f + .6f * K), &Stars.Light);
		}
		const TCHAR* Names[] = {TEXT("农   业"), TEXT("工   业"), TEXT("科   研"), TEXT("军   事")};
		const Vec Centers[] = {{-415, -220}, {427, -230}, {-410, 65}, {427, 213}};
		if (!Model->Inspect && Hover == Id::None && Model->Zoom < 1.32f)
			for (int i = 0; i < 4; ++i)
				Label(Centers[i], Names[i], 23, Palette[i].CopyWithNewOpacity(.74f));
		TSet<Id> Path;
		TFunction<void(Id)> Mark = [&](Id Key)
		{
			if (Path.Contains(Key))
				return;
			Path.Add(Key);
			for (Id Parent : R->Row(Key).Parents)
				Mark(Parent);
		};
		if (Model->Inspect)
			Mark(Model->Selected);
		else if (Hover != Id::None)
			Mark(Hover);
		// 跨领域线仅在追踪相关科技时出现，避免横穿整张图的常驻连线。
		for (int i = 1; i < int(Id::None); ++i)
		{
			const Id Key = Id(i);
			for (Id From : R->Row(Key).Parents)
			{
				const bool Cross = From != Id::Origin && R->Branch(Key) != R->Branch(From);
				const bool Lit = Path.Contains(Key);
				if (Cross && !Lit && Hover != Key)
					continue;
				Vec A = Location(From), B = Location(Key), D = (B - A).GetSafeNormal(), Side(-D.Y, D.X);
				auto C = Cross ? FLinearColor(.96f, .73f, .97f) : Hue(Key);
				if (!Lit && Hover != Key)
					C *= R->Has(From) ? .56f : .32f;
				C.A = Lit ? 1.f : .68f;
				if (Cross)
				{
					for (float T = 32; T < (B - A).Size() - 36; T += 15)
						Line(2, {A + D * T, A + D * (T + 8)}, C, 2);
				}
				else
					Line(1, {A + D * (From == Id::Origin ? 28.f : 16.f), B - D * 21.f}, C, Lit ? 2.6f : 1.6f);
				Vec End = B - D * 25;
				if (Lit || Hover == Key)
					Line(2, {End - D * 8 + Side * 5, End, End - D * 8 - Side * 5}, C, 2.3f);
			}
		}
		for (int i = 0; i < int(Id::None); ++i)
		{
			Id Key = Id(i);
			Vec P = Location(Key);
			auto C = Hue(Key);
			bool Focus = (Model->Inspect && Model->Selected == Key) || Hover == Key, Done = R->Has(Key),
			     Open = R->Ready(Key);
			int32 Index = R->Position(Key);
			float Size = Key == Id::Origin ? 33 : 22;
			if (!Done && !Open && !Focus && Index < 0 && !Path.Contains(Key))
			{
				C *= .8f;
				C.A = 1;
			}
			const bool Sun = Key == Id::Origin;
			const bool Bright = Sun || Focus || Open || Done || Path.Contains(Key) || Index >= 0;
			const float Pulse = .5f + .5f * FMath::Sin(Time * 2.6f);
			const float Radius = Sun ? 330 : Focus ? 208 : Index == 0 ? 158 + Pulse * 37 : Bright ? 148 : 106;
			const auto Starlight = Sun ? FLinearColor(.78f, .9f, 1.f) : C;
			Box(3, P, Vec(Radius), Starlight.CopyWithNewOpacity(Bright ? 1.f : .7f), &Stars.Light);
			Box(4, P, Vec(Radius * .55f), Starlight, &Stars.Light);
			Box(5, P,
			    Vec(Sun      ? 105.f
			        : Bright ? 49.f
			                 : 23.f),
			    FLinearColor::White.CopyWithNewOpacity(Bright ? 1.f : .72f), &Stars.Light);
			Box(5, P, Vec(Sun ? 14.f : Bright ? 8.f : 4.f), FLinearColor::White, &Disc);
			if (Sun)
			{
				Ring(P, 27, Starlight.CopyWithNewOpacity(.64f), 1, 6);
				Ring(P, 33, Starlight.CopyWithNewOpacity(.35f), 1, 6);
			}
			if (Focus)
				Ring(P, Size + 5, FLinearColor::White, 1.6f, 6);
			if (Index == 0)
				Ring(P, Size + Pulse * 13, C.CopyWithNewOpacity(1 - Pulse), 2.4f, 6);
			if (!Done && R->Points(Key) > 0)
				Ring(P, Size, Mint, 3, 6, R->Points(Key) / R->Row(Key).Cost);
			if ((Index >= 0 || (Done && !Sun)) && (!Model->Inspect || Path.Contains(Key)))
			{
				Vec Pos = P + Vec(21, -21);
				Box(7, Pos, {24, 24}, Index == 0 || Done ? Mint : Amber, &Disc);
				if (Done)
					Line(8, {Pos + Vec(-6, 0), Pos + Vec(-1, 5), Pos + Vec(6, -5)}, Night, 3);
				else
					Label(Pos, FString::FromInt(Index + 1), 13, Night);
			}
			if (!Named(Key) && !Path.Contains(Key))
				continue;
			Vec Caption = P + Vec(0, Size + 19);
			Box(8, Caption, {116, 30}, Night.CopyWithNewOpacity(.6f), &Disc);
			Label(Caption, R->Row(Key).Title, 18, Focus || Done || Open || Index >= 0 ? FLinearColor::White : Muted);
		}
		return L + 11;
	}

private:
	State Model;
	Vec Start = Vec::ZeroVector;
	Vec Last = Vec::ZeroVector;
	Id Hover = Id::None;
	FStarfield Stars;
};
#if WITH_DEV_AUTOMATION_TESTS
bool CheckMapInput(SWidget& Widget)
{
	if (Widget.GetType() == FName(TEXT("SResearchMap")))
		return static_cast<SResearchMap&>(Widget).CheckSelection();
	auto* Children = Widget.GetChildren();
	for (int i = 0; Children && i < Children->Num(); ++i)
		if (CheckMapInput(Children->GetChildAt(i).Get()))
			return true;
	return false;
}
#endif
static TSharedRef<SWidget> Action(TAttribute<FText> Title, FLinearColor Color, TFunction<void()> Run,
                                  TAttribute<bool> Enabled = true)
{
	// clang-format off
 return SNew(SButton).IsFocusable(false).HAlign(HAlign_Center).ContentPadding(FMargin(12,9)).IsEnabled(Enabled)
 .ButtonStyle(FCoreStyle::Get(),"Button").ButtonColorAndOpacity(Color)
 .OnClicked_Lambda([Run](){Run();return FReply::Handled();})
 [SNew(STextBlock).Font(Font(16,true)).ColorAndOpacity(FLinearColor::White).Text(Title)];
	// clang-format on
}
TSharedRef<SWidget> Panel(ARTSPlayerController* Controller)
{
	TWeakObjectPtr<ARTSPlayerController> PC(Controller);
	State M = MakeShared<FMapState>();
	M->R = Controller->GetPlayerState<ARTSPlayerState>()->GetResearch();
	auto R = M->R;
	if (R->Current() != Id::None)
		M->Selected = R->Current();
	auto Queue = SNew(SScrollBox);
	for (int i = 0; i < int(Id::None) - 1; i++)
	{
		auto At = [R, i]() { return R.IsValid() && R->Orders().IsValidIndex(i) ? R->Orders()[i] : Id::None; };
		// clang-format off
 Queue->AddSlot().Padding(0,0,0,5)
 [
  SNew(SButton).IsFocusable(false).ContentPadding(FMargin(10,10))
  .Visibility_Lambda([At](){return At()==Id::None?EVisibility::Collapsed:EVisibility::Visible;})
  .ButtonColorAndOpacity(i?Slate:FLinearColor(.025f,.22f,.24f))
  .OnClicked_Lambda([M,At](){if(At()!=Id::None){M->Focus(At());M->Reset();}return FReply::Handled();})
  [
   SNew(STextBlock).Font(Font(16,true)).ColorAndOpacity_Lambda([At](){return FSlateColor(Hue(At()));})
   .Text_Lambda([i,At,R](){return At()!=Id::None?Txt(FString::Printf(TEXT("%02d    %s"),i+1,*R->Row(At()).Title)):FText::GetEmpty();})
  ]
 ];
		// clang-format on
	}
	auto Header = [R]()
	{
		if (!R.IsValid())
			return FText::GetEmpty();
		auto Key = R->Current();
		if (Key == Id::None)
			return Txt(TEXT("空闲"));
		return Txt(R->Row(Key).Title);
	};
	auto Progress = [R]() -> TOptional<float>
	{ return R.IsValid() && R->Current() != Id::None ? R->Points(R->Current()) / R->Row(R->Current()).Cost : 0.f; };
	auto Forecast = [R]()
	{
		if (!R.IsValid())
			return FText::GetEmpty();
		if (R->Current() == Id::None)
			return FText::GetEmpty();
		if (R->Rate() <= 0)
			return Txt(TEXT("无在岗人员"));
		return Txt(
		    FString::Printf(TEXT("%.1f / %d  ·  剩余 %d 秒"), R->Points(R->Current()), R->Row(R->Current()).Cost,
		                    FMath::CeilToInt((R->Row(R->Current()).Cost - R->Points(R->Current())) / R->Rate())));
	};
	auto Detail = [M, R]()
	{
		if (!R.IsValid())
			return FText::GetEmpty();
		Id Key = M->Selected;
		const auto& Row = R->Row(Key);
		if (Key == Id::Origin)
			return Txt(TEXT("开局已掌握"));
		FString S = R->Has(Key)             ? TEXT("已掌握")
		            : R->Current() == Key   ? TEXT("研究中")
		            : R->Position(Key) >= 0 ? TEXT("已排队")
		            : R->Ready(Key)         ? TEXT("可研究")
		                                    : TEXT("需要前置");
		return Txt(S + FString::Printf(TEXT("    %.0f / %d"), R->Points(Key), Row.Cost));
	};
	auto PathLabel = [M, R]()
	{
		if (!R.IsValid())
			return FText::GetEmpty();
		auto Key = M->Selected;
		if (R->Has(Key))
			return Txt(TEXT("已完成"));
		if (R->Position(Key) >= 0)
			return Txt(TEXT("移出队列"));
		int32 Count = R->Plan(Key).Num();
		return Count == 1 ? Txt(TEXT("加入队列")) : Txt(FString::Printf(TEXT("规划路线  +%d"), Count));
	};
	auto RouteCost = [M, R]()
	{
		if (!R.IsValid() || R->Has(M->Selected))
			return FText::GetEmpty();
		if (R->Position(M->Selected) >= 0)
			return FText::GetEmpty();
		float Total = 0;
		for (auto Node : R->Plan(M->Selected))
			Total += R->Row(Node).Cost - R->Points(Node);
		return Txt(FString::Printf(TEXT("合计    %.0f 点"), Total));
	};
	auto Links = [R, M]()
	{
		if (!R.IsValid())
			return FText::GetEmpty();
		TArray<FString> Names;
		for (int i = 1; i < int(Id::None); ++i)
			if (R->Row(Id(i)).Parents.Contains(M->Selected))
				Names.Add(R->Row(Id(i)).Title);
		return Txt(FString::Join(Names, TEXT("  /  ")));
	};
	auto Parents = SNew(SVerticalBox);
	for (int i = 0; i < 2; ++i)
	{
		auto At = [M, R, i]()
		{
			return R.IsValid() && R->Row(M->Selected).Parents.IsValidIndex(i) ? R->Row(M->Selected).Parents[i]
			                                                                  : Id::None;
		};
		// clang-format off
 Parents->AddSlot().AutoHeight().Padding(0,3)
 [
  SNew(SButton).IsFocusable(false).ButtonColorAndOpacity(Slate).ContentPadding(FMargin(12,8))
  .Visibility_Lambda([At](){return At()==Id::None?EVisibility::Collapsed:EVisibility::Visible;})
  .OnClicked_Lambda([M,At](){if(At()!=Id::None){M->Focus(At());M->Reset();}return FReply::Handled();})
  [SNew(STextBlock).Font(Font(15,true)).ColorAndOpacity_Lambda([At](){return FSlateColor(Hue(At()));})
   .Text_Lambda([At,R](){if(At()==Id::None)return FText::GetEmpty();
    return Txt(R->Row(At()).Title+(R->Has(At())?TEXT("    已完成"):R->Position(At())>=0?TEXT("    排队中"):TEXT("    未完成")));})]
 ];
		// clang-format on
	}
	auto Select = [R, M]()
	{
		if (!R.IsValid())
			return;
		if (R->Position(M->Selected) >= 0)
			R->Remove(M->Selected);
		else
			R->EnqueuePath(M->Selected);
	};
	const FLinearColor Side(.006f, .018f, .032f, .92f);
	// clang-format off
 return SNew(SOverlay)
 +SOverlay::Slot()[SNew(SResearchMap,M)]
 +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(38,28)
 [
 SNew(STextBlock).Text(Txt(TEXT("科技星图"))).Font(Font(24,true)).ColorAndOpacity(FLinearColor::White)
 ]
 +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(24)
 [
 SNew(SHorizontalBox)
 +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Action(Txt(TEXT("复位")),Side,[M](){M->Reset();M->Inspect=false;M->ShowQueue=false;})]
 +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Action(Txt(TEXT("关闭")),Side,[PC](){if(PC.IsValid())PC->ToggleResearch();})]
 ]
 +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(26)
 [
 SNew(SVerticalBox)
 +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0,0,0,6)
 [
 SNew(SBox).WidthOverride(286).MaxDesiredHeight(456).Visibility_Lambda([M](){return M->ShowQueue?EVisibility::Visible:EVisibility::Collapsed;})
 [SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Side).Padding(10)[Queue]]
 ]
 +SVerticalBox::Slot().AutoHeight()
 [
 SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Side).Padding(16,10)
 [
 SNew(SVerticalBox)
 +SVerticalBox::Slot().AutoHeight()
 [
 SNew(SHorizontalBox)
 +SHorizontalBox::Slot().AutoWidth().Padding(4,0,24,0).VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(19,true)).ColorAndOpacity(Mint).Text_Lambda(Header)]
 +SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0).VAlign(VAlign_Center)[SNew(STextBlock).Text_Lambda(Forecast).Font(Font(15)).ColorAndOpacity(Muted)]
 +SHorizontalBox::Slot().AutoWidth().Padding(0,0,20,0).VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Mint).Text_Lambda([R](){return R.IsValid()?Txt(FString::Printf(TEXT("%.2f /秒"),R->Rate())):FText::GetEmpty();})]
 +SHorizontalBox::Slot().AutoWidth()[Action(TAttribute<FText>::CreateLambda([R](){return R.IsValid()?Txt(FString::Printf(TEXT("队列  %d"),R->Orders().Num())):FText::GetEmpty();}),Slate,[M](){M->ShowQueue=!M->ShowQueue;},TAttribute<bool>::CreateLambda([R](){return R.IsValid()&&!R->Orders().IsEmpty();}))]
 ]
 +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[SNew(SBox).HeightOverride(4)[SNew(SProgressBar).Percent_Lambda(Progress).FillColorAndOpacity(Mint)]]
 ]
 ]
 ]
 +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0,90,24,90)
 [
 SNew(SBox).WidthOverride(334).HeightOverride(620).Visibility_Lambda([M](){return M->Inspect?EVisibility::Visible:EVisibility::Collapsed;})
 [
 SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Side).Padding(22)
 [
 SNew(SVerticalBox)
 +SVerticalBox::Slot().AutoHeight().Padding(0,15,0,8)
 [SNew(STextBlock).Font(Font(27,true)).ColorAndOpacity_Lambda([M](){return FSlateColor(Hue(M->Selected));})
 .Text_Lambda([M,R](){return R.IsValid()?Txt(R->Row(M->Selected).Title):FText::GetEmpty();})]
 +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(Font(16)).ColorAndOpacity(Muted).Text_Lambda(Detail)]
 +SVerticalBox::Slot().AutoHeight().Padding(0,25)
 [SNew(STextBlock).Font(Font(18)).AutoWrapText(true).ColorAndOpacity(FLinearColor::White)
 .Text_Lambda([M,R](){return R.IsValid()?Txt(R->Row(M->Selected).Effect):FText::GetEmpty();})]
 +SVerticalBox::Slot().AutoHeight().Padding(0,12,0,8)[SNew(STextBlock).Text(Txt(TEXT("前置科技"))).Font(Font(15,true)).ColorAndOpacity(Muted).Visibility_Lambda([M](){return M->Selected==Id::Origin?EVisibility::Collapsed:EVisibility::Visible;})]
 +SVerticalBox::Slot().AutoHeight()[Parents]
 +SVerticalBox::Slot().AutoHeight().Padding(0,20,0,6)[SNew(STextBlock).Text(Txt(TEXT("后续研究"))).Font(Font(15,true)).ColorAndOpacity(Muted).Visibility_Lambda([Links](){return Links().IsEmpty()?EVisibility::Collapsed:EVisibility::Visible;})]
 +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(FLinearColor::White).AutoWrapText(true).Text_Lambda(Links)]
 +SVerticalBox::Slot().FillHeight(1)[SNew(SBox)]
 +SVerticalBox::Slot().AutoHeight().Padding(0,12)[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Muted).AutoWrapText(true).Text_Lambda(RouteCost)]
 +SVerticalBox::Slot().AutoHeight()[Action(TAttribute<FText>::CreateLambda(PathLabel),FLinearColor(.02f,.38f,.33f),Select,TAttribute<bool>::CreateLambda([R,M](){return R.IsValid()&&!R->Has(M->Selected);}))]
 +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[Action(Txt(TEXT("优先研究")),Slate,[R,M](){if(R.IsValid())R->Request(M->Selected,true);},TAttribute<bool>::CreateLambda([R,M](){return R.IsValid()&&R->Ready(M->Selected)&&R->Current()!=M->Selected;}))]
 ]
 ]
 ];
	// clang-format on
}
} // namespace RTSResearchUI
