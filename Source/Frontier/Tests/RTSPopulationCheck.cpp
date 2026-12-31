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

namespace FrontierPopulationTest
{
static bool Expect(bool bOK, const TCHAR* Label)
{
	if (!bOK)
	{
		UE_LOG(LogTemp, Error, TEXT("PopulationCheck FAIL %s"), Label);
		FPlatformMisc::RequestExitWithStatus(false, 1);
	}
	else
		UE_LOG(LogTemp, Display, TEXT("PopulationCheck OK %s"), Label);
	return bOK;
}
#define CHECK_POP(C)                                                                                                   \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!Expect((C), TEXT(#C)))                                                                                    \
			return;                                                                                                    \
	} while (false)

static void Run(UWorld* World)
{
	if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
	    !FParse::Param(FCommandLine::Get(), TEXT("FrontierPopulationTest")) ||
	    World->GetMapName() != TEXT("RTSTestMap"))
		return;
	auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
	CHECK_POP(PC && PC->GetPawn() && Cast<ARTSHUD>(PC->GetHUD()));
	auto* P = PC->GetPlayerState<ARTSPlayerState>();
	auto* Cmd = PC->FindComponentByClass<URTSCommandComponent>();
	auto* Sel = PC->FindComponentByClass<URTSSelectionComponent>();
	CHECK_POP(P && Cmd && Sel && P->GetCurrentPopulation() == 4);
	auto Later = [World](float Seconds, TFunction<void()> Work)
	{
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, MoveTemp(Work), Seconds, false);
	};

	ARTSFoundation* Base = nullptr;
	for (TActorIterator<ARTSFoundation> It(World); It; ++It)
		if (PC->CanControlActor(*It))
			Base = *It;
	CHECK_POP(Base && P->GetCivilianPopulation() == 4 && P->GetTotalPopulation() == 8 && P->GetResources() == 120);
	for (int32 i = 0; i < 4; ++i)
		CHECK_POP(Base->AddCivilian(P));
	CHECK_POP(!Base->AddCivilian(P) && P->GetTotalPopulation() == 12);
	TArray<ARTSUnit*> People;
	for (TActorIterator<ARTSUnit> It(World); It; ++It)
		if (It->GetUnitType() == ERTSUnitType::Civilian)
		{
			CHECK_POP(PC->CanControlActor(*It) && !It->HasAbility(ERTSUnitAbility::Attack) &&
			          !It->HasAbility(ERTSUnitAbility::BuildExtractor));
			People.Add(*It);
			Sel->SelectActor(*It, true);
		}
	CHECK_POP(People.Num() == 8 && Sel->GetUnits().Num() == 8);
	auto* Def = Base->FindTrainableUnit(ERTSUnitType::Worker);
	CHECK_POP(Def != nullptr);
	// 此独立进程只修改内存中的资产，退出前恢复配置。
	const float OldTime = Def->TrainingTime;
	Def->TrainingTime = 0.5f;
	Def->PopulationCost = 8;
	auto Train = [=]() { return Base->TryTrainUnit(P, ERTSUnitType::Worker); };
	CHECK_POP(Train() == ERTSTrainResult::Success && P->GetTotalPopulation() == 12 && P->GetReservedPopulation() == 8);
	CHECK_POP(Sel->GetUnits().IsEmpty() && Train() == ERTSTrainResult::NotEnoughCivilians && P->GetResources() == 95);
	for (auto* Person : People)
		CHECK_POP(Person->IsHidden() && !PC->CanControlActor(Person) &&
		          Person->GetHealthComponent()->ApplyDamage(999) == 0);
	auto Id = Base->GetQueueSnapshot()[0].OrderId;
	CHECK_POP(Base->TryCancelTraining(P, Id) && !Base->TryCancelTraining(P, Id) && P->GetResources() == 120);
	for (auto* Person : People)
		CHECK_POP(PC->CanControlActor(Person) && Person->GetActorEnableCollision());
	if (FParse::Param(FCommandLine::Get(), TEXT("PopulationShot")))
	{
		FScreenshotRequest::RequestScreenshot(
		    FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Population10.png"))),
		    true, false);
	}
	Def->PopulationCost = 2;
	CHECK_POP(Train() == ERTSTrainResult::Success);
	Later(1.f,
	      [=]()
	      {
		      ARTSUnit* Victim = nullptr;
		      for (TActorIterator<ARTSUnit> It(World); It; ++It)
			      if (It->GetUnitType() == ERTSUnitType::Civilian && PC->CanControlActor(*It))
			      {
				      Victim = *It;
				      break;
			      }
		      CHECK_POP(Victim != nullptr && P->GetTotalPopulation() == 12);
		      Victim->GetHealthComponent()->ApplyDamage(999);
		      CHECK_POP(P->GetTotalPopulation() == 11 && P->GetCivilianPopulation() == 5);
		      ARTSUnit* Crew = nullptr;
		      for (TActorIterator<ARTSUnit> It(World); It; ++It)
			      if (P->GetServiceCost(*It) == 2)
				      Crew = *It;
		      CHECK_POP(Crew && P->GetCivilianPopulation() == 5 && P->GetCurrentPopulation() == 6 &&
		                P->GetTotalPopulation() == 11);
		      const auto Home = Crew->GetActorLocation();
		      Crew->SetActorLocation(Home + FVector(1500, 0, 0));
		      CHECK_POP(!Base->TryRetire(P, Crew));
		      Crew->SetActorLocation(Home);
		      Sel->SelectActor(Crew, false);
		      PC->InputKey(
		          FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::R, IE_Pressed, FPlatformTime::Cycles64()));
		      Later(0.1f,
		            [=]()
		            {
			            PC->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::R, IE_Released,
			                                            FPlatformTime::Cycles64()));
			            CHECK_POP(!IsValid(Crew) && Sel->GetUnits().IsEmpty() && P->GetCivilianPopulation() == 7 &&
			                      P->GetResources() == 95 && P->GetTotalPopulation() == 11);
			            Def->PopulationCost = 0;
			            CHECK_POP(Train() == ERTSTrainResult::Success && P->GetReservedPopulation() == 0);
			            Later(1.f,
			                  [=]()
			                  {
				                  CHECK_POP(Base->GetTrainingCount() == 0 && P->GetCurrentPopulation() == 4 &&
				                            P->GetCivilianPopulation() == 7 && P->GetResources() == 70);
				                  Def->TrainingTime = OldTime;
				                  Def->PopulationCost = 1;
				                  UE_LOG(LogTemp, Display, TEXT("PopulationCheck PASS"));
				                  FPlatformMisc::RequestExit(false);
			                  });
		            });
	      });
}
#undef CHECK_POP
static FAutoConsoleCommandWithWorld CmdCheck(TEXT("Frontier.CheckPopulation"),
                                             TEXT("Dedicated RTSTestMap population check only"),
                                             FConsoleCommandWithWorldDelegate::CreateStatic(&Run));
} // namespace FrontierPopulationTest
#endif
