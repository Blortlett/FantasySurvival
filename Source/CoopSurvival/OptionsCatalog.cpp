// Fill out your copyright notice in the Description page of Project Settings.


#include "OptionsCatalog.h"

#include "CoopGameUserSettings.h"
#include "KeyBindings.h"
#include "OptionsMenuWidget.h"
#include "OptionsSettings.h"

#include "Kismet/KismetSystemLibrary.h"

#define LOCTEXT_NAMESPACE "Options"

namespace
{
	FText Percent(float _Value)
	{
		FNumberFormattingOptions Format;
		Format.SetMaximumFractionalDigits(0);
		return FText::AsPercent(_Value, &Format);
	}

	FText Decimal(float _Value)
	{
		FNumberFormattingOptions Format;
		Format.SetMinimumFractionalDigits(2);
		Format.SetMaximumFractionalDigits(2);
		return FText::AsNumber(_Value, &Format);
	}

	FOptionEntryRef Header(const FText& _Label)
	{
		FOptionEntryRef Entry = MakeShared<FOptionEntry>();
		Entry->Kind = EOptionKind::Header;
		Entry->Label = _Label;
		return Entry;
	}

	FOptionEntryRef Choice(const FText& _Label, const FText& _Description, TArray<FText> _Choices,
		TFunction<int32()> _Get, TFunction<void(int32)> _Set)
	{
		FOptionEntryRef Entry = MakeShared<FOptionEntry>();
		Entry->Kind = EOptionKind::Choice;
		Entry->Label = _Label;
		Entry->Description = _Description;
		Entry->GetChoices = [_Choices]() { return _Choices; };
		Entry->GetChoiceIndex = MoveTemp(_Get);
		Entry->SetChoiceIndex = MoveTemp(_Set);
		return Entry;
	}

	FOptionEntryRef Slider(const FText& _Label, const FText& _Description, float _Min, float _Max, float _Step,
		TFunction<float()> _Get, TFunction<void(float)> _Set, TFunction<FText(float)> _Format)
	{
		FOptionEntryRef Entry = MakeShared<FOptionEntry>();
		Entry->Kind = EOptionKind::Slider;
		Entry->Label = _Label;
		Entry->Description = _Description;
		Entry->Min = _Min;
		Entry->Max = _Max;
		Entry->Step = _Step;
		Entry->GetValue = MoveTemp(_Get);
		Entry->SetValue = MoveTemp(_Set);
		Entry->FormatValue = MoveTemp(_Format);
		return Entry;
	}

	FOptionEntryRef Toggle(const FText& _Label, const FText& _Description, TFunction<bool()> _Get, TFunction<void(bool)> _Set)
	{
		FOptionEntryRef Entry = MakeShared<FOptionEntry>();
		Entry->Kind = EOptionKind::Toggle;
		Entry->Label = _Label;
		Entry->Description = _Description;
		Entry->GetBool = MoveTemp(_Get);
		Entry->SetBool = MoveTemp(_Set);
		return Entry;
	}

	TArray<FText> QualityLevelNames()
	{
		return {
			LOCTEXT("Low", "Low"),
			LOCTEXT("Medium", "Medium"),
			LOCTEXT("High", "High"),
			LOCTEXT("Epic", "Epic") };
	}

	// One scalability group, Low to Epic
	FOptionEntryRef Quality(UCoopGameUserSettings* _Settings, const FText& _Label, const FText& _Description,
		int32 (UGameUserSettings::*_Get)() const, void (UGameUserSettings::*_Set)(int32))
	{
		return Choice(_Label, _Description, QualityLevelNames(),
			[_Settings, _Get]() { return FMath::Clamp((_Settings->*_Get)(), 0, 3); },
			[_Settings, _Set](int32 _Index) { (_Settings->*_Set)(_Index); });
	}

	//
	// Display
	//

	void BuildDisplay(TArray<FOptionEntryRef>& _Out, UCoopGameUserSettings* _Settings)
	{
		_Out.Add(Header(LOCTEXT("Window", "Window")));

		static const EWindowMode::Type WindowModes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };
		_Out.Add(Choice(LOCTEXT("WindowMode", "Window mode"),
			LOCTEXT("WindowModeDesc", "Fullscreen gives the best frame rate. Borderless runs at your desktop resolution and makes switching to other windows instant."),
			{ LOCTEXT("Fullscreen", "Fullscreen"), LOCTEXT("Borderless", "Borderless"), LOCTEXT("Windowed", "Windowed") },
			[_Settings]()
			{
				const EWindowMode::Type Mode = _Settings->GetFullscreenMode();
				return Mode == EWindowMode::WindowedFullscreen ? 1 : Mode == EWindowMode::Windowed ? 2 : 0;
			},
			[_Settings](int32 _Index) { _Settings->SetFullscreenMode(WindowModes[FMath::Clamp(_Index, 0, 2)]); }));

		// The list is read once per build of the tab. The current resolution is
		// added if the monitor does not report it, so it can always be shown.
		TSharedRef<TArray<FIntPoint>> Resolutions = MakeShared<TArray<FIntPoint>>();
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(*Resolutions);
		Resolutions->AddUnique(_Settings->GetScreenResolution());
		Resolutions->Sort([](const FIntPoint& _A, const FIntPoint& _B) { return _A.X != _B.X ? _A.X < _B.X : _A.Y < _B.Y; });

		FOptionEntryRef Resolution = MakeShared<FOptionEntry>();
		Resolution->Kind = EOptionKind::Choice;
		Resolution->Label = LOCTEXT("Resolution", "Resolution");
		Resolution->Description = LOCTEXT("ResolutionDesc", "The size of the game window. Borderless always uses your desktop resolution; use Render scale to trade sharpness for speed instead.");
		Resolution->GetChoices = [Resolutions]()
		{
			TArray<FText> Names;
			for (const FIntPoint& Size : *Resolutions)
			{
				Names.Add(FText::Format(LOCTEXT("ResolutionFormat", "{0} × {1}"), FText::AsNumber(Size.X, &FNumberFormattingOptions::DefaultNoGrouping()), FText::AsNumber(Size.Y, &FNumberFormattingOptions::DefaultNoGrouping())));
			}
			return Names;
		};
		Resolution->GetChoiceIndex = [_Settings, Resolutions]() { return Resolutions->Find(_Settings->GetScreenResolution()); };
		Resolution->SetChoiceIndex = [_Settings, Resolutions](int32 _Index)
		{
			if (Resolutions->IsValidIndex(_Index)) { _Settings->SetScreenResolution((*Resolutions)[_Index]); }
		};
		Resolution->IsEnabled = [_Settings]() { return _Settings->GetFullscreenMode() != EWindowMode::WindowedFullscreen; };
		_Out.Add(Resolution);

		_Out.Add(Toggle(LOCTEXT("VSync", "VSync"),
			LOCTEXT("VSyncDesc", "Stops screen tearing by waiting for the monitor. Adds a little input delay."),
			[_Settings]() { return _Settings->IsVSyncEnabled(); },
			[_Settings](bool _On) { _Settings->SetVSyncEnabled(_On); }));

		static const float FrameRates[] = { 30.f, 60.f, 90.f, 120.f, 144.f, 165.f, 240.f, 0.f };
		_Out.Add(Choice(LOCTEXT("FrameRate", "Frame rate limit"),
			LOCTEXT("FrameRateDesc", "Caps the frame rate. A cap near your monitor's refresh rate keeps your graphics card cooler and quieter."),
			{ FText::AsNumber(30), FText::AsNumber(60), FText::AsNumber(90), FText::AsNumber(120), FText::AsNumber(144),
			  FText::AsNumber(165), FText::AsNumber(240), LOCTEXT("Unlimited", "Unlimited") },
			[_Settings]()
			{
				const float Limit = _Settings->GetFrameRateLimit();
				for (int32 Index = 0; Index < UE_ARRAY_COUNT(FrameRates); ++Index)
				{
					if (FMath::IsNearlyEqual(FrameRates[Index], Limit)) { return Index; }
				}
				return int32(UE_ARRAY_COUNT(FrameRates)) - 1;
			},
			[_Settings](int32 _Index) { _Settings->SetFrameRateLimit(FrameRates[FMath::Clamp(_Index, 0, int32(UE_ARRAY_COUNT(FrameRates)) - 1)]); }));

		_Out.Add(Slider(LOCTEXT("Brightness", "Brightness"),
			LOCTEXT("BrightnessDesc", "Adjusts the overall brightness. Raise it if nights are too dark to see on your screen."),
			0.f, 1.f, 0.01f,
			[_Settings]() { return _Settings->Display.Brightness; },
			[_Settings](float _Value) { _Settings->Display.Brightness = _Value; },
			Percent));

		_Out.Add(Header(LOCTEXT("Quality", "Quality")));

		_Out.Add(Choice(LOCTEXT("Preset", "Quality preset"),
			LOCTEXT("PresetDesc", "Sets every quality option below at once. Changing any one of them makes this Custom."),
			{ LOCTEXT("Low", "Low"), LOCTEXT("Medium", "Medium"), LOCTEXT("High", "High"), LOCTEXT("Epic", "Epic"), LOCTEXT("Custom", "Custom") },
			[_Settings]()
			{
				const int32 Level = _Settings->GetOverallScalabilityLevel();
				return Level >= 0 && Level <= 3 ? Level : 4;
			},
			[_Settings](int32 _Index) { if (_Index >= 0 && _Index <= 3) { _Settings->SetOverallScalabilityLevel(_Index); } }));

		FOptionEntryRef Detect = MakeShared<FOptionEntry>();
		Detect->Kind = EOptionKind::Button;
		Detect->Label = LOCTEXT("AutoDetect", "Auto-detect");
		Detect->Description = LOCTEXT("AutoDetectDesc", "Runs a short benchmark and picks quality options to suit your computer. Press Apply to keep them.");
		Detect->ButtonText = LOCTEXT("AutoDetectButton", "Detect");
		Detect->OnPressed = [_Settings]() { _Settings->RunHardwareBenchmark(); };
		_Out.Add(Detect);

		float ScaleNormalized = 0.f, ScaleValue = 100.f, ScaleMin = 50.f, ScaleMax = 100.f;
		_Settings->GetResolutionScaleInformationEx(ScaleNormalized, ScaleValue, ScaleMin, ScaleMax);
		_Out.Add(Slider(LOCTEXT("RenderScale", "Render scale"),
			LOCTEXT("RenderScaleDesc", "Renders the 3D view at a lower resolution and upscales it. Lower values run faster but look softer. The interface stays sharp."),
			ScaleMin, ScaleMax, 1.f,
			[_Settings]()
			{
				float Normalized, Value, Min, Max;
				_Settings->GetResolutionScaleInformationEx(Normalized, Value, Min, Max);
				return Value;
			},
			[_Settings](float _Value) { _Settings->SetResolutionScaleValueEx(_Value); },
			[](float _Value) { return Percent(_Value / 100.f); }));

		_Out.Add(Quality(_Settings, LOCTEXT("ViewDistance", "View distance"),
			LOCTEXT("ViewDistanceDesc", "How far away objects and detail are drawn. High cost on the CPU in built-up areas."),
			&UGameUserSettings::GetViewDistanceQuality, &UGameUserSettings::SetViewDistanceQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("Shadows", "Shadows"),
			LOCTEXT("ShadowsDesc", "Shadow sharpness and distance. One of the most expensive options."),
			&UGameUserSettings::GetShadowQuality, &UGameUserSettings::SetShadowQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("Textures", "Textures"),
			LOCTEXT("TexturesDesc", "Texture detail. Costs video memory rather than frame rate; lower it if your graphics card has little memory."),
			&UGameUserSettings::GetTextureQuality, &UGameUserSettings::SetTextureQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("Effects", "Effects"),
			LOCTEXT("EffectsDesc", "Detail of spell, fire and impact effects."),
			&UGameUserSettings::GetVisualEffectQuality, &UGameUserSettings::SetVisualEffectQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("Foliage", "Foliage"),
			LOCTEXT("FoliageDesc", "How much grass and small plants are drawn."),
			&UGameUserSettings::GetFoliageQuality, &UGameUserSettings::SetFoliageQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("PostProcess", "Post-processing"),
			LOCTEXT("PostProcessDesc", "Bloom, depth of field and other screen effects."),
			&UGameUserSettings::GetPostProcessingQuality, &UGameUserSettings::SetPostProcessingQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("GI", "Global illumination"),
			LOCTEXT("GIDesc", "Light bouncing between surfaces. Very expensive at Epic."),
			&UGameUserSettings::GetGlobalIlluminationQuality, &UGameUserSettings::SetGlobalIlluminationQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("Reflections", "Reflections"),
			LOCTEXT("ReflectionsDesc", "Reflections on water, ice and shiny surfaces."),
			&UGameUserSettings::GetReflectionQuality, &UGameUserSettings::SetReflectionQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("AA", "Anti-aliasing"),
			LOCTEXT("AADesc", "Smooths jagged edges and upscales the image when Render scale is below 100%."),
			&UGameUserSettings::GetAntiAliasingQuality, &UGameUserSettings::SetAntiAliasingQuality));
		_Out.Add(Quality(_Settings, LOCTEXT("Shading", "Shading"),
			LOCTEXT("ShadingDesc", "Detail of surface lighting and materials."),
			&UGameUserSettings::GetShadingQuality, &UGameUserSettings::SetShadingQuality));

		_Out.Add(Toggle(LOCTEXT("MotionBlur", "Motion blur"),
			LOCTEXT("MotionBlurDesc", "Blurs the view when you turn quickly."),
			[_Settings]() { return _Settings->Display.bMotionBlur; },
			[_Settings](bool _On) { _Settings->Display.bMotionBlur = _On; }));
	}

	//
	// Sound
	//

	void BuildSound(TArray<FOptionEntryRef>& _Out, UCoopGameUserSettings* _Settings, UOptionsMenuWidget* _Menu)
	{
		TWeakObjectPtr<UOptionsMenuWidget> Menu = _Menu;

		// Applied on every change rather than on Apply, so the slider is heard
		// as it moves. Discarding puts the saved volumes back.
		auto Volume = [_Settings, Menu](const FText& _Label, const FText& _Description, float FSoundOptions::* _Member)
		{
			return Slider(_Label, _Description, 0.f, 1.f, 0.01f,
				[_Settings, _Member]() { return _Settings->Sound.*_Member; },
				[_Settings, _Member, Menu](float _Value)
				{
					_Settings->Sound.*_Member = _Value;
					if (Menu.IsValid()) { _Settings->ApplySoundSettings(Menu.Get()); }
				},
				Percent);
		};

		_Out.Add(Header(LOCTEXT("Volume", "Volume")));
		_Out.Add(Volume(LOCTEXT("Master", "Master"), LOCTEXT("MasterDesc", "Every sound in the game."), &FSoundOptions::Master));
		_Out.Add(Volume(LOCTEXT("Music", "Music"), LOCTEXT("MusicDesc", "Music and stingers."), &FSoundOptions::Music));
		_Out.Add(Volume(LOCTEXT("SoundEffects", "Effects"), LOCTEXT("SoundEffectsDesc", "Spells, tools, footsteps, building and creatures."), &FSoundOptions::Effects));
		_Out.Add(Volume(LOCTEXT("Ambience", "Ambience"), LOCTEXT("AmbienceDesc", "Wind, fire and the world around you."), &FSoundOptions::Ambience));
		_Out.Add(Volume(LOCTEXT("Interface", "Interface"), LOCTEXT("InterfaceDesc", "Menu and inventory sounds."), &FSoundOptions::Interface));
		_Out.Add(Volume(LOCTEXT("VoiceChat", "Voice chat"), LOCTEXT("VoiceChatDesc", "Other players talking near you."), &FSoundOptions::Voice));

		_Out.Add(Header(LOCTEXT("VoiceHeader", "Voice chat")));

		_Out.Add(Choice(LOCTEXT("VoiceMode", "Voice mode"),
			LOCTEXT("VoiceModeDesc", "Open mic sends your voice whenever you speak. Push to talk only sends it while you hold the Push to Talk key, set on the Input tab."),
			{ LOCTEXT("OpenMic", "Open mic"), LOCTEXT("PushToTalk", "Push to talk") },
			[_Settings]() { return _Settings->Sound.bPushToTalk ? 1 : 0; },
			[_Settings](int32 _Index) { _Settings->Sound.bPushToTalk = _Index == 1; }));

		_Out.Add(Toggle(LOCTEXT("MuteVoice", "Mute voice chat"),
			LOCTEXT("MuteVoiceDesc", "Silences every other player. You can still be heard."),
			[_Settings]() { return _Settings->Sound.bMuteVoice; },
			[_Settings, Menu](bool _On)
			{
				_Settings->Sound.bMuteVoice = _On;
				if (Menu.IsValid()) { _Settings->ApplySoundSettings(Menu.Get()); }
			}));

		_Out.Add(Header(LOCTEXT("Device", "Device")));

		// The device list arrives from the audio mixer a moment after the menu
		// opens. Until it does this row offers only the default.
		FOptionEntryRef Device = MakeShared<FOptionEntry>();
		Device->Kind = EOptionKind::Choice;
		Device->Label = LOCTEXT("OutputDevice", "Output device");
		Device->Description = LOCTEXT("OutputDeviceDesc", "Where game sound plays. System default follows Windows when you plug in headphones.");
		Device->GetChoices = [Menu]()
		{
			TArray<FText> Names = { LOCTEXT("SystemDefault", "System default") };
			if (Menu.IsValid())
			{
				for (const FString& Name : Menu->GetOutputDeviceNames()) { Names.Add(FText::FromString(Name)); }
			}
			return Names;
		};
		Device->GetChoiceIndex = [_Settings, Menu]()
		{
			if (_Settings->Sound.OutputDeviceId.IsEmpty() || !Menu.IsValid()) { return 0; }
			const int32 Index = Menu->GetOutputDeviceIds().Find(_Settings->Sound.OutputDeviceId);
			return Index == INDEX_NONE ? 0 : Index + 1;
		};
		Device->SetChoiceIndex = [_Settings, Menu](int32 _Index)
		{
			_Settings->Sound.OutputDeviceId = (_Index > 0 && Menu.IsValid() && Menu->GetOutputDeviceIds().IsValidIndex(_Index - 1))
				? Menu->GetOutputDeviceIds()[_Index - 1]
				: FString();
		};
		_Out.Add(Device);
	}

	//
	// Gameplay
	//

	void BuildGameplay(TArray<FOptionEntryRef>& _Out, UCoopGameUserSettings* _Settings)
	{
		const UOptionsSettings& Options = UOptionsSettings::Get();

		_Out.Add(Header(LOCTEXT("Camera", "Camera")));

		_Out.Add(Slider(LOCTEXT("FOV", "Field of view"),
			LOCTEXT("FOVDesc", "How wide you see, in degrees across the screen. Wider shows more but makes distant things smaller. Aiming zooms in by the same amount at any setting."),
			Options.MinFieldOfView, Options.MaxFieldOfView, 1.f,
			[_Settings]() { return _Settings->Gameplay.FieldOfView; },
			[_Settings](float _Value) { _Settings->Gameplay.FieldOfView = _Value; },
			[](float _Value) { return FText::Format(LOCTEXT("Degrees", "{0}°"), FText::AsNumber(FMath::RoundToInt(_Value))); }));

		_Out.Add(Slider(LOCTEXT("CameraShake", "Camera shake"),
			LOCTEXT("CameraShakeDesc", "How much the view kicks and shakes when you cast and charge spells. Turn it down if it makes you uncomfortable."),
			0.f, 1.f, 0.01f,
			[_Settings]() { return _Settings->Gameplay.CameraShake; },
			[_Settings](float _Value) { _Settings->Gameplay.CameraShake = _Value; },
			Percent));

		_Out.Add(Header(LOCTEXT("HUD", "HUD")));

		_Out.Add(Toggle(LOCTEXT("ShowCrosshair", "Show crosshair"),
			LOCTEXT("ShowCrosshairDesc", "The dot in the middle of the screen while you hold a wand or look at something you can use."),
			[_Settings]() { return _Settings->Gameplay.bShowCrosshair; },
			[_Settings](bool _On) { _Settings->Gameplay.bShowCrosshair = _On; }));

		_Out.Add(Choice(LOCTEXT("ShowChat", "Show chat"),
			LOCTEXT("ShowChatDesc", "Always shows new messages for a few seconds. Only while typing hides them until you open chat. Off hides chat completely."),
			{ LOCTEXT("ChatAlways", "Always"), LOCTEXT("ChatWhileTyping", "Only while typing"), LOCTEXT("ChatOff", "Off") },
			[_Settings]() { return static_cast<int32>(_Settings->Gameplay.ChatMode); },
			[_Settings](int32 _Index) { _Settings->Gameplay.ChatMode = static_cast<EChatDisplayMode>(FMath::Clamp(_Index, 0, 2)); }));
	}

	//
	// Input
	//

	void BuildInput(TArray<FOptionEntryRef>& _Out, UCoopGameUserSettings* _Settings)
	{
		const UOptionsSettings& Options = UOptionsSettings::Get();

		_Out.Add(Header(LOCTEXT("Mouse", "Mouse")));

		_Out.Add(Slider(LOCTEXT("Sensitivity", "Mouse sensitivity"),
			LOCTEXT("SensitivityDesc", "How far the view turns for a given mouse movement."),
			Options.MinMouseSensitivity, Options.MaxMouseSensitivity, 0.01f,
			[_Settings]() { return _Settings->Input.MouseSensitivity; },
			[_Settings](float _Value) { _Settings->Input.MouseSensitivity = _Value; },
			Decimal));

		_Out.Add(Slider(LOCTEXT("AimSensitivity", "Aim sensitivity"),
			LOCTEXT("AimSensitivityDesc", "A multiplier on mouse sensitivity while aiming. Below 1 makes small corrections easier."),
			0.1f, 2.f, 0.01f,
			[_Settings]() { return _Settings->Input.AimSensitivity; },
			[_Settings](float _Value) { _Settings->Input.AimSensitivity = _Value; },
			Decimal));

		_Out.Add(Toggle(LOCTEXT("InvertY", "Invert vertical look"),
			LOCTEXT("InvertYDesc", "Moving the mouse forward looks down."),
			[_Settings]() { return _Settings->Input.bInvertY; },
			[_Settings](bool _On) { _Settings->Input.bInvertY = _On; }));

		// Grouped under their categories, in the order the categories first
		// appear in the list
		const TArray<const FRebindableAction*> Bindings = FKeyBindings::GetRebindableActions();
		TArray<FString> Categories;
		for (const FRebindableAction* Binding : Bindings) { Categories.AddUnique(Binding->Category.ToString()); }

		for (const FString& Category : Categories)
		{
			_Out.Add(Header(FText::FromString(Category)));

			for (const FRebindableAction* Binding : Bindings)
			{
				if (Binding->Category.ToString() != Category) { continue; }

				FOptionEntryRef Entry = MakeShared<FOptionEntry>();
				Entry->Kind = EOptionKind::KeyBind;
				Entry->Label = Binding->DisplayName;
				Entry->Description = LOCTEXT("KeyBindDesc", "Click a key to change it, then press the new key or mouse button. Esc cancels. Right-click clears it.");
				Entry->BindingId = Binding->Id;
				_Out.Add(Entry);
			}
		}
	}

	//
	// Accessibility
	//

	void BuildAccessibility(TArray<FOptionEntryRef>& _Out, UCoopGameUserSettings* _Settings)
	{
		const UOptionsSettings& Options = UOptionsSettings::Get();

		_Out.Add(Header(LOCTEXT("Colour", "Colour")));

		_Out.Add(Choice(LOCTEXT("ColorBlind", "Colour-blind mode"),
			LOCTEXT("ColorBlindDesc", "Shifts the colours of the whole screen so the ones you find hard to tell apart are easier to see."),
			{ LOCTEXT("Off", "Off"), LOCTEXT("Protanopia", "Protanopia (red)"), LOCTEXT("Deuteranopia", "Deuteranopia (green)"), LOCTEXT("Tritanopia", "Tritanopia (blue)") },
			[_Settings]() { return static_cast<int32>(_Settings->Accessibility.ColorBlindMode); },
			[_Settings](int32 _Index) { _Settings->Accessibility.ColorBlindMode = static_cast<EColorBlindMode>(FMath::Clamp(_Index, 0, 3)); }));

		FOptionEntryRef Strength = Slider(LOCTEXT("ColorBlindStrength", "Strength"),
			LOCTEXT("ColorBlindStrengthDesc", "How strongly colours are shifted."),
			0.f, 1.f, 0.1f,
			[_Settings]() { return _Settings->Accessibility.ColorBlindStrength; },
			[_Settings](float _Value) { _Settings->Accessibility.ColorBlindStrength = _Value; },
			Percent);
		Strength->IsEnabled = [_Settings]() { return _Settings->Accessibility.ColorBlindMode != EColorBlindMode::Off; };
		_Out.Add(Strength);

		_Out.Add(Header(LOCTEXT("InterfaceHeader", "Interface")));

		_Out.Add(Slider(LOCTEXT("InterfaceScale", "Interface scale"),
			LOCTEXT("InterfaceScaleDesc", "The size of all text, the HUD and menus."),
			Options.MinInterfaceScale, Options.MaxInterfaceScale, 0.05f,
			[_Settings]() { return _Settings->Accessibility.InterfaceScale; },
			[_Settings](float _Value) { _Settings->Accessibility.InterfaceScale = _Value; },
			Percent));

		_Out.Add(Header(LOCTEXT("Crosshair", "Crosshair")));

		_Out.Add(Choice(LOCTEXT("CrosshairColour", "Crosshair colour"),
			LOCTEXT("CrosshairColourDesc", "Pick one that stands out against snow and bright sky."),
			Options.CrosshairColorNames,
			[_Settings]() { return _Settings->Accessibility.CrosshairColorIndex; },
			[_Settings](int32 _Index) { _Settings->Accessibility.CrosshairColorIndex = _Index; }));

		_Out.Add(Slider(LOCTEXT("CrosshairSize", "Crosshair size"),
			LOCTEXT("CrosshairSizeDesc", "The size of the crosshair."),
			0.5f, 2.f, 0.05f,
			[_Settings]() { return _Settings->Accessibility.CrosshairScale; },
			[_Settings](float _Value) { _Settings->Accessibility.CrosshairScale = _Value; },
			Percent));

		_Out.Add(Header(LOCTEXT("Controls", "Controls")));

		const TArray<FText> HoldToggle = { LOCTEXT("Hold", "Hold"), LOCTEXT("Toggle", "Toggle") };

		_Out.Add(Choice(LOCTEXT("AimMode", "Aim"),
			LOCTEXT("AimModeDesc", "Hold keeps you aiming while the key is down. Toggle aims on one press and stops on the next."),
			HoldToggle,
			[_Settings]() { return _Settings->Accessibility.bToggleAim ? 1 : 0; },
			[_Settings](int32 _Index) { _Settings->Accessibility.bToggleAim = _Index == 1; }));

		_Out.Add(Choice(LOCTEXT("SprintMode", "Sprint"),
			LOCTEXT("SprintModeDesc", "Hold sprints while the key is down. Toggle starts sprinting on one press and stops on the next."),
			HoldToggle,
			[_Settings]() { return _Settings->Accessibility.bToggleSprint ? 1 : 0; },
			[_Settings](int32 _Index) { _Settings->Accessibility.bToggleSprint = _Index == 1; }));
	}
}

FText OptionsCatalog::GetTabName(EOptionsTab _Tab)
{
	switch (_Tab)
	{
	case EOptionsTab::Display:       return LOCTEXT("TabDisplay", "Display");
	case EOptionsTab::Sound:         return LOCTEXT("TabSound", "Sound");
	case EOptionsTab::Gameplay:      return LOCTEXT("TabGameplay", "Gameplay");
	case EOptionsTab::Input:         return LOCTEXT("TabInput", "Input");
	case EOptionsTab::Accessibility: return LOCTEXT("TabAccessibility", "Accessibility");
	default:                         return FText::GetEmpty();
	}
}

TArray<FOptionEntryRef> OptionsCatalog::BuildTab(EOptionsTab _Tab, UCoopGameUserSettings* _Settings, UOptionsMenuWidget* _Menu)
{
	TArray<FOptionEntryRef> Entries;
	if (_Settings == nullptr) { return Entries; }

	switch (_Tab)
	{
	case EOptionsTab::Display:       BuildDisplay(Entries, _Settings); break;
	case EOptionsTab::Sound:         BuildSound(Entries, _Settings, _Menu); break;
	case EOptionsTab::Gameplay:      BuildGameplay(Entries, _Settings); break;
	case EOptionsTab::Input:         BuildInput(Entries, _Settings); break;
	case EOptionsTab::Accessibility: BuildAccessibility(Entries, _Settings); break;
	default: break;
	}

	return Entries;
}

void OptionsCatalog::ResetTab(EOptionsTab _Tab, UCoopGameUserSettings& _Settings)
{
	switch (_Tab)
	{
	case EOptionsTab::Display:       _Settings.ResetDisplayToDefaults(); break;
	case EOptionsTab::Sound:         _Settings.ResetSoundToDefaults(); break;
	case EOptionsTab::Gameplay:      _Settings.ResetGameplayToDefaults(); break;
	case EOptionsTab::Input:         _Settings.ResetInputToDefaults(); break;
	case EOptionsTab::Accessibility: _Settings.ResetAccessibilityToDefaults(); break;
	default: break;
	}
}

#undef LOCTEXT_NAMESPACE
