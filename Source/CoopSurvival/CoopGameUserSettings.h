// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"

#include "CoopGameUserSettings.generated.h"

struct FSwapAudioOutputResult;

// The display settings the engine's own UGameUserSettings does not cover
USTRUCT()
struct FDisplayOptions
{
	GENERATED_BODY()

	// 0 to 1, mapped onto UOptionsSettings' gamma range. 0.5 is the engine default.
	UPROPERTY(Config)
	float Brightness = 0.5f;

	UPROPERTY(Config)
	bool bMotionBlur = true;
};

USTRUCT()
struct FSoundOptions
{
	GENERATED_BODY()

	// Every volume is 0 to 1
	UPROPERTY(Config)
	float Master = 1.f;

	UPROPERTY(Config)
	float Music = 1.f;

	UPROPERTY(Config)
	float Effects = 1.f;

	UPROPERTY(Config)
	float Ambience = 1.f;

	UPROPERTY(Config)
	float Interface = 1.f;

	UPROPERTY(Config)
	float Voice = 1.f;

	UPROPERTY(Config)
	bool bMuteVoice = false;

	// Open mic when false
	UPROPERTY(Config)
	bool bPushToTalk = false;

	// Empty for the system default
	UPROPERTY(Config)
	FString OutputDeviceId;
};

UENUM()
enum class EChatDisplayMode : uint8
{
	// The feed is on screen and lines fade out on their own
	Always,
	// Lines only show while the text box is open
	WhileTyping,
	// No feed and no text box
	Off
};

USTRUCT()
struct FGameplayOptions
{
	GENERATED_BODY()

	// Horizontal, in degrees. Replaces the character's HipFOV; the aim and
	// first-person FOVs keep their ratio to it.
	UPROPERTY(Config)
	float FieldOfView = 90.f;

	// 0 to 1. Scales every camera shake and the cast FOV kick.
	UPROPERTY(Config)
	float CameraShake = 1.f;

	UPROPERTY(Config)
	bool bShowCrosshair = true;

	UPROPERTY(Config)
	EChatDisplayMode ChatMode = EChatDisplayMode::Always;
};

// A binding the player has changed. Bindings with no entry keep their default.
USTRUCT()
struct FKeyBindOverride
{
	GENERATED_BODY()

	// FRebindableAction::Id
	UPROPERTY(Config)
	FName Id;

	// Invalid means unbound
	UPROPERTY(Config)
	FKey Primary;

	UPROPERTY(Config)
	FKey Secondary;
};

USTRUCT()
struct FInputOptions
{
	GENERATED_BODY()

	// Multiplies the controller's MouseSensitivity
	UPROPERTY(Config)
	float MouseSensitivity = 1.f;

	// Multiplies MouseSensitivity again while aiming down sights
	UPROPERTY(Config)
	float AimSensitivity = 1.f;

	UPROPERTY(Config)
	bool bInvertY = false;

	UPROPERTY(Config)
	TArray<FKeyBindOverride> KeyBinds;
};

UENUM()
enum class EColorBlindMode : uint8
{
	Off,
	Protanopia,
	Deuteranopia,
	Tritanopia
};

USTRUCT()
struct FAccessibilityOptions
{
	GENERATED_BODY()

	UPROPERTY(Config)
	EColorBlindMode ColorBlindMode = EColorBlindMode::Off;

	// 0 to 1
	UPROPERTY(Config)
	float ColorBlindStrength = 1.f;

	// Multiplies the DPI scale of every widget, menus included
	UPROPERTY(Config)
	float InterfaceScale = 1.f;

	// Into UOptionsSettings::CrosshairColors
	UPROPERTY(Config)
	int32 CrosshairColorIndex = 0;

	UPROPERTY(Config)
	float CrosshairScale = 1.f;

	UPROPERTY(Config)
	bool bToggleAim = false;

	UPROPERTY(Config)
	bool bToggleSprint = false;
};

/**
 * Every setting on the options menu, saved per machine to GameUserSettings.ini.
 *
 * The engine's half (resolution, window mode, VSync, frame rate, scalability)
 * is the base class's. This adds the rest in one struct per tab, so resetting
 * a tab is assigning a fresh struct.
 *
 * Nothing here runs on a dedicated server: the apply paths check for a client
 * first. Game code reads values from here when OnSettingsApplied fires rather
 * than keeping its own copies. See Docs/PauseAndOptionsMenuPlan.md.
 */
UCLASS(Config = GameUserSettings, ConfigDoNotCheckDefaults)
class COOPSURVIVAL_API UCoopGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	// Null if GameUserSettingsClassName in DefaultEngine.ini is not this class
	static UCoopGameUserSettings* Get();

	virtual void SetToDefaults() override;

	// Brightness, motion blur, colour-blind filter and interface scale, then
	// OnSettingsApplied. Sound needs a world and is ApplySoundSettings.
	virtual void ApplyNonResolutionSettings() override;

	// The part of ApplyNonResolutionSettings that is ours, without touching
	// scalability. The engine applies settings when a packaged game starts but
	// not when PIE does, so the game instance calls this on start too.
	void ApplyLocalOptions();

	// Pushes the sound mix with every class volume, and moves to the chosen
	// output device if it changed
	void ApplySoundSettings(const UObject* _WorldContext);

	void ResetDisplayToDefaults();
	void ResetSoundToDefaults();
	void ResetGameplayToDefaults();
	void ResetInputToDefaults();
	void ResetAccessibilityToDefaults();

	FLinearColor GetCrosshairColor() const;

	// Broadcast after every apply. The character, controller and HUD widgets
	// re-read what they use from here.
	FSimpleMulticastDelegate OnSettingsApplied;

	UPROPERTY(Config)
	FDisplayOptions Display;

	UPROPERTY(Config)
	FSoundOptions Sound;

	UPROPERTY(Config)
	FGameplayOptions Gameplay;

	UPROPERTY(Config)
	FInputOptions Input;

	UPROPERTY(Config)
	FAccessibilityOptions Accessibility;

private:
	UFUNCTION()
	void HandleOutputDeviceSwapped(const FSwapAudioOutputResult& _Result);

	// The device last asked for, so a swap is only requested when it changes
	FString RequestedOutputDeviceId;
	bool bHasRequestedOutputDevice = false;
};
