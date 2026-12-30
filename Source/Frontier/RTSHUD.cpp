#include "RTSHUD.h"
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
