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
#include "Player/RTSCameraPawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "World/RTSWorldImage.h"
#include "Components/CapsuleComponent.h"
#include "Player/RTSPlacementComponent.h"
#include "Player/RTSSelectionComponent.h"
#include "Units/RTSUnit.h"
#include "Combat/RTSRaiderComponent.h"
#include "Units/RTSUnitVisual.h"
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
	double MessageStart = -1;
	TWeakObjectPtr<ARTSUnit> Scout;
	FVector ScoutStart, CameraStart;
	TArray<uint8> FrozenSight;
	TWeakObjectPtr<URTSPlacementComponent> Probe;
	bool CheckedMirror = false;
	bool HasMirror(UWorld* W) const
	{
		for (TActorIterator<ARTSWorldImage> It(W); It; ++It)
			if (It->GetOwner() == Scout.Get())
				if (auto* Capsule = It->FindComponentByClass<UCapsuleComponent>();
				    Capsule && Capsule->GetComponentLocation().Equals(
				                   Scout->GetActorLocation() + FVector(RTSWorld::Side, 0, 0), 1.))
					return true;
		return false;
	}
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
			auto* Camera = Cast<ARTSCameraPawn>(PC->GetPawn());
			CHECK_SAVE(Camera);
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
				CHECK_SAVE(FMath::IsNearlyEqual(Camera->SpringArm->TargetArmLength, 3000.f));
				FrozenSight = Mode->WorldMap->Sight;
				PausedView = PC->PlayerCameraManager->GetCameraLocation();
				PausedTime = S->Time();
				SendKey(EKeys::W, IE_Pressed);
				SendKey(BuildKey, IE_Pressed);
				Timer = 0;
				return true;
			}
			CHECK_SAVE(W->IsPaused() && S->Time() == PausedTime && FrozenSight == Mode->WorldMap->Sight);
			auto* Placement = PC->FindComponentByClass<URTSPlacementComponent>();
			CHECK_SAVE(Placement && Placement->IsActive());
			const FVector ValidSpot = FVector(110, -675, 0) + S->Rules.Offset();
			if (MessageStart < 0)
			{
				SendKey(EKeys::W, IE_Released);
				SendKey(BuildKey, IE_Released);
				CHECK_SAVE(!PC->PlayerCameraManager->GetCameraLocation().Equals(PausedView, 1.0));
				Camera->ZoomCamera(FInputActionValue(-100.f));
				CHECK_SAVE(Camera->DesiredArmLength == 6000.f);
				CameraStart = Camera->GetActorLocation();
				for (TActorIterator<ARTSUnit> It(W); It; ++It)
					if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Scout)
					{
						Scout = *It;
						break;
					}
				CHECK_SAVE(Scout.IsValid());
				ScoutStart = Scout->GetActorLocation();
				Scout->SetActorLocation(FVector(200 - RTSWorld::Side * .5, 0, 100));
				Camera->SetActorLocation(FVector(RTSWorld::Side * .5 - 200, 0, CameraStart.Z));
				CHECK_SAVE(!HasMirror(W));
				// 用独立的预览组件注入固定落点，避免真实鼠标和 NullRHI 的视口差异。
				Probe = NewObject<URTSPlacementComponent>(PC);
				Probe->RegisterComponent();
				Probe->Open();
				Probe->Choose(1);
				CHECK_SAVE(Probe->Preview.IsValid());
				Probe->NextCheck = 0;
				Probe->UpdatePreviewAt(Base->GetActorLocation());
				CHECK_SAVE(!Probe->GetStatus().IsEmpty());
				Probe->UpdatePreviewAt(ValidSpot);
				CHECK_SAVE(!Probe->GetStatus().IsEmpty());
				PC->ShowFeedback(FText::FromString(TEXT("暂停计时测试")));
				MessageStart = W->GetRealTimeSeconds();
				CHECK_SAVE(PC->HasActiveFeedback());
				Timer = 0;
				return true;
			}
			const double Elapsed = W->GetRealTimeSeconds() - MessageStart;
			if (!CheckedMirror)
			{
				CHECK_SAVE(HasMirror(W) && PC->HasActiveFeedback());
				CHECK_SAVE(Camera->SpringArm->TargetArmLength > 5900.f);
				Camera->SetActorLocation(CameraStart);
				Scout->SetActorLocation(ScoutStart);
				Camera->ZoomCamera(FInputActionValue(15.f));
				CHECK_SAVE(Probe.IsValid() && Probe->Preview.IsValid());
				Probe->UpdatePreviewAt(ValidSpot);
				CHECK_SAVE(Probe->GetStatus().IsEmpty() && Probe->Preview->GetActorLocation().Equals(ValidSpot, 1.));
				Probe->Cancel();
				Probe->DestroyComponent();
				CheckedMirror = true;
				return true;
			}
			if (Elapsed < 3.4)
			{
				CHECK_SAVE(PC->HasActiveFeedback());
				return true;
			}
			if (Elapsed < 3.6)
				return true;
			CHECK_SAVE(!PC->HasActiveFeedback() && !HasMirror(W));
			UE_LOG(LogTemp, Display, TEXT("Planning PASS zoom, frozen fog, mirror, preview, feedback (%.2fs)"),
			       Elapsed);
			CHECK_SAVE(Base->TryTrainUnit(P, ERTSUnitType::Worker) == ERTSTrainResult::Success);
			auto* Site = Placement->PlaceAt(1, ValidSpot, 0);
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
			CHECK_SAVE(Mode->WorldMap->FogTexture);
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
				bool FoundInfantry = false, FoundWorker = false;
				for (TActorIterator<ARTSUnit> It(W); It; ++It)
				{
					if (PC->CanControlActor(*It) && It->GetUnitType() == ERTSUnitType::Worker)
					{
						CHECK_SAVE(It->FindComponentByClass<URTSUnitRenderer>());
						FoundWorker = true;
					}
					auto* Raider = It->FindComponentByClass<URTSRaiderComponent>();
					if (!Raider || Raider->Kind != ERTSHostile::Infantry)
						continue;
					auto& Expected = Mode->Director->Rules->Enemies[int(Raider->Kind)].VisualConfig;
					CHECK_SAVE(Expected.IsNull() && It->GetDefinition()->VisualConfig == Expected);
					CHECK_SAVE(!It->FindComponentByClass<URTSUnitRenderer>());
					FoundInfantry = true;
				}
				CHECK_SAVE(FoundInfantry && FoundWorker);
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
