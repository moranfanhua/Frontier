#include "World/RTSWorldMap.h"
#include "Match/RTSSession.h"
#include "World/RTSWorldGrid.h"
#include "Buildings/RTSFoundation.h"
#include "Buildings/RTSBuildingModel.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "NavAreas/NavArea_Null.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/RTSGroundColor.h"
#include "Async/Async.h"
#include "UObject/ConstructorHelpers.h"

using namespace RTSWorld;
namespace
{
const FVector Colors[RTSWorld::Count] = {{.008, .073, .127}, {.35, .241, .10},   {.123, .221, .078}, {.085, .175, .062},
                                         {.036, .104, .055}, {.082, .093, .128}, {.192, .148, .067}, {.007, .041, .028},
                                         {.014, .087, .041}, {.054, .119, .028}, {.135, .145, .157}, {.128, .088, .032},
                                         {.046, .227, .265}, {.065, .033, .014}, {.22, .304, .064}};

// 装饰仅附在实际的基地上，随基地销毁，不参加选中、视线或寻路。
void DressBase(ARTSFoundation* Base, UStaticMesh* Cube, UMaterialInterface* Mat)
{
	const FVector Navy(.016, .031, .046), Steel(.064, .11, .135), Teal(.012, .41, .32), Sand(.46, .32, .115);
	auto Part = [&](FVector P, FVector Size, FVector Tint, double Yaw = 0.)
	{
		auto* Mesh = NewObject<UStaticMeshComponent>(Base);
		Mesh->SetupAttachment(Base->GetRootComponent());
		Mesh->SetStaticMesh(Cube);
		Mesh->SetMaterial(0, Mat);
		Mesh->SetRelativeLocationAndRotation(P, FRotator(0, Yaw, 0));
		Mesh->SetRelativeScale3D(Size / 100.);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->RegisterComponent();
		Mesh->SetVectorParameterValueOnMaterials(TEXT("Color"), Tint);
	};
	Part({0, 0, 8}, {590, 590, 16}, Navy);
	Part({0, 0, 302}, {512, 512, 12}, Navy);
	Part({0, 0, 319}, {440, 440, 26}, Steel);
	for (int SX : {-1, 1})
		for (int SY : {-1, 1})
		{
			const FVector Corner(SX * 218, SY * 218, 0);
			Part(Corner + FVector(0, 0, 169), {82, 82, 335}, Navy);
			Part(Corner + FVector(0, 0, 339), {60, 60, 10}, Teal);
		}
	Part({0, 0, 349}, {218, 218, 40}, Navy, 45);
	Part({0, 0, 372}, {166, 166, 7}, Teal, 45);
	Part({0, 0, 381}, {119, 119, 14}, Navy, 45);
	Part({0, 0, 392}, {62, 62, 12}, Teal, 45);
	for (int I = -3; I <= 3; ++I)
		for (int Sign : {-1, 1})
			Part({I * 33., Sign * 182., 340}, {20, 43, 18}, Sand);
	Part({-252, 0, 105}, {8, 230, 206}, Navy);
	for (int I = -2; I <= 2; ++I)
		Part({-258., I * 40., 110.}, {5, 20, 128}, Steel);
	Part({-262, 0, 223}, {16, 235, 17}, Teal);
}
} // namespace

ARTSWorldMap::ARTSWorldMap()
{
	static ConstructorHelpers::FObjectFinderOptional<URTSWorldGeneration> Rules(
	    TEXT("/Game/RTS/Data/DA_WorldGeneration"));
	static ConstructorHelpers::FObjectFinderOptional<URTSBuildingVision> Ranges(
	    TEXT("/Game/RTS/Data/DA_BuildingVision"));
	Generation = Rules.Get();
	Vision = Ranges.Get();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Game/RTS/World/SM_Crown.SM_Crown"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Stone(TEXT("/Game/RTS/World/SM_Ridge.SM_Ridge"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Blades(TEXT("/Game/RTS/World/SM_Grass.SM_Grass"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(
	    TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(
	    TEXT("/Game/RTS/Materials/M_WorldSurface.M_WorldSurface"));
	SurfaceMaterial = Surface.Object;
	Barriers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Barriers"));
	Barriers->SetupAttachment(GetRootComponent());
	Barriers->SetStaticMesh(Cube.Object);
	Barriers->SetHiddenInGame(true);
	Barriers->SetCollisionProfileName(TEXT("BlockAll"));
	Barriers->SetCanEverAffectNavigation(false);
	for (int32 I = 0; I < Count; ++I)
	{
		auto* Layer = CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Layer%d"), I));
		Layer->SetupAttachment(GetRootComponent());
		Layer->SetStaticMesh((I == Pine || I == Tip)      ? Cone.Object
		                     : (I == Rock || I == Pebble) ? Stone.Object
		                     : (I == Tuft || I == Fern)   ? Blades.Object
		                                                  : Cube.Object);
		Layer->SetMaterial(0, Mat.Object);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(I == Rock || I == Pine || I == Tip || I == Bark || I == Pebble);
		TerrainLayers.Add(Layer);
	}
}

void ARTSWorldMap::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ARTSFoundation> Base(GetWorld()); Base; ++Base)
		if (!FRTSBuildingModel::Find(*Base))
			DressBase(*Base, TerrainLayers[Meadow]->GetStaticMesh(), TerrainLayers[Meadow]->GetMaterial(0));
	Sight.Init(0, Cells * Cells);
	ActiveSeed = Seed ? Seed : FMath::RandRange(1, 999999999);
	FParse::Value(FCommandLine::Get(), TEXT("WorldSeed="), ActiveSeed);
	ERTSMapType Requested = MapType;
	FString Override;
	if (FParse::Value(FCommandLine::Get(), TEXT("WorldType="), Override))
	{
		const int64 Value = StaticEnum<ERTSMapType>()->GetValueByNameString(Override);
		if (Value >= 0 && Value <= static_cast<int64>(ERTSMapType::Mountains))
			Requested = static_cast<ERTSMapType>(Value);
		else
			UE_LOG(LogTemp, Warning, TEXT("Unknown WorldType=%s, using level setting"), *Override);
	}
	if (auto* Session = URTSGameInstance::Get(GetWorld()); Session && Session->Configured)
	{
		ActiveSeed = Session->Rules.Seed;
		Requested = Session->Rules.Type;
	}
	if (const TCHAR* Recovery = GetWorld()->URL.GetOption(TEXT("RecoverySeed="), nullptr))
		ActiveSeed = FCString::Atoi(Recovery);
	if (!Generation)
		Generation = GetMutableDefault<URTSWorldGeneration>();
	if (!Vision)
		Vision = GetMutableDefault<URTSBuildingVision>();
	Layout.Generate(ActiveSeed, Requested, Generation);
	UE_LOG(LogTemp, Display, TEXT("RTS layout type=%s pass=%s relic=%s"), *UEnum::GetValueAsString(Layout.Type),
	       *Layout.Pass.CenterPoint.ToString(), *Layout.Relic.ToString());
	if (!Layout.Connected())
		return;
	// 后台任务独占布局快照，不持有 Actor。关卡提前卸载时任务结果随共享状态释放。
	if (SurfaceMaterial)
		GroundJob = Async(EAsyncExecution::ThreadPool,
		                  [Plan = Layout, WorldSeed = ActiveSeed]() { return BakeGroundPixels(Plan, WorldSeed); });
	FRandomStream Random(ActiveSeed);
	FRandomStream Detail(ActiveSeed ^ 0x4bd1);
	TArray<FTransform> Blocks;
	TArray<FTransform> Instances[Count];
	auto Add = [&](ETile Layer, FVector Center, FVector Size, double Yaw = 0.)
	{
		// 仅复制镜头可能看见的边缘和角落。导航阻挡仍按扩展后的导航区域生成。
		for (int32 I = -1; I <= 1; ++I)
			for (int32 J = -1; J <= 1; ++J)
			{
				const FVector At = Center + FVector(I * Side, J * Side, 0);
				if (At.GetAbsMax() <= DrawLimit)
					Instances[Layer].Emplace(FRotator(0, Yaw, 0), At, Size / 100.);
			}
	};

	for (int32 Y = 0; Y < Cells; ++Y)
		for (int32 X = 0; X < Cells; ++X)
		{
			const int32 Id = CellIndex(X, Y);
			const FVector P = Center(Id);
			const auto Ground = static_cast<ETile>(Layout.Tiles[Id]);
			const double Top = 0.;
			Add(Ground == Rock ? Grass : Ground, P + FVector(0, 0, Top - 60), FVector(CellSize, CellSize, 120));
			// 独立随机流让装饰密度变化不影响布局或树木位置。
			const double DX0 = Detail.FRandRange(-195, 195);
			const FVector Accent = P + FVector(DX0, Detail.FRandRange(-195, 195), 0);
			const double Angle = Detail.FRandRange(0, 360);
			if (Ground == Meadow || Ground == Grass || Ground == Forest)
			{
				for (int32 I = 0; I < 3; ++I)
				{
					const double S = Detail.FRandRange(.48, .94);
					const FVector Pt = Accent + FVector(65 * I, 0, 0).RotateAngleAxis(Angle, FVector::UpVector);
					if (WaterWeight(Layout, ActiveSeed, Pt) < .30f)
						Add(I == 2 ? Fern : Tuft, Pt, FVector(83, 68, 36) * S, Angle + I * 42);
				}
			}
			if ((Ground == Road || Ground == Shore || Ground == Rock || Detail.FRand() < .22f) &&
			    WaterWeight(Layout, ActiveSeed, Accent) < .28f &&
			    WaterWeight(Layout, ActiveSeed, Accent + FVector(13, 32, 0)) < .28f)
			{
				Add(Pebble, Accent, FVector(59, 35, 27), Angle);
				Add(Pebble, Accent + FVector(13, 32, 0), FVector(23, 26, 21), Angle + 57);
			}
			if (Ground == Road || Ground == Water)
				for (int I = 0; I < 3; ++I)
				{
					const double Length = Detail.FRandRange(29, 127);
					const FVector At = Accent + FVector(I * 35, I * 21, Top + .7);
					const FVector End =
					    FVector(0, Length * .5, 0).RotateAngleAxis(Ground == Water ? 0. : Angle, FVector::UpVector);
					auto Fits = [&](FVector P0)
					{
						const float Wet = WaterWeight(Layout, ActiveSeed, P0);
						return Ground == Water ? Wet > .65f : Wet < .3f;
					};
					if (!Fits(At) || !Fits(At - End) || !Fits(At + End))
						continue;
					Add(Ground == Water ? Ripple : Trail, At, FVector(6, Length, 1), Ground == Water ? 0. : Angle);
				}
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
					Add(Rock, P + FVector(0, 0, Height * .38), FVector(560, 545, Height * 1.17),
					    Random.FRandRange(-12, 12));
					Add(Rock, P + FVector(-110, 96, Height * .21), FVector(285, 280, Height * .62),
					    Random.FRandRange(0, 35));
				}
			}
			else if (Ground == Forest)
			{
				for (int32 Tree = 0; Tree < 3; ++Tree)
				{
					const double DX = Random.FRandRange(-175, 175);
					const FVector Base = P + FVector(DX, Random.FRandRange(-175, 175), 0);
					const double S = Random.FRandRange(.7, 1.35);
					Add(Bark, Base + FVector(0, 0, 55 * S), FVector(24, 24, 110) * S);
					Add(Pine, Base + FVector(0, 0, 146 * S), FVector(186, 186, 198) * S, Angle);
					Add(Tip, Base + FVector(0, 0, 216 * S), FVector(139, 139, 193) * S, Angle + 20);
				}
			}
		}

	// 烘焙期间先用地貌底色显示，碰撞和导航不必等待贴图。
	for (int32 I = 0; I < Count; ++I)
	{
		TerrainLayers[I]->SetVectorParameterValueOnMaterials(TEXT("Color"), Colors[I]);
		TerrainLayers[I]->AddInstances(Instances[I], false, false, false);
	}
	Barriers->SetCanEverAffectNavigation(false);
	Barriers->AddInstances(Blocks, false, false, false);
	// ISM 的物理碰撞与 Recast 禁行区分开。空 ISM 注册后批量加实例不一定导出导航几何。
	for (const auto& Region : Blocks)
	{
		auto* Obstacle = NewObject<UBoxComponent>(this);
		Obstacle->SetupAttachment(GetRootComponent());
		Obstacle->InitBoxExtent(Region.GetScale3D() * 50. + FVector(38, 38, 40));
		Obstacle->SetRelativeLocation(Region.GetLocation());
		Obstacle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Obstacle->bDynamicObstacle = true;
		Obstacle->SetAreaClassOverride(UNavArea_Null::StaticClass());
		Obstacle->SetCanEverAffectNavigation(true);
		Obstacle->RegisterComponent();
	}
	UE_LOG(LogTemp, Display, TEXT("RTS world seed=%d cells=%d"), ActiveSeed, Cells * Cells);
}

void ARTSWorldMap::FinishGround()
{
	if (!GroundJob.IsValid() || !GroundJob.IsReady())
		return;
	auto Pixels = GroundJob.Consume();
	auto* Surface = UMaterialInstanceDynamic::Create(SurfaceMaterial, this);
	if (!ensure(Surface))
		return;
	Surface->SetScalarParameterValue(TEXT("WorldSide"), Side);
	Surface->SetTextureParameterValue(TEXT("GroundColor"), UploadGroundColor(Pixels));
	for (int32 I = 0; I <= Road; ++I)
		if (I != Rock)
			TerrainLayers[I]->SetMaterial(0, Surface);
	bGroundReady = true;
	UE_LOG(LogTemp, Display, TEXT("RTS ground ready seed=%d width=%d"), ActiveSeed, GroundWidth);
}
