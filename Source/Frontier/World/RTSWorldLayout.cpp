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

void FLayout::Generate(int32 Seed)
{
	FRandomStream Random(Seed);
	const double Angle = Random.FRandRange(0, 360);
	auto Spot = [&](double Degrees, double Radius)
	{
		return Center(Index(
		    FVector(Radius, 0, 0).RotateAngleAxis(Angle + Degrees + Random.FRandRange(-9, 9), FVector::UpVector)));
	};
	Relic = Spot(0, 13100);
	Camps = {Spot(112, 12400), Spot(234, 12800)};
	Ore = {Spot(60, 5700), Spot(178, 8700), Spot(300, 10400)};
	Crystals = {Spot(340, 4750), Spot(139, 8200), Spot(268, 10800)};
	TArray<float> Field;
	Tiles.SetNum(Cells * Cells);
	for (int32 I = 0; I < Tiles.Num(); ++I)
		Field.Add(Random.FRand());
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const int32 X = I % Cells, Y = I / Cells;
		const double H = .55 * Sample(Field, X, Y, 8) + .3 * Sample(Field, X, Y, 4) + .15 * Sample(Field, X, Y, 2);
		Tiles[I] = H < .32 ? Water : H < .37 ? Shore : H < .48 ? Meadow : H < .61 ? Grass : H < .74 ? Forest : Rock;
	}
	// 两条贯穿周期的干道保证四向出口，目标支路留出双向编队通行宽度。
	TArray<FVector> Targets = {Relic};
	Targets.Append(Camps);
	Targets.Append(Ore);
	Targets.Append(Crystals);
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const FVector P = Center(I);
		if (FMath::Min(FMath::Abs(P.X), FMath::Abs(P.Y)) < 900)
			Tiles[I] = Road;
		for (const FVector& Goal : Targets)
		{
			if (FMath::PointDistToSegment(P, FVector::ZeroVector, Goal) < 720)
				Tiles[I] = Road;
			if ((P - Goal).Size2D() < 1450)
			{
				Tiles[I] = Meadow;
				break;
			}
		}
		if ((P - FVector(-1000, 0, 0)).Size2D() < 3400)
			Tiles[I] = Meadow;
	}
}

bool FLayout::Connected() const
{
	TBitArray<> Visited(false, Tiles.Num());
	TArray<int32> Queue = {Index(FVector::ZeroVector)};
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
