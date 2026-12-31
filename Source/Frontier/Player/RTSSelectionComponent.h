#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "RTSSelectionComponent.generated.h"

class ARTSUnit;

UCLASS(ClassGroup = (RTS))
class FRONTIER_API URTSSelectionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URTSSelectionComponent();

	// 选择变化事件
	FSimpleMulticastDelegate OnSelectionChanged;

	// 获取当前选中的单位
	const TArray<TWeakObjectPtr<ARTSUnit>>& GetUnits() const
	{
		return SelectedUnits;
	}

	// 获取当前选中的非单位对象
	AActor* GetNonUnit() const
	{
		return SelectedNonUnit.Get();
	}

	// ==================== 选择操作 ====================

	void SelectActor(AActor* Actor, bool bShift);

	void BoxSelectUnits(const FBox2D& Box, bool bShift);

	void ClearSelection();

	void CleanupInvalidUnits();

	// ==================== 框选操作 ====================

	void BeginDrag();

	void CancelDrag()
	{
		bDragging = false;
	}

	bool GetSelectionBox(FBox2D& OutBox) const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// 当前选中的单位
	TArray<TWeakObjectPtr<ARTSUnit>> SelectedUnits;

	// 当前选中的非单位对象
	TWeakObjectPtr<AActor> SelectedNonUnit;

	// 是否正在拖拽
	bool bDragging = false;

	// 拖拽起始位置
	FVector2D DragStart = FVector2D::ZeroVector;

	// 统一应用最终的选择结果
	void ApplySelection(TArray<TWeakObjectPtr<ARTSUnit>> Units, AActor* Other);

	// 设置单个对象的选中表现和事件监听
	void SetSelected(AActor* Actor, bool bSelected);

	// 当前选中的对象退出游戏时触发
	UFUNCTION()
	void OnSelectedActorEnded(AActor* Actor, EEndPlayReason::Type Reason);
};