// Fill out your copyright notice in the Description page of Project Settings.


#include "RTSCameraPawn.h"
#include "Components/SceneComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"

// Sets default values
ARTSCameraPawn::ARTSCameraPawn()
{
 	// Set this pawn to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(
		TEXT("SceneRoot")
	);

	SetRootComponent(SceneRoot);

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(
		TEXT("SpringArm")
	);

	SpringArm->SetupAttachment(SceneRoot);

	SpringArm->TargetArmLength = 1800.f;

	SpringArm->SetRelativeRotation(
		FRotator(-60.f, 0.f, 0.f)
	);

	SpringArm->bDoCollisionTest = false;

	SpringArm->bUsePawnControlRotation = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(
		TEXT("Camera")
	);

	Camera->SetupAttachment(
		SpringArm,
		USpringArmComponent::SocketName
	);

	Camera->bUsePawnControlRotation = false;
}

// Called when the game starts or when spawned
void ARTSCameraPawn::BeginPlay()
{
	Super::BeginPlay();
	
}

// Called every frame
void ARTSCameraPawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

// Called to bind functionality to input
void ARTSCameraPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);

    // 获取当前控制这个 Pawn 的玩家控制器
    APlayerController* PC =
        Cast<APlayerController>(GetController());

    if (!PC) return;

    // 获取增强输入子系统
    UEnhancedInputLocalPlayerSubsystem* Subsystem =
        ULocalPlayer::GetSubsystem<
            UEnhancedInputLocalPlayerSubsystem
        >(PC->GetLocalPlayer());

    // 获取增强输入组件
    UEnhancedInputComponent* EnhancedInput =
        Cast<UEnhancedInputComponent>(PlayerInputComponent);

    // 检查输入系统和输入资产
    if (!Subsystem || !EnhancedInput ||
        !CameraMappingContext || !CameraMoveAction)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("RTS Camera input setup failed!"));

        return;
    }

    // 添加输入映射
    Subsystem->AddMappingContext(CameraMappingContext, 0);

    // 绑定摄像机移动函数
    EnhancedInput->BindAction(
        CameraMoveAction,
        ETriggerEvent::Triggered,
        this,
        &ARTSCameraPawn::MoveCamera
    );
}

void ARTSCameraPawn::MoveCamera(const FInputActionValue& Value)
{
    // 获取二维输入
    const FVector2D MoveInput = Value.Get<FVector2D>();

    // 获取 Pawn 的前方和右方
    const FVector Forward = GetActorForwardVector();
    const FVector Right = GetActorRightVector();

    // 计算移动方向
    FVector MoveDirection =
        Forward * MoveInput.Y +
        Right * MoveInput.X;

    // 限制移动向量的最大长度
    MoveDirection =
        MoveDirection.GetClampedToMaxSize(1.0);

    // 获取当前帧的时间间隔
    const float DeltaTime = GetWorld()->GetDeltaSeconds();

    // 计算这一帧的位移
    const FVector Offset =
        MoveDirection * CameraMoveSpeed * DeltaTime;

    // 移动摄像机 Pawn
    AddActorWorldOffset(Offset);
}

