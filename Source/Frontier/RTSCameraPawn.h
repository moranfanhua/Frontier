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

UCLASS()
class FRONTIER_API ARTSCameraPawn : public APawn
{
	GENERATED_BODY()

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
	virtual void SetupPlayerInputComponent(class UInputComponent *PlayerInputComponent) override;

private:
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
	UPROPERTY(EditDefaultsOnly, Category = "RTS|Camera",
			  meta = (ClampMin = "0.0"))
	float CameraMoveSpeed = 1500.f;

	// 摄像机移动函数
	void MoveCamera(const FInputActionValue &Value);
};
