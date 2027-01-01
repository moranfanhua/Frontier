#pragma once

#include "CoreMinimal.h"

// UE 单位为厘米。原点位于中心，两个水平轴均采用左闭右开区间。
namespace RTSWorld
{
inline constexpr int32 Cells = 64;
inline constexpr double CellSize = 500.;
inline constexpr double Side = Cells * CellSize;

// 远景镜头之外额外保留一圈安全余量，避免复制完整的九张显示地图。
inline constexpr double DrawLimit = Side * .5 + 10000.;

inline double WrapAxis(double Value)
{
	return Value - Side * FMath::FloorToDouble(Value / Side + .5);
}

inline FVector Wrap(FVector Point)
{
	return FVector(WrapAxis(Point.X), WrapAxis(Point.Y), Point.Z);
}

inline FVector ShortestDelta(FVector From, FVector To)
{
	return Wrap(To - From);
}

inline int32 CellIndex(int32 X, int32 Y)
{
	auto Axis = [](int32 I) { return (I % Cells + Cells) % Cells; };
	return Axis(Y) * Cells + Axis(X);
}
inline int32 Index(FVector Point)
{
	return CellIndex(FMath::FloorToInt(Point.X / CellSize) + Cells / 2,
	                 FMath::FloorToInt(Point.Y / CellSize) + Cells / 2);
}

inline FVector Center(int32 I)
{
	return FVector((I % Cells + .5) * CellSize - Side / 2, (I / Cells + .5) * CellSize - Side / 2, 0);
}
} // namespace RTSWorld
