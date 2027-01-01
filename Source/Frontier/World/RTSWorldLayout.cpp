#include "World/RTSWorldLayout.h"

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
static void ConnectRoad(TArray<uint8>& Tiles, int32 Goal)
{
	struct FStep
	{
		int32 Id, Cost, Estimate;
		bool operator<(const FStep& Other) const
		{
			return Estimate != Other.Estimate ? Estimate < Other.Estimate : Id < Other.Id;
		}
	};
	const int32 Start = Index(HomeCenter);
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
				if (Step.Cost + Move >= Best[Next])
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

void FLayout::Generate(int32 Seed)
{
	FRandomStream Random(Seed);
	const double Angle = Random.FRandRange(0, 360);
	auto Spot = [&](double Degrees, double Radius, FVector Origin = FVector::ZeroVector)
	{
		return Center(Index(
		    Origin +
		    FVector(Radius, 0, 0).RotateAngleAxis(Angle + Degrees + Random.FRandRange(-9, 9), FVector::UpVector)));
	};
	Relic = Spot(0, 13100);
	Camps = {Spot(112, 12400), Spot(234, 12800)};
	Ore = {Spot(60, 4000, HomeCenter), Spot(178, 8700), Spot(300, 10400)};
	Crystals = {Spot(340, 4000, HomeCenter), Spot(139, 8200), Spot(268, 10800)};
	TArray<float> Field;
	Tiles.SetNum(Cells * Cells);
	Field.Reserve(Tiles.Num());
	for (int32 I = 0; I < Tiles.Num(); ++I)
		Field.Add(Random.FRand());
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const int32 X = I % Cells, Y = I / Cells;
		const double H = .55 * Sample(Field, X, Y, 8) + .3 * Sample(Field, X, Y, 4) + .15 * Sample(Field, X, Y, 2);
		Tiles[I] = H < .32 ? Water : H < .37 ? Shore : H < .48 ? Meadow : H < .61 ? Grass : H < .74 ? Forest : Rock;
	}
	// 保留两条跨接缝的主干道。先清出基地和目标周围的空地，再连接远处目标。
	TArray<FVector> Targets = {Relic};
	Targets.Append(Camps);
	Targets.Append(Ore);
	Targets.Append(Crystals);
	TBitArray<> Clear(false, Tiles.Num());
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const FVector P = Center(I);
		if (FMath::Min(FMath::Abs(P.X), FMath::Abs(P.Y)) < 900)
			Tiles[I] = Road;
		Clear[I] = (P - HomeCenter).SizeSquared2D() < FMath::Square(3400.);
		for (const FVector& Goal : Targets)
			if ((P - Goal).SizeSquared2D() < FMath::Square(1450.))
			{
				Clear[I] = true;
				break;
			}
		if (Clear[I])
			Tiles[I] = Meadow;
	}
	// 两处近矿的预留区与基地重叠，工人可直接到达。
	for (const FVector& Goal : Targets)
		if (Goal != Ore[0] && Goal != Crystals[0])
			ConnectRoad(Tiles, Index(Goal));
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
	return Visited[Index(Relic)];
}
} // namespace RTSWorld
