#include "World/RTSWorldLayout.h"

URTSWorldGeneration::URTSWorldGeneration()
{
	Terrain.Add(ERTSMapType::Plains, FRTSTerrainProfile(.21, .70, .84));
	Terrain.Add(ERTSMapType::Lakes, FRTSTerrainProfile(.43, .61, .82));
	Terrain.Add(ERTSMapType::Forest, FRTSTerrainProfile(.24, .46, .80));
	Terrain.Add(ERTSMapType::Mountains, FRTSTerrainProfile(.20, .54, .61));
	Terrain.Add(ERTSMapType::Canyon, FRTSTerrainProfile(.14, .61, .69));
	Terrain.Add(ERTSMapType::Basin, FRTSTerrainProfile());
}
namespace RTSWorld
{
// 取样间距均能整除地图边长，最后一个区间自然插值回第 0 列或行。
static double Sample(const TArray<float>& Field, int32 X, int32 Y, int32 Step)
{
	auto Smooth = [](double T) { return T * T * (3. - 2. * T); };
	const int32 A = X / Step * Step, B = Y / Step * Step;
	auto Row = [&](int32 J)
	{
		return FMath::Lerp(double(Field[CellIndex(A, J)]), double(Field[CellIndex(A + Step, J)]),
		                   Smooth(double(X - A) / Step));
	};
	return FMath::Lerp(Row(B), Row(B + Step), Smooth(double(Y - B) / Step));
}

// 在主地图内铺路，避免把通向同一周期内目标的支路绕到另一张导航副本上。
static void ConnectRoad(TArray<uint8>& Tiles, const TBitArray<>& Excluded, int32 Start, int32 Goal)
{
	struct FStep
	{
		int32 Id, Cost, Estimate;
		bool operator<(const FStep& Other) const
		{
			return Estimate != Other.Estimate ? Estimate < Other.Estimate : Id < Other.Id;
		}
	};

	TArray<int32> Best, Parent;
	Best.Init(MAX_int32, Tiles.Num());
	Parent.SetNumUninitialized(Tiles.Num());
	TArray<FStep> Open;
	Best[Start] = 0;
	Open.HeapPush(FStep{Start, 0, 0});
	while (!Open.IsEmpty())
	{
		FStep Step;
		Open.HeapPop(Step, EAllowShrinking::No);
		if (Step.Cost != Best[Step.Id])
			continue;
		if (Step.Id == Goal)
			break;
		for (int32 DY = -1; DY <= 1; ++DY)
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const int32 X = Step.Id % Cells + DX, Y = Step.Id / Cells + DY;
				if ((!DX && !DY) || X < 1 || X >= Cells - 1 || Y < 1 || Y >= Cells - 1)
					continue;
				const int32 Next = CellIndex(X, Y);
				const int32 Move = DX && DY ? 14 : 10;
				if (Excluded[Next] || Step.Cost + Move >= Best[Next])
					continue;
				// 代价包含整条三格宽路面。允许穿过封闭障碍，但优先复用主路、绕开水域。
				const auto Tile = Tiles[Next];
				int32 Cost = Step.Cost + Move * (Tile == Road ? 1 : Tile == Forest || Tile == Shore ? 3 : 2);
				for (int32 J = -1; J <= 1; ++J)
					for (int32 I = -1; I <= 1; ++I)
					{
						const auto Ground = Tiles[Next + J * Cells + I];
						Cost += Ground == Water ? 60 : Ground == Rock ? 35 : 0;
					}
				if (Cost >= Best[Next])
					continue;
				Parent[Next] = Step.Id;
				Best[Next] = Cost;
				const int32 A = FMath::Abs(Goal % Cells - X), B = FMath::Abs(Goal / Cells - Y);
				Open.HeapPush(FStep{Next, Cost, Cost + 10 * FMath::Max(A, B) + 4 * FMath::Min(A, B)});
			}
	}
	if (!ensure(Best[Goal] != MAX_int32))
		return;
	for (int32 Id = Goal; Id != Start; Id = Parent[Id])
		for (int32 J = -1; J <= 1; ++J)
			for (int32 I = -1; I <= 1; ++I)
				Tiles[Id + J * Cells + I] = Road;
}

// 只在主图放置目标。镜像和坐标轴交换保留环形接缝处的安全距离。
static void PlaceRegions(FLayout& Plan, int32 Seed, const URTSWorldGeneration& Rules)
{
	FRandomStream R(Seed ^ 0x376a13);
	const double SX = R.RandRange(0, 1) ? 1. : -1.;
	const double SY = R.RandRange(0, 1) ? 1. : -1.;
	const bool SwapAxes = R.RandRange(0, 1) != 0;
	auto Local = [&](double X, double Y) { return SwapAxes ? FVector(SY * Y, SX * X, 0) : FVector(SX * X, SY * Y, 0); };
	auto Spot = [&](int X0, int X1, int Y0, int Y1)
	{
		const double X = R.RandRange(X0, X1) + .5;
		const double Y = R.RandRange(Y0, Y1) + .5;
		return Local(X, Y) * CellSize;
	};
	Plan.Pass = {Spot(14, 16, 10, 12), Local(1, 0)};
	Plan.Relic = Spot(24, 26, 15, 19);
	Plan.Camps = {Spot(-27, -25, 9, 17), Spot(-15, 14, -27, -24)};
	Plan.Ore[1] = Spot(-18, -16, 3, 7);
	Plan.Crystals[1] = Spot(3, 8, -17, -15);
	Plan.Ore[2] = Spot(23, 25, 4, 7);
	Plan.Crystals[2] = Spot(6, 10, 22, 25);
	if (R.RandRange(0, 1))
		Swap(Plan.Ore[1], Plan.Crystals[1]);
	if (R.RandRange(0, 1))
		Swap(Plan.Ore[2], Plan.Crystals[2]);

	Plan.Headquarters = Spot(-24, -21, -17, -13);
	Plan.Regions.Init(ERegion::Wild, Cells * Cells);
	auto Zone = [&](FVector Origin, double Radius, ERegion Region)
	{
		for (int I = 0; I < Plan.Regions.Num(); ++I)
			if (ShortestDelta(Origin, Center(I)).SizeSquared2D() <= FMath::Square(Radius))
				Plan.Regions[I] = Region;
	};
	for (auto P : {Plan.Ore[2], Plan.Crystals[2], Plan.Relic, Plan.Pass.CenterPoint})
		Zone(P, Rules.ContestedRadius, ERegion::Contested);
	Zone(Plan.Headquarters, Rules.StrongholdRadius, ERegion::Stronghold);
	for (auto P : Plan.Camps)
		Zone(P, Rules.StrongholdRadius, ERegion::Stronghold);
	for (auto P : {Plan.Ore[1], Plan.Crystals[1]})
		Zone(P, Rules.ExpansionRadius, ERegion::Expansion);
	Zone(HomeCenter, Rules.HomeRadius, ERegion::Home);
}

// 频率为整数周期，噪声、山谷和盆地在地图接缝两侧连续。
static ETile Terrain(const FLayout& Plan, int I, double H, double Broad, const FRTSTerrainProfile& Profile)
{
	double Lake = Profile.WaterLevel, Tree = Profile.ForestLevel, Ridge = Profile.RockLevel;
	const FVector P = Center(I);
	switch (Plan.Type)
	{
	case ERTSMapType::Canyon:
	{
		const double Lateral = Plan.Pass.Forward.X != 0 ? P.Y : P.X;
		H += .22 * FMath::Cos(8. * PI * Lateral / Side + 3. * Broad);

		break;
	}
	case ERTSMapType::Basin:
	{
		const double Radius = ShortestDelta(HomeCenter, P).Size2D();
		H += .42 * FMath::Max(0., 1. - FMath::Abs(Radius - 7800. - 2000. * (Broad - .5)) / 2300.);
		break;
	}
	default:
		break;
	}
	// 矿区留出可建设的外围，敌营外围更陡，争夺区减少遮挡。
	switch (Plan.Regions[I])
	{
	case ERegion::Expansion:
		H = .5 + (H - .5) * .62;
		break;
	case ERegion::Stronghold:
		H += .08;
		break;
	case ERegion::Contested:
		Tree += .08;
		break;
	default:
		break;
	}
	return H < Lake          ? Water
	       : H < Lake + .045 ? Shore
	       : H >= Ridge      ? Rock
	       : H >= Tree       ? Forest
	       : H < .48         ? Meadow
	                         : Grass;
}

// 让 A* 先绕过整个山口，包括中间预定的通道。外侧轮廓随地貌变化。
static TBitArray<> ReservePass(FLayout& Plan, const TArray<float>& Field)
{
	TBitArray<> Excluded(false, Plan.Tiles.Num());
	const auto Wall = Plan.Type == ERTSMapType::Lakes ? Water : Rock;
	for (int Sign : {-1, 1})
	{
		const int Length = Plan.Type == ERTSMapType::Plains ? 5 : Plan.Type == ERTSMapType::Canyon ? 8 : 7;
		for (int D = 0; D <= Length; ++D)
		{
			const int Row = Sign * D;
			const int Id = Index(Plan.Pass.At(0, Row));
			const int Width = D <= 2 ? 1 : D == Length ? 0 : 1 + int(Field[Id] * 3);
			for (int X = -Width; X <= Width; ++X)
			{
				if (D >= 2)
					Plan.Tiles[Index(Plan.Pass.At(X, Row))] = Wall;
				// 支路宽三格，其中心必须在保护区外再退一格。
				for (int DX = -1; DX <= 1; ++DX)
					for (int DY = -1; DY <= 1; ++DY)
						Excluded[Index(Plan.Pass.At(X + DX, Row + DY))] = true;
			}
		}
	}
	return Excluded;
}

void FLayout::Generate(int32 Seed, ERTSMapType Requested, const URTSWorldGeneration* Settings)
{
	const auto& Rules = Settings ? *Settings : *GetDefault<URTSWorldGeneration>();
	Type = Requested == ERTSMapType::Auto
	           ? static_cast<ERTSMapType>(
	                 FRandomStream(Seed ^ 0x257a).RandRange(1, static_cast<int>(ERTSMapType::Mountains)))
	           : Requested;
	FRandomStream Random(Seed);
	const double Angle = Random.FRandRange(0, 360);
	auto NearResource = [&](double Degrees)
	{
		return Center(
		    Index(HomeCenter + FVector(Rules.NearResourceDistance, 0, 0)
		                           .RotateAngleAxis(Angle + Degrees + Random.FRandRange(-9, 9), FVector::UpVector)));
	};
	Ore.SetNum(3);
	Crystals.SetNum(3);
	Ore[0] = NearResource(60);
	Crystals[0] = NearResource(340);
	PlaceRegions(*this, Seed, Rules);
	const auto* Profile = Rules.Terrain.Find(Type);
	if (!Profile)
		Profile = GetDefault<URTSWorldGeneration>()->Terrain.Find(Type);
	const auto Levels = Profile ? *Profile : FRTSTerrainProfile();
	TArray<float> Field;
	Tiles.SetNum(Cells * Cells);
	Field.Reserve(Tiles.Num());
	for (int32 I = 0; I < Tiles.Num(); ++I)
		Field.Add(Random.FRand());
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const int32 X = I % Cells, Y = I / Cells;
		const double Broad = Sample(Field, X, Y, 8);
		const double H = .55 * Broad + .3 * Sample(Field, X, Y, 4) + .15 * Sample(Field, X, Y, 2);
		Tiles[I] = Terrain(*this, I, H, Broad, Levels);
	}
	// 保留两条跨接缝的主干道。先清出基地和目标周围的空地，再连接远处目标。
	TArray<FVector> Targets = {Relic, Headquarters};
	Targets.Append(Camps);
	Targets.Append(Ore);
	Targets.Append(Crystals);
	TBitArray<> Clear(false, Tiles.Num());
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const FVector P = Center(I);
		if (FMath::Min(FMath::Abs(P.X), FMath::Abs(P.Y)) < 900)
			Tiles[I] = Road;
		Clear[I] = (P - HomeCenter).SizeSquared2D() < FMath::Square(double(Rules.BaseClearing));
		for (const FVector& Goal : Targets)
			if ((P - Goal).SizeSquared2D() < FMath::Square(double(Rules.TargetClearing)))
			{
				Clear[I] = true;
				break;
			}
		if (Clear[I])
			Tiles[I] = Meadow;
	}
	// 两处近矿的预留区与基地重叠，工人可直接到达。
	const auto Excluded = ReservePass(*this, Field);
	const int32 Start = Index(HomeCenter);
	for (const FVector& Goal : Targets)
		if (Goal != Ore[0] && Goal != Crystals[0])
			ConnectRoad(Tiles, Excluded, Start, Index(Goal));
	// 两端分别接入基地和遗迹，最后打开三格宽的捷径。
	ConnectRoad(Tiles, Excluded, Start, Index(Pass.At(-4, 0)));
	ConnectRoad(Tiles, Excluded, Index(Relic), Index(Pass.At(4, 0)));
	for (int X = -4; X <= 4; ++X)
		for (int Y = -1; Y <= 1; ++Y)
			Tiles[Index(Pass.At(X, Y))] = Road;
	for (int32 I = 0; I < Tiles.Num(); ++I)
		if (Clear[I])
			Tiles[I] = Meadow;
}

bool FLayout::Connected() const
{
	TBitArray<> Visited(false, Tiles.Num());
	TArray<int32> Queue = {Index(HomeCenter)};
	if (!Passable(Queue[0]))
		return false;
	Visited[Queue[0]] = true;
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const int32 X = Queue[Head] % Cells, Y = Queue[Head] / Cells;
		for (int32 I : {CellIndex(X - 1, Y), CellIndex(X + 1, Y), CellIndex(X, Y - 1), CellIndex(X, Y + 1)})
			if (!Visited[I] && Passable(I))
			{
				Visited[I] = true;
				Queue.Add(I);
			}
	}
	for (const auto* Group : {&Camps, &Ore, &Crystals})
		for (const auto& P : *Group)
			if (!Visited[Index(P)])
				return false;
	return Visited[Index(Relic)] && Visited[Index(Headquarters)];
}
} // namespace RTSWorld
