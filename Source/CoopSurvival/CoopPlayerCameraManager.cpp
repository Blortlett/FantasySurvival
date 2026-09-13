// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopPlayerCameraManager.h"

ACoopPlayerCameraManager::ACoopPlayerCameraManager()
{
	// Just short of straight up and straight down. Going the whole 90 lets the
	// view roll over the pole, which flips the world upside down for a frame.
	ViewPitchMin = -89.0f;
	ViewPitchMax = 89.0f;
}
