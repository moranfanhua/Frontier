#pragma once
#include "CoreMinimal.h"
class ARTSPlayerController;
class SWidget;
namespace RTSResearchUI
{
#if WITH_DEV_AUTOMATION_TESTS
bool CheckMapInput(SWidget& Panel);
#endif
TSharedRef<SWidget> Bar(ARTSPlayerController* Controller);
TSharedRef<SWidget> Panel(ARTSPlayerController* Controller);
} // namespace RTSResearchUI
