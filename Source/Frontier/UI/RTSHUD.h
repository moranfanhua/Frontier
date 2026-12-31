// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RTSHUD.generated.h"

/**
 *
 */
UCLASS()
class FRONTIER_API ARTSHUD : public AHUD
{
	GENERATED_BODY()

public:
	// 重写了引擎提供的 DrawHUD()
	virtual void DrawHUD() override;

private:
	void DrawRelic(class ARTSPlayerController* PC);
	void DrawHealthBars(class ARTSPlayerController* PC);
};
