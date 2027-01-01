#if WITH_DEV_AUTOMATION_TESTS
#include "World/RTSWorldGrid.h"
#include "World/RTSWorldPreview.h"
#include "Player/RTSCameraPawn.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

struct FRTSWorldCheck
{
	static bool Check(UWorld* World)
	{
		using namespace RTSWorld;
		auto* PC = World->GetFirstPlayerController();
		auto* Pawn = PC ? Cast<ARTSCameraPawn>(PC->GetPawn()) : nullptr;
		if (!Pawn || CellIndex(-1, 64) != 63 || WrapAxis(16000) != -16000 ||
		    ShortestDelta({15500, 0, 0}, {-15500, 0, 0}) != FVector(1000, 0, 0))
			return false;
		Pawn->SetActorLocation(FVector(15990, -15990, 100));
		Pawn->PanBy({20 + Side * 2, -20 - Side, 0});
		if (World->GetMapName() == TEXT("RTSTestMap"))
			return !Pawn->bWrapWorld &&
			       Pawn->GetActorLocation() == FVector(Pawn->CameraBounds.X, -Pawn->CameraBounds.Y, 100);
		if (Pawn->GetActorLocation() != FVector(-15990, 15990, 100))
			return false;
		Pawn->PanBy({-20, 20, 0});
		if (Pawn->GetActorLocation() != FVector(15990, -15990, 100))
			return false;
		TActorIterator<ARTSWorldPreview> Preview(World);
		if (!Preview)
			return false;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Layers(*Preview);
		int32 Ground = 0;
		uint32 Hash = 0;
		for (auto* Layer : Layers)
		{
			if (Layer == Preview->Barriers)
				continue;
			const int32 N = Layer->GetInstanceCount();
			if (N % 9 || Layer->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
				return false;
			if ((Layer->GetName().Len() == 6 && Layer->GetName() <= TEXT("Layer4")) ||
			    Layer->GetName() == TEXT("Layer6"))
				Ground += N / 9;
			Hash = HashCombine(Hash, GetTypeHash(N));
			for (int32 I = 0; I < N; I += 9)
			{
				FTransform Center;
				Layer->GetInstanceTransform(I + 4, Center);
				Hash = HashCombine(Hash, GetTypeHash(Center.GetLocation()));
				for (int32 J = 0; J < 9; ++J)
				{
					FTransform Copy;
					Layer->GetInstanceTransform(I + J, Copy);
					const FVector Delta((J / 3 - 1) * Side, (J % 3 - 1) * Side, 0);
					if (!(Copy.GetLocation() - Center.GetLocation()).Equals(Delta, .01))
						return false;
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("WorldCheck ground=%d layoutHash=%u"), Ground, Hash);
		for (int32 Seed = 0; Seed < 100; ++Seed)
		{
			FLayout Plan;
			Plan.Generate(Seed);
			if (!Plan.Connected())
				return false;
			for (auto P : Plan.Camps)
				if (ShortestDelta(FVector(-1000, 0, 0), P).Size2D() < 10000)
					return false;
		}
		return Ground == Cells * Cells;
	}

	static void Run(UWorld* World)
	{
		if (!World || GIsEditor || !FParse::Param(FCommandLine::Get(), TEXT("FrontierWorldTest")) ||
		    (World->GetMapName() != TEXT("RTSWorld") && World->GetMapName() != TEXT("RTSTestMap")))
			return;
		const bool OK = Check(World);
		UE_LOG(LogTemp, Display, TEXT("WorldCheck %s"), OK ? TEXT("PASS") : TEXT("FAIL"));
		FPlatformMisc::RequestExitWithStatus(false, OK ? 0 : 1);
	}
};
static FAutoConsoleCommandWithWorld WorldCheck(TEXT("Frontier.CheckWorld"), TEXT("Standalone world checks"),
                                               FConsoleCommandWithWorldDelegate::CreateStatic(&FRTSWorldCheck::Run));
#endif
