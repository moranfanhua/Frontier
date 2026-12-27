#pragma once

#include "CoreMinimal.h"

class UWorld;

// RTS 编队计算工具类
class FRONTIER_API FRTSFormationSolver
{
public:
	// 生成矩形编队坐标
	static void GenerateGridFormation(const FVector& Center, int32 Count, float Spacing, TArray<FVector>& OutLocations);

	// 尝试将整个编队投影到导航网格
	static bool TryProjectFormation(UWorld* World, const TArray<FVector>& Locations, float Spacing,
	                                TArray<FVector>& OutLocations);
};