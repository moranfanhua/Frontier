#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "RTSSelectable.generated.h"

// 提供 UE 反射信息
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class URTSSelectable : public UInterface
{
	GENERATED_BODY()
};

// C++ 接口
class FRONTIER_API IRTSSelectable
{
	GENERATED_BODY()

public:
	// 设置对象的选中状态
	virtual void SetRTSSelected(bool bSelected) = 0;
};