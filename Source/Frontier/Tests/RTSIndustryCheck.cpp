// 在独立 RTSTestMap 进程运行，禁止在编辑器或普通对局中执行。
#if WITH_DEV_AUTOMATION_TESTS
#include "EngineUtils.h"
#include "Widgets/SWidget.h"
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
struct FRTSIndustryCheck
{
	static bool Expect(bool bOK, const TCHAR* Label)
	{
		if (!bOK)
		{
			UE_LOG(LogTemp, Error, TEXT("IndustryCheck FAIL %s"), Label);
			FPlatformMisc::RequestExitWithStatus(false, 1);
		}
		else
			UE_LOG(LogTemp, Display, TEXT("IndustryCheck OK %s"), Label);
		return bOK;
	}
#define VERIFY_INDUSTRY(C)                                                                                             \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!Expect((C), TEXT(#C)))                                                                                    \
			return;                                                                                                    \
	} while (false)

	static void Run(UWorld* World)
	{
		if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
		    !FParse::Param(FCommandLine::Get(), TEXT("FrontierIndustryTest")) ||
		    World->GetMapName() != TEXT("RTSTestMap"))
			return;
		auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
		VERIFY_INDUSTRY(PC && PC->GetPawn() && Cast<ARTSHUD>(PC->GetHUD()));
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		auto* Cmd = PC->FindComponentByClass<URTSCommandComponent>();
		auto* Sel = PC->FindComponentByClass<URTSSelectionComponent>();
		VERIFY_INDUSTRY(P && Cmd && Sel && P->GetCurrentPopulation() == 4);
		auto Later = [World](float Seconds, TFunction<void()> Work)
		{
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, MoveTemp(Work), Seconds, false);
		};

		ARTSFoundation* Base = nullptr;
		for (TActorIterator<ARTSFoundation> It(World); It; ++It)
			if (PC->CanControlActor(*It))
				Base = *It;
		VERIFY_INDUSTRY(Base && P->GetCivilianPopulation() == 4 && P->GetTotalPopulation() == 8 &&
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
		VERIFY_INDUSTRY(Build && First && People.Num() == 4);

		using T = ERTSTech;
		auto* R = P->GetResearch();
		VERIFY_INDUSTRY(R && R->UsingAsset() && int(T::None) == 81);
		VERIFY_INDUSTRY(!Base->FindTrainableUnit(ERTSUnitType::Heavy) &&
		                !Base->FindTrainableUnit(ERTSUnitType::Sniper));
		VERIFY_INDUSTRY(R->EnqueuePath(T::Cloning) && R->Excluded(T::Diet) && !R->EnqueuePath(T::Diet));
		VERIFY_INDUSTRY(R->Remove(T::Cloning) && !R->Excluded(T::Diet));
		R->Queue.Reset();
		ARTSCrystalNode* Node = nullptr;
		int Count = 0;
		for (TActorIterator<ARTSCrystalNode> It(World); It; ++It)
		{
			++Count;
			if (It->GetActorLocation().X < 2000)
				Node = *It;
		}
		VERIFY_INDUSTRY(Count == 2 && Node && Node->RemainingOre() == 180);
		auto* Builder = First->FindComponentByClass<URTSBuilderComponent>();
		VERIFY_INDUSTRY(Builder && !Builder->TryBuildExtractorCommand(P, Node));
		Sel->SelectActor(First, false);
		VERIFY_INDUSTRY(!Build->PlaceAt(11, FVector(110, -675, 0), 0));
		for (int i = 1; i < int(T::None); ++i)
		{
			auto Tech = T(i);
			if (Tech != T::Diet && Tech != T::Assault && Tech != T::Recovery)
				R->Progress.Add(Tech, R->Row(Tech).Cost);
		}
		VERIFY_INDUSTRY(R->Excluded(T::Assault) && !R->Request(T::Assault) && !R->EnqueuePath(T::Assault));
		VERIFY_INDUSTRY(P->Exchange({}, FRTSBundle(780, 194, 70, 160, 0, 18, 10)));
		VERIFY_INDUSTRY(Builder->TryBuildExtractorCommand(P, Node));
		auto Shot = [](const TCHAR* Name)
		{
			if (!FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
				FScreenshotRequest::RequestScreenshot(
				    FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / Name), true, false);
		};
		// 快速搭建负载，保留真实报价、结算、登记和完工回调。
		auto Plant = [=](int index, FVector point) -> ARTSConstructionSite*
		{
			auto* Site = World->SpawnActor<ARTSConstructionSite>(Build->Catalog[index], point, FRotator::ZeroRotator);
			if (!Site || !Site->Plan(P) || !P->CommitConstruction(Site))
				return nullptr;
			Site->bPaid = Site->bComplete = true;
			Site->Paint();
			P->RegisterFacility(Site);
			Site->Completed(P);
			return Site;
		};
		Later(32,
		      [=]()
		      {
			      auto* Mine = Node->GetFacility();
			      VERIFY_INDUSTRY(Mine && Node->RemainingOre() < 180 && P->Inventory().Crystal > 0);
			      VERIFY_INDUSTRY(Mine->UpgradeDrive(P) && !Mine->UpgradeDrive(P) && P->Grid().Demand == 8);
			      auto* Work = Cast<ARTSWorkshop>(Plant(8, FVector(100, 670, 0)));
			      VERIFY_INDUSTRY(Work && Work->Assign(People[0], P));
			      auto* Turbine = Plant(15, FVector(600, 670, 0));
			      VERIFY_INDUSTRY(Turbine && !Turbine->GetProduction()->Blocked().IsEmpty());
			      auto* Reactor = Plant(14, FVector(650, -650, 0));
			      auto* Purifier = Plant(12, FVector(100, -670, 0));
			      auto* Depot = Plant(16, FVector(1050, 670, 0));
			      VERIFY_INDUSTRY(Reactor && Purifier && Depot && P->Capacity().Ore == 2500);
			      auto* Purify = Purifier->GetProduction();
			      VERIFY_INDUSTRY(!Purify->CanSwitch());
			      R->Progress.Add(T::Recovery, R->Row(T::Recovery).Cost);
			      VERIFY_INDUSTRY(Purify->CanSwitch());
			      Purify->NextRecipe();
			      VERIFY_INDUSTRY(Purify->Outputs().Crystal == 1);
			      auto* Generator = Plant(9, FVector(1050, -670, 0));
			      VERIFY_INDUSTRY(Generator && P->Grid().Supply == 70);
			      Later(
			          14,
			          [=]()
			          {
				          UE_LOG(LogTemp, Display, TEXT("IndustryCheck Arrival pos %s goal %s Incoming %d"),
				                 *People[0]->GetActorLocation().ToString(), *Work->GetActorLocation().ToString(),
				                 Work->Incoming());
				          VERIFY_INDUSTRY(Work->Staff() == 1);
				          VERIFY_INDUSTRY(Work->Upgrade(P));
				          VERIFY_INDUSTRY(Work->Watts == 22 && Work->GetProduction()->Outputs().Parts == 4);
				          VERIFY_INDUSTRY(Work->Upgrade(P) && Work->Automated && Work->Staff() == 0 &&
				                          Work->Watts == 35 && !Work->Upgrade(P));
				          VERIFY_INDUSTRY(!Work->Assign(People[0], P) && Work->GetProduction()->Blocked().IsEmpty());
				          VERIFY_INDUSTRY(P->Grid().Supply == 170 && P->Inventory().Fuel == 4);
				          Turbine->GetProduction()->TogglePaused();
				          VERIFY_INDUSTRY(P->Grid().Supply == 70);
				          Turbine->GetProduction()->TogglePaused();
				          auto* Shaper = Plant(11, FVector(1520, 670, 0));
				          auto* Packager = Plant(13, FVector(1520, -670, 0));
				          VERIFY_INDUSTRY(Shaper && Packager);
				          auto* Barracks = Plant(20, FVector(900, 1350, 0));
				          VERIFY_INDUSTRY(Barracks != nullptr);
				          auto* Training = Barracks->FindComponentByClass<URTSUnitProductionComponent>();
				          VERIFY_INDUSTRY(Training != nullptr);
				          auto Before = P->Inventory();
				          VERIFY_INDUSTRY(Training->TryTrainUnit(P, ERTSUnitType::Heavy) == ERTSTrainResult::Success);
				          VERIFY_INDUSTRY(P->Inventory().Alloy == Before.Alloy - 4 &&
				                          Training->TryCancelTraining(P, Training->GetQueueSnapshot()[0].OrderId));
				          VERIFY_INDUSTRY(P->Inventory().Alloy == Before.Alloy && P->Inventory().Parts == Before.Parts);
				          VERIFY_INDUSTRY(Training->TryTrainUnit(P, ERTSUnitType::Heavy) == ERTSTrainResult::Success &&
				                          Training->TryTrainUnit(P, ERTSUnitType::Sniper) == ERTSTrainResult::Success);
				          Sel->SelectActor(Barracks, false);
				          PC->OpenFoundationWindow();
				          Later(.5f, [=]() { Shot(TEXT("Training16.png")); });
				          Later(3,
				                [=]()
				                {
					                PC->CloseFoundationWindow();
					                PC->bEconomyOpen = true;
					                Shot(TEXT("Resources16.png"));
				                });
				          if (!FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
				          {
					          auto Click = [=](float x, float y)
					          {
						          auto W = PC->ObjectiveWidget;
						          if (!W.IsValid())
							          return false;
						          const auto& G = W->GetCachedGeometry();
						          auto Pixel = G.LocalToAbsolute(FVector2f(x, y) * (G.GetLocalSize().X / 1920.f));
						          TSet<FKey> Keys;
						          FPointerEvent E(0, Pixel, Pixel, Keys, EKeys::LeftMouseButton, 0,
						                          FModifierKeysState());
						          return W->OnMouseButtonDown(G, E).IsEventHandled();
					          };
					          Later(4, [=]() { VERIFY_INDUSTRY(Click(831, 235)); });
					          Later(5, [=]() { Shot(TEXT("Production16.png")); });
					          Later(6, [=]() { VERIFY_INDUSTRY(Click(1398, 370)); });
					          Later(6.5f, [=]() { VERIFY_INDUSTRY(Click(1398, 370)); });
					          Later(7, [=]() { VERIFY_INDUSTRY(Click(946, 235)); });
					          Later(8, [=]() { Shot(TEXT("Power16.png")); });
					          Later(9, [=]() { VERIFY_INDUSTRY(Click(510, 370) && !PC->bEconomyOpen); });
				          }
				          Later(10,
				                [=]()
				                {
					                PC->bEconomyOpen = false;
					                Sel->SelectActor(Work, false);
					                Shot(TEXT("Workshop16.png"));
				                });
				          Later(32,
				                [=]()
				                {
					                VERIFY_INDUSTRY(P->Inventory().Alloy > Before.Alloy - 4 &&
					                                P->Inventory().Circuit > Before.Circuit &&
					                                P->Inventory().Parts > Before.Parts - 4);
					                int Found = 0;
					                for (TActorIterator<ARTSUnit> It(World); It; ++It)
						                if (PC->CanControlActor(*It) && (It->GetUnitType() == ERTSUnitType::Heavy ||
						                                                 It->GetUnitType() == ERTSUnitType::Sniper))
						                {
							                VERIFY_INDUSTRY(It->HasAbility(ERTSUnitAbility::Attack) &&
							                                It->HasAbility(ERTSUnitAbility::Capture));
							                ++Found;
						                }
					                VERIFY_INDUSTRY(Found == 2 && Training->GetTrainingCount() == 0);
					                Depot->Destroy();
					                VERIFY_INDUSTRY(P->Capacity().Ore == 1000);
					                UE_LOG(LogTemp, Display, TEXT("IndustryCheck PASS"));
					                FPlatformMisc::RequestExit(false);
				                });
			          });
		      });
	}
};
#undef VERIFY_INDUSTRY
static FAutoConsoleCommandWithWorld IndustryCheck(
    TEXT("Frontier.CheckIndustry"), TEXT("Standalone industrial integration checks"),
    FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSIndustryCheck::Run));
#endif
