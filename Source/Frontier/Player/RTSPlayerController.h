#pragma once

#include "CoreMinimal.h"
#include "Units/RTSUnitDefinition.h"
#include "GameFramework/PlayerController.h"
#include "RTSPlayerController.generated.h"

class UInputMappingContext;
class UInputAction;
class ARTSFoundation;
class URTSSelectionComponent;
class URTSResourceWidget;
class URTSFoundationWidget;
class URTSSelectionWidget;
class URTSCommandComponent;
enum class ERTSBattleResult : uint8;

UCLASS()
class FRONTIER_API ARTSPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ARTSPlayerController();
	void TrackRelic(class ARTSRelic* Relic);
	ARTSRelic* GetRelic() const;
	void LockBattlefield(ERTSBattleResult Result);
	bool IsBattlefieldLocked() const
	{
		return bBattlefieldLocked;
	}

	bool CanControlActor(const AActor* TargetActor) const;

	// 获取当前鼠标拖拽矩形，供 HUD 绘制
	bool GetSelectionBox(FBox2D& OutBox) const;

	// 判断当前是否打开了基地管理窗口
	bool IsFoundationWindowOpen() const;

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	virtual void SetupInputComponent() override;
	void RetireSelected();
	void OpenBuildMenu();
	void CancelPlacement();
	void ChooseFarm();
	void ChooseHouse();
	void DemolishSelected();
	UPROPERTY(VisibleAnywhere, Category = "RTS|Build")
	TObjectPtr<class URTSPlacementComponent> Placement;

	// 玩家状态通过网络更新后重新绑定 UI
	virtual void OnRep_PlayerState() override;

	// 检查当前选择对象是否仍然拥有控制权
	virtual void PlayerTick(float DeltaTime) override;

private:
	friend struct FRTSMatchCheck;
	friend struct FRTSResearchCheck;
	bool bBattlefieldLocked = false;
	TWeakObjectPtr<ARTSRelic> Objective;
	TSharedPtr<SWidget> ObjectiveWidget;
	TSharedPtr<SWidget> FoodWidget;
	TSharedPtr<SWidget> ResearchPanel;
	TSharedPtr<SWidget> ResearchBar;
	void UpgradeSelected();
	void WithdrawResearcher();
	void CloseResearch();

public:
	void ToggleResearch();
	bool IsResearchOpen() const
	{
		return ResearchPanel.IsValid();
	}

private:
	void TogglePlanter();
	TSharedPtr<SWidget> ResultWidget;
	TSharedPtr<class SButton> RestartButton;
	FReply HandleRestart();
	bool bRestartRequested = false;
	void RemoveObjective();

	// 玩家选择组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Selection")
	TObjectPtr<URTSSelectionComponent> SelectionComponent;

	// 玩家指令组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Command")
	TObjectPtr<URTSCommandComponent> CommandComponent;

	// 仅记录生产委托绑定到哪座基地，当前选择只保存在选择组件里。
	TWeakObjectPtr<ARTSFoundation> ObservedFoundation;
	void StopObservingFoundation();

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

	// 右键移动动作
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> MoveCommandAction;

	// 处理鼠标右键
	void OnRightClick();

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

	// 区分点击与拖动的最小像素距离
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Selection", meta = (ClampMin = "1.0"))
	float DragThreshold = 8.f;

	// 鼠标左键按下
	void OnLeftMousePressed();

	// 鼠标左键松开
	void OnLeftMouseReleased();

	// 取消本次拖拽
	void CancelSelectionDrag();
};
