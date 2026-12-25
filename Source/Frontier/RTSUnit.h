#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RTSUnit.generated.h"

class UStaticMeshComponent;

UCLASS()
class FRONTIER_API ARTSUnit : public ACharacter
{
    GENERATED_BODY()

public:
    ARTSUnit();

    // 设置单位选中状态
    void SetUnitSelected(bool bSelected);
    
    // 接收移动指令
    void MoveToLocationCommand(const FVector &TargetLocation);

protected:
    virtual void BeginPlay() override;

private:
    // 单位脚下的选中圆环
    UPROPERTY(VisibleAnywhere, Category = "RTS|Selection")
    TObjectPtr<UStaticMeshComponent> SelectionRing;
};