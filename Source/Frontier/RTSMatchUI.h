#pragma once

#include "CoreMinimal.h"

class ARTSRelic;
class SWidget;

// 顶层界面由本地玩家控制器管理，Slate 属性只读弱引用。
namespace RTSMatchUI
{
TSharedRef<SWidget> MakeObjective(ARTSRelic* Relic);
}
