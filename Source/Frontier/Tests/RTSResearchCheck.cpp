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
#include "UI/RTSResearchUI.h"

#include "Buildings/RTSBuilderComponent.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSIncomeComponent.h"
struct FRTSResearchCheck
{
	static bool Expect(bool bOK, const TCHAR* Label)
	{
		if (!bOK)
		{
			UE_LOG(LogTemp, Error, TEXT("ResearchCheck FAIL %s"), Label);
			FPlatformMisc::RequestExitWithStatus(false, 1);
		}
		else
			UE_LOG(LogTemp, Display, TEXT("ResearchCheck OK %s"), Label);
		return bOK;
	}
#define VERIFY_TECH(C)                                                                                                 \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!Expect((C), TEXT(#C)))                                                                                    \
			return;                                                                                                    \
	} while (false)

	static void Run(UWorld* World)
	{
		if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
		    !FParse::Param(FCommandLine::Get(), TEXT("FrontierResearchTest")) ||
		    World->GetMapName() != TEXT("RTSTestMap"))
			return;
		auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
		VERIFY_TECH(PC && PC->GetPawn() && Cast<ARTSHUD>(PC->GetHUD()));
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		auto* Cmd = PC->FindComponentByClass<URTSCommandComponent>();
		auto* Sel = PC->FindComponentByClass<URTSSelectionComponent>();
		VERIFY_TECH(P && Cmd && Sel && P->GetCurrentPopulation() == 4);
		auto Later = [World](float Seconds, TFunction<void()> Work)
		{
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, MoveTemp(Work), Seconds, false);
		};

		ARTSFoundation* Base = nullptr;
		for (TActorIterator<ARTSFoundation> It(World); It; ++It)
			if (PC->CanControlActor(*It))
				Base = *It;
		VERIFY_TECH(Base && P->GetCivilianPopulation() == 4 && P->GetTotalPopulation() == 8 &&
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
		VERIFY_TECH(Build && First && People.Num() == 4);

		using T = ERTSTech;
		auto* R = P->GetResearch();
		VERIFY_TECH(R && R->UsingAsset() && R->Current() == T::None && R->Rate() == 0);
		VERIFY_TECH(!R->Request(T::Cultivation));
		auto* Sample = NewObject<URTSTechnologyTree>(World);
		VERIFY_TECH(Sample->IsUsable());
		Sample->Rows[int32(T::Storage)].Parents = {T::Biosphere};
		VERIFY_TECH(!Sample->IsUsable());
		Sample->Rows[int32(T::Storage)].Parents.Reset();
		VERIFY_TECH(!Sample->IsUsable());
		VERIFY_TECH(R->Has(T::Origin) && !R->Request(T::Origin));
		VERIFY_TECH(R->Request(T::Storage) && R->Request(T::Greenhouse) && !R->Request(T::Cultivation));
		VERIFY_TECH(R->Request(T::Instruments) && R->Request(T::Cultivation) && R->Request(T::Hydro));
		VERIFY_TECH(R->Remove(T::Instruments) && R->Position(T::Hydro) < 0 && R->Position(T::Cultivation) < 0 &&
		            R->Position(T::Greenhouse) == 1);
		VERIFY_TECH(R->Remove(T::Storage) && R->EnqueuePath(T::Biosphere));
		VERIFY_TECH(R->Position(T::Instruments) >= 0 && R->Position(T::Housing) >= 0 && R->Orders().Num() == 10);
		VERIFY_TECH(R->Remove(T::Storage) && R->Position(T::Biosphere) < 0);
		VERIFY_TECH(R->Remove(T::Instruments) && R->Remove(T::Housing) && R->EnqueuePath(T::Cultivation));
		VERIFY_TECH(R->Remove(T::Storage) && R->Remove(T::Instruments) && R->Current() == T::None);
		VERIFY_TECH(R->EnqueuePath(T::Greenhouse));
		VERIFY_TECH(!R->Request(T::Cultivation, true) && R->Remove(T::Storage) && R->Current() == T::None);
		VERIFY_TECH(R->Request(T::Instruments) && R->Request(T::Network) && !R->Request(T::Instruments));
		Sel->SelectActor(First, false);
		FVector Spot(110, -675, 0);
		VERIFY_TECH(!Build->PlaceAt(3, Spot, 0) && !Build->PlaceAt(4, Spot, 0) && !Build->PlaceAt(5, Spot, 0));
		auto* Lab = Cast<ARTSResearchLab>(Build->PlaceAt(2, Spot, 0));
		VERIFY_TECH(Lab && !Lab->Assign(People[0], P));
		auto Shot = [](const TCHAR* File)
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("ResearchShot")))
				FScreenshotRequest::RequestScreenshot(
				    FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), File)), true, false);
		};

		// 后半程复用同一块空地。前一座验收完再拆除，等导航更新后放下一座。
		auto VerifyTower = [=]()
		{
			Sel->SelectActor(First, false);
			auto* Tower = Cast<ARTSTower>(Build->PlaceAt(5, Spot, 0));
			VERIFY_TECH(Tower != nullptr);
			Later(19,
			      [=]()
			      {
				      VERIFY_TECH(IsValid(Tower) && Tower->IsBuilt() && Tower->Upgrade(P));
				      Sel->SelectActor(Tower, false);
				      Shot(TEXT("Tower13.png"));
				      Later(.5f,
				            []()
				            {
					            UE_LOG(LogTemp, Display, TEXT("ResearchCheck PASS"));
					            FPlatformMisc::RequestExit(false);
				            });
			      });
		};
		auto VerifyHouse = [=]()
		{
			auto* House = Cast<ARTSHouse>(Build->PlaceAt(1, Spot, 0));
			VERIFY_TECH(House != nullptr);
			Later(16,
			      [=]()
			      {
				      VERIFY_TECH(IsValid(House) && House->IsBuilt() && P->GetPopulationCap() == 20);
				      Sel->SelectActor(House, false);
				      PC->UpgradeSelected();
				      VERIFY_TECH(P->GetPopulationCap() == 24);
				      House->Destroy();
				      VERIFY_TECH(P->GetPopulationCap() == 12);
				      Later(.5f, VerifyTower);
			      });
		};
		auto VerifyGreenhouse = [=]()
		{
			auto* Greenhouse = Cast<ARTSGreenhouse>(Build->PlaceAt(3, Spot, 0));
			VERIFY_TECH(Greenhouse != nullptr);
			Later(20,
			      [=]()
			      {
				      VERIFY_TECH(IsValid(Greenhouse) && Greenhouse->IsBuilt() && Greenhouse->GetIncomeAmount() == 4 &&
				                  Greenhouse->GetProduction()->Yield() == 7 && Greenhouse->GetBuildCost() == 52);
				      Greenhouse->GetProduction()->TogglePaused();
				      VERIFY_TECH(Greenhouse->Upgrade(P) && Greenhouse->GetIncomeAmount() == 6 &&
				                  Greenhouse->GetProduction()->Yield() == 9 && Greenhouse->GetProduction()->IsPaused());
				      Greenhouse->Destroy();
				      Later(.5f, VerifyHouse);
			      });
		};
		auto VerifyStore = [=]()
		{
			Build->Cancel();
			auto* Store = Cast<ARTSGranary>(Build->PlaceAt(4, Spot, 0));
			VERIFY_TECH(Store && Store->GetBuildSeconds() == 9);
			Later(16,
			      [=]()
			      {
				      VERIFY_TECH(IsValid(Store) && Store->IsBuilt() && P->GetGrowth()->GetFoodCap() == 350);
				      VERIFY_TECH(Store->Upgrade(P) && P->GetGrowth()->GetFoodCap() == 500);
				      Store->Destroy();
				      VERIFY_TECH(P->GetGrowth()->GetFoodCap() == 200);
				      Later(.5f, VerifyGreenhouse);
			      });
		};
		Later(26,
		      [=]()
		      {
			      VERIFY_TECH(IsValid(Lab) && Lab->IsBuilt() && R->Points(T::Instruments) == 0 && !Lab->Upgrade(P));
			      VERIFY_TECH(!Lab->Assign(First, P));
			      VERIFY_TECH(Lab->Assign(People[0], P) && P->AvailableCivilians() == 3);
			      People[0]->MoveToLocationCommand(FVector(100, 100, 0));
			      VERIFY_TECH(Lab->Incoming() == 0 && P->AvailableCivilians() == 4);
			      Sel->SelectActor(People[0], false);
			      VERIFY_TECH(Cmd->HandleContextCommand(Lab, Spot, *Sel) == ERTSContextResult::MoveIssued);
			      VERIFY_TECH(Lab->Assign(People[1], P) && Lab->Assign(People[2], P) && !Lab->Assign(People[3], P));
			      VERIFY_TECH(P->AvailableCivilians() == 1 && P->GetTotalPopulation() == 8);
			      P->AddResources(600);
			      VERIFY_TECH(P->Exchange({}, FRTSBundle(0, 0, 1)));
			      Sel->SelectActor(First, false);
			      auto* Other = Cast<ARTSResearchLab>(Build->PlaceAt(2, FVector(100, 670, 0), 0));
			      VERIFY_TECH(Other != nullptr);
			      Later(9,
			            [=]()
			            {
				            VERIFY_TECH(Lab->Staff() == 3 && R->Rate() == 3 && People[0]->IsHidden() &&
				                        !People[0]->GetActorEnableCollision());
				            VERIFY_TECH(R->Points(T::Instruments) > 0 && R->Points(T::Instruments) < 40);
				            float Saved = R->Points(T::Instruments);
				            VERIFY_TECH(R->Request(T::Storage, true) && R->Current() == T::Storage);
				            PC->ToggleResearch();
				            VERIFY_TECH(PC->ResearchPanel.IsValid() && !World->IsPaused());
				            Later(2,
				                  [=]()
				                  {
					                  VERIFY_TECH(R->Points(T::Storage) > 0 && R->Points(T::Instruments) == Saved);
					                  Shot(TEXT("Research13.png"));
					                  if (FParse::Param(FCommandLine::Get(), TEXT("ResearchShot")))
					                  {
						                  Later(.2f, [=]()
						                        { VERIFY_TECH(RTSResearchUI::CheckMapInput(*PC->ResearchPanel)); });
						                  Later(.6f, [=]() { Shot(TEXT("Cross13.png")); });
					                  }
				                  });
				            Later(3,
				                  [=]()
				                  {
					                  PC->ToggleResearch();
					                  VERIFY_TECH(!PC->ResearchPanel.IsValid() && R->Remove(T::Storage) &&
					                              R->Current() == T::Instruments);
				                  });
			            });
			      Later(28,
			            [=]()
			            {
				            VERIFY_TECH(IsValid(Other) && Other->IsBuilt() && R->Has(T::Instruments));
				            int32 Before = P->GetResources();
				            VERIFY_TECH(Lab->Upgrade(P) && !Lab->Upgrade(P) && P->GetResources() == Before - 30);
				            VERIFY_TECH(Other->Assign(People[3], P) && P->AvailableCivilians() == 0);
				            VERIFY_TECH(Base->TryTrainUnit(P, ERTSUnitType::Worker) ==
				                        ERTSTrainResult::NotEnoughCivilians);
				            Later(8,
				                  [=]()
				                  {
					                  VERIFY_TECH(Other->Staff() == 1 && R->Staff() == 4 && R->Rate() > 3 &&
					                              R->Rate() < 4);
					                  float OldRate = R->Rate();
					                  int32 Funds = P->GetResources();
					                  for (int32 i = 0; i < int32(T::None); ++i)
						                  if (!R->Excluded(T(i)) && !R->Has(T(i)) && R->Position(T(i)) < 0)
							                  VERIFY_TECH(R->EnqueuePath(T(i)));
					                  for (int32 i = 0; i < 9000; ++i)
						                  R->Advance();
					                  for (int32 i = 0; i < int32(T::None); ++i)
						                  VERIFY_TECH(R->Has(T(i)) ||
						                              (R->Excluded(T(i)) && (T(i) == T::Diet || T(i) == T::Ambush)));
					                  VERIFY_TECH(R->Rate() > OldRate && R->Current() == T::None &&
					                              Funds == P->GetResources());
					                  Other->Withdraw();
					                  VERIFY_TECH(!People[3]->IsHidden() && People[3]->CanBeDamaged() &&
					                              P->AvailableCivilians() == 1);
					                  Lab->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(999);
					                  VERIFY_TECH(!IsValid(Lab) && R->Staff() == 0 && P->AvailableCivilians() == 4 &&
					                              P->GetTotalPopulation() == 8);
					                  Sel->SelectActor(First, false);
					                  Build->Open();
					                  Shot(TEXT("Catalog13.png"));
					                  Later(.5f, VerifyStore);
				                  });
			            });
		      });
	}
};
#undef VERIFY_TECH
static FAutoConsoleCommandWithWorld ResearchCheck(
    TEXT("Frontier.CheckResearch"), TEXT("Standalone technology checks"),
    FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSResearchCheck::Run));
#endif
