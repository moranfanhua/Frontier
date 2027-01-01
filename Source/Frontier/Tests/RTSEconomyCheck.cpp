// 在独立 RTSTestMap 进程运行，禁止在编辑器或普通对局中执行。
#if WITH_DEV_AUTOMATION_TESTS
#include "EngineUtils.h"
#include "Buildings/RTSResearchLab.h"
#include "Match/RTSPopulationGrowthComponent.h"
#include "Player/RTSPlacementComponent.h"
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
#include "Buildings/RTSIndustry.h"
#include "Buildings/Extractor.h"

#include "Buildings/RTSBuilderComponent.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSIncomeComponent.h"
struct FRTSEconomyCheck
{
	static bool Expect(bool bOK, const TCHAR* Label)
	{
		if (!bOK)
		{
			UE_LOG(LogTemp, Error, TEXT("EconomyCheck FAIL %s"), Label);
			FPlatformMisc::RequestExitWithStatus(false, 1);
		}
		else
			UE_LOG(LogTemp, Display, TEXT("EconomyCheck OK %s"), Label);
		return bOK;
	}
#define VERIFY_ECONOMY(C)                                                                                              \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!Expect((C), TEXT(#C)))                                                                                    \
			return;                                                                                                    \
	} while (false)

	static void Run(UWorld* World)
	{
		if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
		    !FParse::Param(FCommandLine::Get(), TEXT("FrontierEconomyTest")) ||
		    World->GetMapName() != TEXT("RTSTestMap"))
			return;
		auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
		VERIFY_ECONOMY(PC && PC->GetPawn() && Cast<ARTSHUD>(PC->GetHUD()));
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		auto* Cmd = PC->FindComponentByClass<URTSCommandComponent>();
		auto* Sel = PC->FindComponentByClass<URTSSelectionComponent>();
		VERIFY_ECONOMY(P && Cmd && Sel && P->GetCurrentPopulation() == 4);
		auto Later = [World](float Seconds, TFunction<void()> Work)
		{
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, MoveTemp(Work), Seconds, false);
		};

		ARTSFoundation* Base = nullptr;
		for (TActorIterator<ARTSFoundation> It(World); It; ++It)
			if (PC->CanControlActor(*It))
				Base = *It;
		VERIFY_ECONOMY(Base && P->GetCivilianPopulation() == 4 && P->GetTotalPopulation() == 8 &&
		               P->GetResources() == 120);

		auto* Build = PC->FindComponentByClass<URTSPlacementComponent>();
		ARTSUnit* First = nullptr;
		TArray<ARTSUnit*> People;
		for (TActorIterator<ARTSUnit> It(World); It; ++It)
		{
			if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Worker)
				First = *It;
			if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Civilian)
				People.Add(*It);
		}
		VERIFY_ECONOMY(Build && First && People.Num() == 4);

		VERIFY_ECONOMY(P->EconomyRules() != GetDefault<URTSEconomyRules>() && P->EconomyRules()->Recipes.Num() == 12);
		VERIFY_ECONOMY(!P->Exchange(FRTSBundle(1, 13), FRTSBundle(0, 0, 1)) && P->GetResources() == 120);
		VERIFY_ECONOMY(!P->Exchange(FRTSBundle(1), FRTSBundle(0, 300)) && P->GetResources() == 120);
		VERIFY_ECONOMY(Base->TryTrainUnit(P, ERTSUnitType::Soldier) == ERTSTrainResult::Success);
		VERIFY_ECONOMY(P->Inventory().Metal == 10 && Base->TryCancelTraining(P, Base->GetQueueSnapshot()[0].OrderId));
		VERIFY_ECONOMY(P->Inventory().Metal == 12 && P->GetResources() == 120);
		AResourceNode* Rich = nullptr;
		bool Infinite = false;
		for (TActorIterator<AResourceNode> It(World); It; ++It)
			if (!It->IsPlanterSite())
			{
				if (It->RemainingOre() == 300)
					Rich = *It;
				if (It->RemainingOre() < 0)
					Infinite = true;
			}
		VERIFY_ECONOMY(Infinite && Rich);
		Rich->Deposit = 2;
		FActorSpawnParameters Params;
		Params.Owner = Rich;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Mine = World->SpawnActor<AExtractor>(Rich->GetActorLocation(), FRotator::ZeroRotator, Params);
		VERIFY_ECONOMY(Mine && Mine->InitializeExtractor(P, 3, .25f));
		Later(.75f,
		      [=]()
		      {
			      VERIFY_ECONOMY(Rich->RemainingOre() == 0 && P->GetResources() == 122);
			      Mine->Destroy();
		      });
		Later(1.f,
		      [=]()
		      {
			      P->AddResources(400);
			      auto Place = [=](int Index, FVector Point)
			      {
				      Sel->SelectActor(First, false);
				      return Build->PlaceAt(Index, Point, 0);
			      };
			      FVector A(110, -675, 0), B(100, 670, 0), C(650, -650, 0);
			      auto* Temp = Place(8, A);
			      VERIFY_ECONOMY(Temp && P->Reserved().Metal == 5 && !P->CanPay(FRTSBundle(0, 8)));
			      Temp->Destroy();
			      VERIFY_ECONOMY(P->Reserved().Empty());
			      auto* Furnace = Cast<ARTSFoundry>(Place(6, A));
			      VERIFY_ECONOMY(IsValid(Furnace));
			      Later(26,
			            [=]()
			            {
				            VERIFY_ECONOMY(IsValid(Furnace) && Furnace->IsBuilt() && P->Inventory().Metal >= 14);
				            auto* Smelt = Furnace->GetProduction();
				            Smelt->NextRecipe();
				            VERIFY_ECONOMY(!Smelt->Blocked().IsEmpty());
				            auto* Pump = Cast<ARTSPump>(Place(7, B));
				            VERIFY_ECONOMY(IsValid(Pump));
				            Later(27,
				                  [=]()
				                  {
					                  VERIFY_ECONOMY(IsValid(Pump) && Pump->IsBuilt() && P->Inventory().Water > 0 &&
					                                 Smelt->Blocked().IsEmpty());
					                  auto* Work = Cast<ARTSWorkshop>(Place(8, C));
					                  VERIFY_ECONOMY(IsValid(Work));
					                  Later(25,
					                        [=]()
					                        {
						                        VERIFY_ECONOMY(IsValid(Work) && Work->IsBuilt() &&
						                                       !Work->GetProduction()->Blocked().IsEmpty());
						                        VERIFY_ECONOMY(P->Grid().Demand == 33 &&
						                                       FMath::IsNearlyEqual(P->Grid().Factor(), 30.f / 33.f));
						                        Smelt->TogglePaused();
						                        VERIFY_ECONOMY(P->Grid().Demand == 21);
						                        Smelt->TogglePaused();
						                        VERIFY_ECONOMY(Work->Assign(People[0], P));
						                        Sel->SelectActor(Work, false);
						                        Later(
						                            22,
						                            [=]()
						                            {
							                            VERIFY_ECONOMY(Work->Staff() == 1 && P->Inventory().Parts >= 2);
							                            if (!FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
								                            FScreenshotRequest::RequestScreenshot(
								                                FPaths::ConvertRelativePathToFull(
								                                    FPaths::ProjectSavedDir() / TEXT("Industry15.png")),
								                                true, false);
							                            Later(1,
							                                  [=]()
							                                  {
								                                  Work->Withdraw();
								                                  VERIFY_ECONOMY(Work->Staff() == 0);
								                                  Work->Destroy();
								                                  auto* Gen = Cast<ARTSGenerator>(Place(9, C));
								                                  VERIFY_ECONOMY(IsValid(Gen));
								                                  Later(22,
								                                        [=]()
								                                        {
									                                        VERIFY_ECONOMY(IsValid(Gen) &&
									                                                       Gen->IsBuilt() &&
									                                                       P->Grid().Supply == 70);
									                                        Gen->Destroy();
									                                        auto* Warehouse =
									                                            Cast<ARTSWarehouse>(Place(10, C));
									                                        VERIFY_ECONOMY(IsValid(Warehouse));
									                                        Later(22,
									                                              [=]()
									                                              {
										                                              VERIFY_ECONOMY(
										                                                  IsValid(Warehouse) &&
										                                                  Warehouse->IsBuilt() &&
										                                                  P->Capacity().Ore == 1500 &&
										                                                  P->Grid().Supply == 30);
										                                              P->AddResources(
										                                                  1200 - P->GetResources());
										                                              Warehouse->Destroy();
										                                              VERIFY_ECONOMY(
										                                                  P->Capacity().Ore == 1000 &&
										                                                  P->GetResources() == 1200 &&
										                                                  !P->Exchange({},
										                                                               FRTSBundle(1)));
										                                              UE_LOG(LogTemp, Display,
										                                                     TEXT("EconomyCheck PASS"));
										                                              FPlatformMisc::RequestExit(false);
									                                              });
								                                        });
							                                  });
						                            });
					                        });
				                  });
			            });
		      });
	}
};
#undef VERIFY_ECONOMY
static FAutoConsoleCommandWithWorld EconomyCheck(
    TEXT("Frontier.CheckEconomy"), TEXT("Standalone economy checks"),
    FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSEconomyCheck::Run));
#endif
