#pragma once
#include "CoreMinimal.h"
class ARTSPlayerController;
class SWidget;
namespace RTSResearchUI
{
TSharedRef<SWidget> Bar(ARTSPlayerController* Controller);
TSharedRef<SWidget> Panel(ARTSPlayerController* Controller);
} // namespace RTSResearchUI
