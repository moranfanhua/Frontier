#include "RTSFormationSolver.h"

#include "NavigationSystem.h"

void FRTSFormationSolver::GenerateGridFormation(const FVector& Center, int32 Count, float Spacing,
                                                TArray<FVector>& OutLocations)
{
	// 清理上一次的计算结果
	OutLocations.Reset();

	// 检查输入参数
	if (Count <= 0 || !FMath::IsFinite(Spacing) || Spacing <= 0.f || Center.ContainsNaN())
	{
		return;
	}

	// 预留数组容量
	OutLocations.Reserve(Count);

	// 计算编队列数
	const int32 Columns = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(Count)));

	// 计算编队行数
	const int32 Rows = FMath::DivideAndRoundUp(Count, Columns);

	// 生成每个单位的位置
	for (int32 i = 0; i < Count; ++i)
	{
		// 当前行列索引
		const int32 Row = i / Columns;

		const int32 Column = i % Columns;

		// 当前行实际拥有的单位数量
		const int32 InRow = FMath::Min(Columns, Count - Row * Columns);

		// 计算相对编队中心的偏移
		const float X = (Row - (Rows - 1) * 0.5f) * Spacing;

		const float Y = (Column - (InRow - 1) * 0.5f) * Spacing;

		// 保存最终的世界坐标
		OutLocations.Add(Center + FVector(X, Y, 0.f));
	}
}
bool FRTSFormationSolver::TryProjectFormation(UWorld* World, const TArray<FVector>& Locations, float Spacing,
                                              TArray<FVector>& OutLocations)
{
	// 获取导航系统
	auto* Nav = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;

	// 检查输入
	if (!Nav || Locations.IsEmpty() || !FMath::IsFinite(Spacing) || Spacing <= 0.f)
	{
		OutLocations.Reset();

		return false;
	}

	// 编队整体偏移候选
	const FVector Offsets[] = {FVector::ZeroVector,

	                           FVector(Spacing, 0, 0),        FVector(-Spacing, 0, 0),

	                           FVector(0, Spacing, 0),        FVector(0, -Spacing, 0),

	                           FVector(Spacing, Spacing, 0),  FVector(Spacing, -Spacing, 0),

	                           FVector(-Spacing, Spacing, 0), FVector(-Spacing, -Spacing, 0)};

	// 导航投影范围
	const FVector QueryExtent(25.f, 25.f, 100.f);

	// 临时保存当前候选编队
	TArray<FVector> Projected;

	Projected.Reserve(Locations.Num());

	// 尝试每一种整体偏移
	for (const FVector& Offset : Offsets)
	{
		Projected.Reset();

		for (const FVector& Location : Locations)
		{
			FNavLocation Point;

			// 尝试将当前站位投影到导航网格
			if (!Nav->ProjectPointToNavigation(Location + Offset, Point, QueryExtent))
			{
				// 当前编队存在无效站位
				break;
			}

			Projected.Add(Point.Location);
		}

		// 所有单位的位置均投影成功
		if (Projected.Num() == Locations.Num())
		{
			// 将完整结果移交给调用者
			OutLocations = MoveTemp(Projected);

			UE_LOG(LogTemp, Display, TEXT("RTS Formation Valid: Offset = %s"), *Offset.ToString());

			return true;
		}
	}

	// 所有候选编队均不可用
	OutLocations.Reset();

	return false;
}
