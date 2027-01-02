// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RTSCameraPawn.generated.h"

class USceneComponent;
class USpringArmComponent;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
struct FInputActionValue;

namespace SaveTest
{
struct FRun;
}

UCLASS()
class FRONTIER_API ARTSCameraPawn : public APawn
{
	GENERATED_BODY()
	friend struct SaveTest::FRun;
	friend struct FRTSSnapshotCodec;

public:
	// Sets default values for this pawn's properties
	ARTSCameraPawn();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// Called to bind functionality to input
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

private:
	bool bWrapWorld = false;
	void PanBy(FVector Offset);
	friend struct FRTSWorldCheck;

	// 根组件
	UPROPERTY(VisibleAnywhere, Category = "RTS|Camera")
	TObjectPtr<USceneComponent> SceneRoot;

	// 弹簧臂
	UPROPERTY(VisibleAnywhere, Category = "RTS|Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

	// 摄像机
	UPROPERTY(VisibleAnywhere, Category = "RTS|Camera")
	TObjectPtr<UCameraComponent> Camera;

	// 摄像机输入映射
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputMappingContext> CameraMappingContext;

	// 摄像机移动动作
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> CameraMoveAction;

	// 摄像机移动速度，单位为厘米/秒
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Camera", meta = (ClampMin = "0.0"))
	float CameraMoveSpeed = 1500.f;

	// 摄像机移动函数
	void MoveCamera(const FInputActionValue& Value);

	// 摄像机缩放输入
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Input")
	TObjectPtr<UInputAction> CameraZoomAction;

	// 最小缩放距离
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Zoom", meta = (ClampMin = "1.0"))
	float MinZoomLength = 800.f;

	// 最大缩放距离
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Zoom", meta = (ClampMin = "1.0"))
	float MaxZoomLength = 6000.f;

	// 每次滚轮缩放距离
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Zoom", meta = (ClampMin = "1.0"))
	float ZoomStep = 200.f;

	// 缩放插值速度
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Zoom", meta = (ClampMin = "0.1"))
	float ZoomInterpSpeed = 10.f;

	// 当前希望达到的弹簧臂长度
	float DesiredArmLength = 1800.f;

	// 处理缩放输入
	void ZoomCamera(const FInputActionValue& Value);

	// 摄像机移动范围，表示地图半径（X、Y方向）
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Bounds")
	FVector2D CameraBounds = FVector2D(7800.f, 7800.f);
};
