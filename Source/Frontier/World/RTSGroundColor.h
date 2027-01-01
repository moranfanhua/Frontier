#pragma once
#include "World/RTSWorldLayout.h"
#include "Engine/Texture2D.h"

namespace RTSWorld
{
// 与贴图相同的水面权重，供装饰选点使用。
float WaterWeight(const FLayout& Layout, int32 Seed, FVector Point);
UTexture2D* MakeGroundColor(const FLayout& Layout, int32 Seed);
} // namespace RTSWorld
