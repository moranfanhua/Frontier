#if WITH_DEV_AUTOMATION_TESTS
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/HUD.h"
#include "HAL/IConsoleManager.h"
#include "UnrealClient.h"
#include "Widgets/SLeafWidget.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSResearchComponent.h"
#include "Match/RTSPopulationGrowthComponent.h"
#include "Match/RTSRelic.h"
#include "Player/RTSPlayerController.h"
#include "Player/RTSSelectionComponent.h"
#include "Units/RTSUnit.h"
#include "Combat/RTSHealthComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/ResourceNode.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Buildings/RTSIncomeComponent.h"

namespace HUDPreview
{
using V = FVector2f;
using C = FLinearColor;
const C Ink(.005f, .012f, .023f, .95f), Tile(.021f, .043f, .065f), Edge(.11f, .19f, .25f), White(.87f, .95f, 1),
    Grey(.45f, .6f, .7f), Mint(.1f, .87f, .68f), Gold(1, .63f, .14f), Blue(.19f, .65f, 1), Violet(.69f, .46f, 1),
    Red(1, .29f, .18f);
class SPreview final : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPreview)
	{
	}
	SLATE_END_ARGS()
	void Construct(const FArguments&)
	{
		SetVisibility(EVisibility::Visible);
		ForceVolatile(true);
	}
	TArray<FString> Values;
	TArray<int> Notices;
	int Counts[3] = {};
	int Hover = -1, Menu = -1;
	TWeakObjectPtr<ACameraActor> Cam;
	FVector Targets[4] = {};
	bool Auto = false;
	static constexpr float SlotWidth = 152.f;
	static constexpr int FoodTip = 30, PopulationTip = 31;
	FString FoodLimit, PopulationLimit;
	int Hit(V p, float h) const
	{
		if (p.Y >= 0 && p.Y < 58 && p.X >= SlotWidth && p.X < 3 * SlotWidth)
			return p.X < 2 * SlotWidth ? FoodTip : PopulationTip;
		for (int i = 0; i < Notices.Num(); ++i)
			if ((p - V(49 + i * 62, 101)).Size() < 26)
				return Notices[i];
		for (int i = 0; i < 4; ++i)
			if (FMath::Abs(p.X - 1868) < 28 && FMath::Abs(p.Y - (h * .44f - 96 + i * 64)) < 28)
				return 10 + i;
		for (int i = 0; i < 3; ++i)
			if (FMath::Abs(p.X - (84 + i * 128)) < 60 && FMath::Abs(p.Y - (h - 53)) < 29)
				return 20 + i;
		return -1;
	}
	int Pick(const FGeometry& g, const FPointerEvent& e) const
	{
		float z = g.GetLocalSize().X / 1920.f;
		return Hit(V(g.AbsoluteToLocal(e.GetScreenSpacePosition())) / z, g.GetLocalSize().Y / z);
	}
	virtual FReply OnMouseMove(const FGeometry& g, const FPointerEvent& e) override
	{
		if (!Auto)
			Hover = Pick(g, e);
		return FReply::Handled();
	}
	virtual void OnMouseLeave(const FPointerEvent& e) override
	{
		SLeafWidget::OnMouseLeave(e);
		if (!Auto)
			Hover = -1;
	}
	void Choose(int id, bool dismiss)
	{
		if (id == 0 || id == 1)
		{
			if (dismiss)
			{
				Notices.Remove(id);
				Hover = -1;
				return;
			}
			id = id == 0 ? 20 : 22;
		}
		if (id >= 10 && id < 14 && Cam.IsValid())
			Cam->SetActorLocation(Targets[id - 10] - Cam->GetActorForwardVector() * 2170);
		Menu = Menu == id || id < 20 || id > 22 ? -1 : id;
	}
	virtual FReply OnMouseButtonDown(const FGeometry& g, const FPointerEvent& e) override
	{
		Choose(Pick(g, e), e.GetEffectingButton() == EKeys::RightMouseButton);
		return FReply::Handled();
	}
	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D::ZeroVector;
	}
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
	                      int32 L, const FWidgetStyle&, bool) const override
	{
		const float Z = G.GetLocalSize().X / 1920.f, H = G.GetLocalSize().Y / Z;
		auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		auto Box = [&](float x, float y, float w, float h, C c, int layer = 1)
		{
			FSlateDrawElement::MakeBox(Out, L + layer,
			                           G.ToPaintGeometry(V(w, h) * Z, FSlateLayoutTransform(V(x, y) * Z)),
			                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, c);
		};
		auto Panel = [&](float x, float y, float w, float h)
		{
			Box(x, y + 4, w, h, C(0, 0, 0, .22f), 0);
			Box(x, y, w, h, Ink);
			Box(x, y, w, 1, Edge, 2);
		};
		auto Font = [Z](int n, bool bold)
		{ return FCoreStyle::GetDefaultFontStyle(bold ? "Bold" : "Regular", FMath::RoundToInt(n * Z)); };
		auto Label = [&](float x, float y, const FString& s, int n, C c, bool bold = true)
		{
			auto f = Font(n, bold);
			V d(Measure->Measure(FStringView(s), f));
			FSlateDrawElement::MakeText(Out, L + 6,
			                            G.ToPaintGeometry(d, FSlateLayoutTransform(V(x, y) * Z - V(0, d.Y * .5f))), s,
			                            f, ESlateDrawEffect::None, c);
			return x + d.X / Z;
		};
		auto Line = [&](TArray<V> p, C c, float w = 2)
		{
			for (auto& a : p)
				a *= Z;
			FSlateDrawElement::MakeLines(Out, L + 5, G.ToPaintGeometry(), MoveTemp(p), ESlateDrawEffect::None, c, true,
			                             w * Z);
		};
		auto Icon = [&](int id, float x, float y, C c, float k = 1.f)
		{
			auto Path = [&](TArray<V> p)
			{
				for (auto& a : p)
					a = V(x, y) + a * k;
				Line(MoveTemp(p), c, 2.2 * k);
			};
			switch (id)
			{
			case 0:
				Path({{0, -12}, {11, -6}, {11, 6}, {0, 12}, {-11, 6}, {-11, -6}, {0, -12}});
				Path({{-11, -6}, {0, 0}, {11, -6}});
				Path({{0, 0}, {0, 12}});
				break;
			case 1:
				Path({{-8, 7}, {-10, 0}, {-8, -5}, {-3, -9}, {11, -11}, {9, 2}, {6, 7}, {1, 9}, {-8, 7}});
				Path({{-12, 12}, {5, -5}});
				break;
			case 2:
				Path({{-10, 10}, {-10, 6}, {-7, 3}, {-1, 2}, {5, 3}, {8, 6}, {8, 10}, {-10, 10}});
				Path({{-5, -8}, {-3, -11}, {1, -11}, {3, -8}, {3, -5}, {1, -2}, {-3, -2}, {-5, -5}, {-5, -8}});
				break;
			case 3:
				Path({{-6, -11}, {6, -11}});
				Path({{-3, -11}, {-3, -3}, {-10, 8}, {-9, 10}, {9, 10}, {10, 8}, {3, -3}, {3, -11}});
				Path({{-6, 3}, {6, 3}});
				break;
			case 4:
				Path({{0, -13}, {10, 0}, {0, 13}, {-10, 0}, {0, -13}});
				Path({{0, -5}, {0, 5}});
				break;
			case 5:
				Path({{-10, 0}, {-9, -5}, {-4, -9}, {4, -9}, {9, -5}, {10, 0}});
				Path({{-13, 1}, {13, 1}});
				Path({{-8, 4}, {-5, 9}, {5, 9}, {8, 4}});
				Path({{0, -12}, {0, -4}});
				break;
			case 7:
				Path({{-11, 8}, {1, -4}, {5, 0}, {-7, 12}, {-11, 8}});
				Path({{-3, -8}, {3, -11}, {8, -6}, {12, -2}, {8, 2}, {-3, -8}});
				break;
			case 10:
				Path({{-12, 0}, {0, -11}, {12, 0}});
				Path({{-9, -2}, {-9, 10}, {9, 10}, {9, -2}});
				Path({{-3, 10}, {-3, 2}, {3, 2}, {3, 10}});
				break;
			case 11:
				Path({{0, -12}, {10, -8}, {9, 3}, {5, 8}, {0, 11}, {-5, 8}, {-9, 3}, {-10, -8}, {0, -12}});
				Path({{-5, 0}, {5, 0}});
				Path({{0, -5}, {0, 5}});
				break;
			}
		};
		auto Stat = [&](int i, float left, float y)
		{
			const C colors[] = {Gold, Mint, Blue, Violet};
			constexpr float IconRadius = 12.f, TextOffset = 23.f, Gap = 10.f;
			const float MainWidth = Measure->Measure(FStringView(Values[i]), Font(16, true)).X / Z;
			const float DeltaWidth =
			    i < 2 ? Gap + Measure->Measure(FStringView(Values[7 + i]), Font(12, false)).X / Z : 0.f;
			const float GroupWidth = IconRadius + TextOffset + MainWidth + DeltaWidth;
			const float x = left + (SlotWidth - GroupWidth) * .5f + IconRadius;
			Icon(i, x, y, colors[i]);
			const float End = Label(x + TextOffset, y, Values[i], 16, White);
			if (i < 2)
				Label(End + Gap, y + 1, Values[7 + i], 12, i ? Red : Mint, false);
		};
		auto Relic = [&](float x, float y)
		{
			Icon(4, x, y, Gold);
			Label(x + 24, y, TEXT("遗迹"), 14, White, false);
			Label(x + 78, y, Values[5], 14, Gold);
		};
		auto Unit = [&](float x, float y)
		{
			Box(x, y - 21, 42, 42, Tile, 2);
			Icon(5, x + 21, y, Mint, 1.1f);
			Label(x + 58, y - 7, TEXT("工人"), 16, White);
			Label(x + 137, y - 7, Values[6], 13, Grey);
			Box(x + 58, y + 14, 146, 4, Mint, 3);
		};
		Panel(0, 0, 1920, 58);
		Box(0, 57, 1920, 1, Edge, 2);
		for (int i = 0; i < 4; i++)
		{
			float x = i * SlotWidth;
			Stat(i, x, 29);
			Box(x + SlotWidth, 17, 1, 24, Edge, 2);
		}
		Relic(1730, 29);
		Panel(1660, H - 82, 236, 58);
		Unit(1676, H - 53);
		// 只有悬停时才展开容量、人口与提醒详情。
		static const FSlateRoundedBoxBrush Disc(C::White, 32.f);
		auto Circle = [&](float x, float y, float r, C c, int layer)
		{
			FSlateDrawElement::MakeBox(
			    Out, L + layer, G.ToPaintGeometry(V(2 * r, 2 * r) * Z, FSlateLayoutTransform(V(x - r, y - r) * Z)),
			    &Disc, ESlateDrawEffect::None, c);
		};
		for (int i = 0; i < Notices.Num(); ++i)
		{
			int id = Notices[i];
			float x = 49 + i * 62;
			C col = id ? Violet : Gold;
			Circle(x, 104, 26, C(0, 0, 0, .22f), 0);
			Circle(x, 101, 26, col, 1);
			Circle(x, 101, Hover == id ? 23 : 24, Hover == id ? Tile : Ink, 2);
			Icon(id ? 3 : 1, x, 101, col);
			if (Hover == id)
			{
				Panel(x - 25, 139, 238, 76);
				Label(x - 9, 161, id ? TEXT("研究队列为空") : TEXT("食物赤字"), 14, col);
				Label(x - 9, 191, id ? TEXT("尚未选择科技") : Values[8] + TEXT(" /分"), 13, White, false);
			}
		}
		if (Hover == FoodTip || Hover == PopulationTip)
		{
			const bool food = Hover == FoodTip;
			const float x = food ? SlotWidth : 2 * SlotWidth;
			const C accent = food ? Mint : Blue;
			constexpr float DetailWidth = 184.f;
			Panel(x, 66, DetailWidth, food ? 56 : 218);
			Box(x, 56, SlotWidth, 2, accent, 3);
			Label(x + 16, 94, food ? TEXT("食物") : TEXT("人口"), 14, accent, false);
			Label(x + 83, 94, food ? FoodLimit : PopulationLimit, 14, White);
			if (!food)
			{
				Box(x + 16, 119, DetailWidth - 32, 1, Edge, 2);
				const TCHAR* names[] = {TEXT("平民"), TEXT("工人"), TEXT("侦察兵"), TEXT("士兵")};
				for (int i = 0; i < 4; ++i)
				{
					float y = 141 + i * 40;
					Label(x + 16, y, names[i], 14, Grey, false);
					Label(x + 143, y, i ? FString::FromInt(Counts[i - 1]) : Values[4], 14, White);
				}
			}
		}
		const int nav[] = {10, 5, 0, 4};
		const TCHAR* dest[] = {TEXT("基地"), TEXT("工人"), TEXT("矿点"), TEXT("遗迹")};
		for (int i = 0; i < 4; ++i)
		{
			float y = H * .44f - 96 + i * 64;
			Panel(1840, y - 28, 56, 56);
			Icon(nav[i], 1868, y, Hover == 10 + i ? Mint : White);
			if (Hover == 10 + i)
			{
				Panel(1750, y - 21, 80, 42);
				Label(1771, y, dest[i], 14, White, false);
			}
		}
		const int tabs[] = {7, 11, 3};
		const TCHAR* title[] = {TEXT("建造"), TEXT("训练"), TEXT("科技")};
		for (int i = 0; i < 3; ++i)
		{
			float x = 24 + i * 128;
			bool active = Menu == 20 + i || Hover == 20 + i;
			Panel(x, H - 82, 120, 58);
			if (active)
				Box(x, H - 82, 120, 3, Mint, 3);
			Icon(tabs[i], x + 30, H - 53, active ? Mint : Grey);
			Label(x + 57, H - 53, title[i], 15, White, false);
		}
		if (Menu >= 20)
		{
			const TCHAR* rows[] = {TEXT("种植机"), TEXT("住宅"), TEXT("研究所"), TEXT("温室"), TEXT("粮仓"),
			                       TEXT("防御塔"), TEXT("工人"), TEXT("侦察兵"), TEXT("士兵")};
			if (Menu == 22)
			{
				Panel(24, H - 164, 376, 72);
				Icon(3, 56, H - 128, Violet);
				Label(87, H - 128, TEXT("科技星图"), 15, White);
			}
			else
				for (int i = 0; i < (Menu == 20 ? 6 : 3); ++i)
				{
					float x = 24 + i % 3 * 128, y = H - 144 - i / 3 * 60;
					Panel(x, y, 120, 52);
					Label(x + 16, y + 26, FString::FromInt(i + 1), 12, Grey);
					Label(x + 40, y + 26, rows[i + (Menu == 20 ? 0 : 6)], 14, White, false);
				}
		}
		return L + 6;
	}
};

static void Run(UWorld* W)
{
	if (!W || GIsEditor || W->GetNetMode() != NM_Standalone || W->GetMapName() != TEXT("RTSTestMap") ||
	    !FParse::Param(FCommandLine::Get(), TEXT("FrontierHUDDemo")))
		return;
	auto* PC = W->GetFirstPlayerController<ARTSPlayerController>();
	auto* P = PC ? PC->GetPlayerState<ARTSPlayerState>() : nullptr;
	if (!P || !PC->GetRelic() || !W->GetGameViewport())
		return;
	ARTSUnit* Worker = nullptr;
	auto UI = SNew(SPreview);
	double Nearest = DBL_MAX;
	double Income = 0, Food = -P->GetTotalPopulation();
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		if (auto* Supply = It->FindComponentByClass<URTSIncomeComponent>();
		    Supply && Supply->PerMinute() > 0 && URTSResearchComponent::For(*It) == P->GetResearch())
		{
			if (Supply->Kind() == ERTSIncomeType::Food)
				Food += Supply->PerMinute();
			else
				Income += Supply->PerMinute();
		}
		if (It->ActorHasTag(TEXT("RTSGround")))
		{
			if (auto* M = It->FindComponentByClass<UStaticMeshComponent>())
			{
				if (auto* Mat =
				        LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RTS/Materials/M_UnitState.M_UnitState")))
				{
					M->SetMaterial(0, Mat);
					M->SetVectorParameterValueOnMaterials(TEXT("StateColor"), FVector(.014f, .026f, .039f));
				}
			}
		}
		auto Loc = It->GetActorLocation();
		if (It->IsA<ARTSFoundation>() && PC->CanControlActor(*It))
			UI->Targets[0] = Loc;
		if (It->IsA<AResourceNode>() && Loc.SizeSquared() < Nearest)
		{
			Nearest = Loc.SizeSquared();
			UI->Targets[2] = Loc;
		}
		if (auto* U = Cast<ARTSUnit>(*It); U && PC->CanControlActor(U))
		{
			switch (U->GetUnitType())
			{
			case ERTSUnitType::Worker:
				++UI->Counts[0];
				Worker = U;
				break;
			case ERTSUnitType::Scout:
				++UI->Counts[1];
				break;
			case ERTSUnitType::Soldier:
				++UI->Counts[2];
				break;
			default:
				break;
			}
		}
	}
	if (!Worker)
		return;
	PC->FindComponentByClass<URTSSelectionComponent>()->SelectActor(Worker, false);
	auto* HP = Worker->GetHealthComponent();
	UI->FoodLimit = FString::Printf(TEXT("%.0f / %d"), P->GetGrowth()->GetFood(), P->GetGrowth()->GetFoodCap());
	UI->PopulationLimit = FString::Printf(TEXT("%d / %d"), P->GetTotalPopulation(), P->GetPopulationCap());
	UI->Values = {FString::FromInt(P->GetResources()),
	              FString::Printf(TEXT("%.0f"), P->GetGrowth()->GetFood()),
	              FString::FromInt(P->GetTotalPopulation()),
	              FString::Printf(TEXT("%.1f /s"), P->GetResearch()->Rate()),
	              FString::FromInt(P->GetCivilianPopulation()),
	              FString::Printf(TEXT("%.0f / %.0f s"), PC->GetRelic()->GetElapsed(), PC->GetRelic()->GetDuration()),
	              FString::Printf(TEXT("%d / %d"), HP->GetHealth(), HP->GetMaxHealth()),
	              FString::Printf(TEXT("%+.0f"), Income),
	              FString::Printf(TEXT("%+.0f"), Food)};
	FRotator Rot(-56, -24, 0);
	auto* Cam = W->SpawnActor<ACameraActor>(FVector(-610, -180, 0) - Rot.Vector() * 2170, Rot);
	UI->Cam = Cam;
	UI->Targets[1] = Worker->GetActorLocation();
	UI->Targets[3] = PC->GetRelic()->GetActorLocation();
	if (Food < 0)
		UI->Notices.Add(0);
	if (P->GetResearch()->Current() == ERTSTech::None)
		UI->Notices.Add(1);
	PC->SetViewTarget(Cam);
	PC->GetHUD()->bShowHUD = false;
	PC->bShowMouseCursor = !FParse::Param(FCommandLine::Get(), TEXT("HUDShots"));
	W->GetGameViewport()->RemoveAllViewportWidgets();
	W->GetGameViewport()->AddViewportWidgetContent(UI, 200);
	UI->Auto = FParse::Param(FCommandLine::Get(), TEXT("HUDShots"));
	if (!UI->Auto)
	{
		PC->SetInputMode(FInputModeUIOnly());
		return;
	}
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
	    [UI, Weak = TWeakObjectPtr<ARTSPlayerController>(PC), Frame = 0](float) mutable
	    {
		    if (!Weak.IsValid())
			    return false;
		    Frame++;
		    if (Frame == 80 || Frame == 90 || Frame == 100 || Frame == 110)
		    {
			    if (Frame == 90)
				    UI->Hover = UI->Hit(V(SPreview::SlotWidth * 1.5f, 29), 1080);
			    if (Frame == 100)
				    UI->Hover = UI->Hit(V(SPreview::SlotWidth * 2.5f, 29), 1080);
			    if (Frame == 110)
			    {
				    UI->Hover = UI->Hit(V(49, 101), 1080);
				    UI->Choose(UI->Hover, false);
			    }
			    auto Name = FString::Printf(TEXT("HUD-Centered%d.png"), (Frame - 70) / 10);
			    FScreenshotRequest::RequestScreenshot(
			        FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / Name), true, false);
		    }
		    if (Frame >= 126)
		    {
			    FPlatformMisc::RequestExit(false);
			    return false;
		    }
		    return true;
	    }));
}
static FAutoConsoleCommandWithWorld Demo(TEXT("Frontier.HUDDemo"), TEXT("Standalone HUD layout preview"),
                                         FConsoleCommandWithWorldDelegate::CreateStatic(&Run));
} // namespace HUDPreview
#endif
