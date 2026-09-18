// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopPlayerCameraManager.h"

ACoopPlayerCameraManager::ACoopPlayerCameraManager()
{
	// The UE first person template's limits. Short of straight up and down —
	// going the whole 90 lets the view roll over the pole and flip the world
	// upside down for a frame — and tighter than that again because the warp
	// rig the camera hangs off cannot frame the arms past these angles.
	ViewPitchMin = -70.0f;
	ViewPitchMax = 80.0f;
}
