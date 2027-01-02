#if WITH_DEV_AUTOMATION_TESTS
#include "World/RTSSpace.h"
#include "World/RTSWorldMap.h"
#include "World/RTSWorldImage.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSThreatDirector.h"
#include "Match/RTSRelic.h"
#include "Match/RTSPlayerState.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSConstructionSite.h"
#include "Combat/RTSGuardComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Combat/RTSAttackComponent.h"
#include "Player/RTSPlayerController.h"
#include "Player/RTSSelectionComponent.h"
#include "Player/RTSPlacementComponent.h"
#include "Units/RTSUnit.h"
#include "Units/RTSUnitVisual.h"
#include "GameFramework/SpringArmComponent.h"
#include "SpineSkeletonAnimationComponent.h"
#include "SpineAtlasAsset.h"
#include "SpineSkeletonDataAsset.h"
#include "Units/RTSUnitDefinition.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "HAL/IConsoleManager.h"
#include "UnrealClient.h"
#include "Engine/Texture2D.h"

namespace WorldMatchTest
{
#define VERIFY_WORLD(Expr)                                                                                             \
	if (!(Expr))                                                                                                       \
	{                                                                                                                  \
		UE_LOG(LogTemp, Error, TEXT("WorldMatch FAIL %s"), TEXT(#Expr));                                               \
		FPlatformMisc::RequestExitWithStatus(false, 1);                                                                \
		return;                                                                                                        \
	}
void Run(UWorld* World)
{
	if (!World || GIsEditor || World->GetNetMode() != NM_Standalone || World->GetMapName() != TEXT("RTSWorld") ||
	    !FParse::Param(FCommandLine::Get(), TEXT("FrontierWorldTest")))
		return;
	auto* Mode = World->GetAuthGameMode<ARTSGameMode>();
	auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
	auto* Map = RTSWorld::Map(World);
	VERIFY_WORLD(Map && PC && PC->GetPawn() && Mode && Mode->Director);
	if (FParse::Param(FCommandLine::Get(), TEXT("WorldRetryTest")))
	{
		VERIFY_WORLD(PC->IsBattlefieldLocked() && !Mode->GetRelic());
		// 只改本局副本。不可达的遗迹触发真实导航超时，跨世界检查重载结果。
		Map->Generation = DuplicateObject<URTSWorldGeneration>(Map->Generation, Map);
		Map->Generation->NavigationTimeout = 0;
		Map->Layout.Relic = FVector(0, 0, 50000);
		const bool Exhaust = FParse::Param(FCommandLine::Get(), TEXT("WorldExhaust"));
		if (Exhaust)
			Map->Generation->RetryLimit = 0;
		const int32 Expected = Map->ActiveSeed == MAX_int32 ? 1 : Map->ActiveSeed + 1;
		TWeakObjectPtr<UGameInstance> Instance = World->GetGameInstance();
		FTSTicker::GetCoreTicker().AddTicker(
		    FTickerDelegate::CreateLambda(
		        [Instance, Expected, Exhaust, Deadline = FPlatformTime::Seconds() + 90.](float)
		        {
			        auto* Next = Instance.IsValid() ? Instance->GetWorld() : nullptr;
			        auto* Game = Next ? Next->GetAuthGameMode<ARTSGameMode>() : nullptr;
			        auto* Controller = Next ? Next->GetFirstPlayerController<ARTSPlayerController>() : nullptr;
			        const bool Done = Game && Controller && (Game->GetRelic() || Next->IsPaused());
			        if (!Done && FPlatformTime::Seconds() < Deadline)
				        return true;
			        if (Done && Game->WorldMap.IsValid() &&
			            (Exhaust ? Next->IsPaused() && !Game->GetRelic() && Controller->IsBattlefieldLocked()
			                     : Game->GetRelic() && Game->WorldMap->ActiveSeed == Expected &&
			                           !Controller->IsBattlefieldLocked()))
			        {
				        UE_LOG(LogTemp, Display, TEXT("WorldRetry PASS"));
				        FPlatformMisc::RequestExit(false);
			        }
			        else
			        {
				        UE_LOG(LogTemp, Error, TEXT("WorldRetry FAIL"));
				        FPlatformMisc::RequestExitWithStatus(false, 1);
			        }
			        return false;
		        }),
		    .2f);
		return;
	}
	auto Later = [World](float Seconds, TFunction<void()> Work)
	{
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, MoveTemp(Work), Seconds, false);
	};
	if (FParse::Param(FCommandLine::Get(), TEXT("WorldShot")))
	{
		Later(10, []() { FScreenshotRequest::RequestScreenshot(TEXT("WorldBase.png"), true, false); });
		Later(18, []() { FScreenshotRequest::RequestScreenshot(TEXT("WorldSeam.png"), true, false); });
	}
	Later(14,
	      [=]()
	      {
		      TActorIterator<ARTSFoundation> Home(World);
		      auto* Player = PC->GetPlayerState<ARTSPlayerState>();
		      VERIFY_WORLD(Home && Mode->GetRelic() && Player && Player->GetCivilianPopulation() >= 4);
		      if (FParse::Param(FCommandLine::Get(), TEXT("CheckLoss")))
		      {
			      Home->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(100000);
			      VERIFY_WORLD(Mode->GetBattleResult() == ERTSBattleResult::Defeat);
			      UE_LOG(LogTemp, Display, TEXT("WorldMatch PASS defeat"));
			      FPlatformMisc::RequestExit(false);
			      return;
		      }
		      int32 Camps = 0, Nodes = 0;
		      for (TActorIterator<ARTSEnemyCamp> It(World); It; ++It)
			      ++Camps;
		      for (TActorIterator<AResourceNode> It(World); It; ++It)
			      ++Nodes;
		      VERIFY_WORLD(Mode->Director->HQ.IsValid() &&
		                   Mode->Director->HQ->GetActorLocation().Equals(Map->Layout.Headquarters));
		      VERIFY_WORLD(Camps == 3 + Mode->Director->Rules->TowerOffsets.Num() && Nodes == 7);
		      VERIFY_WORLD(Mode->Director->Rules->Borders.Num() == 1 &&
		                   Mode->Director->Rules->Borders[0] == Map->Layout.Headquarters);
		      auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		      VERIFY_WORLD(Nav);
		      int32 Samples = 0;
		      for (int32 I = 0; I < Map->Layout.Tiles.Num(); ++I)
		      {
			      if (Map->Layout.Passable(I))
				      continue;
			      FNavLocation Out;
			      if (Nav->ProjectPointToNavigation(RTSWorld::Center(I), Out, FVector(24, 24, 55)))
			      {
				      UE_LOG(LogTemp, Warning, TEXT("WorldMatch projection %s to %s"), *RTSWorld::Center(I).ToString(),
				             *Out.Location.ToString());
				      VERIFY_WORLD(false);
			      }
			      ++Samples;
		      }
		      VERIFY_WORLD(Samples > 0);
		      const FVector Exit(300, -450, 0);
		      auto Reachable = [World](FVector From, FVector To)
		      {
			      auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, From, To);
			      return Path && Path->IsValid() && !Path->IsPartial();
		      };
		      VERIFY_WORLD(Map->GroundReady() && Map->FogTexture && Map->FogTexture->GetSizeX() == RTSWorld::Cells);
		      VERIFY_WORLD(Reachable(Exit, Map->Layout.Headquarters + FVector(-850, 0, 0)));
		      const auto& Pass = Map->Layout.Pass;
		      VERIFY_WORLD(Reachable(Exit, Pass.At(-4, 0)) && Reachable(Pass.At(4, 0), Map->Layout.Relic));
		      auto* Crossing =
		          UNavigationSystemV1::FindPathToLocationSynchronously(World, Pass.At(-4, 0), Pass.At(4, 0));
		      VERIFY_WORLD(Crossing && Crossing->IsValid() && !Crossing->IsPartial() &&
		                   Crossing->GetPathLength() < 4500);
		      for (const auto& Camp : Map->Layout.Camps)
		      {
			      VERIFY_WORLD(Reachable(Camp + FVector(435, 215, 0), Exit));
			      const FRTSRaidFormation Formation{
			          Camp, RTSWorld::ShortestDelta(Camp, RTSWorld::HomeCenter).GetSafeNormal2D()};
			      for (int Lane : {0, 1})
			      {
				      const FVector Rally = Formation.Rally(Lane);
				      VERIFY_WORLD(Reachable(Rally, Exit));
				      for (int Slot = 0; Slot < 12; ++Slot)
				      {
					      FNavLocation Feet;
					      VERIFY_WORLD(
					          Nav->ProjectPointToNavigation(Formation.SpawnPoint(Slot), Feet, FVector(175, 175, 300)));
					      VERIFY_WORLD(Reachable(Feet.Location, Rally));
				      }
			      }
		      }
		      // 矿点模型会阻挡导航，按工人建造时的半径寻找可达站位。
		      for (const FVector& Node : {Map->Layout.Ore[0], Map->Layout.Crystals[0]})
		      {
			      bool Found = false;
			      for (int I = 0; I < 8 && !Found; ++I)
			      {
				      const FVector Direction =
				          (Exit - Node).GetSafeNormal2D().RotateAngleAxis(45. * I, FVector::UpVector);
				      FNavLocation Stand;
				      Found = Nav->ProjectPointToNavigation(Node + Direction * 190., Stand, FVector(30, 30, 100)) &&
				              FVector::Dist2D(Node, Stand.Location) <= 210 && Reachable(Exit, Stand.Location);
			      }
			      VERIFY_WORLD(Found);
		      }
		      UE_LOG(LogTemp, Display, TEXT("WorldMatch camp formations and near resources passed"));
		      auto* Route =
		          UNavigationSystemV1::FindPathToLocationSynchronously(World, FVector(300, -450, 0), Map->Layout.Relic);
		      VERIFY_WORLD(Route && Route->IsValid() && !Route->IsPartial());
		      ARTSUnit *Worker = nullptr, *Scout = nullptr, *Soldier = nullptr, *Rival = nullptr;
		      for (TActorIterator<ARTSUnit> It(World); It; ++It)
		      {
			      if (It->FindComponentByClass<URTSGuardComponent>())
				      Rival = *It;
			      if (!PC->CanControlActor(*It))
				      continue;
			      if (It->GetUnitType() == ERTSUnitType::Worker)
				      Worker = *It;
			      if (It->GetUnitType() == ERTSUnitType::Scout)
				      Scout = *It;
			      if (It->GetUnitType() == ERTSUnitType::Soldier)
				      Soldier = *It;
		      }
		      VERIFY_WORLD(Worker && Scout && Soldier && Rival);
		      VERIFY_WORLD(Scout->GetDefinition() && Scout->GetDefinition()->SightCells == 8);
		      VERIFY_WORLD(Map->Generation && !Map->Generation->HasAnyFlags(RF_ClassDefaultObject));
		      VERIFY_WORLD(Map->Vision && !Map->Vision->HasAnyFlags(RF_ClassDefaultObject));
		      VERIFY_WORLD(Map->Concealed(Rival));
		      const bool SoldierShot = FParse::Param(FCommandLine::Get(), TEXT("SoldierShot"));
		      if (SoldierShot || FParse::Param(FCommandLine::Get(), TEXT("ScoutShot")))
		      {
			      auto* Subject = SoldierShot ? Soldier : Scout;
			      if (SoldierShot)
			      {
				      // The legacy shot uses a transient fixture. No live unit type owns this rig.
				      auto* Fixture = DuplicateObject<URTSUnitDefinition>(Soldier->GetDefinition(), Soldier);
				      Fixture->VisualConfig = TSoftObjectPtr<URTSUnitVisual>(
				          FSoftObjectPath(TEXT("/Game/RTS/Units/Soldier/DA_Soldier_Skadi.DA_Soldier_Skadi")));
				      VERIFY_WORLD(Subject->ApplyUnitDefinition(Fixture));
			      }
			      const FString Prefix = SoldierShot ? TEXT("Soldier") : TEXT("Scout");
			      const bool Sequence = SoldierShot && FParse::Param(FCommandLine::Get(), TEXT("SoldierSequence"));
			      auto Shot = [Prefix, Sequence](const TCHAR* Name)
			      {
				      if (!Sequence)
					      FScreenshotRequest::RequestScreenshot(Prefix + Name + TEXT(".png"), false, false);
			      };
			      auto* View = Subject->FindComponentByClass<URTSUnitRenderer>();
			      auto* Anim = Subject->FindComponentByClass<USpineSkeletonAnimationComponent>();
			      APawn* Camera = PC->GetPawn();
			      auto* Arm = Camera->FindComponentByClass<USpringArmComponent>();
			      VERIFY_WORLD(View && Anim && Arm);
			      const auto* InitialAtlas = Anim->Atlas;
			      const auto* InitialData = Anim->SkeletonData;
			      auto Playing = [Anim, Prefix, SoldierShot, InitialAtlas, InitialData](const TCHAR* Expected)
			      {
				      // A matching clip name alone does not catch a mid-stride change of outfit.
				      if (SoldierShot && (Anim->Atlas != InitialAtlas || Anim->SkeletonData != InitialData))
					      return false;
				      auto* Entry = Anim->GetTrack(0);
				      if (!Entry)
					      return false;
				      FString Clip;
				      float Seconds = 0;
				      Entry->ProcessEvent(Entry->FindFunctionChecked(TEXT("getAnimationName")), &Clip);
				      Entry->ProcessEvent(Entry->FindFunctionChecked(TEXT("GetTrackTime")), &Seconds);
				      UE_LOG(LogTemp, Display, TEXT("%sShot %s %.2fs"), *Prefix, *Clip, Seconds);
				      return Clip == Expected && Seconds > .1f;
			      };
			      if (Sequence)
			      {
				      for (int32 Frame = 0; Frame < 190; ++Frame)
					      Later(.2f + (Frame + .5f) / 30.f,
					            [Frame]()
					            {
						            FScreenshotRequest::RequestScreenshot(
						                FString::Printf(TEXT("SkadiTake%03d.png"), Frame), false, false);
					            });
			      }
			      Camera->SetActorTickEnabled(false);
			      Arm->TargetArmLength = 800;
			      Camera->SetActorLocation(FVector(15500, 0, 90));
			      Subject->SetActorLocation(FVector(15500, -180, 90));
			      Subject->SetActorRotation(FRotator(0, 90, 0));
			      Later(.6f,
			            [=]()
			            {
				            VERIFY_WORLD(View->GetNumSections() > 0 &&
				                         Playing(SoldierShot ? TEXT("Idle") : TEXT("Relax")));
				            Shot(TEXT("Idle"));
			            });
			      Later(1, [=]() { Subject->MoveToLocationCommand(FVector(15500, 240, 0)); });
			      Later(1.65f,
			            [=]()
			            {
				            VERIFY_WORLD(Subject->GetUnitState() == ERTSUnitState::Moving && Playing(TEXT("Move")) &&
				                         View->GetNumSections() > 0);
				            Shot(TEXT("Move"));
			            });
			      if (SoldierShot)
			      {
				      VERIFY_WORLD(!Rival->FindComponentByClass<URTSUnitRenderer>());
				      Rival->FindComponentByClass<URTSGuardComponent>()->DestroyComponent();
				      const int32 HP = Rival->GetHealthComponent()->GetHealth();
				      Later(2.6f,
				            [=]()
				            {
					            VERIFY_WORLD(Playing(TEXT("Idle")));
					            Subject->SetActorLocation(FVector(15500, -75, 90));
					            Rival->SetActorLocation(FVector(15500, 75, 90));
					            VERIFY_WORLD(Subject->FindComponentByClass<URTSAttackComponent>()->TryAttack(Rival));
				            });
				      Later(
				          3.4f, [=]()
				          { VERIFY_WORLD(Playing(TEXT("Attack")) && Rival->GetHealthComponent()->GetHealth() == HP); });
				      Later(3.53f,
				            [=]()
				            {
					            VERIFY_WORLD(Playing(TEXT("Attack")) &&
					                         Rival->GetHealthComponent()->GetHealth() ==
					                             HP - Subject->GetDefinition()->AttackDamage);
					            Shot(TEXT("Attack"));
				            });
				      Later(
				          4.6f, [=]()
				          { VERIFY_WORLD(Playing(TEXT("Attack")) && Rival->GetHealthComponent()->GetHealth() < HP); });
				      Later(5.2f,
				            [=]()
				            {
					            VERIFY_WORLD(Rival->GetHealthComponent()->GetHealth() ==
					                         HP - 2 * Subject->GetDefinition()->AttackDamage);
				            });
			      }
			      const float DeathTime = SoldierShot ? 5.4f : 3.f;
			      Later(DeathTime, [=]() { Subject->GetHealthComponent()->ApplyDamage(10000); });
			      Later(DeathTime + .4f,
			            [=]()
			            {
				            VERIFY_WORLD(Subject->IsDead() && Playing(TEXT("Die")) && View->GetNumSections() > 0);
				            Shot(TEXT("Die"));
			            });
			      Later(DeathTime + 2,
			            [Prefix]()
			            {
				            UE_LOG(LogTemp, Display, TEXT("%sShot PASS"), *Prefix);
				            FPlatformMisc::RequestExit(false);
			            });
			      return;
		      }
		      Scout->SetActorLocation(FVector(15500, 0, 90));
		      Worker->SetActorLocation(FVector(0, 15400, 90));
		      PC->GetPawn()->SetActorLocation(FVector(15900, 0, 100));
		      Scout->MoveToLocationCommand(FVector(-15400, 0, 0));
		      Later(5,
		            [=]()
		            {
			            VERIFY_WORLD(FVector::Dist2D(Scout->GetActorLocation(), FVector(-15400, 0, 0)) < 100);
			            bool Mirror = false;
			            for (TActorIterator<ARTSWorldImage> It(World); It; ++It)
				            if (RTSWorld::Pick(*It) == Scout)
					            Mirror = true;
			            VERIFY_WORLD(Mirror && Map->Visible(FVector(0, -15600, 0)));
			            FHitResult Pick;
			            VERIFY_WORLD(World->LineTraceSingleByChannel(Pick, FVector(16600, 0, 480),
			                                                         FVector(16600, 0, -20), ECC_Visibility));
			            VERIFY_WORLD(RTSWorld::Pick(Pick.GetActor()) == Scout);
			            PC->FindComponentByClass<URTSSelectionComponent>()->SelectActor(Worker, false);
			            auto* Place = PC->FindComponentByClass<URTSPlacementComponent>();
			            auto* Site = Place->PlaceAt(1, FVector(0, 16400, 0), 1);
			            if (!Site)
				            UE_LOG(LogTemp, Warning, TEXT("WorldMatch place %s"), *Place->GetStatus().ToString());
			            VERIFY_WORLD(Site && Site->GetActorLocation().Y == -15600);
			            Rival->FindComponentByClass<URTSGuardComponent>()->DestroyComponent();
			            Rival->SetActorLocation(FVector(-15940, 0, 90));
			            Soldier->SetActorLocation(FVector(15940, 0, 90));
			            const int32 Before = Rival->GetHealthComponent()->GetHealth();
			            VERIFY_WORLD(Soldier->FindComponentByClass<URTSAttackComponent>()->TryAttack(Rival));
			            Later(6,
			                  [=]()
			                  {
				                  VERIFY_WORLD(IsValid(Site) && Site->IsPaid() && Site->Fraction() > 0);
				                  bool SiteImage = false;
				                  for (TActorIterator<ARTSWorldImage> It(World); It; ++It)
					                  if (It->GetOwner() == Site)
						                  SiteImage = true;
				                  VERIFY_WORLD(SiteImage);
				                  VERIFY_WORLD(!IsValid(Rival) || Rival->GetHealthComponent()->GetHealth() < Before);
				                  for (TActorIterator<ARTSUnit> It(World); It; ++It)
					                  if (!PC->CanControlActor(*It) && !It->IsDead())
						                  It->GetHealthComponent()->ApplyDamage(99999);
				                  Soldier->SetActorLocation(Map->Layout.Relic + FVector(0, 0, 90));
				                  Later(23,
				                        [=]()
				                        {
					                        VERIFY_WORLD(Mode->GetRelic()->Controlled &&
					                                     Mode->GetBattleResult() == ERTSBattleResult::InProgress);
					                        VERIFY_WORLD(Mode->Director->HQ.IsValid());
					                        Mode->Director->HQ->HP->ApplyDamage(9999);
				                        });
				                  UE_LOG(LogTemp, Display,
				                         TEXT("WorldMatch march, image, combat, construction passed"));
				                  Later(18,
				                        [=]()
				                        {
					                        VERIFY_WORLD(IsValid(Site) && Site->IsBuilt() &&
					                                     Mode->GetRelic()->GetFraction() > .75f);
				                        });
			                  });
		            });
	      });
	// 结算会暂停世界，用不受暂停影响的核心计时器验证最终状态。
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
	                                         [Weak = TWeakObjectPtr<ARTSGameMode>(Mode)](float)
	                                         {
		                                         if (!Weak.IsValid())
			                                         return false;
		                                         if (Weak->GetBattleResult() == ERTSBattleResult::Victory)
		                                         {
			                                         UE_LOG(LogTemp, Display, TEXT("WorldMatch PASS victory"));
			                                         FPlatformMisc::RequestExit(false);
			                                         return false;
		                                         }
		                                         return true;
	                                         }),
	                                     .25f);
}
#undef VERIFY_WORLD
static FAutoConsoleCommandWithWorld Match(TEXT("Frontier.CheckWorldMatch"), TEXT("Standalone world gameplay check"),
                                          FConsoleCommandWithWorldDelegate::CreateStatic(&Run));
} // namespace WorldMatchTest
#endif
