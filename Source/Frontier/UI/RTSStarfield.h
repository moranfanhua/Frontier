#pragma once
#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"

namespace RTSResearchUI
{
// 纹理像素在进程内只计算一次，UE 对象跟随面板释放，不依赖磁盘贴图或随机全局状态。
class FStarfield
{
	static constexpr int32 W = 1280, H = 720, N = 192;
	TStrongObjectPtr<UTexture2D> SkyTexture, LightTexture;
	static TArray<FColor> SkyPixels()
	{
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(W * H);
		FRandomStream Dice(17315);
		for (int32 Y = 0; Y < H; ++Y)
			for (int32 X = 0; X < W; ++X)
			{
				const float U = float(X) / W - .5f, V = float(Y) / H - .5f;
				FVector2D P(U * 4.5 + 3.28, V * 3.0 + 6.83);
				const float Warp = FMath::PerlinNoise2D(P);
				const float Axis = V + .52f * U + .14f * Warp;
				float Veil = 0;
				for (float A = .6f; A > .032f; A *= .57f)
				{
					P = P * 2.13 + FVector2D(3.7, 1.45);
					Veil += A * FMath::Abs(FMath::PerlinNoise2D(P));
				}
				const float Core = FMath::Exp(-9.f * (U * U + V * V));
				// 扁平旋臂叠加扰动的星云。象限有独立色温，留出暗色航道。
				const float Xn = U * 1.38f, Yn = V;
				const float Radius = FMath::Sqrt(Xn * Xn + Yn * Yn);
				const float Phi = FMath::Atan2(Yn, Xn) + Radius * 5.f + Warp * .38f;
				const float Arm = FMath::Square(.5f + .5f * FMath::Cos(4 * Phi));
				const float Band = FMath::Exp(-Axis * Axis * 19.f);
				const float Clouds =
				    (.055f + .23f * Band + .51f * Arm + .13f * Core) * FMath::Square(Veil + .07f) * 2.1f;
				const float Gas = FMath::Clamp(.5f + Warp * .85f + U * .35f, 0.f, 1.f);
				const float Nebula = FMath::Exp(-9.f * FMath::Square(Radius - .34f)) * (.23f + .6f * Veil) *
				                     FMath::Clamp(FMath::Min(FMath::Abs(U), FMath::Abs(V)) * 14, 0.f, 1.f);
				const FVector3f Tint = U < 0 ? (V < 0 ? FVector3f(0, 69, 50) : FVector3f(2, 49, 104))
				                             : (V < 0 ? FVector3f(99, 54, 4) : FVector3f(90, 4, 15));
				const float Center = FMath::Exp(-Radius * 16.f) * 140;
				const float Dust = Dice.FRandRange(0.f, 3.f);
				auto Channel = [](float Value) { return uint8(FMath::Clamp(Value, 0.f, 255.f)); };
				Pixels[X + W * Y] =
				    FColor(Channel(3 + Tint.X * Nebula + Center + Dust + Clouds * (108 - 89 * Gas)),
				           Channel(6 + Tint.Y * Nebula + Center + Dust + Clouds * (47 + 65 * Gas)),
				           Channel(14 + Tint.Z * Nebula + Center + Dust + Core * 10 + Clouds * 170), 255);
			}
		// 多种星等与色温，银河附近的星点更密集。
		for (int32 i = 0; i < 4900; ++i)
		{
			const int32 X = Dice.RandRange(2, W - 3);
			int32 Y = Dice.RandRange(2, H - 3);
			if (i > 3500)
				Y = FMath::RoundToInt(H * .5f - (X - W * .5f) * .35f + Dice.FRandRange(-80, 80));
			if (Y < 2 || Y >= H - 2)
				continue;
			const float Magnitude = Dice.FRand();
			const float Peak = 28 + 200 * FMath::Pow(Magnitude, 5.f);
			const float Warm = Dice.FRand();
			for (int j = -1; j <= 1; ++j)
				for (int k = -1; k <= 1; ++k)
				{
					FColor& Star = Pixels[X + j + (Y + k) * W];
					const float Amount = Peak / float(1 + 10 * (j * j + k * k));
					Star.R = uint8(FMath::Min(255.f, Star.R + Amount * (.64f + Warm * .36f)));
					Star.G = uint8(FMath::Min(255.f, Star.G + Amount * .83f));
					Star.B = uint8(FMath::Min(255.f, Star.B + Amount * (1.f - .25f * Warm)));
				}
		}
		return Pixels;
	}
	static TArray<FColor> LightPixels()
	{
		TArray<FColor> Pixels;
		Pixels.Reserve(N * N);
		for (int Y = 0; Y < N; ++Y)
			for (int X = 0; X < N; ++X)
			{
				const float U = FMath::Abs((2 * X + 1.f) / N - 1), V = FMath::Abs((2 * Y + 1.f) / N - 1);
				const float R = FMath::Sqrt(U * U + V * V);
				const float Rays = FMath::Exp(-U * 88 - V * 4) + FMath::Exp(-V * 100 - U * 2.7f);
				const float Alpha =
				    (FMath::Exp(-R * 5) + Rays * .85f + FMath::Exp(-R * R * 380.f)) * FMath::Max(0.f, 1 - R * R);
				Pixels.Emplace(255, 255, 255, uint8(255 * FMath::Min(1.f, Alpha)));
			}
		return Pixels;
	}
	static void Load(int Width, int Height, const TArray<FColor>& Pixels, TStrongObjectPtr<UTexture2D>& Ref,
	                 FSlateBrush& Brush)
	{
		Ref.Reset(UTexture2D::CreateTransient(
		    Width, Height, PF_B8G8R8A8, NAME_None,
		    TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor))));
		if (!Ref.IsValid())
			return;
		Ref->SRGB = true;
		Ref->NeverStream = true;
		Ref->UpdateResource();
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.SetResourceObject(Ref.Get());
	}

public:
	FSlateBrush Sky, Light;
	FStarfield()
	{
		if (!FApp::CanEverRender())
			return;
		static const auto Galaxy = SkyPixels();
		static const auto Flare = LightPixels();
		Load(W, H, Galaxy, SkyTexture, Sky);
		Load(N, N, Flare, LightTexture, Light);
	}
};
} // namespace RTSResearchUI
