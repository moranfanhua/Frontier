#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RTSUnit.generated.h"

UCLASS()
class FRONTIER_API ARTSUnit : public ACharacter
{
    GENERATED_BODY()

public:

    ARTSUnit();

protected:

    virtual void BeginPlay() override;
};