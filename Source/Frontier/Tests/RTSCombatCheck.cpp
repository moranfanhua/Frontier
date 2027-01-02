// 在独立 RTSTestMap 进程运行，禁止在编辑器或普通对局中执行。
#if WITH_DEV_AUTOMATION_TESTS
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Units/RTSUnit.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSOwnershipComponent.h"
#include "Player/RTSPlayerController.h"
#include "Match/RTSPlayerState.h"
#include "Player/RTSSelectionComponent.h"
#include "Player/RTSCommandComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Combat/RTSAttackComponent.h"
#include "Buildings/RTSBuilderComponent.h"
#include "Combat/RTSGuardComponent.h"
#include "Buildings/RTSFoundation.h"
#include "UI/RTSHUD.h"
#include "Buildings/ResourceNode.h"
#include "Buildings/Extractor.h"
#include "Kismet/GameplayStatics.h"

namespace FrontierCombatTest
{
static bool Expect(bool bOK, const TCHAR* Label)
{
	if (!bOK)
	{
		UE_LOG(LogTemp, Error, TEXT("CombatCheck FAIL %s"), Label);
		FPlatformMisc::RequestExitWithStatus(false, 1);
	}
	else
		UE_LOG(LogTemp, Display, TEXT("CombatCheck OK %s"), Label);
	return bOK;
}
#define CHECK_RTS(C)                                                                                                   \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!Expect((C), TEXT(#C)))                                                                                    \
			return;                                                                                                    \
	} while (false)

static void Run(UWorld* World)
{
	if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
	    !FParse::Param(FCommandLine::Get(), TEXT("FrontierCombatTest")) || World->GetMapName() != TEXT("RTSTestMap"))
		return;
	auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
	CHECK_RTS(PC && PC->GetPawn() && Cast<ARTSHUD>(PC->GetHUD()));
	auto* P = PC->GetPlayerState<ARTSPlayerState>();
	auto* Cmd = PC->FindComponentByClass<URTSCommandComponent>();
	auto* Sel = PC->FindComponentByClass<URTSSelectionComponent>();
	CHECK_RTS(P && Cmd && Sel && P->GetCurrentPopulation() == 4);
	auto Later = [World](float Seconds, TFunction<void()> Work)
	{
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, MoveTemp(Work), Seconds, false);
	};
	auto Shot = [](const TCHAR* Name)
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("CombatShots")))
			return;
		const auto Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Combat"));
		IFileManager::Get().MakeDirectory(*Dir, true);
		FScreenshotRequest::RequestScreenshot(
		    FPaths::ConvertRelativePathToFull(FPaths::Combine(Dir, FString(Name) + TEXT(".png"))), true, false);
	};
	ARTSUnit *Worker = nullptr, *Scout = nullptr, *Guard = nullptr, *Elite = nullptr;
	ARTSFoundation* Base = nullptr;
	AResourceNode* Mine = nullptr;
	AActor* Ground = nullptr;
	TArray<ARTSUnit*> Soldiers;
	for (TActorIterator<AActor> It(World); It; ++It)
		if (It->ActorHasTag(TEXT("RTSGround")))
			Ground = *It;
	for (TActorIterator<ARTSFoundation> It(World); It; ++It)
		if (PC->CanControlActor(*It))
			Base = *It;
	for (TActorIterator<AResourceNode> It(World); It; ++It)
		if (It->GetIncomeInterval() == 4.f)
			Mine = *It;
	for (TActorIterator<ARTSUnit> It(World); It; ++It)
	{
		if (It->FindComponentByClass<URTSGuardComponent>())
		{
			if (It->GetHealthComponent()->GetMaxHealth() == 110)
				Guard = *It;
			else
				Elite = *It;
		}
		else if (PC->CanControlActor(*It))
		{
			if (It->GetUnitType() == ERTSUnitType::Worker)
				Worker = *It;
			if (It->GetUnitType() == ERTSUnitType::Scout)
				Scout = *It;
			if (It->GetUnitType() == ERTSUnitType::Soldier)
				Soldiers.Add(*It);
		}
	}
	CHECK_RTS(Base && Mine && Ground && Worker && Scout && Guard && Elite && Soldiers.Num() == 2);
	auto* A = Soldiers[0];
	auto* B = Soldiers[1];
	A->SetStance(ERTSStance::Passive);
	B->SetStance(ERTSStance::Passive);
	Worker->SetStance(ERTSStance::Passive);
	auto* Attack = A->FindComponentByClass<URTSAttackComponent>();
	auto* Defender = Guard->FindComponentByClass<URTSGuardComponent>();
	auto* GuardAttack = Guard->FindComponentByClass<URTSAttackComponent>();
	auto* HP = A->GetHealthComponent();
	auto* EnemyHP = Guard->GetHealthComponent();
	CHECK_RTS(Attack && GuardAttack && !Worker->FindComponentByClass<URTSAttackComponent>() &&
	          !Scout->FindComponentByClass<URTSAttackComponent>());
	CHECK_RTS(HP->GetMaxHealth() == 120 && Worker->GetHealthComponent()->GetMaxHealth() == 80 &&
	          Scout->GetHealthComponent()->GetMaxHealth() == 65);
	CHECK_RTS(Elite->GetHealthComponent()->GetMaxHealth() == 180 && !PC->CanControlActor(Guard));
	CHECK_RTS(Attack->CanTarget(Guard) && !Attack->CanTarget(B) && !Attack->CanTarget(Mine) && !Attack->CanTarget(A));
	CHECK_RTS(!GuardAttack->CanTarget(Elite) && !Attack->TryAttack(Worker));
	CHECK_RTS(HP->ApplyDamage(-5) == 0 && HP->Heal(5) == 0);
	UGameplayStatics::ApplyDamage(A, 15.f, PC, nullptr, nullptr);
	CHECK_RTS(HP->GetHealth() == 105 && HP->Heal(200) == 15 && HP->GetHealth() == 120);
	Sel->SelectActor(Guard, false);
	CHECK_RTS(Sel->GetUnits().IsEmpty());
	auto Order = [=](AActor* Actor) { return Cmd->HandleContextCommand(Actor, Actor->GetActorLocation(), *Sel); };
	Sel->SelectActor(Worker, false);
	Sel->SelectActor(Scout, true);
	CHECK_RTS(Order(Guard) == ERTSContextResult::NeedsAttacker);
	const FVector Home = Guard->GetActorLocation();
	const FVector Retreat = Scout->GetActorLocation();
	auto Place = [](ARTSUnit* Who, FVector At)
	{ Who->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics); };
	PC->GetPawn()->SetActorLocation(FVector(Home.X - 250, Home.Y, 0));
	Place(Scout, Home - FVector(490, 0, 0));
	Later(.65f,
	      [=]()
	      {
		      CHECK_RTS(Defender->GetGuardState() == ERTSGuardState::Chase && GuardAttack->GetTarget() == Scout);
		      Place(Scout, Retreat);
	      });
	Later(.96f, [=]() { CHECK_RTS(Defender->GetGuardState() == ERTSGuardState::Return && !GuardAttack->GetTarget()); });
	Later(2.2f,
	      [=]()
	      {
		      CHECK_RTS(Defender->GetGuardState() == ERTSGuardState::Idle &&
		                FVector::Dist2D(Home, Guard->GetActorLocation()) < 70.f);
		      Place(A, Guard->GetActorLocation() - FVector(130, 0, 0));
		      Sel->SelectActor(A, true);
		      CHECK_RTS(Order(Guard) == ERTSContextResult::AttackIssued && Attack->IsWindingUp());
		      Sel->SelectActor(A, false);
		      CHECK_RTS(Cmd->HandleContextCommand(Ground, Home - FVector(450, 0, Home.Z), *Sel) ==
		                ERTSContextResult::MoveIssued);
		      CHECK_RTS(!Attack->GetTarget() && !Attack->IsWindingUp());
	      });
	Later(3.9f,
	      [=]()
	      {
		      CHECK_RTS(EnemyHP->GetHealth() == 110);
		      Place(A, Guard->GetActorLocation() - FVector(140, 0, 0));
		      CHECK_RTS(Order(Guard) == ERTSContextResult::AttackIssued && Attack->IsWindingUp());
		      Place(A, Retreat);
	      });
	Later(5.2f,
	      [=]()
	      {
		      CHECK_RTS(EnemyHP->GetHealth() == 110);
		      Attack->StopAttack();
	      });

	// 从追击到连续挥击，检查出手次数、命中时点、守卫还击和死亡。
	auto Times = MakeShared<TArray<float>>();
	auto Hits = MakeShared<TArray<float>>();
	Later(7.5f,
	      [=]()
	      {
		      HP->Heal(120);
		      Place(A, Guard->GetActorLocation() - FVector(680, 0, 0));
		      Attack->OnAttackStarted.AddLambda([Times, World]() { Times->Add(World->GetTimeSeconds()); });
		      EnemyHP->OnHealthChanged.AddLambda([Hits, World](int32, int32, AActor*)
		                                         { Hits->Add(World->GetTimeSeconds()); });
		      CHECK_RTS(Order(Guard) == ERTSContextResult::AttackIssued && Attack->GetTarget() == Guard);
		      CHECK_RTS(Times->IsEmpty() && !Attack->IsWindingUp());
	      });
	Later(8.3f,
	      [=]()
	      {
		      CHECK_RTS(Times->Num() == 1 && Hits->IsEmpty() && EnemyHP->GetHealth() == 110);
		      CHECK_RTS(Attack->IsWindingUp() && A->GetUnitState() == ERTSUnitState::Attacking);
		      CHECK_RTS(Order(Guard) == ERTSContextResult::AttackIssued && Times->Num() == 1);
		      Shot(TEXT("Windup"));
	      });
	Later(10.95f,
	      [=]()
	      {
		      UE_LOG(LogTemp, Display, TEXT("CombatCheck swings=%d hits=%d hp=%d enemy=%d"), Times->Num(), Hits->Num(),
		             HP->GetHealth(), EnemyHP->GetHealth());
		      CHECK_RTS(Times->Num() >= 2 && Hits->Num() == 2 && EnemyHP->GetHealth() == 60 && HP->GetHealth() < 120);
		      CHECK_RTS(FMath::IsNearlyEqual((*Times)[1] - (*Times)[0], 1.5f, .04f));
		      CHECK_RTS(FMath::IsNearlyEqual((*Hits)[0] - (*Times)[0], .867f, .04f));
		      Shot(TEXT("Duel"));
	      });
	Later(12.1f,
	      [=]()
	      {
		      Place(B, Guard->GetActorLocation() + FVector(0, 140, 0));
		      Sel->SelectActor(B, true);
		      CHECK_RTS(Order(Guard) == ERTSContextResult::AttackIssued && Sel->GetUnits().Num() == 2);
	      });
	Later(12.55f, [=]() { Shot(TEXT("Assist")); });
	TWeakObjectPtr<ARTSUnit> DeadGuard = Guard;
	Later(13.75f,
	      [=]()
	      {
		      CHECK_RTS(DeadGuard.IsValid() && Guard->IsDead() && Defender->GetGuardState() == ERTSGuardState::Dead);
		      CHECK_RTS(!Guard->GetActorEnableCollision() && !Attack->GetTarget() && !Attack->CanTarget(Guard));
		      CHECK_RTS(EnemyHP->Heal(500) == 0 && EnemyHP->ApplyDamage(50) == 0);
		      Shot(TEXT("Dead"));
	      });
	Later(15.6f,
	      [=]()
	      {
		      CHECK_RTS(!DeadGuard.IsValid() && P->GetCurrentPopulation() == 4);
		      Sel->SelectActor(B, false);
		      Sel->SelectActor(Worker, true);
		      B->GetHealthComponent()->ApplyDamage(999);
		      CHECK_RTS(B->IsDead() && !PC->CanControlActor(B) && P->GetCurrentPopulation() == 3);
		      CHECK_RTS(Sel->GetUnits().Num() == 1 && Sel->GetUnits()[0].Get() == Worker);
		      CHECK_RTS(!P->RegisterPopulationUnit(B));
		      P->UnregisterPopulationUnit(B);
		      CHECK_RTS(P->GetCurrentPopulation() == 3);
		      PC->GetPawn()->SetActorLocation(Mine->GetActorLocation());
		      CHECK_RTS(Order(Mine) == ERTSContextResult::BuildAssigned);
	      });
	Later(21.f,
	      [=]()
	      {
		      CHECK_RTS(P->GetCurrentPopulation() == 3 && Worker->IsConstructing() && Mine->IsReserved());
		      Worker->GetHealthComponent()->ApplyDamage(500);
		      CHECK_RTS(Worker->IsDead() && !Worker->IsConstructing() && !Mine->IsReserved() &&
		                Sel->GetUnits().IsEmpty());
		      CHECK_RTS(P->GetCurrentPopulation() == 2 && !Worker->GetActorEnableCollision());
		      CHECK_RTS(Cmd->IssueTrainCommand(Base, ERTSUnitType::Worker) == ERTSTrainResult::Success);
	      });
	Later(34.f,
	      [=]()
	      {
		      CHECK_RTS(!Mine->IsBuilt() && !Mine->IsReserved() && P->GetCurrentPopulation() == 3);
		      ARTSUnit* NewWorker = nullptr;
		      for (TActorIterator<ARTSUnit> It(World); It; ++It)
			      if (It->GetUnitType() == ERTSUnitType::Worker)
				      NewWorker = *It;
		      CHECK_RTS(NewWorker && NewWorker->GetHealthComponent()->GetHealth() == 80);
		      Sel->SelectActor(NewWorker, false);
		      CHECK_RTS(Order(Mine) == ERTSContextResult::BuildAssigned);
	      });
	// 临时敌兵必须自己走到基地外沿才能命中，死亡后不得再结算下一击。
	Later(39.f,
	      [=]()
	      {
		      auto* Stats = Base->FindTrainableUnit(ERTSUnitType::Soldier);
		      CHECK_RTS(IsValid(Stats));
		      auto* Raider = World->SpawnActor<ARTSUnit>(
		          Stats->UnitClass, Base->GetActorLocation() + FVector(0, -1050, 100), FRotator::ZeroRotator);
		      CHECK_RTS(Raider && Raider->ApplyUnitDefinition(Stats));
		      Raider->FindComponentByClass<URTSOwnershipComponent>()->AssignToPlayer(
		          Elite->FindComponentByClass<URTSOwnershipComponent>()->GetOwningPlayerState());
		      auto* Swing = Raider->FindComponentByClass<URTSAttackComponent>();
		      auto* BuildingHP = Base->FindComponentByClass<URTSHealthComponent>();
		      CHECK_RTS(Swing && BuildingHP && Swing->TryAttack(Base) && !Swing->IsWindingUp());
		      Swing->OnAttackStarted.AddLambda(
		          [=]()
		          {
			          if (BuildingHP->GetHealth() < 600)
				          Raider->GetHealthComponent()->ApplyDamage(999);
		          });
		      TWeakObjectPtr<ARTSUnit> WeakRaider = Raider;
		      Later(9.f, [=]() { CHECK_RTS(!WeakRaider.IsValid() && BuildingHP->GetHealth() == 575); });
	      });
	Later(53.f,
	      [=]()
	      {
		      CHECK_RTS(Mine->IsBuilt());
		      AExtractor* Facility = nullptr;
		      for (TActorIterator<AExtractor> It(World); It; ++It)
			      if (It->GetOwner() == Mine)
				      Facility = *It;
		      CHECK_RTS(Facility && Facility->FindComponentByClass<URTSHealthComponent>()->GetHealth() == 180);
		      auto* BuildingHP = Facility->FindComponentByClass<URTSHealthComponent>();
		      CHECK_RTS(Order(Facility) == ERTSContextResult::NodeBuilt);
		      CHECK_RTS(BuildingHP->ApplyDamage(75) == 75 && BuildingHP->GetHealth() == 105);
		      CHECK_RTS(Order(Facility) == ERTSContextResult::MoveIssued);
		      CHECK_RTS(BuildingHP->GetHealth() == 113);
		      Shot(TEXT("Facility"));
		      Later(.6f,
		            [=]()
		            {
			            BuildingHP->ApplyDamage(999);
			            CHECK_RTS(!Mine->IsBuilt());
			            CHECK_RTS(Order(Mine) == ERTSContextResult::BuildAssigned && Mine->IsReserved());
		            });
	      });
	Later(55.f,
	      [=]()
	      {
		      auto* BuildingHP = Base->FindComponentByClass<URTSHealthComponent>();
		      CHECK_RTS(BuildingHP && BuildingHP->GetMaxHealth() == 600);
		      Sel->SelectActor(Base, false);
		      const int32 Before = P->GetResources();
		      CHECK_RTS(Cmd->IssueTrainCommand(Base, ERTSUnitType::Scout) == ERTSTrainResult::Success);
		      CHECK_RTS(P->GetReservedPopulation() == 1 && P->GetResources() == Before - 20);
		      BuildingHP->ApplyDamage(999);
		      CHECK_RTS(!IsValid(Base) && P->GetReservedPopulation() == 0 && P->GetResources() == Before &&
		                P->GetCivilianPopulation() == 3 && !Sel->GetNonUnit());
		      UE_LOG(LogTemp, Display, TEXT("CombatCheck PASS"));
		      FPlatformMisc::RequestExit(false);
	      });
}
#undef CHECK_RTS
static FAutoConsoleCommandWithWorld CmdCheck(TEXT("Frontier.CheckCombat"),
                                             TEXT("Dedicated RTSTestMap combat check only"),
                                             FConsoleCommandWithWorldDelegate::CreateStatic(&Run));
} // namespace FrontierCombatTest
#endif
