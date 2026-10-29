// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopGameUserSettings.h"

#include "OptionsSettings.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/UserInterfaceSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/SlateRenderer.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

UCoopGameUserSettings* UCoopGameUserSettings::Get()
{
	return GEngine != nullptr ? Cast<UCoopGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void UCoopGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();

	Display = FDisplayOptions();
	Sound = FSoundOptions();
	Gameplay = FGameplayOptions();
	Input = FInputOptions();
	Accessibility = FAccessibilityOptions();
}

void UCoopGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();

	ApplyLocalOptions();
}

void UCoopGameUserSettings::ApplyLocalOptions()
{
	if (IsRunningDedicatedServer()) { return; }

	const UOptionsSettings& Options = UOptionsSettings::Get();

	if (GEngine != nullptr)
	{
		GEngine->DisplayGamma = FMath::Lerp(Options.MinGamma, Options.MaxGamma, FMath::Clamp(Display.Brightness, 0.f, 1.f));
	}

	// Set by game setting, which outranks the post-process scalability group
	// that would otherwise put it back
	if (IConsoleVariable* MotionBlur = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
	{
		MotionBlur->Set(Display.bMotionBlur ? 4 : 0, ECVF_SetByGameSetting);
	}

	// Read by the game viewport's DPI scaler on every layout, so it takes effect
	// on the next frame without rebuilding any widget
	GetMutableDefault<UUserInterfaceSettings>()->ApplicationScale =
		FMath::Clamp(Accessibility.InterfaceScale, Options.MinInterfaceScale, Options.MaxInterfaceScale);

	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer() != nullptr)
	{
		EColorVisionDeficiency Deficiency = EColorVisionDeficiency::NormalVision;
		switch (Accessibility.ColorBlindMode)
		{
		case EColorBlindMode::Protanopia:   Deficiency = EColorVisionDeficiency::Protanope; break;
		case EColorBlindMode::Deuteranopia: Deficiency = EColorVisionDeficiency::Deuteranope; break;
		case EColorBlindMode::Tritanopia:   Deficiency = EColorVisionDeficiency::Tritanope; break;
		default: break;
		}

		// Correcting, not simulating: the filter shifts colours so a player
		// with this deficiency can tell them apart
		const int32 Severity = FMath::TruncToInt32(FMath::Clamp(Accessibility.ColorBlindStrength, 0.f, 1.f) * 10.f);
		FSlateApplication::Get().GetRenderer()->SetColorVisionDeficiencyType(
			Deficiency, Severity, /*bCorrectDeficiency=*/ true, /*bShowCorrectionWithDeficiency=*/ false);
	}

	OnSettingsApplied.Broadcast();
}

void UCoopGameUserSettings::ApplySoundSettings(const UObject* _WorldContext)
{
	if (IsRunningDedicatedServer() || _WorldContext == nullptr) { return; }

	const UOptionsSettings& Options = UOptionsSettings::Get();

	USoundMix* Mix = Options.SoundMix.LoadSynchronous();
	if (Mix == nullptr) { return; }

	auto SetClassVolume = [&](const TSoftObjectPtr<USoundClass>& _Class, float _Volume)
	{
		if (USoundClass* Class = _Class.LoadSynchronous())
		{
			// No fade, so a slider being dragged is heard as it moves
			UGameplayStatics::SetSoundMixClassOverride(_WorldContext, Mix, Class,
				FMath::Clamp(_Volume, 0.f, 1.f), 1.f, /*FadeInTime=*/ 0.f, /*bApplyToChildren=*/ true);
		}
	};

	SetClassVolume(Options.MasterClass, Sound.Master);
	SetClassVolume(Options.MusicClass, Sound.Music);
	SetClassVolume(Options.EffectsClass, Sound.Effects);
	SetClassVolume(Options.AmbienceClass, Sound.Ambience);
	SetClassVolume(Options.InterfaceClass, Sound.Interface);
	SetClassVolume(Options.VoiceClass, Sound.bMuteVoice ? 0.f : Sound.Voice);

	UGameplayStatics::PushSoundMixModifier(_WorldContext, Mix);

	// The first apply of a run only swaps when a device was chosen, since the
	// mixer already opened the system default
	const bool bDeviceChanged = bHasRequestedOutputDevice
		? RequestedOutputDeviceId != Sound.OutputDeviceId
		: !Sound.OutputDeviceId.IsEmpty();

	if (bDeviceChanged)
	{
		RequestedOutputDeviceId = Sound.OutputDeviceId;
		bHasRequestedOutputDevice = true;

		FOnCompletedDeviceSwap OnSwapped;
		OnSwapped.BindDynamic(this, &UCoopGameUserSettings::HandleOutputDeviceSwapped);
		UAudioMixerBlueprintLibrary::SwapAudioOutputDevice(_WorldContext, Sound.OutputDeviceId, OnSwapped);
	}
}

void UCoopGameUserSettings::HandleOutputDeviceSwapped(const FSwapAudioOutputResult& _Result)
{
	if (_Result.Result != ESwapAudioOutputDeviceResultState::Success)
	{
		UE_LOG(LogTemp, Warning, TEXT("UCoopGameUserSettings: could not switch audio output to '%s'."),
			*_Result.RequestedDeviceId);
	}
}

void UCoopGameUserSettings::ResetDisplayToDefaults()
{
	SetFullscreenMode(GetDefaultWindowMode());
	SetScreenResolution(GetDesktopResolution());
	SetVSyncEnabled(false);
	SetFrameRateLimit(0.f);
	SetResolutionScaleNormalized(1.f);
	SetOverallScalabilityLevel(3);

	Display = FDisplayOptions();
}

void UCoopGameUserSettings::ResetSoundToDefaults()
{
	Sound = FSoundOptions();
}

void UCoopGameUserSettings::ResetGameplayToDefaults()
{
	Gameplay = FGameplayOptions();
}

void UCoopGameUserSettings::ResetInputToDefaults()
{
	Input = FInputOptions();
}

void UCoopGameUserSettings::ResetAccessibilityToDefaults()
{
	Accessibility = FAccessibilityOptions();
}

FLinearColor UCoopGameUserSettings::GetCrosshairColor() const
{
	const TArray<FLinearColor>& Colors = UOptionsSettings::Get().CrosshairColors;
	return Colors.IsValidIndex(Accessibility.CrosshairColorIndex) ? Colors[Accessibility.CrosshairColorIndex] : FLinearColor::White;
}
