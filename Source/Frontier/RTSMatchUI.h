#pragma once

#include "CoreMinimal.h"

class ARTSRelic;
class SWidget;
class ARTSPlayerState;
enum class ERTSBattleResult : uint8;

// 顶层界面由本地玩家控制器管理，Slate 属性只读弱引用。
namespace RTSMatchUI
{
TSharedRef<SWidget> MakeObjective(ARTSRelic* Relic);
TSharedRef<SWidget> MakeResult(ERTSBattleResult Result, const ARTSPlayerState& Player, float Time);
}
