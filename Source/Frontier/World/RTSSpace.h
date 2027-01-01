#pragma once
#include "World/RTSWorldGrid.h"

class ARTSWorldPreview;
struct FCollisionQueryParams;
namespace RTSWorld
{
ARTSWorldPreview* Map(const UWorld* World);
inline FVector Canonical(const UWorld* World, FVector P)
{
	return Map(World) ? Wrap(P) : P;
}
inline FVector Delta(const UWorld* World, FVector From, FVector To)
{
	return Canonical(World, To - From);
}
inline FVector Near(const UWorld* World, FVector Origin, FVector P)
{
	return Map(World) ? Origin + ShortestDelta(Origin, P) : P;
}
inline double Distance(const UWorld* World, FVector A, FVector B)
{
	return Delta(World, A, B).Size2D();
}
inline double Squared(const UWorld* World, FVector A, FVector B)
{
	return Delta(World, A, B).SizeSquared2D();
}
// 将行军起点换到目标附近的等价周期，终点始终在中心地图。保留同一控制器和移动请求。
FVector Prepare(AActor* Unit, FVector Goal);
AActor* Resolve(AActor* Hit);
AActor* Pick(AActor* Hit);
void Ignore(FCollisionQueryParams& Query, const AActor* Actor);
FVector OnScreen(const APlayerController* Player, FVector P);
} // namespace RTSWorld
