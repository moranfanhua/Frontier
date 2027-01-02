#if WITH_DEV_AUTOMATION_TESTS
#include "Match/RTSSession.h"
#include "RTSArmyFixture.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSThreatDirector.h"
#include "Match/RTSVictory.h"
#include "Match/RTSPopulationGrowthComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSConstructionSite.h"
#include "Combat/RTSHealthComponent.h"
#include "Player/RTSPlayerController.h"
#include "Player/RTSPlacementComponent.h"
#include "Player/RTSSelectionComponent.h"
#include "Units/RTSUnit.h"
#include "World/RTSWorldMap.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Camera/PlayerCameraManager.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"
#define CHECK_SAVE(X)                                                                                                  \
	if (!(X))                                                                                                          \
	{                                                                                                                  \
		UE_LOG(LogTemp, Error, TEXT("Save19 FAIL %s phase=%d"), TEXT(#X), Phase);                                      \
		FPlatformMisc::RequestExitWithStatus(false, 1);                                                                \
		return false;                                                                                                  \
	}
namespace SaveTest
{
struct FRun
{
	TWeakObjectPtr<URTSGameInstance> Game;
	bool Delivered = false;
	int Population = 0;
	int Phase = 0, Ore = 0, Reserved = 0;
	float Timer = 0, Left = 0;
	double Food = 0;
	FVector PausedView;
	double PausedTime = -1;
	bool Peace = FParse::Param(FCommandLine::Get(), TEXT("Peace19"));
	bool Army = FParse::Param(FCommandLine::Get(), TEXT("Army20"));
	bool Reload = FParse::Param(FCommandLine::Get(), TEXT("Reload19"));
	void Shot(const TCHAR* Name)
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / Name),
			                                      true, false);
	}
	bool Tick(float Delta)
	{
		Timer += Delta;
		if (Timer < .6)
			return true;
		CHECK_SAVE(Game.IsValid() && Timer < 75);
		auto* S = Game.Get();
		auto* W = S->GetWorld();
		if (!W)
			return true;
		auto* PC = W->GetFirstPlayerController<ARTSPlayerController>();
		auto* Mode = W->GetAuthGameMode<ARTSGameMode>();
		if (!PC || !Mode)
			return true;
		auto* Slots = S->Saves();
		auto Step = [this]()
		{
			++Phase;
			Timer = 0;
			return true;
		};
		if (Phase == 0)
		{
			CHECK_SAVE(S->Open && S->Panel && S->Page == ERTSMenu::Home);
			if (Reload)
			{
				CHECK_SAVE(Slots->Load(TEXT("Quick")));
				Phase = 6;
				Timer = 0;
				return true;
			}
			Shot(TEXT("Main19.png"));
			return Step();
		}
		if (Phase == 1)
		{
			S->Draft = FRTSGameRules();
			S->Draft.Seed = 21;
			S->Draft.Type = ERTSMapType::Canyon;
			S->Draft.Start = Peace ? 2 : 1;
			if (Peace)
			{
				S->Draft.Hostility = 0;
				S->Draft.Relic = false;
				S->Draft.Fog = false;
			}
			S->Show(ERTSMenu::Setup);
			return Step();
		}
		if (Phase == 2)
		{
			Shot(TEXT("Setup19.png"));
			return Step();
		}
		if (Phase == 3)
		{
			S->Start(S->Draft);
			return Step();
		}
		if (!S->Running)
			return true;
		CHECK_SAVE(Mode->WorldMap.IsValid() && Mode->WorldMap->ActiveSeed == 21);
		TActorIterator<ARTSFoundation> Base(W);
		auto* P = PC->GetPlayerState<ARTSPlayerState>();
		CHECK_SAVE(Base && P);
		if (Phase == 4)
		{
			if (S->Time() < 6)
				return true;
			CHECK_SAVE(P->GetTotalPopulation() == 8);
			CHECK_SAVE(!Mode->Director->HQ.IsValid() == Peace && (!Mode->GetRelic()) == Peace);
			if (Peace)
				CHECK_SAVE(!S->Rules.Enabled(0) && !S->Rules.Enabled(2) &&
				           Mode->WorldMap->Visible(Mode->WorldMap->Layout.Relic));
			auto SendKey = [PC](FKey Key, EInputEvent Event)
			{ PC->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Key, Event, FPlatformTime::Cycles64())); };
			const FKey BuildKey = S->Settings()->Key(EKeys::B);
			if (PausedTime < 0)
			{
				S->Rate(2);
				S->Rate(0);
				CHECK_SAVE(S->Tactical && W->IsPaused());
				for (TActorIterator<ARTSUnit> It(W); It; ++It)
					if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Worker)
					{
						PC->FindComponentByClass<URTSSelectionComponent>()->SelectActor(*It, false);
						break;
					}
				PausedView = PC->PlayerCameraManager->GetCameraLocation();
				PausedTime = S->Time();
				SendKey(EKeys::W, IE_Pressed);
				SendKey(BuildKey, IE_Pressed);
				Timer = 0;
				return true;
			}
			SendKey(EKeys::W, IE_Released);
			SendKey(BuildKey, IE_Released);
			CHECK_SAVE(W->IsPaused() && S->Time() == PausedTime);
			CHECK_SAVE(!PC->PlayerCameraManager->GetCameraLocation().Equals(PausedView, 1.0));
			CHECK_SAVE(Base->TryTrainUnit(P, ERTSUnitType::Worker) == ERTSTrainResult::Success);
			auto* Placement = PC->FindComponentByClass<URTSPlacementComponent>();
			CHECK_SAVE(Placement && Placement->IsActive());
			auto* Site = Placement->PlaceAt(1, FVector(110, -675, 0) + S->Rules.Offset(), 0);
			CHECK_SAVE(Site);
			Placement->Cancel();
			if (Army)
			{
				auto* Factory = FRTSArmyCheck::Build(P, FVector(110, 950, 0) + S->Rules.Offset(), true);
				CHECK_SAVE(Factory);
				FRTSArmyCheck::Supply(P);
				CHECK_SAVE(Factory->TryTrainUnit(P, ERTSUnitType::ArmoredCar) == ERTSTrainResult::Success);
				for (TActorIterator<ARTSUnit> It(W); It; ++It)
					if (PC->CanControlActor(*It))
						It->SetStance(ERTSStance::Hold);
			}
			Base->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(17);
			if (!Peace)
			{
				CHECK_SAVE(Mode->Director->Reinforce(*Base, 1));
			}
			CHECK_SAVE(!URTSGameInstance::Allowed(W, 4));
			S->Show(ERTSMenu::Pause);
			Shot(TEXT("Battle19.png"));
			return Step();
		}
		if (Phase == 5)
		{
			float Fraction = 0;
			CHECK_SAVE(Base->TryGetFrontProgress(Fraction, Left));
			Ore = P->GetResources();
			Reserved = P->GetReservedResources();
			Food = P->GetGrowth()->GetFood();
			CHECK_SAVE(Slots->Save(TEXT("Quick")));
			CHECK_SAVE(Slots->Save(TEXT("Manual"), TEXT("测试记录")));
			FString Manual;
			for (auto& Header : Slots->List())
				if (Header.Slot.StartsWith(TEXT("Manual")))
				{
					Manual = Header.Slot;
					break;
				}
			CHECK_SAVE(!Manual.IsEmpty() && Slots->Save(Manual, TEXT("覆盖")));
			auto TestPath = FPaths::ProjectSavedDir() / TEXT("Automation/Save19") / (Manual + TEXT(".sav"));
			CHECK_SAVE(FFileHelper::SaveStringToFile(TEXT("bad"), *TestPath));
			bool Backup = false;
			for (auto& Header : Slots->List())
				if (Header.Slot == Manual)
					Backup = Header.Backup && Header.Title == TEXT("测试记录");
			CHECK_SAVE(Backup && Slots->Delete(Manual) && !Slots->Delete(TEXT("../quick")));
			for (int i = 0; i < 4; i++)
				CHECK_SAVE(Slots->Save(TEXT("Auto")));
			int N = 0;
			for (auto& H : Slots->List())
				N += H.Slot.StartsWith(TEXT("Auto"));
			CHECK_SAVE(N == 3);
			S->Show(ERTSMenu::Load);
			Shot(TEXT("Slots19.png"));
			CHECK_SAVE(Slots->Load(TEXT("Quick")));
			return Step();
		}
		if (Phase == 6)
		{
			CHECK_SAVE(S->Tactical && S->Speed == 2 && W->IsPaused() && Base->GetTrainingCount() == 1 &&
			           P->GetTotalPopulation() == 8);
			float Fraction = 0, Remaining = 0;
			CHECK_SAVE(Base->TryGetFrontProgress(Fraction, Remaining));
			if (!Reload)
				CHECK_SAVE(FMath::Abs(Remaining - Left) < .05 && P->GetResources() == Ore &&
				           P->GetReservedResources() == Reserved && P->GetGrowth()->GetFood() == Food);
			CHECK_SAVE(TActorIterator<ARTSConstructionSite>(W));
			if (Army)
			{
				TActorIterator<ARTSVehicleFactory> Factory(W);
				CHECK_SAVE(Factory && P->GetReservedPopulation() == 2);
				auto* Q = Factory->FindComponentByClass<URTSUnitProductionComponent>();
				CHECK_SAVE(Q && Q->GetTrainingCount() == 1 &&
				           Q->GetFrontDefinition()->UnitType == ERTSUnitType::ArmoredCar);
				for (TActorIterator<ARTSUnit> It(W); It; ++It)
					if (PC->CanControlActor(*It))
						CHECK_SAVE(It->Stance == ERTSStance::Hold);
			}
			if (!S->Rules.Hostility)
			{
				CHECK_SAVE(!Mode->Director->HQ.IsValid());
			}
			else
			{
				CHECK_SAVE(Mode->Director->WaveCount() == 1);
			}
			auto* HP = Base->FindComponentByClass<URTSHealthComponent>();
			CHECK_SAVE(HP->GetHealth() == HP->GetMaxHealth() - 17);
			S->Rate(3);
			return Step();
		}
		if (Phase == 7)
		{
			// Verify delivery before the restored raiders can kill a colonist.
			if (!Delivered && Base->GetTrainingCount() == 0)
			{
				CHECK_SAVE(P->GetReservedPopulation() == (Army ? 1 : 0) && P->GetTotalPopulation() == 8);
				Delivered = true;
			}
			if (S->Time() < 44)
				return true;
			CHECK_SAVE(Delivered);
			if (Army)
				CHECK_SAVE(P->VehicleLoad() == 3 && P->GetReservedPopulation() == 0);
			S->Rate(0);
			Population = P->GetTotalPopulation();
			TActorIterator<ARTSConstructionSite> Site(W);
			CHECK_SAVE(Site && Site->IsBuilt());
			CHECK_SAVE(Slots->Save(TEXT("Exit")));
			Shot(TEXT("Running19.png"));
			return Step();
		}
		if (Phase == 8)
		{
			CHECK_SAVE(Slots->Load(TEXT("Exit")));
			return Step();
		}
		if (Phase == 9)
		{
			if (Army)
				CHECK_SAVE(P->VehicleLoad() == 3 && P->GetReservedPopulation() == 0);
			CHECK_SAVE(Base->GetTrainingCount() == 0 && P->GetPopulationCap() == 18 &&
			           P->GetTotalPopulation() == Population);
			S->Show(ERTSMenu::Load);
			Shot(TEXT("Loaded19.png"));
			return Step();
		}
		if (Phase == 10)
		{
			S->Show(ERTSMenu::Settings);
			Shot(TEXT("Settings19.png"));
			return Step();
		}
		if (Phase == 11)
		{
			S->Show(ERTSMenu::Keys);
			Shot(TEXT("Keys19.png"));
			return Step();
		}
		if (Phase == 12)
		{
			S->Home();
			return Step();
		}
		return true;
	}
};
void Run(UWorld* W)
{
	if (!W || GIsEditor || !FParse::Param(FCommandLine::Get(), TEXT("FrontierSaveTest")))
		return;
	auto Test = MakeShared<FRun>();
	Test->Game = URTSGameInstance::Get(W);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
	    [Test](float Delta)
	    {
		    if (Test->Phase == 13 && Test->Game.IsValid() && Test->Game->Open && Test->Game->Page == ERTSMenu::Home)
		    {
			    UE_LOG(LogTemp, Display, TEXT("Save19 PASS"));
			    FPlatformMisc::RequestExit(false);
			    return false;
		    }
		    return Test->Tick(Delta);
	    }));
}
static FAutoConsoleCommandWithWorld C(TEXT("Frontier.CheckSave"), TEXT("Standalone session and save checks"),
                                      FConsoleCommandWithWorldDelegate::CreateStatic(&Run));
} // namespace SaveTest
#undef CHECK_SAVE
#endif
