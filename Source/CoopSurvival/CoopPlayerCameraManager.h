// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "CoopPlayerCameraManager.generated.h"

/**
 * Clamps how far up and down the player can look.
 *
 * APlayerController::UpdateRotation runs every look input through the camera
 * manager, so limiting the view here means the control rotation can never hold
 * an angle the camera won't show — which is what lets the pitch clamp live in
 * one place instead of being reapplied by every caller that writes rotation.
 */
UCLASS()
class COOPSURVIVAL_API ACoopPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	ACoopPlayerCameraManager();
};
