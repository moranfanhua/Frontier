#include "World/RTSGroundColor.h"
#include "Async/ParallelFor.h"

namespace RTSWorld
{
namespace
{
// 以格为单位。所有频率都在 64 格内重复，左右及上下边界没有独立的随机样本。
float Noise(float X, float Y, int32 Frequency, uint32 Salt)
{
	const int32 Mask = Cells * Frequency - 1;
	X *= Frequency;
	Y *= Frequency;
	const int32 A = FMath::FloorToInt(X), B = FMath::FloorToInt(Y);
	auto Value = [=](int32 I, int32 J)
	{
		uint32 H = Salt + uint32(I & Mask) * 0x9e3779b9u + uint32(J & Mask) * 0x85ebca6bu;
		H = (H ^ (H >> 16)) * 0x7feb352du;
		H = (H ^ (H >> 15)) * 0x846ca68bu;
		return float(H >> 8) * (2.f / 16777216.f) - 1.f;
	};
	const float U = FMath::SmoothStep(0.f, 1.f, X - A);
	const float V = FMath::SmoothStep(0.f, 1.f, Y - B);
	return FMath::Lerp(FMath::Lerp(Value(A, B), Value(A + 1, B), U),
	                   FMath::Lerp(Value(A, B + 1), Value(A + 1, B + 1), U), V);
}

// RGB 存储陆地底色，A 存储水面覆盖率。先混合陆地再画水线，避免蓝绿色渗入整片沙地。
const FLinearColor Palette[] = {{.31f, .216f, .105f, 1.f},  {.31f, .216f, .105f, 0.f}, {.119f, .20f, .070f, 0.f},
                                {.077f, .156f, .052f, 0.f}, {.032f, .09f, .041f, 0.f}, {.076f, .114f, .064f, 0.f},
                                {.206f, .148f, .078f, 0.f}};

FLinearColor SampleGround(const FLayout& Layout, uint32 Seed, float X, float Y)
{
	const float Wide = Noise(X, Y, 1, Seed);
	const float Patch = Noise(X, Y, 2, Seed + 1);
	const float Fine = Noise(X, Y, 8, Seed + 2);
	const float Grain = Noise(X, Y, 16, Seed + 3);
	// 约束轮廓偏移，保留每格中心的地貌和狭窄通道。
	const float U = X - .5f + .21f * Wide + .085f * Patch + .032f * Fine + .012f * Grain;
	const float V = Y - .5f + .21f * Noise(X, Y, 1, Seed + 4) + .085f * Noise(X, Y, 2, Seed + 5) +
	                .032f * Noise(X, Y, 8, Seed + 6) - .012f * Grain;
	const int32 I = FMath::FloorToInt(U), J = FMath::FloorToInt(V);
	const float T = FMath::SmoothStep(.08f, .92f, U - I);
	auto Row = [&](int32 K)
	{ return FMath::Lerp(Palette[Layout.Tiles[CellIndex(I, K)]], Palette[Layout.Tiles[CellIndex(I + 1, K)]], T); };
	FLinearColor Color = FMath::Lerp(Row(J), Row(J + 1), FMath::SmoothStep(.08f, .92f, V - J));
	const float Wet = Color.A;
	if (Wet > .01f)
	{
		const FLinearColor Sand(.274f, .193f, .097f);
		const FLinearColor Lagoon(.015f, .156f, .167f);
		const FLinearColor Deep(.006f, .063f, .117f);
		Color = FMath::Lerp(Color, Sand, FMath::SmoothStep(.03f, .36f, Wet));
		Color = FMath::Lerp(Color, Lagoon, FMath::SmoothStep(.33f, .56f, Wet));
		Color = FMath::Lerp(Color, Deep, FMath::SmoothStep(.52f, 1.f, Wet));
		const float Foam = 1.f - FMath::SmoothStep(.005f, .085f, FMath::Abs(Wet - .48f));
		Color = FMath::Lerp(Color, FLinearColor(.38f, .51f, .389f), Foam * (.52f + .21f * Fine));
	}
	Color *= 1.f + .077f * Wide + .073f * Patch + .043f * Fine + .031f * Grain;
	Color.A = Wet;
	return Color;
}
} // namespace

float WaterWeight(const FLayout& Layout, int32 Seed, FVector Point)
{
	Point = Wrap(Point);
	return SampleGround(Layout, Seed, Point.X / CellSize + Cells * .5, Point.Y / CellSize + Cells * .5).A;
}

TArray<FColor> BakeGroundPixels(const FLayout& Layout, int32 Seed)
{
	constexpr int32 Density = GroundDensity, Width = GroundWidth;
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Width * Width);
	ParallelFor(Width,
	            [&](int32 Y)
	            {
		            for (int32 X = 0; X < Width; ++X)
		            {
			            auto Color = SampleGround(Layout, Seed, (X + .5f) / Density, (Y + .5f) / Density);
			            Color.A = 1.f;
			            Pixels[Y * Width + X] = Color.ToFColorSRGB();
		            }
	            });
	return Pixels;
}

UTexture2D* UploadGroundColor(const TArray<FColor>& Pixels)
{
	check(IsInGameThread());
	constexpr int32 Width = GroundWidth;
	check(Pixels.Num() == Width * Width);
	auto* Texture = UTexture2D::CreateTransient(
	    Width, Width, PF_B8G8R8A8, NAME_None,
	    TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor)));
	Texture->SRGB = true;
	Texture->AddressX = TA_Wrap;
	Texture->AddressY = TA_Wrap;
	Texture->Filter = TF_Bilinear;
	Texture->UpdateResource();
	return Texture;
}
} // namespace RTSWorld
