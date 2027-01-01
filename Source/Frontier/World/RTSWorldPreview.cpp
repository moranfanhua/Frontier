#include "World/RTSWorldPreview.h"
#include "World/RTSWorldGrid.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

using namespace RTSWorld;
namespace
{
const FVector Colors[RTSWorld::Count] = {{.012, .097, .17}, {.51, .35, .155},   {.22, .35, .10},
                                         {.10, .235, .06},  {.048, .145, .064}, {.17, .18, .21},
                                         {.36, .245, .121}, {.013, .071, .043}, {.035, .15, .074}};
}

ARTSWorldPreview::ARTSWorldPreview()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(
	    TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Barriers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Barriers"));
	Barriers->SetupAttachment(GetRootComponent());
	Barriers->SetStaticMesh(Cube.Object);
	Barriers->SetHiddenInGame(true);
	Barriers->SetCollisionProfileName(TEXT("BlockAll"));
	Barriers->SetCanEverAffectNavigation(true);
	for (int32 I = 0; I < Count; ++I)
	{
		auto* Layer = CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Layer%d"), I));
		Layer->SetupAttachment(GetRootComponent());
		Layer->SetStaticMesh(I >= Pine ? Cone.Object : Cube.Object);
		Layer->SetMaterial(0, Mat.Object);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(I >= Rock);
		TerrainLayers.Add(Layer);
	}
}

void ARTSWorldPreview::BeginPlay()
{
	Super::BeginPlay();
	Sight.Init(0, Cells * Cells);
	ActiveSeed = Seed ? Seed : FMath::RandRange(1, 999999999);
	FParse::Value(FCommandLine::Get(), TEXT("WorldSeed="), ActiveSeed);
	Layout.Generate(ActiveSeed);
	if (!ensure(Layout.Connected()))
		return;
	FRandomStream Random(ActiveSeed);
	TArray<FTransform> Blocks;
	TArray<FTransform> Instances[Count];
	auto Add = [&](ETile Layer, FVector Center, FVector Size, double Yaw = 0.)
	{
		// 只生成一次地貌，八个相邻周期共用同一批网格和材质。
		for (int32 I = -1; I <= 1; ++I)
			for (int32 J = -1; J <= 1; ++J)
				Instances[Layer].Emplace(FRotator(0, Yaw, 0), Center + FVector(I * Side, J * Side, 0), Size / 100.);
	};

	for (int32 Y = 0; Y < Cells; ++Y)
		for (int32 X = 0; X < Cells; ++X)
		{
			const int32 Id = CellIndex(X, Y);
			const FVector P = Center(Id);
			const auto Ground = static_cast<ETile>(Layout.Tiles[Id]);
			const double Top = Ground == Water ? -45. : 0.;
			Add(Ground == Rock ? Grass : Ground, P + FVector(0, 0, Top - 60), FVector(CellSize, CellSize, 120));
			if (!Layout.Passable(Id))
			{
				// 同一行连续的水域或岩壁共享一块阻挡体。
				if (X == 0 || Layout.Passable(Id - 1))
				{
					int32 N = 1;
					while (X + N < Cells && !Layout.Passable(Id + N))
						++N;
					for (int32 A = -1; A <= 1; ++A)
						for (int32 B = -1; B <= 1; ++B)
						{
							const FVector At = P + FVector(A * Side + (N - 1) * CellSize * .5, B * Side, 120);
							if (FMath::Abs(At.X) <= 34500 + N * CellSize * .5 && FMath::Abs(At.Y) <= 35000)
								Blocks.Emplace(FRotator::ZeroRotator, At,
								               FVector(N * CellSize / 100., CellSize / 100., 2.5));
						}
				}
				if (Ground == Rock)
				{
					const double Height = Random.FRandRange(270, 540);
					Add(Rock, P + FVector(0, 0, Height * .38), FVector(440, 420, Height), Random.FRandRange(-12, 12));
					Add(Rock, P + FVector(-110, 96, Height * .21), FVector(285, 280, Height * .62),
					    Random.FRandRange(0, 35));
				}
			}
			else if (Ground == Forest || (Ground == Grass && Random.FRand() < .12f))
			{
				for (int32 Tree = 0; Tree < 3; ++Tree)
				{
					const double DX = Random.FRandRange(-175, 175);
					const FVector Base = P + FVector(DX, Random.FRandRange(-175, 175), 0);
					const double S = Random.FRandRange(.7, 1.35);
					Add(Pine, Base + FVector(0, 0, 110 * S), FVector(180, 180, 220) * S);
					Add(Tip, Base + FVector(0, 0, 205 * S), FVector(135, 135, 190) * S);
				}
			}
		}

	for (int32 I = 0; I < Count; ++I)
	{
		TerrainLayers[I]->SetVectorParameterValueOnMaterials(TEXT("Color"), Colors[I]);
		TerrainLayers[I]->AddInstances(Instances[I], false, false, false);
	}
	Barriers->AddInstances(Blocks, false, false, true);
	UE_LOG(LogTemp, Display, TEXT("RTS world preview seed=%d cells=%d"), ActiveSeed, Cells * Cells);
}
