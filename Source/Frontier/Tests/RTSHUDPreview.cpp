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
		SetVisibility(EVisibility::HitTestInvisible);
		ForceVolatile(true);
	}
	int Mode = 0;
	TArray<FString> Values;
	struct FDot
	{
		V P;
		C Color;
		float Size;
	};
	TArray<FDot> Dots;
	TArray<V> Footprint;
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
		auto Label = [&](float x, float y, FString s, int n, C c, bool bold = true)
		{
			auto f = FCoreStyle::GetDefaultFontStyle(bold ? "Bold" : "Regular", FMath::RoundToInt(n * Z));
			V d(Measure->Measure(FStringView(s), f));
			FSlateDrawElement::MakeText(Out, L + 6,
			                            G.ToPaintGeometry(d, FSlateLayoutTransform(V(x, y) * Z - V(0, d.Y * .5f))), s,
			                            f, ESlateDrawEffect::None, c);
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
			case 6:
				Path({{-10, -11}, {11, -2}, {2, 1}, {-1, 11}, {-10, -11}});
				break;
			case 7:
				Path({{-11, 8}, {1, -4}, {5, 0}, {-7, 12}, {-11, 8}});
				Path({{-3, -8}, {3, -11}, {8, -6}, {12, -2}, {8, 2}, {-3, -8}});
				break;
			case 8:
				Path({{-8, -8}, {8, -8}, {8, 8}, {-8, 8}, {-8, -8}});
				break;
			case 9:
				Path({{-1, -10}, {-10, -10}, {-10, 10}, {-1, 10}});
				Path({{-4, 0}, {11, 0}});
				Path({{5, -6}, {11, 0}, {5, 6}});
				break;
			}
		};
		auto Stat = [&](int i, float x, float y)
		{
			const C colors[] = {Gold, Mint, Blue, Violet};
			Icon(i, x, y, colors[i]);
			Label(x + 25, y, Values[i], 16, White);
			if (i == 2)
				Label(x + 104, y, Values[4], 13, Grey, false);
		};
		auto Relic = [&](float x, float y)
		{
			Icon(4, x, y, Gold);
			Label(x + 24, y, TEXT("遗迹"), 14, White, false);
			Label(x + 78, y, Values[5], 14, Gold);
		};
		auto Radar = [&](float x, float y, float size)
		{
			Panel(x, y, size, size);
			float r = size - 16;
			Box(x + 8, y + 8, r, r, Tile, 2);
			for (int i = 1; i < 8; i++)
			{
				Box(x + 8 + i * r / 8, y + 8, 1, r, C(.06f, .11f, .15f, .55f), 3);
				Box(x + 8, y + 8 + i * r / 8, r, 1, C(.06f, .11f, .15f, .55f), 3);
			}
			auto Outline = Footprint;
			for (auto& Point : Outline)
				Point = V(x + 8, y + 8) + Point * r;
			Line(MoveTemp(Outline), C(.5f, .8f, 1, .55f), 1.25f);
			for (auto d : Dots)
			{
				V a = V(x + 8, y + 8) + d.P * r;
				if (d.Size == 0)
					Icon(4, a.X, a.Y, Gold, .68f);
				else
					Box(a.X - d.Size / 2, a.Y - d.Size / 2, d.Size, d.Size, d.Color, 4);
			}
			Box(x, y, 25, 2, Mint, 5);
			Box(x + size - 25, y + size - 2, 25, 2, Mint, 5);
		};
		auto Unit = [&](float x, float y)
		{
			Box(x, y - 26, 52, 52, Tile, 2);
			Icon(5, x + 26, y, Mint, 1.3f);
			Label(x + 70, y - 7, TEXT("工人"), 16, White);
			Label(x + 137, y - 7, Values[6], 13, Grey);
			Box(x + 70, y + 14, 134, 4, Mint, 3);
		};
		auto Actions = [&](float x, float y, bool words)
		{
			const TCHAR* names[] = {TEXT("移动"), TEXT("建造"), TEXT("停止"), TEXT("退役")};
			for (int i = 0; i < 4; i++)
			{
				float a = x + i * (words ? 104 : 62);
				Box(a, y - 26, words ? 96 : 54, 52, i == 1 ? C(.02f, .13f, .14f) : Tile, 2);
				C col = i == 1 ? Mint : White;
				Icon(i + 6, a + (words ? 24 : 27), y, col);
				if (words)
					Label(a + 46, y, names[i], 13, col, false);
			}
		};
		if (Mode == 0)
		{
			Panel(0, 0, 1920, 58);
			Box(0, 57, 1920, 1, Edge, 2);
			float pos[] = {38, 238, 465, 687};
			for (int i = 0; i < 4; i++)
			{
				Stat(i, pos[i], 29);
				if (i)
					Box(pos[i] - 37, 17, 1, 24, Edge, 2);
			}
			Label(117, 29, Values[7], 13, Mint, false);
			Label(365, 29, Values[8], 13, Red, false);
			Relic(1730, 29);
			Radar(24, H - 260, 236);
			Panel(1452, H - 181, 444, 157);
			Unit(1470, H - 139);
			Actions(1470, H - 68, true);
		}
		else if (Mode == 1)
		{
			Panel(605, 22, 710, 62);
			float pos[] = {640, 780, 950, 1170};
			for (int i = 0; i < 4; i++)
				Stat(i, pos[i], 53);
			Panel(24, 22, 202, 62);
			Relic(51, 53);
			Radar(24, H - 232, 208);
			Panel(699, H - 115, 522, 88);
			Unit(717, H - 71);
			Box(938, H - 97, 1, 52, Edge, 3);
			Actions(961, H - 71, false);
		}
		else
		{
			Panel(24, 24, 232, 208);
			for (int i = 0; i < 4; i++)
				Stat(i, 54, 56 + i * 48);
			Radar(1690, 24, 206);
			Panel(1690, 236, 206, 48);
			Relic(1715, 260);
			Panel(24, H - 112, 682, 88);
			Unit(42, H - 68);
			Box(265, H - 94, 1, 52, Edge, 3);
			Actions(280, H - 68, true);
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
	FBox Bounds(ForceInit);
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
		if (It->IsA<ARTSUnit>() || It->IsA<ARTSFoundation>() || It->IsA<AResourceNode>() || It->IsA<ARTSRelic>())
		{
			auto Loc = It->GetActorLocation();
			Bounds += Loc;
			UE_LOG(LogTemp, Display, TEXT("HUDPreview %s %s"), *It->GetName(), *Loc.ToString());
			bool mine = PC->CanControlActor(*It);
			UI->Dots.Add({V(Loc.Y, -Loc.X),
			              It->IsA<AResourceNode>() ? Gold
			              : mine                   ? Mint
			                                       : Red,
			              It->IsA<ARTSRelic>()        ? 0.f
			              : It->IsA<ARTSFoundation>() ? 10.f
			                                          : 5.f});
			if (auto* U = Cast<ARTSUnit>(*It); U && mine && U->GetUnitType() == ERTSUnitType::Worker)
				Worker = U;
		}
	}
	if (!Worker)
		return;
	PC->FindComponentByClass<URTSSelectionComponent>()->SelectActor(Worker, false);
	auto* HP = Worker->GetHealthComponent();
	UI->Values = {FString::FromInt(P->GetResources()),
	              FString::Printf(TEXT("%.0f / %d"), P->GetGrowth()->GetFood(), P->GetGrowth()->GetFoodCap()),
	              FString::Printf(TEXT("%d / %d"), P->GetTotalPopulation(), P->GetPopulationCap()),
	              FString::Printf(TEXT("%.1f /s"), P->GetResearch()->Rate()),
	              FString::Printf(TEXT("平民 %d"), P->GetCivilianPopulation()),
	              FString::Printf(TEXT("%.0f / %.0f s"), PC->GetRelic()->GetElapsed(), PC->GetRelic()->GetDuration()),
	              FString::Printf(TEXT("%d / %d"), HP->GetHealth(), HP->GetMaxHealth()),
	              FString::Printf(TEXT("%+.0f /分"), Income),
	              FString::Printf(TEXT("%+.0f /分"), Food)};
	FRotator Rot(-56, -24, 0);
	auto* Cam = W->SpawnActor<ACameraActor>(FVector(-610, -180, 0) - Rot.Vector() * 2170, Rot);
	// 演示镜头使用默认 90 度水平视野。四角射线与地面相交，得到小地图视野框。
	const FVector Eye = Cam->GetActorLocation();
	const V Corners[] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
	for (V Corner : Corners)
	{
		auto Ray = Rot.RotateVector(FVector(1, Corner.X, Corner.Y * 9 / 16));
		auto Hit = Eye - Ray * (Eye.Z / Ray.Z);
		Bounds += Hit;
		UI->Footprint.Add(V(Hit.Y, -Hit.X));
	}
	auto Center = Bounds.GetCenter();
	auto Project = [&](V Point)
	{ return V(.5f, .5f) + (Point - V(Center.Y, -Center.X)) / (Bounds.GetSize().GetMax() + 550); };
	for (auto& d : UI->Dots)
		d.P = Project(d.P);
	for (auto& Point : UI->Footprint)
		Point = Project(Point);
	PC->SetViewTarget(Cam);
	PC->GetHUD()->bShowHUD = false;
	PC->bShowMouseCursor = false;
	W->GetGameViewport()->RemoveAllViewportWidgets();
	W->GetGameViewport()->AddViewportWidgetContent(UI, 200);
	const bool Shots = FParse::Param(FCommandLine::Get(), TEXT("HUDShots"));
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
	    [UI, Weak = TWeakObjectPtr<ARTSPlayerController>(PC), Shots, Frame = 0](float) mutable
	    {
		    if (!Weak.IsValid())
			    return false;
		    if (!Shots)
		    {
			    if (Weak->WasInputKeyJustPressed(EKeys::F1))
				    UI->Mode = 0;
			    if (Weak->WasInputKeyJustPressed(EKeys::F2))
				    UI->Mode = 1;
			    if (Weak->WasInputKeyJustPressed(EKeys::F3))
				    UI->Mode = 2;
			    return true;
		    }
		    Frame++;
		    if (Frame == 80 || Frame == 90 || Frame == 100)
		    {
			    UI->Mode = (Frame - 80) / 10;
			    auto Name = FString::Printf(TEXT("HUD-%c.png"), 'A' + UI->Mode);
			    FScreenshotRequest::RequestScreenshot(
			        FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / Name), true, false);
		    }
		    if (Frame >= 116)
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
