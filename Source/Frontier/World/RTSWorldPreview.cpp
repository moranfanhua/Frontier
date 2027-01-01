#include "World/RTSWorldPreview.h"
#include "World/RTSWorldGrid.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum ELayer
{
	Water,
	Shore,
	Meadow,
	Grass,
	Forest,
	Rock,
	Pine,
	Tip,
	Count
};
const FVector Colors[Count] = {{.035, .23, .35}, {.66, .51, .26}, {.36, .52, .18},   {.22, .4, .14},
                               {.11, .27, .12},  {.32, .33, .31}, {.032, .16, .085}, {.08, .31, .14}};

// 每层噪声都在完整一圈内采样整数个周期，末端插值回第一个样本。
double Sample(const TArray<float>& Field, int32 X, int32 Y, int32 Step)
{
	auto Smooth = [](double T) { return T * T * (3. - 2. * T); };
	const int32 A = X / Step * Step, B = Y / Step * Step;
	const double U = Smooth(double(X - A) / Step), V = Smooth(double(Y - B) / Step);
	auto Row = [&](int32 J)
	{
		return FMath::Lerp(double(Field[RTSWorld::CellIndex(A, J)]), double(Field[RTSWorld::CellIndex(A + Step, J)]),
		                   U);
	};
	return FMath::Lerp(Row(B), Row(B + Step), V);
}
} // namespace

ARTSWorldPreview::ARTSWorldPreview()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(
	    TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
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
	using namespace RTSWorld;
	int32 ActiveSeed = Seed;
	FParse::Value(FCommandLine::Get(), TEXT("WorldSeed="), ActiveSeed);
	FRandomStream Random(ActiveSeed);
	TArray<float> Field;
	for (int32 I = 0; I < Cells * Cells; ++I)
		Field.Add(Random.FRand());

	TArray<FTransform> Instances[Count];
	auto Add = [&](ELayer Layer, FVector Center, FVector Size, double Yaw = 0.)
	{
		// 只生成一次地貌，八个相邻周期共用同一批网格和材质。
		for (int32 I = -1; I <= 1; ++I)
			for (int32 J = -1; J <= 1; ++J)
				Instances[Layer].Emplace(FRotator(0, Yaw, 0), Center + FVector(I * Side, J * Side, 0), Size / 100.);
	};

	for (int32 Y = 0; Y < Cells; ++Y)
		for (int32 X = 0; X < Cells; ++X)
		{
			const FVector P((X + .5) * CellSize - Side / 2, (Y + .5) * CellSize - Side / 2, 0);
			const double H = .55 * Sample(Field, X, Y, 8) + .3 * Sample(Field, X, Y, 4) + .15 * Sample(Field, X, Y, 2);
			ELayer Ground = H < .32 ? Water : H < .37 ? Shore : H < .48 ? Meadow : H < .61 ? Grass : Forest;
			if (P.SizeSquared2D() < FMath::Square(1800.))
				Ground = Meadow;
			const double Top = Ground == Water ? -45. : 0.;
			Add(Ground, P + FVector(0, 0, Top - 60), FVector(CellSize, CellSize, 120));
			if (H > .74 && Ground == Forest)
			{
				Add(Rock, P + FVector(0, 0, 65), FVector(390, 340, Random.FRandRange(240, 590)),
				    Random.FRandRange(0, 90));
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
	UE_LOG(LogTemp, Display, TEXT("RTS world preview seed=%d cells=%d"), ActiveSeed, Cells * Cells);
}
