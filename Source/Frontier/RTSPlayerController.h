#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RTSPlayerController.generated.h"

class UInputMappingContext;
class UInputAction;

UCLASS()
class FRONTIER_API ARTSPlayerController
    : public APlayerController
{
    GENERATED_BODY()

protected:

    virtual void BeginPlay() override;

    virtual void SetupInputComponent() override;

private:

    // RTS 指令输入映射
    UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
    TObjectPtr<UInputMappingContext> CommandMappingContext;

    // 左键选择动作
    UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
    TObjectPtr<UInputAction> SelectUnitAction;

    // 处理左键点击
    void OnLeftClick();
};