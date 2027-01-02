#if WITH_DEV_AUTOMATION_TESTS
#include "RTSArmyFixture.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif
#include "Buildings/Extractor.h"
#include "Buildings/RTSIndustry.h"
#include "Buildings/RTSPlanter.h"
#include "Buildings/RTSBuildingModel.h"
#include "Combat/RTSHealthComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"
#include "Match/RTSGameMode.h"
#include "Match/RTSThreatDirector.h"
#include "SpineSkeletonAnimationComponent.h"
#include "Units/RTSUnit.h"
#include "Units/RTSUnitVisual.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"

#define VERIFY_ART(X)                                                                                                  \
	do                                                                                                                 \
	{                                                                                                                  \
		if (!(X))                                                                                                      \
		{                                                                                                              \
			UE_LOG(LogTemp, Error, TEXT("ArtCheck FAIL %s"), TEXT(#X));                                                \
			FPlatformMisc::RequestExitWithStatus(false, 1);                                                            \
			return;                                                                                                    \
		}                                                                                                              \
	} while (false)
void FRTSArmyCheck::CheckArt(UWorld* W)
{
	if (!W || GIsEditor || W->GetNetMode() != NM_Standalone ||
	    !FParse::Param(FCommandLine::Get(), TEXT("FrontierArtTest")) || W->GetMapName() != TEXT("RTSTestMap"))
		return;
	auto* Mode = W->GetAuthGameMode<ARTSGameMode>();
	APawn* Camera = W->GetFirstPlayerController()->GetPawn();
	VERIFY_ART(Mode && Camera && Mode->Director && Mode->Director->Rules);
	auto* Arm = Camera->FindComponentByClass<USpringArmComponent>();
	VERIFY_ART(Arm);
	Camera->SetActorTickEnabled(false);
	Camera->SetActorLocation({0, 3000, 60});
	Arm->TargetArmLength = 790;
	int Col = 0;
	for (auto* Type : {ARTSPlanter::StaticClass(), ARTSFoundry::StaticClass(), ARTSPump::StaticClass(),
	                   ARTSShaper::StaticClass(), AExtractor::StaticClass()})
	{
		auto* A = W->SpawnActor<AActor>(Type, FVector(155, 2500 + 250. * Col++, 0), FRotator::ZeroRotator);
		VERIFY_ART(A && FRTSBuildingModel::Find(A));
		if (auto* Site = Cast<ARTSConstructionSite>(A))
		{
			VERIFY_ART(!Site->FinishedModel);
			Site->bPaid = Site->bComplete = true;
			Site->Paint();
			auto* Mesh = Site->FinishedModel.Get();
			VERIFY_ART(Mesh && Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
			           !Mesh->CanEverAffectNavigation());
			const FBox Bounds = Mesh->Bounds.GetBox();
			VERIFY_ART(FMath::Abs(Bounds.Min.Z) < 2 && Bounds.Max.Z < 300 &&
			           FMath::Max(Bounds.GetSize().X, Bounds.GetSize().Y) < 165);
			Site->Paint();
			VERIFY_ART(Site->FinishedModel == Mesh);
		}
	}
	TArray<ARTSUnit*> CastList;
	using T = ERTSUnitType;
	for (auto Type : {T::Civilian, T::Scout, T::Soldier, T::Worker})
	{
		auto* Def = URTSUnitCatalog::Find(Type);
		VERIFY_ART(Def);
		auto* U = W->SpawnActor<ARTSUnit>(Def->UnitClass, FVector(-150, 2610 + 260. * CastList.Num(), 90),
		                                  FRotator(0, 90, 0));
		VERIFY_ART(U);
		if (CastList.Num() == 2)
		{
			auto* Assault = URTSUnitCatalog::Find(T::Assault);
			VERIFY_ART(Assault && Assault->VisualConfig.IsNull() && Def->VisualConfig.IsNull());
			Def = DuplicateObject<URTSUnitDefinition>(Def, U);
			Def->VisualConfig = TSoftObjectPtr<URTSUnitVisual>(
			    FSoftObjectPath(TEXT("/Game/RTS/Units/Soldier/DA_Soldier_Skadi.DA_Soldier_Skadi")));
		}
		VERIFY_ART(U->ApplyUnitDefinition(Def));
		VERIFY_ART(U->GetComponentsByTag(UStaticMeshComponent::StaticClass(), TEXT("FieldKit")).IsEmpty());
		auto* Anim = U->FindComponentByClass<USpineSkeletonAnimationComponent>();
		VERIFY_ART(Anim && (Type == T::Scout || (Anim->HasAnimation(TEXT("Move")) && Anim->HasAnimation(TEXT("Die")))));
		CastList.Add(U);
	}
#if WITH_EDITOR
	if (FApp::CanEverRender())
		FAssetCompilingManager::Get().FinishAllCompilation();
#endif
	auto Later = [W](float Seconds, TFunction<void()> Job)
	{
		FTimerHandle Handle;
		W->GetTimerManager().SetTimer(Handle, MoveTemp(Job), Seconds, false);
	};
	Later(2,
	      [=]()
	      {
		      for (auto* U : CastList)
		      {
			      auto* View = U->FindComponentByClass<URTSUnitRenderer>();
			      VERIFY_ART(View && View->GetNumSections() > 0);
			      UE_LOG(LogTemp, Display, TEXT("ArtCheck %s bounds %s"), *U->GetDefinition()->VisualConfig.ToString(),
			             *View->Bounds.GetBox().GetSize().ToString());
		      }
		      if (FApp::CanEverRender())
			      FScreenshotRequest::RequestScreenshot(
			          FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FieldArt.png")), false,
			          false);
	      });
	Later(2.3f,
	      [=]()
	      {
		      auto* Miner = CastList.Last();
		      auto* Anim = Miner->FindComponentByClass<USpineSkeletonAnimationComponent>();
		      VERIFY_ART(Anim->HasAnimation(TEXT("Attack")));
		      Miner->SetConstructing(true);
		      CastList[0]->GetHealthComponent()->ApplyDamage(10000);
	      });
	Later(2.6f,
	      [=]()
	      {
		      for (int i : {0, 3})
		      {
			      auto* Entry = CastList[i]->FindComponentByClass<USpineSkeletonAnimationComponent>()->GetTrack(0);
			      VERIFY_ART(Entry);
			      FString Clip;
			      Entry->ProcessEvent(Entry->FindFunctionChecked(TEXT("getAnimationName")), &Clip);
			      VERIFY_ART(Clip == (i == 0 ? TEXT("Die") : TEXT("Attack")));
		      }
		      UE_LOG(LogTemp, Display, TEXT("ArtCheck PASS"));
		      FPlatformMisc::RequestExit(false);
	      });
}
#undef VERIFY_ART
static FAutoConsoleCommandWithWorld CheckArtCommand(
    TEXT("Frontier.CheckArt"), TEXT("Check configured unit and building visuals"),
    FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSArmyCheck::CheckArt));
#endif
