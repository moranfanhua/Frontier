#if WITH_DEV_AUTOMATION_TESTS
#include "World/RTSWorldGrid.h"
#include "World/RTSGroundColor.h"
#include "World/RTSWorldMap.h"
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
		TActorIterator<ARTSWorldMap> Surface(World);
		if (!Surface)
			return false;
		const int32 Span = FMath::RoundToInt(2 * DrawLimit / CellSize);
		TBitArray<> Covered(false, Span * Span);
		uint32 Hash = 0;
		int32 Total = 0;
		for (int32 Kind = 0; Kind < Count; ++Kind)
		{
			auto* Layer = Surface->TerrainLayers[Kind].Get();
			if (!Layer || !Layer->GetStaticMesh() || Layer->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
				return false;
			Total += Layer->GetInstanceCount();
			Hash = HashCombine(Hash, GetTypeHash(Kind));
			for (int32 I = 0; I < Layer->GetInstanceCount(); ++I)
			{
				FTransform Transform;
				Layer->GetInstanceTransform(I, Transform);
				const FVector P = Transform.GetLocation();
				if (P.GetAbsMax() > DrawLimit + .01)
					return false;
				Hash = HashCombine(Hash, GetTypeHash(P));
				if (Kind == Ripple || Kind == Pebble)
				{
					const float Wet = WaterWeight(Surface->Layout, Surface->ActiveSeed, P);
					if ((Kind == Ripple && Wet < .649f) || (Kind == Pebble && Wet > .281f))
						return false;
				}
				if (Kind > Road || Kind == Rock)
					continue;
				const int32 Id = FMath::FloorToInt((P.X + DrawLimit) / CellSize) +
				                 Span * FMath::FloorToInt((P.Y + DrawLimit) / CellSize);
				if (Id < 0 || Id >= Covered.Num() || Covered[Id])
					return false;
				Covered[Id] = true;
				const auto Tile = Surface->Layout.Tiles[Index(P)];
				if (Kind != (Tile == Rock ? Grass : Tile))
					return false;
			}
		}
		if (Covered.CountSetBits() != Span * Span || !Surface->Barriers->GetInstanceCount())
			return false;
		UE_LOG(LogTemp, Display, TEXT("WorldCheck ground=%d display=%d instances=%d layoutHash=%u"), Cells * Cells,
		       Span * Span, Total, Hash);
		FLayout Replay;
		Replay.Generate(Surface->ActiveSeed, Surface->Layout.Type, Surface->Generation);
		if (Replay.Tiles != Surface->Layout.Tiles || Replay.Regions != Surface->Layout.Regions ||
		    Replay.Camps != Surface->Layout.Camps)
			return false;
		for (auto Type : {ERTSMapType::Plains, ERTSMapType::Canyon, ERTSMapType::Lakes, ERTSMapType::Forest,
		                  ERTSMapType::Basin, ERTSMapType::Mountains})
		{
			int32 Roads = 0, Lakes = 0, Rocks = 0, Woods = 0;
			UE_LOG(LogTemp, Display, TEXT("WorldCheck testing %s"), *UEnum::GetValueAsString(Type));
			for (int32 Seed = 0; Seed <= 1000; ++Seed)
			{
				FLayout Plan;
				Plan.Generate(Seed, Type, Surface->Generation);
				if (!Plan.Connected() || Plan.Ore.Num() != 3 || Plan.Crystals.Num() != 3 || Plan.Camps.Num() != 2)
				{
					UE_LOG(LogTemp, Error, TEXT("WorldCheck layout seed=%d"), Seed);
					return false;
				}
				// 草地和森林本身也可通行。只保留道路和预留草甸，防止支路漏铺仍通过普通连通检查。
				FLayout Network = Plan;
				for (auto& Tile : Network.Tiles)
					if (Tile != Road && Tile != Meadow)
						Tile = Rock;
				auto Zone = [&](FVector Point) { return Plan.Regions[Index(Point)]; };
				if (Plan.Type != Type || Zone(HomeCenter) != ERegion::Home || Zone(Plan.Relic) != ERegion::Contested ||
				    Zone(Plan.Pass.CenterPoint) != ERegion::Contested || Zone(Plan.Ore[1]) != ERegion::Expansion ||
				    Zone(Plan.Crystals[1]) != ERegion::Expansion || Zone(Plan.Ore[2]) != ERegion::Contested ||
				    Zone(Plan.Crystals[2]) != ERegion::Contested || Zone(Plan.Camps[0]) != ERegion::Stronghold ||
				    Zone(Plan.Camps[1]) != ERegion::Stronghold || Zone(Plan.Headquarters) != ERegion::Stronghold)
				{
					UE_LOG(LogTemp, Error, TEXT("WorldCheck regions seed=%d"), Seed);
					return false;
				}
				for (int X = -1; X <= 1; ++X)
					for (int Y = -2; Y <= 2; ++Y)
					{
						const int Id = Index(Plan.Pass.At(X, Y));
						if (FMath::Abs(Y) == 2 ? Plan.Passable(Id) : Plan.Tiles[Id] != Road)
						{
							UE_LOG(LogTemp, Error, TEXT("WorldCheck pass seed=%d"), Seed);
							return false;
						}
						Network.Tiles[Id] = Rock;
					}
				// 封住隘口再验证支路可绕行。
				if (!Network.Connected())
				{
					UE_LOG(LogTemp, Error, TEXT("WorldCheck road network seed=%d"), Seed);
					return false;
				}
				for (auto P : Plan.Camps)
				{
					if (ShortestDelta(HomeCenter, P).Size2D() < 10000)
						return false;
					// 最大集结偏移约 976 cm。营地周围 5×5 格应对任意进攻方向保持开阔。
					for (int32 Y = -2; Y <= 2; ++Y)
						for (int32 X = -2; X <= 2; ++X)
							if (!Plan.Passable(Index(P + FVector(X * CellSize, Y * CellSize, 0))))
							{
								UE_LOG(LogTemp, Error, TEXT("WorldCheck camp clearance seed=%d"), Seed);
								return false;
							}
				}
				for (auto P : {Plan.Ore[0], Plan.Crystals[0]})
				{
					const double Distance = ShortestDelta(HomeCenter, P).Size2D();
					if (Distance < 3500 || Distance > 4500)
					{
						UE_LOG(LogTemp, Error, TEXT("WorldCheck near resource seed=%d distance=%.1f"), Seed, Distance);
						return false;
					}
				}
				if (Seed > 0)
					for (int32 I = 0; I < Plan.Tiles.Num(); ++I)
					{
						Roads += Plan.Tiles[I] == Road;
						Lakes += Plan.Tiles[I] == Water;
						Rocks += Plan.Tiles[I] == Rock;
						Woods += Plan.Tiles[I] == Forest;
					}
			}
			UE_LOG(LogTemp, Display, TEXT("WorldCheck seeds=1..1000 roads=%d water=%d rock=%d forest=%d"), Roads, Lakes,
			       Rocks, Woods);
		}
		return true;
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
