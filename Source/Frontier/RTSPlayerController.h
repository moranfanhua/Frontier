#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RTSPlayerController.generated.h"

class UInputMappingContext;
class UInputAction;
class ARTSUnit;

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

	// 当前选中的所有单位
	TArray<TWeakObjectPtr<ARTSUnit>> SelectedUnits;

	// 处理单位选择
	void SelectUnit(ARTSUnit *NewUnit, bool bShiftPressed);

	// 清除全部选择
	void ClearSelection();

	// 清理已经失效的单位引用
	void CleanupInvalidUnits();

	// 右键移动动作
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> MoveCommandAction;

	// 处理鼠标右键
	void OnRightClick();
};