// 在独立 RTSTestMap 进程运行，禁止在编辑器或普通对局中执行。
#if WITH_DEV_AUTOMATION_TESTS
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "Units/RTSUnit.h"
#include "Player/RTSPlayerController.h"
#include "Match/RTSPlayerState.h"
#include "Player/RTSSelectionComponent.h"
#include "Player/RTSCommandComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Buildings/RTSFoundation.h"
#include "UI/RTSHUD.h"

#include "Match/RTSPopulationGrowthComponent.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSIncomeComponent.h"
struct FRTSGrowthCheck
{
	static bool Expect(bool bOK, const TCHAR* Label)
	{
		if (!bOK)
		{
			UE_LOG(LogTemp, Error, TEXT("GrowthCheck FAIL %s"), Label);
			FPlatformMisc::RequestExitWithStatus(false, 1);
		}
		else
			UE_LOG(LogTemp, Display, TEXT("GrowthCheck OK %s"), Label);
		return bOK;
	}
#define CHECK_GROW(C)                                                                                                  \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!Expect((C), TEXT(#C)))                                                                                    \
			return;                                                                                                    \
	} while (false)

	static void CheckEconomy(ARTSPlayerState* P, ARTSFoundation* Base)
	{
		auto* G = P->GetGrowth();
		// 同一帧内手动推进逻辑秒，世界定时器不会在断言之间插入另一笔收支。
		G->AddFood(500);
		const FGuid Temp = FGuid::NewGuid();
		CHECK_GROW(P->TryReservePopulation(Base, Temp, 4) && P->GetCivilianPopulation() == 0 && G->GetRate() > 0);
		CHECK_GROW(P->ReleasePopulationReservation(Base, Temp));
		CHECK_GROW(G->GetFood() == 200);
		CHECK_GROW(Base->TryTrainUnit(P, ERTSUnitType::Worker) == ERTSTrainResult::Success);
		const int64 OldFood = G->FoodTicks;
		G->AdvanceSecond();
		CHECK_GROW(OldFood - G->FoodTicks == 8 && P->GetReservedPopulation() == 1);
		CHECK_GROW(Base->TryCancelTraining(P, Base->GetQueueSnapshot()[0].OrderId));
		G->SetFoodTicks(19 * 60);
		const double OldProgress = G->GetProgress();
		G->AdvanceSecond();
		CHECK_GROW(G->GetProgress() == OldProgress && G->GetRate() == 0);

		G->Progress = 0;
		G->SetFoodTicks(50 * 60);
		for (int32 i = 0; i < 89; ++i)
			G->AdvanceSecond();
		CHECK_GROW(P->GetTotalPopulation() == 8 && G->GetProgress() > .98 && G->GetProgress() < 1);

		// 临时移除合法地面标签，使出口搜索的所有候选位置都失败。
		TArray<AActor*> Floors;
		for (TActorIterator<AActor> It(P->GetWorld()); It; ++It)
		{
			if (It->Tags.Remove(TEXT("RTSGround")) > 0)
				Floors.Add(*It);
		}
		G->AdvanceSecond();
		CHECK_GROW(!Floors.IsEmpty() && G->IsWaitingForExit() && G->GetProgress() == 1 &&
		           P->GetTotalPopulation() == 8 && G->FoodTicks == 38 * 60);
		for (auto* Floor : Floors)
			Floor->Tags.AddUnique(TEXT("RTSGround"));
		G->AdvanceSecond();
		CHECK_GROW(P->GetTotalPopulation() == 9 && P->GetCivilianPopulation() == 5 && G->FoodTicks == 18 * 60 - 8 &&
		           G->GetProgress() == 0);
		for (int32 i = 0; i < 3; ++i)
			CHECK_GROW(Base->AddCivilian(P));
		G->AddFood(50);
		G->Progress = .7;
		G->AdvanceSecond();
		CHECK_GROW(P->GetTotalPopulation() == 12 && G->GetProgress() == .7);
		G->SetFoodTicks(0);
		for (int32 i = 0; i < 119; ++i)
			G->AdvanceSecond();
		CHECK_GROW(G->HungerSeconds == 119 && P->GetTotalPopulation() == 12);
		G->AdvanceSecond();
		CHECK_GROW(P->GetTotalPopulation() == 11);
		for (int32 i = 0; i < 30; ++i)
			G->AdvanceSecond();
		CHECK_GROW(P->GetTotalPopulation() == 10);
		G->AddFood(5);
		CHECK_GROW(G->HungerSeconds == 0 && G->GetRate() == 0);
		G->SetFoodTicks(0);
		CHECK_GROW(Base->TryTrainUnit(P, ERTSUnitType::Worker) == ERTSTrainResult::Success);
		for (int32 i = 0; i < 400; ++i)
			G->AdvanceSecond();
		CHECK_GROW(P->GetTotalPopulation() == 0 && Base->GetTrainingCount() == 0 && P->GetReservedPopulation() == 0);
		G->AddFood(200);
		for (int32 i = 0; i < 100; ++i)
			G->AdvanceSecond();
		CHECK_GROW(P->GetTotalPopulation() == 0 && G->GetFood() == 200 && G->GetProgress() == 0);
		UE_LOG(LogTemp, Display, TEXT("GrowthCheck PASS"));
		FPlatformMisc::RequestExit(false);
	}
	static void Run(UWorld* World)
	{
		if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
		    !FParse::Param(FCommandLine::Get(), TEXT("FrontierGrowthTest")) ||
		    World->GetMapName() != TEXT("RTSTestMap"))
			return;
		auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
		CHECK_GROW(PC && PC->GetPawn() && Cast<ARTSHUD>(PC->GetHUD()));
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		auto* Cmd = PC->FindComponentByClass<URTSCommandComponent>();
		auto* Sel = PC->FindComponentByClass<URTSSelectionComponent>();
		CHECK_GROW(P && Cmd && Sel && P->GetCurrentPopulation() == 4);
		auto Later = [World](float Seconds, TFunction<void()> Work)
		{
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, MoveTemp(Work), Seconds, false);
		};

		ARTSFoundation* Base = nullptr;
		for (TActorIterator<ARTSFoundation> It(World); It; ++It)
			if (PC->CanControlActor(*It))
				Base = *It;
		CHECK_GROW(Base && P->GetCivilianPopulation() == 4 && P->GetTotalPopulation() == 8 && P->GetResources() == 120);

		auto* G = P->GetGrowth();
		CHECK_GROW(G->GetFood() == 50 && G->GetFoodCap() == 200);
		auto Factor = URTSPopulationGrowthComponent::PopulationFactor;
		CHECK_GROW(Factor(0, 12) == 0 && Factor(6, 12) == 1 && Factor(12, 12) == 0 && Factor(13, 12) == 0);
		CHECK_GROW(Factor(2, 12) < Factor(4, 12) && Factor(4, 12) < Factor(6, 12) && Factor(6, 12) > Factor(8, 12) &&
		           Factor(8, 12) > Factor(10, 12));
		CHECK_GROW(FMath::IsNearlyEqual(Factor(4, 12), Factor(8, 12)));
		ARTSUnit* Worker = nullptr;
		for (TActorIterator<ARTSUnit> It(World); It; ++It)
			if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Worker)
				Worker = *It;
		ARTSPlanterSite* Site = nullptr;
		int32 Sites = 0;
		for (TActorIterator<ARTSPlanterSite> It(World); It; ++It)
		{
			++Sites;
			if (It->GetActorLocation().Y < 0)
				Site = *It;
		}
		CHECK_GROW(Sites == 2 && Worker && Site && !Site->IsBuilt() && Site->GetBuildCost() == 40 &&
		           Site->GetBuildSeconds() == 15);
		Sel->SelectActor(Worker, false);
		CHECK_GROW(Cmd->HandleContextCommand(Site, Site->GetActorLocation(), *Sel) == ERTSContextResult::BuildAssigned);
		CHECK_GROW(Site->IsReserved());
		Later(19.f,
		      [=]()
		      {
			      auto* Plant = Cast<ARTSPlanter>(Site->GetFacility());
			      CHECK_GROW(Plant && PC->CanControlActor(Plant) && Plant->GetProduction()->IsIncomeActive());
			      CHECK_GROW(P->GetResources() == 83 &&
			                 Plant->FindComponentByClass<URTSHealthComponent>()->GetHealth() == 300);
			      Sel->SelectActor(Plant, false);
			      CHECK_GROW(Sel->GetNonUnit() == Plant);
			      if (FParse::Param(FCommandLine::Get(), TEXT("GrowthShot")))
				      FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::Combine(
				                                                FPaths::ProjectSavedDir(), TEXT("Growth11.png"))),
				                                            true, false);
			      Later(5.2f,
			            [=]()
			            {
				            CHECK_GROW(G->GetFood() > 48.7 && G->GetFood() < 51.1);
				            PC->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::P, IE_Pressed,
				                                            FPlatformTime::Cycles64()));
				            Later(.2f,
				                  [=]()
				                  {
					                  PC->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::P,
					                                                  IE_Released, FPlatformTime::Cycles64()));
					                  CHECK_GROW(Plant->GetProduction()->IsPaused());
					                  Plant->GetProduction()->TogglePaused();
					                  CHECK_GROW(Plant->GetProduction()->IsIncomeActive());
					                  Plant->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(500);
					                  CHECK_GROW(!Site->IsBuilt() && !Sel->GetNonUnit());
					                  CheckEconomy(P, Base);
				                  });
			            });
		      });
	}
};
#undef CHECK_GROW
static FAutoConsoleCommandWithWorld GrowthCheck(TEXT("Frontier.CheckGrowth"), TEXT("Dedicated growth checks"),
                                                FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSGrowthCheck::Run));
#endif
