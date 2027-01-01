#pragma once
#include "World/RTSWorldLayout.h"
#include "Engine/Texture2D.h"

namespace RTSWorld
{
// 与贴图相同的水面权重，供装饰选点使用。
float WaterWeight(const FLayout& Layout, int32 Seed, FVector Point);
inline constexpr int32 GroundDensity = 32;
inline constexpr int32 GroundWidth = Cells * GroundDensity;
TArray<FColor> BakeGroundPixels(const FLayout& Layout, int32 Seed);
UTexture2D* UploadGroundColor(const TArray<FColor>& Pixels);
} // namespace RTSWorld
