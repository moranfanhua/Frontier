#if WITH_DEV_AUTOMATION_TESTS
#include "RTSArmyFixture.h"
#include "EngineUtils.h"
#include "Player/RTSPlayerController.h"
#include "Player/RTSSelectionComponent.h"
#include "Units/RTSUnit.h"
#include "Match/RTSOwnershipComponent.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "HAL/IConsoleManager.h"
#include "UnrealClient.h"
#include "InputKeyEventArgs.h"
#define ARMY(C)                                                                                                        \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!(C))                                                                                                      \
		{                                                                                                              \
			UE_LOG(LogTemp, Error, TEXT("ArmyCheck FAIL %s"), TEXT(#C));                                               \
			FPlatformMisc::RequestExitWithStatus(false, 1);                                                            \
			return;                                                                                                    \
		}                                                                                                              \
	} while (false)
void FRTSArmyCheck::Run(UWorld* W)
{
	if (!W || GIsEditor || W->GetNetMode() != NM_Standalone ||
	    !FParse::Param(FCommandLine::Get(), TEXT("FrontierArmyTest")) || W->GetMapName() != TEXT("RTSTestMap"))
		return;
	using T = ERTSUnitType;
	auto* PC = W->GetFirstPlayerController<ARTSPlayerController>();
	auto* P = PC->GetPlayerState<ARTSPlayerState>();
	auto* R = P->GetResearch();
	auto* C = URTSUnitCatalog::Get();
	ARMY(C && C->Units.Num() == 14);
	for (const auto& D : C->Units)
	{
		ARMY(D && D->IsConfigured() && URTSUnitCatalog::Resolve(D->StableId) == D &&
		     URTSUnitCatalog::Find(D->UnitType) == D);
	}
	TActorIterator<ARTSFoundation> Base(W);
	ARMY(Base && Base->GetTrainableDefinitions().Num() == 3);
	auto* HQ = *Base;
	auto* B = Build(P, {1200, 1200, 0}, false);
	auto* F = Build(P, {1200, -1200, 0}, true);
	ARMY(B && F && !B->FindTrainableUnit(T::Heavy) && !F->FindTrainableUnit(T::Tank));
	for (auto& D : C->Units)
		for (ERTSTech Key : D->RequiresTech)
			Unlock(P, Key);
	ARMY(B->GetTrainableDefinitions().Num() == 7 && F->GetTrainableDefinitions().Num() == 3 &&
	     HQ->GetTrainableDefinitions().Num() == 4);
	ARMY(B->Duration(B->FindTrainableUnit(T::Soldier), P) <
	     HQ->Production->Duration(HQ->FindTrainableUnit(T::Soldier), P));
	const int Initial = P->Grid().Demand;
	Supply(P);
	auto Order = [P](URTSUnitProductionComponent* Q, T Type)
	{ return Q->TryTrainUnit(P, Type) == ERTSTrainResult::Success; };
	ARMY(Order(F, T::Tank) && P->GetReservedPopulation() == 2);
	auto ID = F->GetQueueSnapshot()[0].OrderId;
	ARMY(!B->TryCancelTraining(P, ID) && F->TryCancelTraining(P, ID) && P->GetReservedPopulation() == 0);
	ARMY(Order(F, T::Tank) && Order(B, T::Medic) && Order(HQ->Production, T::Engineer));
	ARMY(P->GetTotalPopulation() == 8 && P->GetReservedPopulation() == 4);
	Unlock(P, ERTSTech::Robotics);
	ARMY(F->FindTrainableUnit(T::Tank)->Crew(R) == 1);
	Unlock(P, ERTSTech::Automation);
	Unlock(P, ERTSTech::Quantum);
	Supply(P);
	ARMY(Order(F, T::ArmoredCar) && P->GetReservedPopulation() == 4);
	PC->FindComponentByClass<URTSSelectionComponent>()->SelectActor(B->GetOwner(), false);
	PC->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::B, IE_Pressed, FPlatformTime::Cycles64()));
	auto Later = [W](float Sec, TFunction<void()> Job)
	{
		FTimerHandle H;
		W->GetTimerManager().SetTimer(H, MoveTemp(Job), Sec, false);
	};
	Later(1,
	      [=]()
	      {
		      PC->InputKey(
		          FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::B, IE_Released, FPlatformTime::Cycles64()));
		      ARMY(PC->IsFoundationWindowOpen());
		      if (!FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
			      FScreenshotRequest::RequestScreenshot(
			          FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Army20.png")), true, false);
	      });
	Later(46,
	      [=]()
	      {
		      auto Find = [W](T Type) -> ARTSUnit*
		      {
			      for (TActorIterator<ARTSUnit> It(W); It; ++It)
				      if (It->GetUnitType() == Type)
					      return *It;
			      return nullptr;
		      };
		      auto* Medic = Find(T::Medic);
		      auto* Eng = Find(T::Engineer);
		      auto* Tank = Find(T::Tank);
		      auto* Car = Find(T::ArmoredCar);
		      ARMY(Medic && Eng && Tank && Car && F->GetTrainingCount() == 0);
		      ARMY(P->GetServiceCost(Tank) == 2 && P->GetServiceCost(Car) == 0 && P->GetTotalPopulation() == 8 &&
		           P->VehicleLoad() == 9 && P->Grid().Demand == Initial + 9);
		      Tank->GetHealthComponent()->ApplyDamage(80);
		      Eng->GetHealthComponent()->ApplyDamage(40);
		      Eng->SetActorLocation(Tank->GetActorLocation() + FVector(0, 165, 0));
		      Medic->SetActorLocation(Eng->GetActorLocation() + FVector(0, 160, 0));
		      ARMY(!Medic->CanSupport(Tank) && Eng->CanSupport(Tank) && Medic->CanSupport(Eng));
		      ARMY(URTSAttackComponent::AdjustDamage(Car, Tank, 20) == 10);
		      ARMY(Eng->OrderSupport(Tank));
		      Later(2,
		            [=]()
		            {
			            ARMY(Tank->GetHealthComponent()->GetHealth() > 620 &&
			                 Eng->GetHealthComponent()->GetHealth() > 70);

			            Tank->SetActorLocation(HQ->GetUnitSpawnLocation() + FVector(100, 100, 0));
			            ARMY(HQ->TryRetire(P, Tank) && P->GetTotalPopulation() == 8 && P->VehicleLoad() == 3);
			            Car->SetActorLocation(HQ->GetUnitSpawnLocation() + FVector(0, -170, 0));
			            ARMY(HQ->TryRetire(P, Car));
			            ARMY(P->VehicleLoad() == 0 && P->GetTotalPopulation() == 8);
			            ARTSPlayerState* Enemy = nullptr;
			            for (TActorIterator<ARTSUnit> It(W); It; ++It)
				            if (auto* Team = It->FindComponentByClass<URTSOwnershipComponent>();
				                Team && Team->HasValidPlayer() && !Team->IsFriendlyTo(P))
				            {
					            Enemy = Team->GetOwningPlayerState();
					            break;
				            }
			            ARMY(Enemy);
			            auto Spawn = [W](T Type, ARTSPlayerState* Team, FVector Pos)
			            {
				            auto* D = URTSUnitCatalog::Find(Type);
				            auto* U = W->SpawnActor<ARTSUnit>(D->UnitClass, Pos, FRotator::ZeroRotator);
				            if (U && U->ApplyUnitDefinition(D))
					            U->FindComponentByClass<URTSOwnershipComponent>()->AssignToPlayer(Team);
				            return U;
			            };
			            auto* Gun = Spawn(T::Howitzer, P, {1450, 2000, 100});
			            auto* Target = Spawn(T::Tank, Enemy, {2250, 2000, 100});
			            auto* Near = Spawn(T::Tank, Enemy, {1650, 2000, 100});
			            auto* Second = Spawn(T::Tank, Enemy, {2250, 2160, 100});
			            auto* Friendly = Spawn(T::Tank, P, {2250, 1840, 100});
			            ARMY(Gun && Target && Near && Second && Friendly);
			            Friendly->SetStance(ERTSStance::Passive);
			            auto* Attack = Gun->FindComponentByClass<URTSAttackComponent>();
			            ARMY(Attack && !Attack->CanAcquire(Near) && Attack->CanAcquire(Target));
			            Gun->SetStance(ERTSStance::Hold);
			            Later(.7f,
			                  [=]()
			                  {
				                  ARMY(Attack->AutoOrder && Attack->GetTarget() == Target);
				                  Gun->SetStance(ERTSStance::Passive);
				                  ARMY(!Attack->GetTarget() && Attack->TryAttack(Target));
				                  Later(8.f,
				                        [=]()
				                        {
					                        ARMY(Target->GetHealthComponent()->GetHealth() == 596 &&
					                             Second->GetHealthComponent()->GetHealth() == 648 &&
					                             Friendly->GetHealthComponent()->GetHealth() == 700 &&
					                             Near->GetHealthComponent()->GetHealth() == 700);
					                        UE_LOG(LogTemp, Display, TEXT("ArmyCheck PASS"));
					                        FPlatformMisc::RequestExit(false);
				                        });
			                  });
		            });
	      });
}
#undef ARMY
static FAutoConsoleCommandWithWorld ArmyCommand(TEXT("Frontier.CheckArmy"), TEXT("Check military production"),
                                                FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSArmyCheck::Run));
#endif
