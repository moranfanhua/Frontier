// Fill out your copyright notice in the Description page of Project Settings.

#include "RTSCameraPawn.h"
#include "Match/RTSSession.h"
#include "World/RTSWorldGrid.h"
#include "Buildings/RTSFoundation.h"
#include "World/RTSWorldMap.h"
#include "EngineUtils.h"
#include "RTSPlayerController.h"

#include "Components/SceneComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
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
	PrimaryActorTick.bTickEvenWhenPaused = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));

	SetRootComponent(SceneRoot);

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));

	SpringArm->SetupAttachment(SceneRoot);
	SpringArm->PrimaryComponentTick.bTickEvenWhenPaused = true;

	SpringArm->TargetArmLength = 1800.f;

	SpringArm->SetRelativeRotation(FRotator(-60.f, 0.f, 0.f));

	SpringArm->bDoCollisionTest = false;

	SpringArm->bUsePawnControlRotation = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));

	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);

	Camera->bUsePawnControlRotation = false;
}

// Called when the game starts or when spawned
void ARTSCameraPawn::BeginPlay()
{
	Super::BeginPlay();
	bWrapWorld = !!TActorIterator<ARTSWorldMap>(GetWorld());

	// 防止蓝图中设置了不合理的缩放范围
	MaxZoomLength = FMath::Max(MaxZoomLength, MinZoomLength);

	// 同时展示基地与前方的初始部队。
	if (bWrapWorld)
	{
		SpringArm->TargetArmLength = FMath::Clamp(3000.f, MinZoomLength, MaxZoomLength);
		TActorIterator<ARTSFoundation> Base(GetWorld());
		if (Base)
			SetActorLocation(Base->GetActorLocation() + FVector(520, 0, GetActorLocation().Z));
	}

	// 从实际弹簧臂长度初始化目标距离
	DesiredArmLength = FMath::Clamp(SpringArm->TargetArmLength, MinZoomLength, MaxZoomLength);
}

// Called every frame
void ARTSCameraPawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	auto* S = URTSGameInstance::Get(GetWorld());
	if (S && S->Open)
		return;
	DeltaTime = FMath::Min(.1f, float(FApp::GetDeltaTime()));
	if (S && S->Running && S->Settings()->EdgeScroll)
	{
		auto* PC = Cast<ARTSPlayerController>(GetController());
		float X, Y;
		int32 W = 0, H = 0;
		if (PC && !PC->IsResearchOpen() && !PC->IsFoundationWindowOpen() && PC->GetMousePosition(X, Y))
		{
			PC->GetViewportSize(W, H);
			if (X >= 0 && Y >= 0 && X < W && Y < H)
				PanBy((GetActorForwardVector() * double((Y < 6) - (Y >= H - 6)) +
				       GetActorRightVector() * double((X >= W - 6) - (X < 6)))
				          .GetSafeNormal() *
				      CameraMoveSpeed * DeltaTime * S->Settings()->CameraSpeed * .01);
		}
	}

	// 平滑调整弹簧臂长度
	SpringArm->TargetArmLength =
	    FMath::FInterpTo(SpringArm->TargetArmLength, DesiredArmLength, DeltaTime, ZoomInterpSpeed);
}

// Called to bind functionality to input
void ARTSCameraPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 获取当前控制这个 Pawn 的玩家控制器
	APlayerController* PC = Cast<APlayerController>(GetController());

	if (!PC)
		return;

	// 获取增强输入子系统
	UEnhancedInputLocalPlayerSubsystem* Subsystem =
	    ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());

	// 获取增强输入组件
	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);

	// 检查输入系统和输入资产
	if (!Subsystem || !EnhancedInput || !CameraMappingContext || !CameraMoveAction)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS Camera input setup failed!"));

		return;
	}

	// 添加输入映射
	Subsystem->AddMappingContext(CameraMappingContext, 0);

	// 绑定摄像机移动函数
	CameraMoveAction->bTriggerWhenPaused = true;
	if (CameraZoomAction)
		CameraZoomAction->bTriggerWhenPaused = true;
	EnhancedInput->BindAction(CameraMoveAction, ETriggerEvent::Triggered, this, &ARTSCameraPawn::MoveCamera);

	// 绑定摄像机缩放
	if (CameraZoomAction)
	{
		EnhancedInput->BindAction(CameraZoomAction, ETriggerEvent::Triggered, this, &ARTSCameraPawn::ZoomCamera);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("CameraZoomAction is not assigned!"));
	}
}

void ARTSCameraPawn::MoveCamera(const FInputActionValue& Value)
{
	// 获取当前控制摄像机的玩家控制器
	const ARTSPlayerController* PC = Cast<ARTSPlayerController>(GetController());

	// 管理窗口打开时禁止移动摄像机
	if (PC && (PC->IsFoundationWindowOpen() || PC->IsResearchOpen()))
	{
		return;
	}

	// 获取二维输入
	const FVector2D MoveInput = Value.Get<FVector2D>();

	// 获取 Pawn 的前方和右方
	const FVector Forward = GetActorForwardVector();
	const FVector Right = GetActorRightVector();

	// 计算移动方向
	FVector MoveDirection = Forward * MoveInput.Y + Right * MoveInput.X;

	// 限制移动向量的最大长度
	MoveDirection = MoveDirection.GetClampedToMaxSize(1.0);

	// 获取当前帧的时间间隔
	auto* Session = URTSGameInstance::Get(GetWorld());
	const float DeltaTime =
	    FMath::Min(.1f, float(FApp::GetDeltaTime())) * (Session ? Session->Settings()->CameraSpeed * .01f : 1.f);

	// 计算这一帧的位移
	const FVector Offset = MoveDirection * CameraMoveSpeed * DeltaTime;

	PanBy(Offset);
}

void ARTSCameraPawn::PanBy(FVector Offset)
{
	FVector Position = GetActorLocation() + Offset;
	if (bWrapWorld)
	{
		const FVector Wrapped = RTSWorld::Wrap(Position);
		if (Wrapped != Position)
		{
			if (auto* PC = Cast<APlayerController>(GetController()); PC && PC->PlayerCameraManager)
				PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		}
		SetActorLocation(Wrapped, false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	Position.X = FMath::Clamp(Position.X, -CameraBounds.X, CameraBounds.X);
	Position.Y = FMath::Clamp(Position.Y, -CameraBounds.Y, CameraBounds.Y);
	SetActorLocation(Position);
}

void ARTSCameraPawn::ZoomCamera(const FInputActionValue& Value)
{
	// 获取当前控制摄像机的玩家控制器
	const ARTSPlayerController* PC = Cast<ARTSPlayerController>(GetController());

	// 管理窗口打开时禁止摄像机缩放
	if (PC && (PC->IsFoundationWindowOpen() || PC->IsResearchOpen()))
	{
		return;
	}

	// 获取滚轮输入
	const float ZoomInput = Value.Get<float>();

	// 计算新的目标长度
	DesiredArmLength -= ZoomInput * ZoomStep;

	// 限制缩放范围
	DesiredArmLength = FMath::Clamp(DesiredArmLength, MinZoomLength, MaxZoomLength);
}
