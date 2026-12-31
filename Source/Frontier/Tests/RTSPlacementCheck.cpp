// 在独立 RTSTestMap 进程运行，禁止在编辑器或普通对局中执行。
#if WITH_DEV_AUTOMATION_TESTS
#include "EngineUtils.h"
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

#include "Buildings/RTSBuilderComponent.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSIncomeComponent.h"
struct FRTSPlacementCheck
{
	static bool Expect(bool bOK, const TCHAR* Label)
	{
		if (!bOK)
		{
			UE_LOG(LogTemp, Error, TEXT("PlacementCheck FAIL %s"), Label);
			FPlatformMisc::RequestExitWithStatus(false, 1);
		}
		else
			UE_LOG(LogTemp, Display, TEXT("PlacementCheck OK %s"), Label);
		return bOK;
	}
#define CHECK_SITE(C)                                                                                                  \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!Expect((C), TEXT(#C)))                                                                                    \
			return;                                                                                                    \
	} while (false)

	static void Run(UWorld* World)
	{
		if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
		    !FParse::Param(FCommandLine::Get(), TEXT("FrontierPlacementTest")) ||
		    World->GetMapName() != TEXT("RTSTestMap"))
			return;
		auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
		CHECK_SITE(PC && PC->GetPawn() && Cast<ARTSHUD>(PC->GetHUD()));
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		auto* Cmd = PC->FindComponentByClass<URTSCommandComponent>();
		auto* Sel = PC->FindComponentByClass<URTSSelectionComponent>();
		CHECK_SITE(P && Cmd && Sel && P->GetCurrentPopulation() == 4);
		auto Later = [World](float Seconds, TFunction<void()> Work)
		{
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, MoveTemp(Work), Seconds, false);
		};

		ARTSFoundation* Base = nullptr;
		for (TActorIterator<ARTSFoundation> It(World); It; ++It)
			if (PC->CanControlActor(*It))
				Base = *It;
		CHECK_SITE(Base && P->GetCivilianPopulation() == 4 && P->GetTotalPopulation() == 8 && P->GetResources() == 120);

		auto* Build = PC->FindComponentByClass<URTSPlacementComponent>();
		ARTSUnit* First = nullptr;
		ARTSUnit* Other = nullptr;
		for (TActorIterator<ARTSUnit> It(World); It; ++It)
		{
			if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Worker)
				First = *It;
			if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Scout)
				Other = *It;
		}
		CHECK_SITE(Build && First && Other);
		FVector Spot(110.5, -675.25, 0);
		CHECK_SITE(!Build->PlaceAt(1, Spot, 0));
		Sel->SelectActor(First, false);
		CHECK_SITE(!Build->PlaceAt(0, Base->GetActorLocation(), 0));
		CHECK_SITE(!Build->PlaceAt(0, Base->GetUnitSpawnLocation(), 0));
		CHECK_SITE(!Build->PlaceAt(0, FVector(500000, 0, 0), 0));
		CHECK_SITE(Base->TryTrainUnit(P, ERTSUnitType::Worker) == ERTSTrainResult::Success);
		auto* Temp = Build->PlaceAt(1, Spot, 0);
		CHECK_SITE(Temp && P->GetResources() == 95 && P->GetReservedResources() == 50 && P->GetSpendable() == 45);
		CHECK_SITE(!P->TrySpendResources(46) && !Build->PlaceAt(0, Spot, 1));
		Sel->SelectActor(Temp, false);
		Build->Demolish();
		CHECK_SITE(!IsValid(Temp) && P->GetSpendable() == 95 && P->GetReservedResources() == 0);
		Sel->SelectActor(First, false);
		Other->SetActorLocation(Spot + FVector(0, 0, 90));
		auto* Site = Build->PlaceAt(1, Spot, 1);
		if (!Site)
			UE_LOG(LogTemp, Warning, TEXT("Rejected %s"), *Build->GetStatus().ToString());
		CHECK_SITE(Site != nullptr);
		CHECK_SITE(FMath::IsNearlyEqual(Site->GetActorRotation().Yaw, 90., .001));
		CHECK_SITE(FVector::Dist2D(Spot, Site->GetActorLocation()) < .01);
		auto Shot = [](const TCHAR* File)
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("PlacementShot")))
				FScreenshotRequest::RequestScreenshot(
				    FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), File)), true, false);
		};
		Later(6.f,
		      [=]()
		      {
			      CHECK_SITE(IsValid(Site) && Site->IsPaid() && Site->Fraction() > 0 && Site->Fraction() < .5 &&
			                 First->IsConstructing());
			      CHECK_SITE(P->GetResources() == 46 && P->GetReservedResources() == 0 &&
			                 FVector::Dist2D(Spot, Other->GetActorLocation()) > 140);
			      auto Saved = Site->Fraction();
			      First->MoveToLocationCommand(FVector(-300, -620, 0));
			      CHECK_SITE(!Site->IsReserved() && !First->IsConstructing());
			      Later(5.f,
			            [=]()
			            {
				            CHECK_SITE(IsValid(Site) && Site->Fraction() == Saved);
				            ARTSUnit* Second = nullptr;
				            for (TActorIterator<ARTSUnit> It(World); It; ++It)
					            if (*It != First && PC->CanControlActor(*It) &&
					                It->GetUnitType() == ERTSUnitType::Worker)
						            Second = *It;
				            CHECK_SITE(Second != nullptr);
				            Sel->SelectActor(Second, false);
				            CHECK_SITE(Cmd->HandleContextCommand(Site, Spot, *Sel) == ERTSContextResult::BuildAssigned);
				            Sel->SelectActor(First, false);
				            CHECK_SITE(Cmd->HandleContextCommand(Site, Spot, *Sel) == ERTSContextResult::NodeReserved);
				            Later(6.f,
				                  [=]()
				                  {
					                  CHECK_SITE(Second->IsConstructing() && Site->Fraction() > Saved);
					                  auto BeforeDeath = Site->Fraction();
					                  Second->GetHealthComponent()->ApplyDamage(999);
					                  CHECK_SITE(!Site->IsReserved() && Site->Fraction() == BeforeDeath);
					                  CHECK_SITE(Cmd->HandleContextCommand(Site, Spot, *Sel) ==
					                             ERTSContextResult::BuildAssigned);
				                  });
			            });
		      });
		Later(33.f,
		      [=]()
		      {
			      CHECK_SITE(IsValid(Site) && Site->IsBuilt() && P->GetPopulationCap() == 18 &&
			                 P->GetResources() == 51);
			      Build->Open();
			      CHECK_SITE(Build->IsActive());
			      Shot(TEXT("BuildMenu12.png"));
		      });
		Later(33.5f,
		      [=]()
		      {
			      Build->Choose(0);
			      Build->Rotate();
			      Build->Cancel();
			      CHECK_SITE(!Build->IsActive() && P->GetReservedResources() == 0);
			      auto* Farm = Build->PlaceAt(0, FVector(100, 670, 0), 0);
			      CHECK_SITE(Farm != nullptr);
			      Later(23.f,
			            [=]()
			            {
				            CHECK_SITE(IsValid(Farm) && Farm->IsBuilt() && Farm->GetProduction()->IsIncomeActive());
				            Sel->SelectActor(Site, false);
				            Shot(TEXT("Buildings12.png"));
				            Later(.5f,
				                  [=]()
				                  {
					                  const int32 Before = P->GetResources();
					                  for (int32 i = 0; i < 6; ++i)
						                  CHECK_SITE(Base->AddCivilian(P));
					                  CHECK_SITE(P->GetTotalPopulation() == 13);
					                  Build->Demolish();
					                  CHECK_SITE(!IsValid(Site) && P->GetPopulationCap() == 12 &&
					                             P->GetTotalPopulation() == 13 && !P->HasPopulationSpace(1));
					                  CHECK_SITE(P->GetResources() == Before);
					                  Farm->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(999);
					                  CHECK_SITE(!IsValid(Farm));
					                  UE_LOG(LogTemp, Display, TEXT("PlacementCheck PASS"));
					                  FPlatformMisc::RequestExit(false);
				                  });
			            });
		      });
	}
};
#undef CHECK_SITE
static FAutoConsoleCommandWithWorld SiteCheck(TEXT("Frontier.CheckPlacement"), TEXT("Dedicated placement checks"),
                                              FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSPlacementCheck::Run));
#endif
