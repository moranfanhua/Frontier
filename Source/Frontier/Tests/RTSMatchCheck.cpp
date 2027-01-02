// 只在显式启动的独立测试进程运行。CoreTicker 跨过暂停与地图重载。
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Player/RTSCommandComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSThreatDirector.h"
#include "Combat/RTSGuardComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Player/RTSPlayerController.h"
#include "Match/RTSPlayerState.h"
#include "Match/RTSRelic.h"
#include "Player/RTSSelectionComponent.h"
#include "Units/RTSUnit.h"
#include "UnrealClient.h"
#include "Widgets/Input/SButton.h"

#define MATCH_CHECK(Condition)                                                                                         \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!Expect((Condition), TEXT(#Condition)))                                                                    \
			return false;                                                                                              \
	} while (false)

struct FRTSMatchCheck
{
	int32 Round = 0;
	int32 Step = 0;
	int32 Checks = 0;
	int32 Frames = 0;
	int32 PausedFrames = 0;
	float Previous = 0.f;
	float LastOrder = 0.f;
	int32 FrozenBalance = 0;
	float FrozenTime = 0.f;
	bool bTravel = false;
	TWeakObjectPtr<UWorld> OldWorld;
	TWeakObjectPtr<ARTSRelic> OldRelic;
	TWeakPtr<SWidget> OldResult;
	TWeakObjectPtr<ARTSFoundation> Base;
	TWeakObjectPtr<ARTSUnit> Rival;
	TWeakObjectPtr<ARTSUnit> CurrentTarget;
	TWeakObjectPtr<AActor> Ground;

	bool Expect(bool bOK, const TCHAR* Expression)
	{
		if (!bOK)
		{
			UE_LOG(LogTemp, Error, TEXT("MatchCheck FAIL round=%d step=%d %s"), Round, Step, Expression);
			FPlatformMisc::RequestExitWithStatus(false, 1);
		}
		else
		{
			++Checks;
			UE_LOG(LogTemp, Display, TEXT("MatchCheck OK round=%d step=%d %s"), Round, Step, Expression);
		}
		return bOK;
	}

	static void Shot(const TCHAR* Name)
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("MatchShots")))
			return;
		const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Match"));
		IFileManager::Get().MakeDirectory(*Dir, true);
		FScreenshotRequest::RequestScreenshot(
		    FPaths::ConvertRelativePathToFull(FPaths::Combine(Dir, FString(Name) + TEXT(".png"))), true, false);
	}

	bool Tick(float)
	{
		if (++Frames > 48000)
			return Expect(false, TEXT("travel or game timeout"));
		auto* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		if (!World || !World->HasBegunPlay() || (bTravel && OldWorld.Get() == World))
			return true;
		auto* Mode = World->GetAuthGameMode<ARTSGameMode>();
		auto* PC = World->GetFirstPlayerController<ARTSPlayerController>();
		if (!Mode || !PC || !PC->GetPawn() || !Mode->GetRelic())
			return Expect(false, TEXT("missing world actors"));
		auto* Relic = Mode->GetRelic();
		auto* PS = PC->GetPlayerState<ARTSPlayerState>();
		auto* Selection = PC->FindComponentByClass<URTSSelectionComponent>();
		auto* Cmd = PC->FindComponentByClass<URTSCommandComponent>();
		const float Time = World->GetTimeSeconds();
		if (!PS || !Cmd || !Selection || Time > 460.f)
			return Expect(false, TEXT("game stalled"));
		if (bTravel)
		{
			bTravel = false;
			++Round;
			PausedFrames = 0;
			Step = 0;
			MATCH_CHECK(!OldWorld.IsValid() && !OldRelic.IsValid());
		}

		// 占领仅取得控制权。随后在独立测试世界摧毁指挥中心，验证军事结算与重开。
		if (Round < 2 && Relic->Controlled && Mode->GetBattleResult() == ERTSBattleResult::InProgress)
		{
			MATCH_CHECK(Mode->Director->HQ.IsValid() && Relic->GetCaptureState() == ERTSRelicState::Captured);
			Mode->Director->HQ->HP->ApplyDamage(9999);
		}
		if (Mode->GetBattleResult() != ERTSBattleResult::InProgress)
		{
			++PausedFrames;
			if (PausedFrames == 2)
			{
				const bool bWon = Round != 2;
				MATCH_CHECK(Mode->GetBattleResult() == (bWon ? ERTSBattleResult::Victory : ERTSBattleResult::Defeat));
				MATCH_CHECK((Round == 0 && Step == 7) || (Round == 1 && Step == 5) || (Round == 2 && Step == 3));
				MATCH_CHECK(UGameplayStatics::IsGamePaused(World) && !Relic->IsActorTickEnabled());
				MATCH_CHECK(PC->IsBattlefieldLocked() && PC->RestartButton.IsValid() && PC->ResultWidget.IsValid() &&
				            !PC->ObjectiveWidget.IsValid());
				MATCH_CHECK(Selection->GetUnits().IsEmpty() && !Selection->GetNonUnit());
				MATCH_CHECK(Cmd->HandleContextCommand(Ground.Get(), FVector::ZeroVector, *Selection) ==
				            ERTSContextResult::Ignored);
				if (bWon)
				{
					MATCH_CHECK(Relic->GetElapsed() == 20.f && Relic->GetCaptureState() == ERTSRelicState::Captured);
					MATCH_CHECK(Cmd->IssueTrainCommand(Base.Get(), ERTSUnitType::Worker) == ERTSTrainResult::Rejected);
					if (Round == 0)
					{
						Base->Destroy();
						MATCH_CHECK(Mode->GetBattleResult() == ERTSBattleResult::Victory);
					}
				}
				else
				{
					MATCH_CHECK(!Base.IsValid() && PS->GetReservedPopulation() == 0);
				}
				FrozenBalance = PS->GetResources();
				FrozenTime = Time;
				Shot(bWon ? (Round == 1 ? TEXT("Victory") : TEXT("Rules")) : TEXT("Defeat"));
			}
			if (PausedFrames == 18)
			{
				MATCH_CHECK(Time == FrozenTime && PS->GetResources() == FrozenBalance);
				MATCH_CHECK(PC->RestartButton->IsEnabled());
				OldResult = PC->ResultWidget;
				OldWorld = World;
				OldRelic = Relic;
				bTravel = true;
				PC->RestartButton->SimulateClick();
				MATCH_CHECK(!PC->RestartButton->IsEnabled() && PC->bRestartRequested);
			}
			return true;
		}

		if (Time < .35f || (Round == 2 && Step == 1 && Time < 300.5f))
			return true;
		const FVector Center = Relic->GetActorLocation();
		TArray<ARTSUnit*> Troops, Guards;
		ARTSUnit *Worker = nullptr, *Scout = nullptr;
		for (TActorIterator<ARTSUnit> It(World); It; ++It)
		{
			if (It->IsDead())
				continue;
			if (It->FindComponentByClass<URTSGuardComponent>())
				Guards.Add(*It);
			else if (PC->CanControlActor(*It))
			{
				if (It->GetUnitType() == ERTSUnitType::Soldier)
					Troops.Add(*It);
				if (It->GetUnitType() == ERTSUnitType::Worker)
					Worker = *It;
				if (It->GetUnitType() == ERTSUnitType::Scout)
					Scout = *It;
			}
		}

		if (Step == 0)
		{
			for (TActorIterator<ARTSFoundation> It(World); It; ++It)
				if (PC->CanControlActor(*It))
					Base = *It;
			for (TActorIterator<AActor> It(World); It; ++It)
				if (It->ActorHasTag(TEXT("RTSGround")))
					Ground = *It;
			int32 Relics = 0;
			for (TActorIterator<ARTSRelic> It(World); It; ++It)
				++Relics;
			MATCH_CHECK(Relics == 1 && Base.IsValid() && Ground.IsValid() && Troops.Num() == 2 && Guards.Num() == 3 &&
			            Worker && Scout);
			MATCH_CHECK(PS->GetTotalPopulation() == 8 && PS->GetCivilianPopulation() == 4 &&
			            PS->GetResources() == 120 && PS->GetCurrentPopulation() == 4 &&
			            PS->GetReservedPopulation() == 0);
			MATCH_CHECK(Base->GetTrainingCount() == 0 &&
			            Base->FindComponentByClass<URTSHealthComponent>()->GetHealth() == 600);
			MATCH_CHECK(Relic->GetElapsed() == 0.f && Relic->CountOccupants(PS).Enemies == 2 &&
			            Relic->GetCaptureState() == ERTSRelicState::Guarded);
			MATCH_CHECK(!PC->IsBattlefieldLocked() && PC->ObjectiveWidget.IsValid() && !PC->ResultWidget.IsValid() &&
			            !OldResult.IsValid());
			MATCH_CHECK(!World->IsPaused() && !Mode->IsBaseUnderAttack() && Selection->GetUnits().IsEmpty());
			++Step;
			if (Round == 0)
			{
				// 与右键指令相同的通道，确保遗迹模型不会挡住地面。
				FHitResult Hit;
				MATCH_CHECK(World->LineTraceSingleByChannel(Hit, Center + FVector(0, 0, 750),
				                                            Center - FVector(0, 0, 100), ECC_Visibility) &&
				            Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RTSGround")));
				// 第一局仅隔离规则。移除守卫 AI，保留真实阵营与受伤组件。
				MATCH_CHECK(Relic->ContainsPoint(Center + FVector(380, 0, 88)) &&
				            !Relic->ContainsPoint(Center + FVector(381, 0, 88)));
				for (auto* U : Troops)
					U->SetStance(ERTSStance::Passive);
				for (auto* Unit : Guards)
				{
					if (!Relic->ContainsPoint(Unit->GetActorLocation()))
						continue;
					Unit->FindComponentByClass<URTSGuardComponent>()->DestroyComponent();
					if (!Rival.IsValid())
						Rival = Unit;
					else
						Unit->GetHealthComponent()->ApplyDamage(999);
				}
				PC->GetPawn()->SetActorLocation(Center);
				Worker->SetActorLocation(Center + FVector(0, 190, 90));
				Scout->SetActorLocation(Center + FVector(0, -190, 90));
				MATCH_CHECK(Relic->CountOccupants(PS).Soldiers == 0 && Relic->CountOccupants(PS).Enemies == 1);
			}
			if (Round == 1)
			{
				// 第二局使用正常经济和指令。不传送单位、不改血量、不改占领时间。
				for (int32 I = 0; I < 3; ++I)
				{
					MATCH_CHECK(Cmd->IssueTrainCommand(Base.Get(), ERTSUnitType::Soldier) == ERTSTrainResult::Success);
				}
				MATCH_CHECK(PS->GetCivilianPopulation() == 1 && PS->GetTotalPopulation() == 8 &&
				            PS->GetResources() == 15 && PS->GetReservedPopulation() == 3);
				Shot(TEXT("Opening"));
			}
			if (Round == 2)
			{
				for (auto* U : Troops)
					U->SetStance(ERTSStance::Passive);
				Worker->SetStance(ERTSStance::Passive);
				Selection->SelectActor(Base.Get(), false);
			}
		}

		if (Round == 0)
		{
			if (Step == 1 && Time >= 1.f)
			{
				MATCH_CHECK(Relic->GetElapsed() == 0.f && Relic->GetCaptureState() == ERTSRelicState::Guarded);
				Rival->SetActorLocation(Center + FVector(700, 0, 90));
				Troops[0]->SetActorLocation(Center + FVector(-210, 0, 90));
				Troops[1]->SetActorLocation(Center + FVector(210, 0, 90));
				++Step;
			}
			else if (Step == 2 && Time >= 4.f)
			{
				Previous = Relic->GetElapsed();
				MATCH_CHECK(Relic->CountOccupants(PS).Soldiers == 2 && FMath::IsNearlyEqual(Previous, 3.f, .16f));
				Rival->SetActorLocation(Center + FVector(-180, -180, 90));
				++Step;
			}
			else if (Step == 3 && Time >= 5.f)
			{
				MATCH_CHECK(Relic->GetCaptureState() == ERTSRelicState::Contested && Previous == Relic->GetElapsed());
				Shot(TEXT("Contested"));
				++Step;
			}
			else if (Step == 4 && Time >= 5.5f)
			{
				Troops[0]->GetHealthComponent()->ApplyDamage(999);
				Troops[1]->SetActorLocation(Center + FVector(-600, 0, 90));
				MATCH_CHECK(Relic->CountOccupants(PS).Soldiers == 0);
				++Step;
			}
			else if (Step == 5 && Time >= 6.f)
			{
				MATCH_CHECK(Relic->GetCaptureState() == ERTSRelicState::Guarded && Previous == Relic->GetElapsed());
				Rival->GetHealthComponent()->ApplyDamage(999);
				++Step;
			}
			else if (Step == 6 && Time >= 8.f)
			{
				MATCH_CHECK(Relic->GetCaptureState() == ERTSRelicState::Receding &&
				            FMath::IsNearlyEqual(Previous - Relic->GetElapsed(), 1.f, .12f));
				Troops[0]->SetActorLocation(Center + FVector(-210, 0, 90));
				++Step;
			}
			else if (Step == 7 && Time > 27.f)
				return Expect(false, TEXT("capture did not complete"));
		}
		if (Round == 1)
		{
			if (Step == 1 && Time > 55.f)
			{
				MATCH_CHECK(Troops.Num() == 5 && PS->GetCurrentPopulation() == 7 && PS->GetReservedPopulation() == 0);
				for (auto* Unit : Troops)
					Selection->SelectActor(Unit, true);
				MATCH_CHECK(Selection->GetUnits().Num() == 5);
				++Step;
			}
			if (Step == 2 && (!CurrentTarget.IsValid() || CurrentTarget->IsDead() || Time - LastOrder > 8.f))
			{
				if (Guards.IsEmpty())
				{
					MATCH_CHECK(!Troops.IsEmpty() && Cmd->HandleContextCommand(Ground.Get(), Center, *Selection) ==
					                                     ERTSContextResult::MoveIssued);
					++Step;
				}
				else
				{
					Guards.Sort(
					    [&](const ARTSUnit& A, const ARTSUnit& B)
					    {
						    return FVector::DistSquared2D(A.GetActorLocation(), Base->GetActorLocation()) <
						           FVector::DistSquared2D(B.GetActorLocation(), Base->GetActorLocation());
					    });
					CurrentTarget = Guards[0];
					LastOrder = Time;
					MATCH_CHECK(Cmd->HandleContextCommand(CurrentTarget.Get(), CurrentTarget->GetActorLocation(),
					                                      *Selection) == ERTSContextResult::AttackIssued);
				}
			}
			if (Step == 3 && Relic->GetElapsed() >= 3.f)
			{
				PC->GetPawn()->SetActorLocation(Center);
				MATCH_CHECK(Relic->GetCaptureState() == ERTSRelicState::Capturing &&
				            Relic->CountOccupants(PS).Soldiers > 0);
				++Step;
			}
			if (Step == 4 && Relic->GetElapsed() >= 13.f)
			{
				Shot(TEXT("Capture"));
				// 让一个训练计时器跨过预计结算时刻，重开后检查不会凭空生成新兵。
				MATCH_CHECK(Cmd->IssueTrainCommand(Base.Get(), ERTSUnitType::Worker) == ERTSTrainResult::Success);
				++Step;
			}
			if (Time > 145.f)
				return Expect(false, TEXT("troops failed to clear and occupy"));
		}
		// 第三局完全不防守，验证实际行军、伤害与失败。
		if (Round == 2)
		{
			if (Step == 1 && Time >= 300.5f && Mode->IsBaseUnderAttack())
			{
				MATCH_CHECK(Mode->IsBaseUnderAttack() && Base.IsValid());
				PC->GetPawn()->SetActorLocation(Base->GetActorLocation());
				++Step;
			}
			if (Step == 2 && Base.IsValid() && Base->FindComponentByClass<URTSHealthComponent>()->GetHealth() < 500)
			{
				Shot(TEXT("Siege"));
				++Step;
			}
		}
		if (Round == 3 && Time >= 15.5f)
		{
			MATCH_CHECK(PS->GetResources() == 123 && PS->GetCurrentPopulation() == 4 &&
			            PS->GetReservedPopulation() == 0);
			MATCH_CHECK(Guards.Num() == 3 && !Mode->IsBaseUnderAttack() && !PC->IsBattlefieldLocked());
			MATCH_CHECK(Cmd->IssueTrainCommand(Base.Get(), ERTSUnitType::Worker) == ERTSTrainResult::Success);
			UE_LOG(LogTemp, Display, TEXT("MatchCheck PASS checks=%d restarts=3"), Checks);
			FPlatformMisc::RequestExit(false);
			return false;
		}
		return true;
	}
};
#undef MATCH_CHECK

static FAutoConsoleCommandWithWorld CheckRTSMatch(
    TEXT("Frontier.CheckMatch"), TEXT("Run dedicated single-player match checks"),
    FConsoleCommandWithWorldDelegate::CreateLambda(
        [](UWorld* World)
        {
	        if (!World || GIsEditor || World->GetNetMode() != NM_Standalone ||
	            World->GetMapName() != TEXT("RTSTestMap") ||
	            !FParse::Param(FCommandLine::Get(), TEXT("FrontierMatchTest")))
		        return;
	        auto Run = MakeShared<FRTSMatchCheck>();
	        FTSTicker::GetCoreTicker().AddTicker(
	            FTickerDelegate::CreateLambda([Run](float Delta) { return Run->Tick(Delta); }));
        }));
#endif
