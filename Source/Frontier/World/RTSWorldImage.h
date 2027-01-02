#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSWorldImage.generated.h"

// 仅持有表现和碰撞。点击通过 Owner 回到唯一的逻辑实体。
UCLASS(NotBlueprintable, Transient)
class ARTSWorldImage : public AActor
{
	GENERATED_BODY()
public:
	ARTSWorldImage();
	void Sync(AActor* Source, FVector Offset);

private:
	TMap<TWeakObjectPtr<UPrimitiveComponent>, TWeakObjectPtr<UPrimitiveComponent>> Parts;
};
