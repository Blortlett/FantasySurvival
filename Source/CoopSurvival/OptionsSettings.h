// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"

#include "OptionsSettings.generated.h"

class UInputAction;
class UInputMappingContext;
class USoundClass;
class USoundMix;

/**
 * One row on the Input tab's key binding list.
 *
 * A binding is found in the mapping context by its action, and by its default
 * key when the action has more than one mapping (IA_Move has one per WASD key).
 * Leaving DefaultKey empty takes the action's first mapping. An action the
 * context has no mapping for is given one on DefaultKey, so a new binding
 * needs only an input action and a line here.
 */
USTRUCT()
struct FRebindableAction
{
	GENERATED_BODY()

	// Saved in the player's settings, so it must never change once shipped
	UPROPERTY(EditAnywhere, Category = "Binding")
	FName Id;

	UPROPERTY(EditAnywhere, Category = "Binding")
	FText DisplayName;

	// The heading the row is listed under
	UPROPERTY(EditAnywhere, Category = "Binding")
	FText Category;

	UPROPERTY(EditAnywhere, Category = "Binding")
	TSoftObjectPtr<UInputAction> Action;

	UPROPERTY(EditAnywhere, Category = "Binding")
	FKey DefaultKey;
};

/**
 * Project-wide setup for the options menu, under Project Settings → Game →
 * Options.
 *
 * The player's own choices live in UCoopGameUserSettings. This holds what the
 * player chooses between: the ranges, the sound classes each slider drives and
 * the list of rebindable keys. See Docs/PauseAndOptionsMenuPlan.md.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Options"))
class COOPSURVIVAL_API UOptionsSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UOptionsSettings& Get() { return *GetDefault<UOptionsSettings>(); }

	//
	// Sound
	//

	// Pushed once per world. Every class volume below is an override on it.
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<USoundMix> SoundMix;

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<USoundClass> MasterClass;

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<USoundClass> MusicClass;

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<USoundClass> EffectsClass;

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<USoundClass> AmbienceClass;

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<USoundClass> InterfaceClass;

	// Also set as VoiPSoundClass in the engine's audio settings, so incoming
	// voice plays through it
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<USoundClass> VoiceClass;

	//
	// Display
	//

	// How long "Keep these display settings?" waits before reverting
	UPROPERTY(EditAnywhere, Config, Category = "Display", meta = (ClampMin = "3"))
	float DisplayRevertSeconds = 15.f;

	// The display gamma at the two ends of the brightness slider. The middle
	// of the slider is the engine default of 2.2.
	UPROPERTY(EditAnywhere, Config, Category = "Display", meta = (ClampMin = "1.0"))
	float MinGamma = 1.7f;

	UPROPERTY(EditAnywhere, Config, Category = "Display", meta = (ClampMin = "1.0"))
	float MaxGamma = 2.7f;

	//
	// Gameplay
	//

	UPROPERTY(EditAnywhere, Config, Category = "Gameplay", meta = (ClampMin = "40", ClampMax = "150"))
	float MinFieldOfView = 70.f;

	UPROPERTY(EditAnywhere, Config, Category = "Gameplay", meta = (ClampMin = "40", ClampMax = "150"))
	float MaxFieldOfView = 110.f;

	//
	// Input
	//

	// A multiplier on the controller's own MouseSensitivity, so 1 is the feel
	// the game was tuned with
	UPROPERTY(EditAnywhere, Config, Category = "Input", meta = (ClampMin = "0.01"))
	float MinMouseSensitivity = 0.1f;

	UPROPERTY(EditAnywhere, Config, Category = "Input", meta = (ClampMin = "0.01"))
	float MaxMouseSensitivity = 3.f;

	// The context the bindings below are found in. Must be the one the player
	// controller adds, since that is the one the overrides are applied to.
	UPROPERTY(EditAnywhere, Config, Category = "Input")
	TSoftObjectPtr<UInputMappingContext> KeyBindingContext;

	// In the order they are listed. Anything in the context but not here keeps
	// its key and cannot be rebound.
	UPROPERTY(EditAnywhere, Config, Category = "Input")
	TArray<FRebindableAction> RebindableActions;

	// Never offered as a binding, and never rebindable
	UPROPERTY(EditAnywhere, Config, Category = "Input")
	TArray<FKey> ReservedKeys = { EKeys::Escape };

	//
	// Accessibility
	//

	UPROPERTY(EditAnywhere, Config, Category = "Accessibility", meta = (ClampMin = "0.25"))
	float MinInterfaceScale = 0.75f;

	UPROPERTY(EditAnywhere, Config, Category = "Accessibility", meta = (ClampMin = "0.25"))
	float MaxInterfaceScale = 1.5f;

	// Offered in order on the crosshair colour row. The first is the default.
	UPROPERTY(EditAnywhere, Config, Category = "Accessibility")
	TArray<FLinearColor> CrosshairColors = {
		FLinearColor::White,
		FLinearColor::Green,
		FLinearColor(0.f, 1.f, 1.f),
		FLinearColor::Yellow,
		FLinearColor(1.f, 0.f, 1.f),
		FLinearColor::Red };

	// Names for CrosshairColors, index for index
	UPROPERTY(EditAnywhere, Config, Category = "Accessibility")
	TArray<FText> CrosshairColorNames = {
		NSLOCTEXT("Options", "White", "White"),
		NSLOCTEXT("Options", "Green", "Green"),
		NSLOCTEXT("Options", "Cyan", "Cyan"),
		NSLOCTEXT("Options", "Yellow", "Yellow"),
		NSLOCTEXT("Options", "Magenta", "Magenta"),
		NSLOCTEXT("Options", "Red", "Red") };
};
