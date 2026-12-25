#include "RTSHUD.h"
#include "RTSPlayerController.h"
#include "Math/Box2D.h"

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