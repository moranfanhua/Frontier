#include "RTSHUD.h"
#include "RTSRelic.h"
#include "RTSPlayerController.h"
#include "Math/Box2D.h"
#include "RTSHealthComponent.h"
#include "RTSAttackComponent.h"
#include "RTSOwnershipComponent.h"
#include "RTSPlayerState.h"
#include "RTSUnit.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"

void ARTSHUD::DrawHUD()
{
    Super::DrawHUD();

    // 获取自己的玩家控制器
    ARTSPlayerController* PC =
        Cast<ARTSPlayerController>(
            GetOwningPlayerController()
        );

    if (!PC)
    {
        return;
    }

	// 血条与框选相互独立，画在 HUD 上，不参与鼠标命中。
	DrawRelic(PC);
	DrawHealthBars(PC);

	// 获取实时框选矩形
	FBox2D SelectionBox(ForceInit);

	if (!PC->GetSelectionBox(SelectionBox))
    {
        return;
    }

    const FVector2D Min = SelectionBox.Min;
    const FVector2D Max = SelectionBox.Max;

    const float Width = Max.X - Min.X;
    const float Height = Max.Y - Min.Y;

    // 半透明绿色填充
    const FLinearColor FillColor(
        0.05f, 0.8f, 0.2f, 0.15f
    );

    // 绿色边框
    const FLinearColor BorderColor(
        0.1f, 1.f, 0.3f, 1.f
    );

    const float Thickness = 2.f;

    // 填充矩形
    DrawRect(
        FillColor,
        Min.X,
        Min.Y,
        Width,
        Height
    );

    // 上边框
    DrawLine(
        Min.X, Min.Y,
        Max.X, Min.Y,
        BorderColor, Thickness
    );

    // 下边框
    DrawLine(
        Min.X, Max.Y,
        Max.X, Max.Y,
        BorderColor, Thickness
    );

    // 左边框
    DrawLine(
        Min.X, Min.Y,
        Min.X, Max.Y,
        BorderColor, Thickness
    );

    // 右边框
    DrawLine(
        Max.X, Min.Y,
        Max.X, Max.Y,
        BorderColor, Thickness
    );
}

void ARTSHUD::DrawRelic(ARTSPlayerController* PC)
{
	const auto* Relic = PC->GetRelic();
	if (!Canvas || !Relic)
		return;
	const FVector Center = Relic->GetActorLocation() + FVector(0, 0, 5);
	const FVector2D Half(Canvas->SizeX * 0.5, Canvas->SizeY * 0.5);
	const FLinearColor Ink(0.006f, 0.055f, 0.095f, 0.92f);
	const FLinearColor Cyan(0.02f, 0.93f, 0.84f);
	auto Stroke = [&](FVector2D A, FVector2D B, FLinearColor Color, float Width)
	{
		DrawLine(A.X, A.Y, B.X, B.Y, Ink, Width + 3);
		DrawLine(A.X, A.Y, B.X, B.Y, Color, Width);
	};
	FVector2D Screen;
	const bool bProjected = PC->ProjectWorldLocationToScreen(Center, Screen, true);
	if (!bProjected || Screen.X < 0 || Screen.X > Canvas->SizeX || Screen.Y < 0 || Screen.Y > Canvas->SizeY)
	{
		// 由相机坐标的横向、垂直分量求方位，处理目标落在摄像机背后的情况。
		FVector Eye;
		FRotator Orientation;
		PC->GetPlayerViewPoint(Eye, Orientation);
		const FVector Local = Orientation.UnrotateVector(Center - Eye);
		const FVector2D D = FVector2D(Local.Y, -Local.Z).GetSafeNormal();
		if (D.IsNearlyZero())
			return;
		const FVector2D Side(-D.Y, D.X);
		const FVector2D Tip = Half + D / FMath::Max(FMath::Abs(D.X) / FMath::Max(1., Half.X - 42.),
		                                            FMath::Abs(D.Y) / FMath::Max(1., Half.Y - 148.));
		for (double Sign : {-1., 1.})
		{
			const FVector2D Wing = Tip - 22. * D + Sign * 12. * Side;
			Stroke(Wing, Tip, Cyan, 4);
			Stroke(Wing, Tip - 16. * D, Cyan, 3);
		}
		return;
	}
	const int32 Segments = 96;
	FVector2D Previous = FVector2D::ZeroVector;
	bool bPrevious = false;
	for (int32 I = 0; I <= Segments; ++I)
	{
		const double Angle = UE_TWO_PI * I / Segments;
		FVector2D Point;
		const bool bVisible = PC->ProjectWorldLocationToScreen(
		    Center + Relic->GetRadius() * FVector(FMath::Sin(Angle), -FMath::Cos(Angle), 0), Point, true);
		if (bVisible && bPrevious)
			Stroke(Previous, Point, I <= Relic->GetFraction() * Segments ? FLinearColor(1.f, 0.67f, 0.1f) : Cyan, 2.5f);
		if (bVisible)
			Previous = Point;
		bPrevious = bVisible;
	}
}

void ARTSHUD::DrawHealthBars(ARTSPlayerController* PC)
{
	if (!Canvas)
		return;
	const auto* Player = PC->GetPlayerState<ARTSPlayerState>();
	const float Scale = FMath::Clamp(Canvas->SizeY / 900.f, 0.8f, 1.6f);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		const auto* HP = Actor->FindComponentByClass<URTSHealthComponent>();
		if (!HP || HP->IsDead() || Actor->IsHidden())
			continue;
		const bool bUnit = Actor->IsA<ARTSUnit>();
		if (!bUnit && HP->GetHealth() == HP->GetMaxHealth())
			continue;
		const auto* OwnerInfo = Actor->FindComponentByClass<URTSOwnershipComponent>();
		if (!OwnerInfo || OwnerInfo->GetTeamID() == INDEX_NONE)
			continue;

		FVector Center, Extent;
		Actor->GetActorBounds(true, Center, Extent);
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Center + FVector(0, 0, Extent.Z + 24.f), Screen, true))
			continue;
		const float W = FMath::RoundToFloat((bUnit ? 54.f : 90.f) * Scale);
		const float H = FMath::RoundToFloat(5.f * Scale);
		const float X = FMath::RoundToFloat(Screen.X - W * 0.5);
		const float Y = FMath::RoundToFloat(Screen.Y - H);
		if (X < -W || X > Canvas->SizeX || Y < -H || Y > Canvas->SizeY)
			continue;

		const FLinearColor Fill =
		    OwnerInfo->IsFriendlyTo(Player) ? FLinearColor(0.03f, 0.78f, 0.42f) : FLinearColor(1.f, 0.07f, 0.04f);
		DrawRect(FLinearColor(0.012f, 0.022f, 0.04f, 0.96f), X - 1, Y - 1, W + 2, H + 2);
		DrawRect(Fill, X, Y, W * float(HP->GetHealth()) / HP->GetMaxHealth(), H);
		const auto* Attack = Actor->FindComponentByClass<URTSAttackComponent>();
		if (Attack && Attack->IsWindingUp())
		{
			DrawRect(FLinearColor(1.f, 0.55f, 0.025f), X, Y + H + 2, W, 2.f);
		}
		for (int32 i = 1; i < 4; ++i)
		{
			DrawRect(FLinearColor(0, 0, 0, 0.46f), X + FMath::RoundToFloat(W * i / 4.f), Y, 1, H);
		}
	}
}
