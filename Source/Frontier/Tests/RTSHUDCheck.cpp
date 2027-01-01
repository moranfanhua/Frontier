#if WITH_DEV_AUTOMATION_TESTS
#include "EngineUtils.h"
#include "Player/RTSPlayerController.h"
#include "Player/RTSPlacementComponent.h"
#include "Player/RTSSelectionComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Match/RTSPlayerState.h"
#include "Units/RTSUnit.h"
#include "Widgets/SWidget.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"

// 仅在独立测试进程中驱动正式控件，坐标使用 1920×1080 设计空间。
struct FRTSHUDCheck
{
	static void Run(UWorld* W)
	{
		if (!W || GIsEditor || W->GetNetMode() != NM_Standalone || W->GetMapName() != TEXT("RTSTestMap") ||
		    !FParse::Param(FCommandLine::Get(), TEXT("FrontierHUDTest")))
			return;
		auto* PC = W->GetFirstPlayerController<ARTSPlayerController>();
		if (!PC)
			return;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		    [Weak = TWeakObjectPtr<ARTSPlayerController>(PC), Frame = -120, First = FGuid()](float) mutable
		    {
			    auto* Controller = Weak.Get();
#define HUD_REQUIRE(Test)                                                                                              \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!(Test))                                                                                                   \
		{                                                                                                              \
			UE_LOG(LogTemp, Error, TEXT("HUDCheck FAIL frame %d %s"), Frame, TEXT(#Test));                             \
			FPlatformMisc::RequestExitWithStatus(false, 1);                                                            \
			return false;                                                                                              \
		}                                                                                                              \
	} while (false)
			    if (++Frame < 50)
				    return true;
			    HUD_REQUIRE(Controller && Controller->ObjectiveWidget.IsValid());
			    auto Widget = Controller->ObjectiveWidget;
			    const auto& G = Widget->GetCachedGeometry();
			    auto click = [&](float x, float y, FKey key = EKeys::LeftMouseButton, bool battlefield = false)
			    {
				    auto pixel = G.LocalToAbsolute(FVector2f(x, y) * (G.GetLocalSize().X / 1920.f));
				    TSet<FKey> down;
				    FPointerEvent evt(0, pixel, pixel, down, key, 0, FModifierKeysState());
				    Widget->OnMouseMove(G, evt);
				    if (!key.IsValid())
					    return false;
				    auto* viewport = Controller->GetWorld()->GetGameViewport();
				    auto& app = FSlateApplication::Get();
				    auto path = app.LocateWindowUnderMouse(pixel, {viewport->GetWindow().ToSharedRef()}, true);
				    if (!path.ContainsWidget(Widget.Get()) ||
				        !path.ContainsWidget(viewport->GetGameViewportWidget().Get()))
				    {
					    UE_LOG(LogTemp, Error, TEXT("HUDCheck hit path mismatch: HUD=%d Viewport=%d"),
					           path.ContainsWidget(Widget.Get()),
					           path.ContainsWidget(viewport->GetGameViewportWidget().Get()));
					    return false;
				    }
				    if (battlefield && Widget->OnMouseButtonDown(G, evt).IsEventHandled())
					    return false;
				    auto handled = app.RoutePointerDownEvent(path, evt).IsEventHandled();
				    app.RoutePointerUpEvent(path, evt);
				    return handled;
			    };
			    auto shot = [](const TCHAR* name)
			    {
				    FScreenshotRequest::RequestScreenshot(
				        FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() /
				                                          (FParse::Param(FCommandLine::Get(), TEXT("HUDSmall"))
				                                               ? FString(TEXT("Small-")) + name
				                                               : FString(name))),
				        true, false);
			    };
			    auto* selection = Controller->SelectionComponent.Get();
			    auto* build = Controller->Placement.Get();
			    auto* account = Controller->GetPlayerState<ARTSPlayerState>();
			    auto* base = Cast<ARTSFoundation>(selection->GetNonUnit());
			    HUD_REQUIRE(account && G.GetLocalSize().X > 0);
			    switch (Frame)
			    {
			    case 50:
				    HUD_REQUIRE(click(900, 500, EKeys::LeftMouseButton, true));
				    break;
			    case 54:
				    HUD_REQUIRE(click(1868, 443) && selection->GetUnits().Num() == 1);
				    break;
			    case 60:
				    click(870, 690, FKey());
				    shot(TEXT("Battle14.png"));
				    break;
			    case 67:
				    click(380, 30, FKey());
				    shot(TEXT("Population14.png"));
				    break;
			    case 74:
				    HUD_REQUIRE(click(49, 101) && build->IsActive());
				    break;
			    case 80:
				    shot(TEXT("Build14.png"));
				    break;
			    case 84:
				    HUD_REQUIRE(click(66, 945) && build->IsActive());
				    break;
			    case 90:
				    HUD_REQUIRE(click(443, 1022));
				    Controller->CancelPlacement();
				    HUD_REQUIRE(!build->IsActive());
				    break;
			    case 96:
				    HUD_REQUIRE(click(205, 1020) && Controller->IsFoundationWindowOpen());
				    break;
			    case 102:
				    HUD_REQUIRE(base && click(100, 950) && base->GetTrainingCount() == 1);
				    First = base->GetQueueSnapshot()[0].OrderId;
				    break;
			    case 108:
				    HUD_REQUIRE(base && click(100, 950) && base->GetTrainingCount() == 2);
				    break;
			    case 114:
				    click(870, 690, FKey());
				    shot(TEXT("Queue14.png"));
				    break;
			    case 120:
				    HUD_REQUIRE(base && click(480, 806) && base->GetTrainingCount() == 1 &&
				                base->GetQueueSnapshot()[0].OrderId == First);
				    break;
			    case 128:
				    HUD_REQUIRE(base && click(480, 806) && base->GetTrainingCount() == 0 &&
				                account->GetReservedPopulation() == 0);
				    break;
			    case 132:
				    HUD_REQUIRE(click(205, 1020) && !Controller->IsFoundationWindowOpen());
				    break;
			    case 138:
				    HUD_REQUIRE(click(111, 100) && Controller->IsResearchOpen());
				    break;
			    case 144:
				    Controller->CancelPlacement();
				    HUD_REQUIRE(!Controller->IsResearchOpen());
				    break;
			    case 150:
				    HUD_REQUIRE(click(49, 101, EKeys::RightMouseButton));
				    break;
			    case 158:
				    HUD_REQUIRE(click(49, 101) && Controller->IsResearchOpen());
				    Controller->ToggleResearch();
				    break;
			    case 163:
				    selection->ClearSelection();
				    for (TActorIterator<ARTSUnit> It(Controller->GetWorld()); It; ++It)
					    if (Controller->CanControlActor(*It))
						    selection->SelectActor(*It, true);
				    HUD_REQUIRE(selection->GetUnits().Num() > 1);
				    break;
			    case 170:
				    click(1720, 1022, FKey());
				    shot(TEXT("Group14.png"));
				    break;
			    case 180:
				    HUD_REQUIRE(click(80, 28) && Controller->bEconomyOpen);
				    break;
			    case 185:
				    shot(TEXT("Ledger16.png"));
				    break;
			    case 190:
				    HUD_REQUIRE(click(831, 235));
				    break;
			    case 195:
				    HUD_REQUIRE(click(943, 235));
				    break;
			    case 200:
				    HUD_REQUIRE(click(1445, 235) && !Controller->bEconomyOpen);
				    break;
			    case 205:
				    UE_LOG(LogTemp, Display, TEXT("HUDCheck PASS"));
				    FPlatformMisc::RequestExit(false);
				    return false;
			    }
#undef HUD_REQUIRE
			    return true;
		    }));
	}
};
static FAutoConsoleCommandWithWorld CheckHUD(TEXT("Frontier.CheckHUD"), TEXT("Standalone HUD integration check"),
                                             FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSHUDCheck::Run));
#endif
