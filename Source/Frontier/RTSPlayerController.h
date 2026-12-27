#pragma once

#include "CoreMinimal.h"
#include "RTSUnitDefinition.h"
#include "GameFramework/PlayerController.h"
#include "RTSPlayerController.generated.h"

class UInputMappingContext;
class UInputAction;
class ARTSUnit;
class URTSResourceWidget;
class URTSFoundationWidget;
class URTSSelectionWidget;
class AResourceNode;

UCLASS()
class FRONTIER_API ARTSPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	// 获取当前鼠标拖拽矩形，供 HUD 绘制
	bool GetSelectionBox(FBox2D& OutBox) const;

	// 判断当前是否打开了基地管理窗口
	bool IsFoundationWindowOpen() const;

protected:
	virtual void BeginPlay() override;

	virtual void SetupInputComponent() override;

	// 玩家状态通过网络更新后重新绑定 UI
	virtual void OnRep_PlayerState() override;

	// 检查当前选择对象是否仍然拥有控制权
	virtual void PlayerTick(float DeltaTime) override;

private:
	// ==================== 玩家界面 ====================

	// 资源界面蓝图类
	UPROPERTY(EditDefaultsOnly, Category = "RTS|UI")
	TSubclassOf<URTSResourceWidget> ResourceWidgetClass;

	// 运行时创建的资源界面实例
	UPROPERTY(Transient)
	TObjectPtr<URTSResourceWidget> ResourceWidget;

	// 创建资源界面
	void CreateResourceWidget();

	// 基地管理窗口蓝图类
	UPROPERTY(EditDefaultsOnly, Category = "RTS|UI")
	TSubclassOf<URTSFoundationWidget> FoundationWidgetClass;

	// 运行时创建的基地管理窗口实例
	UPROPERTY(Transient)
	TObjectPtr<URTSFoundationWidget> FoundationWidget;

	// ==================== 战场快捷面板 ====================

	// 快捷面板蓝图类
	UPROPERTY(EditDefaultsOnly, Category = "RTS|UI")
	TSubclassOf<URTSSelectionWidget> SelectionWidgetClass;

	// 快捷面板运行时实例
	UPROPERTY(Transient)
	TObjectPtr<URTSSelectionWidget> SelectionWidget;

	// 选择发生变化时刷新快捷面板
	void RefreshSelectionPanel();

	// 生产状态变化时刷新摘要
	void RefreshProductionSummary();

	// 打开基地管理窗口
	void OpenFoundationWindow();

	// 关闭基地管理窗口
	void CloseFoundationWindow();

	// 当前选中的基地退出游戏时触发
	UFUNCTION()
	void OnSelectedFoundationEnded(AActor* Actor, EEndPlayReason::Type Reason);

	// RTS 指令输入映射
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputMappingContext> CommandMappingContext;

	// ==================== 基地管理输入 ====================

	// 打开基地管理窗口
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> OpenFoundationAction;

	// 关闭基地管理窗口
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> CloseFoundationAction;

	// 左键选择动作
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> SelectUnitAction;

	// 处理左键点击
	void OnLeftClick();

	// 当前选中的所有单位
	TArray<TWeakObjectPtr<ARTSUnit>> SelectedUnits;

	// 当前单独选中的非单位对象，例如基地
	TWeakObjectPtr<AActor> SelectedNonUnit;

	// 处理可选择对象
	void SelectActor(AActor* NewActor, bool bShiftPressed);

	// 判断当前玩家是否拥有该对象的控制权
	bool CanControlActor(const AActor* TargetActor) const;

	// 清除全部选择
	void ClearSelection();

	// 清理已经失效的单位引用
	void CleanupInvalidUnits();

	// 右键移动动作
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> MoveCommandAction;

	// 处理鼠标右键
	void OnRightClick();

	// ==================== 矿点建造指令 ====================

	// 从当前选中单位中选择工人执行建造任务
	void HandleResourceNodeCommand(AResourceNode* Node);

	// ==================== 单位生产指令 ====================

	// 训练工人输入动作
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> TrainWorkerAction;

	// 训练侦察兵输入动作
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> TrainScoutAction;

	// 训练士兵输入动作
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> TrainSoldierAction;

	// 统一处理训练指令
	void OnTrainUnit(ERTSUnitType UnitType);

	// 统一处理取消生产订单指令
	void OnCancelTraining(FGuid OrderId);

	// 鼠标左键是否处于按下状态
	bool bIsSelecting = false;

	// 鼠标按下时的屏幕坐标
	FVector2D SelectionStart = FVector2D::ZeroVector;

	// 区分点击与拖动的最小像素距离
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Selection", meta = (ClampMin = "1.0"))
	float DragThreshold = 8.f;

	// 鼠标左键按下
	void OnLeftMousePressed();

	// 鼠标左键松开
	void OnLeftMouseReleased();

	// 取消本次拖拽
	void CancelSelectionDrag();

	// 执行框选
	void BoxSelectUnits(const FBox2D& SelectionBox, bool bShiftPressed);
};