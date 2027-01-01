#if WITH_DEV_AUTOMATION_TESTS
#include "Match/RTSVictory.h"
#include "World/RTSWorldMap.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSThreatDirector.h"
#include "Match/RTSRelic.h"
#include "Match/RTSPopulationGrowthComponent.h"
#include "Match/RTSPlayerState.h"
#include "Buildings/RTSResearchLab.h"
#include "Buildings/RTSIncomeComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Player/RTSPlayerController.h"
#include "Player/RTSPlacementComponent.h"
#include "Units/RTSUnit.h"
#include "Widgets/SWidget.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"
#define GOAL_CHECK(X)                                                                                                  \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!(X))                                                                                                      \
		{                                                                                                              \
			UE_LOG(LogTemp, Error, TEXT("VictoryCheck FAIL %s"), TEXT(#X));                                            \
			FPlatformMisc::RequestExitWithStatus(false, 1);                                                            \
			return;                                                                                                    \
		}                                                                                                              \
	} while (false)
struct FRTSVictoryCheck
{
	static void Run(UWorld* W)
	{
		if (!W || GIsEditor || W->GetNetMode() != NM_Standalone ||
		    (W->GetMapName() != TEXT("RTSTestMap") && W->GetMapName() != TEXT("RTSWorld")) ||
		    !FParse::Param(FCommandLine::Get(), TEXT("FrontierVictoryTest")))
			return;
		using Path = ERTSRoute;
		int Choice = 1;
		FParse::Value(FCommandLine::Get(), TEXT("Route="), Choice);
		GOAL_CHECK(Choice >= 1 && Choice <= 3);
		auto Route = Path(Choice);
		auto* PC = W->GetFirstPlayerController<ARTSPlayerController>();
		auto* Mode = W->GetAuthGameMode<ARTSGameMode>();
		GOAL_CHECK(PC && Mode && Mode->Victory);
		auto* V = Mode->Victory.Get();
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		auto* D = Mode->Director.Get();
		auto* R = P->GetResearch();
		auto* Build = PC->FindComponentByClass<URTSPlacementComponent>();
		bool Render = !FParse::Param(FCommandLine::Get(), TEXT("NullRHI"));
		auto Later = [W](float Time, TFunction<void()> Func)
		{
			FTimerHandle Handle;
			W->GetTimerManager().SetTimer(Handle, MoveTemp(Func), Time, false);
		};
		auto Click = [PC](float X, float Y)
		{
			auto Widget = PC->ObjectiveWidget;
			if (!Widget)
				return false;
			const auto& G = Widget->GetCachedGeometry();
			auto Pixel = G.LocalToAbsolute(FVector2f(X, Y) * (G.GetLocalSize().X / 1920.f));
			TSet<FKey> Down;
			FPointerEvent E(0, Pixel, Pixel, Down, EKeys::LeftMouseButton, 0, FModifierKeysState());
			return Widget->OnMouseButtonDown(G, E).IsEventHandled();
		};
		auto Shot = [Render](const TCHAR* File)
		{
			if (Render)
				FScreenshotRequest::RequestScreenshot(
				    FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / File), true, false);
		};
		Later(Mode->WorldMap.IsValid() ? 14 : 6,
		      [=]()
		      {
			      GOAL_CHECK(V->Rules && V->Rules->Valid() && !V->Rules->HasAnyFlags(RF_ClassDefaultObject) &&
			                 R->UsingAsset() && Build->Catalog.Num() == 20);
			      GOAL_CHECK(D->HQ.IsValid() && D->Towers.Num() == 2 && D->HQ->Patrol.Num() >= 3);
			      D->Stop();
			      W->GetTimerManager().ClearTimer(V->Clock);
			      V->Act(Route);
			      GOAL_CHECK(V->Active == Path::None);
			      V->Rules = DuplicateObject<URTSVictoryRules>(V->Rules, V);
			      for (int i = 1; i < int(ERTSTech::None); i++)
				      if (!R->Excluded(ERTSTech(i)))
					      R->Progress.Add(ERTSTech(i), R->Row(ERTSTech(i)).Cost);
			      if (auto* Map = Mode->WorldMap.Get(); Map && Route == Path::Settlement)
			      {
				      const auto Location = Map->Layout.Relic;
				      const auto Edge = Location + FVector(Map->Vision->Standard * RTSWorld::CellSize, 0, 0);
				      GOAL_CHECK(!Map->Known(Location) && !Map->Known(Edge));
				      P->Refund(FRTSBundle(200, 60, 30, 0, 30, 30, 30));
				      auto* Site =
				          W->SpawnActor<ARTSConstructionSite>(Build->Catalog[1], Location, FRotator::ZeroRotator);
				      GOAL_CHECK(Site && Site->Plan(P));
				      Map->Survey(PC);
				      GOAL_CHECK(!Map->Known(Location) && !Map->Known(Edge));
				      GOAL_CHECK(P->CommitConstruction(Site));
				      Site->bPaid = true;
				      Map->Survey(PC);
				      GOAL_CHECK(!Map->Known(Location) && !Map->Known(Edge));
				      Site->bComplete = true;
				      Map->Survey(PC);
				      GOAL_CHECK(Map->Visible(Location) && Map->Visible(Edge) &&
				                 !Map->Visible(Edge + FVector(RTSWorld::CellSize, 0, 0)));
				      Site->Destroy();
				      Map->Survey(PC);
				      GOAL_CHECK(!Map->Visible(Location) && Map->Known(Location));
				      GOAL_CHECK(D->Camps.Num() == 2);
				      for (auto Camp : D->Camps)
					      Camp->HP->ApplyDamage(9999);
				      const float Now = W->GetTimeSeconds();
				      D->Maintain(Now);
				      GOAL_CHECK(!D->CampCount() && D->HQ.IsValid());
				      D->HQ->Reserve = 500;
				      D->HQ->ReadyAt = Now;
				      D->Dispatch(Now);
				      GOAL_CHECK(D->Groups.Num() == 1 && D->Groups[0].Source == D->HQ && D->Groups[0].Cost > 0);
				      GOAL_CHECK(D->HQ->Reserve == 500 - D->Groups[0].Cost && D->NextEvent > Now + 150);
				      for (auto Member : D->Groups[0].Members)
					      if (Member.IsValid())
						      Member->Destroy();
				      D->Groups.Reset();
				      D->Wave = 0;
				      D->Dispatch(Now);
				      GOAL_CHECK(D->Groups.IsEmpty());
				      auto Fort = D->HQ;
				      D->HQ.Reset();
				      D->Dispatch(Now + 500);
				      GOAL_CHECK(D->Groups.IsEmpty());
				      D->HQ = Fort;
				      UE_LOG(LogTemp, Display, TEXT("Site vision and headquarters raid PASS"));
			      }
			      auto Plant = [=](int Index, FVector Point) -> ARTSConstructionSite*
			      {
				      P->Refund(FRTSBundle(200, 60, 30, 0, 30, 30, 30));
				      auto* Site =
				          W->SpawnActor<ARTSConstructionSite>(Build->Catalog[Index], Point, FRotator::ZeroRotator);
				      if (!Site || !Site->Plan(P) || !P->CommitConstruction(Site))
					      return nullptr;
				      Site->bPaid = Site->bComplete = true;
				      Site->Paint();
				      P->RegisterFacility(Site);
				      Site->Completed(P);
				      return Site;
			      };
			      auto* Port = Plant(17, FVector(-1300, 1450, 0));
			      GOAL_CHECK(Port);
			      V->Act(Path::Launch, 0);
			      GOAL_CHECK(V->Job == 0 && P->ProjectLoad == 25);
			      for (int i = 0; i < 50; i++)
				      V->TickSecond();
			      GOAL_CHECK(V->Modules.Contains(0) && !P->ProjectLoad);
			      Port->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(9999);
			      V->TickSecond();
			      GOAL_CHECK(!V->Modules.Contains(0) && V->Job == -1);
			      for (int i = 0; i < 8; i++)
				      GOAL_CHECK(Plant(9, FVector(-2650 + i * 400, -2000, 0)));
			      P->GetGrowth()->AddFood(180);
			      P->Refund(FRTSBundle(0, 0, 0, 100, 0, 0, 0, 120));
			      if (Route == Path::Launch)
			      {
				      GOAL_CHECK(Plant(17, FVector(-1300, 1450, 0)));
				      for (int i = 0; i < 6; i++)
				      {
					      V->Act(Route, i);
					      GOAL_CHECK(V->Job == i);
					      for (int j = 0; j < 50; j++)
						      V->TickSecond();
					      GOAL_CHECK(V->Modules.Contains(i));
				      }
			      }
			      else if (Route == Path::Ascension)
			      {
				      auto* Point = Mode->GetRelic();
				      FString Error;
				      GOAL_CHECK(!V->BuildingAllowed(GetDefault<ARTSObservatory>(), Point->GetActorLocation(), Error));
				      // 先清空圈内，再让同一名守卫夺回；最后由己方重新占领。
				      ARTSUnit* Guard = nullptr;
				      ARTSUnit* Soldier = nullptr;
				      const auto Center = Point->GetActorLocation();
				      for (TActorIterator<ARTSUnit> It(W); It; ++It)
				      {
					      if (Point->ContainsPoint(It->GetActorLocation()) && !PC->CanControlActor(*It))
					      {
						      Guard = *It;
						      It->SetActorLocation(Center + FVector(1200, 0, 90));
					      }
					      if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Soldier)
						      Soldier = *It;
				      }
				      GOAL_CHECK(Soldier && Guard);
				      Soldier->SetActorLocation(Center + FVector(0, 0, 90));
				      Point->Tick(21);
				      GOAL_CHECK(Point->Controlled && Mode->GetBattleResult() == ERTSBattleResult::InProgress);
				      Soldier->SetActorLocation(Center + FVector(-1200, 0, 90));
				      Guard->SetActorLocation(Center + FVector(0, 0, 90));
				      Point->Tick(10);
				      GOAL_CHECK(Point->Controlled && Point->GetElapsed() == 10);
				      Point->Tick(11);
				      GOAL_CHECK(!Point->Controlled);
				      Guard->SetActorLocation(Center + FVector(1350, 0, 90));
				      Soldier->SetActorLocation(Center + FVector(0, 0, 90));
				      Point->Tick(21);
				      GOAL_CHECK(Point->Controlled && V->BuildingAllowed(GetDefault<ARTSObservatory>(), Center, Error));
				      GOAL_CHECK(Plant(18, Point->GetActorLocation() + FVector(-800, 0, 0)));
				      auto* Lab = Cast<ARTSResearchLab>(Plant(2, FVector(0, 750, 0)));
				      GOAL_CHECK(Lab);
				      for (TActorIterator<ARTSUnit> It(W); It && Lab->People.Num() < 3; ++It)
					      if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Civilian)
						      Lab->People.Add(*It);
				      for (int i = 0; i < 121; i++)
					      V->TickSecond();
				      GOAL_CHECK(V->Decoded >= V->Rules->DecodeSeconds && R->RelicBonus == 2);
				      GOAL_CHECK(Plant(19, FVector(-850, 1700, 0)));
			      }
			      else
			      {
				      V->Rules->Population = 8;
				      V->Rules->Housing = 12;
				      int j = 0;
				      for (int Index : {6, 7, 8, 11, 13})
				      {
					      auto* Site = Plant(Index, FVector(2000, 1500 + j++ * 350, 0));
					      GOAL_CHECK(Site);
					      if (Index == 8)
						      Site->Automated = true;
				      }
			      }
			      V->Survey();
			      for (auto& Item : V->Goals(Route))
				      if (!Item.Done)
					      UE_LOG(LogTemp, Display, TEXT("Blocked: %s %s"), *Item.Name, *Item.Detail);
			      if (Render)
				      GOAL_CHECK(Click(1820, 30) && PC->bEconomyOpen);
			      Later(.2f,
			            [=]()
			            {
				            if (Render)
					            GOAL_CHECK(Click(558 + Choice * 254, 309));
			            });
			      Later(.5f, [=]() { Shot(TEXT("Objectives18.png")); });
			      Later(.9f,
			            [=]()
			            {
				            if (Render)
				            {
					            GOAL_CHECK(Click(1300, 745));
				            }
				            else
					            V->Act(Route);
				            GOAL_CHECK(V->Active == Route && D->Crisis);
				            P->ProjectLoad += 999;
				            V->TickSecond();
				            GOAL_CHECK(V->Shortage == 1 && V->Elapsed == 0);
				            if (Route == Path::Settlement)
				            {
					            for (int t = 1; t < 75; t++)
						            V->TickSecond();
					            GOAL_CHECK(V->Active == Path::None && !D->Crisis && V->Won == Path::None);
					            V->Act(Route);
					            GOAL_CHECK(V->Active == Route);
				            }
				            V->UpdateLoad();
				            V->TickSecond();
				            GOAL_CHECK(V->Elapsed == 1 && D->WaveCount() > 0);
				            for (int i = 1; i < V->Duration(Route); i++)
					            V->TickSecond();
				            GOAL_CHECK(V->Won == Route && Mode->GetBattleResult() == ERTSBattleResult::Victory &&
				                       PC->IsBattlefieldLocked() && !V->Record.IsEmpty() && !D->Crisis);
				            FTSTicker::GetCoreTicker().AddTicker(
				                FTickerDelegate::CreateLambda(
				                    [=](float Delta) mutable
				                    {
					                    if (Render)
						                    Shot(TEXT("Victory18.png"));
					                    FTSTicker::GetCoreTicker().AddTicker(
					                        FTickerDelegate::CreateLambda(
					                            [=](float)
					                            {
						                            PC->HandleContinue();
						                            if (Mode->GetBattleResult() != ERTSBattleResult::InProgress ||
						                                PC->IsBattlefieldLocked() || V->Won != Route || W->IsPaused() ||
						                                !Mode->GetRelic()->IsActorTickEnabled())
						                            {
							                            UE_LOG(LogTemp, Error, TEXT("VictoryCheck FAIL resume"));
							                            FPlatformMisc::RequestExitWithStatus(false, 1);
						                            }
						                            else
						                            {
							                            UE_LOG(LogTemp, Display, TEXT("VictoryCheck PASS route=%d"),
							                                   Choice);
							                            FPlatformMisc::RequestExit(false);
						                            }
						                            return false;
					                            }),
					                        .3f);
					                    return false;
				                    }),
				                .3f);
			            });
		      });
	}
};
#undef GOAL_CHECK
static FAutoConsoleCommandWithWorld VictoryCheck(
    TEXT("Frontier.CheckVictory"), TEXT("Standalone victory checks"),
    FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSVictoryCheck::Run));
#endif
