#pragma once

#include "CoreMinimal.h"
#include "Widgets/Input/SButton.h"

class URTSSelectionComponent;
class ARTSRelic;
class SWidget;
class ARTSPlayerState;
enum class ERTSBattleResult : uint8;

// 顶层界面由本地玩家控制器管理，Slate 属性只读弱引用。
namespace RTSMatchUI
{
FText Describe(const ARTSRelic& Relic);
TSharedRef<SWidget> MakeResult(ERTSBattleResult Result, const ARTSPlayerState& Player, float Time, FOnClicked Restart,
                               FOnClicked Continue, TSharedPtr<SButton>& Button);
} // namespace RTSMatchUI
