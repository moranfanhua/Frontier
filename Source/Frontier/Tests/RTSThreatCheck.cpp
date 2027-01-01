#if WITH_DEV_AUTOMATION_TESTS
#include "Match/RTSGameMode.h"
#include "Match/RTSRelic.h"
#include "Combat/RTSRaiderComponent.h"
#include "Combat/RTSAttackComponent.h"
#include "Combat/RTSGuardComponent.h"
#include "Combat/RTSHealthComponent.h"
#include "Buildings/RTSFoundation.h"
#include "Units/RTSUnitDefinition.h"
#include "EngineUtils.h"
#include "Player/RTSPlayerController.h"
#include "Widgets/SWidget.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"
#define THREAT_CHECK(X)                                                                                                \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!(X))                                                                                                      \
		{                                                                                                              \
			UE_LOG(LogTemp, Error, TEXT("ThreatCheck FAIL %s"), TEXT(#X));                                             \
			FPlatformMisc::RequestExitWithStatus(false, 1);                                                            \
			return;                                                                                                    \
		}                                                                                                              \
	} while (false)
struct FRTSThreatCheck
{
	static void Run(UWorld* World)
	{
		if (!World || GIsEditor || World->GetNetMode() != NM_Standalone || World->GetMapName() != TEXT("RTSTestMap") ||
		    !FParse::Param(FCommandLine::Get(), TEXT("FrontierThreatTest")))
			return;
		auto Later = [World](float Seconds, TFunction<void()> Fn)
		{
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, MoveTemp(Fn), Seconds, false);
		};
		Later(5,
		      [=]()
		      {
			      auto* Mode = World->GetAuthGameMode<ARTSGameMode>();
			      THREAT_CHECK(Mode && Mode->Director);
			      auto* D = Mode->Director.Get();
			      D->Stop();
			      float Now = World->GetTimeSeconds();
			      THREAT_CHECK(D->Rules && D->Rules->Valid() && !D->Rules->HasAnyFlags(RF_ClassDefaultObject));
			      THREAT_CHECK(D->NextEvent == 270 && D->Home.IsValid() && D->Camps.Num() == 2 && D->Groups.IsEmpty());
			      for (auto Camp : D->Camps)
			      {
				      THREAT_CHECK(Camp.IsValid() && Camp->Patrol.Num() == 2 && Camp->Reserve > 0 &&
				                   Camp->Reserve < 90);
				      Camp->Reserve = 560;
			      }
			      ARTSUnit* Scout = nullptr;
			      ARTSUnit* Soldier = nullptr;
			      ARTSUnit* Guard = nullptr;
			      for (auto W : D->Targets)
				      if (auto* U = Cast<ARTSUnit>(W.Get()))
				      {
					      if (U->GetUnitType() == ERTSUnitType::Scout)
						      Scout = U;
					      if (U->GetUnitType() == ERTSUnitType::Soldier)
						      Soldier = U;
				      }
			      for (TActorIterator<ARTSUnit> It(World); It; ++It)
				      if (auto* C = It->FindComponentByClass<URTSGuardComponent>();
				          C && Mode->GetRelic()->ContainsPoint(C->GetHome()))
					      Guard = *It;
			      THREAT_CHECK(Scout && Soldier && Guard &&
			                   Soldier->FindComponentByClass<URTSAttackComponent>()->CanTarget(D->Camps[0].Get()));
			      TArray<ARTSUnit*> Units;
			      for (int i = 0; i < 7; ++i)
			      {
				      auto* U = D->Spawn(ERTSHostile(i), FVector(-4100 + i * 275, 2650, 0));
				      THREAT_CHECK(U && U->GetHealthComponent()->GetMaxHealth() == D->Rules->Enemies[i].HP);
				      Units.Add(U);
			      }
			      auto Brain = [&](int i) { return Units[i]->FindComponentByClass<URTSRaiderComponent>(); };
			      THREAT_CHECK(Brain(2)->Absorb(100) == 65 && Brain(3)->Strike(100) == 120 &&
			                   Brain(3)->Absorb(100) == 85);
			      Brain(5)->Distance = 800;
			      THREAT_CHECK(Brain(5)->Strike(100) == 240 && Brain(5)->Strike(100) == 120);
			      auto Saved = Scout->GetActorLocation();
			      Scout->SetActorLocation(Units[4]->GetActorLocation() + FVector(0, 190, 0));
			      int HP = Scout->GetHealthComponent()->GetHealth();
			      Units[4]->GetHealthComponent()->ApplyDamage(9999);
			      THREAT_CHECK(Brain(4)->Detonated && Brain(4)->LastCue == TEXT("Die") &&
			                   Scout->GetHealthComponent()->GetHealth() == HP - 42 &&
			                   Units[3]->GetHealthComponent()->GetHealth() == 80);
			      Scout->SetActorLocation(Saved);
			      for (auto U : Units)
				      U->Destroy();
			      D->Score = 90;
			      D->Dispatch(Now);
			      THREAT_CHECK(D->Groups.Num() == 2 && !D->Warning() && D->NextEvent >= Now + 130);
			      auto& G = D->Groups[0];
			      THREAT_CHECK(G.Phase == ERTSPhase::Muster && G.Source.IsValid() && G.Cost <= 255 &&
			                   G.Source->Reserve == 560 - G.Cost && G.Initial > 1 &&
			                   D->Groups[1].Members[0]->FindComponentByClass<URTSRaiderComponent>()->Elite);
			      Scout->SetActorLocation(G.Origin + FVector(0, 950, 90));
			      D->Survey(Now);
			      THREAT_CHECK(G.Identified && G.Source->Known && D->Warning());
			      Scout->SetActorLocation(Saved);
			      D->Radar = D->Advanced = true;
			      auto A = D->Contact();
			      auto B = D->Contact();
			      THREAT_CHECK(FVector::Dist2D(A, B) > 3000 && D->Intel().Contains(TEXT("目标")));
			      D->Contact();
			      APawn* Camera = World->GetFirstPlayerController()->GetPawn();
			      Camera->SetActorLocation((G.Origin + G.Rally) * .5 + FVector(0, 0, Camera->GetActorLocation().Z));
			      for (auto& Group : D->Groups)
				      D->Command(Group, Now);
			      Later(.4f,
			            [=]()
			            {
				            if (FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
					            return;
				            auto Widget = World->GetFirstPlayerController<ARTSPlayerController>()->ObjectiveWidget;
				            THREAT_CHECK(Widget.IsValid());
				            // 离屏窗口每帧还会产生合成鼠标事件，在 Slate 绘制前重放悬停。
				            Widget->RegisterActiveTimer(
				                0, FWidgetActiveTimerDelegate::CreateLambda(
				                       [Weak = TWeakPtr<SWidget>(Widget), Frames = 0](double, float) mutable
				                       {
					                       auto Panel = Weak.Pin();
					                       if (!Panel || ++Frames > 18)
						                       return EActiveTimerReturnType::Stop;
					                       const auto& Geometry = Panel->GetCachedGeometry();
					                       auto Pixel = Geometry.LocalToAbsolute(FVector2f(49, 101));
					                       TSet<FKey> Down;
					                       FPointerEvent Event(0, Pixel, Pixel, Down, EKeys::LeftMouseButton, 0,
					                                           FModifierKeysState());
					                       Panel->OnMouseMove(Geometry, Event);
					                       return EActiveTimerReturnType::Continue;
				                       }));
			            });
			      Later(.6f,
			            [=]()
			            {
				            if (!FParse::Param(FCommandLine::Get(), TEXT("NullRHI")))
					            FScreenshotRequest::RequestScreenshot(
					                FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Threat17.png")),
					                true, false);
			            });
			      Later(1.1f,
			            [=]()
			            {
				            auto& First = D->Groups[0];
				            First.Source->HP->ApplyDamage(9999);
				            D->Maintain(Now + 2);
				            D->Command(First, Now + 2);
				            THREAT_CHECK(First.Phase == ERTSPhase::Retreat && D->Camps.Num() == 1 &&
				                         Guard->GetHealthComponent()->GetMaxHealth() == 135);
				            auto& Second = D->Groups[1];
				            D->Command(Second, Now + 31);
				            THREAT_CHECK(Second.Phase == ERTSPhase::March || Second.Phase == ERTSPhase::Fight);
				            D->Camps[0]->HP->ApplyDamage(9999);
				            D->Maintain(Now + 32);
				            THREAT_CHECK(D->Camps.IsEmpty() && Guard->GetHealthComponent()->GetMaxHealth() == 90);
				            for (auto& Group : D->Groups)
				            {
					            D->Command(Group, Now + 32);
					            D->Command(Group, Now + 65);
					            THREAT_CHECK(Group.Members.IsEmpty());
				            }
				            D->Groups.Reset();
				            D->Home->FindComponentByClass<URTSHealthComponent>()->ApplyDamage(410);
				            D->Survey(Now + 66);
				            THREAT_CHECK(D->Recovery > .2f && D->Recovery <= .45f &&
				                         D->Rules->Budget(90, D->Recovery, 0) < D->Rules->Budget(90, 0, 2));
				            D->Dispatch(Now + 180);
				            THREAT_CHECK(D->Groups.Num() == 1 && D->Groups[0].External && D->Groups[0].Cost <= 120);
				            UE_LOG(LogTemp, Display, TEXT("ThreatCheck PASS"));
				            FPlatformMisc::RequestExit(false);
			            });
		      });
	}
};
#undef THREAT_CHECK
static FAutoConsoleCommandWithWorld ThreatCheck(TEXT("Frontier.CheckThreat"), TEXT("Standalone threat checks"),
                                                FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSThreatCheck::Run));
#endif
