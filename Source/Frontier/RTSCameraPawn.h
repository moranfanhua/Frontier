// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "RTSCameraPawn.generated.h"

class USceneComponent;
class USpringArmComponent;
class UCameraComponent;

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
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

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

};
