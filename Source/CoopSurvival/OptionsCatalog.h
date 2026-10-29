// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "OptionsTypes.h"

class UCoopGameUserSettings;
class UOptionsMenuWidget;

/**
 * What is on each tab of the options menu: the rows, in order, with their
 * text and the settings they read and write.
 *
 * Adding a setting is adding it to UCoopGameUserSettings and one entry here.
 * The widgets need no change.
 */
namespace OptionsCatalog
{
	FText GetTabName(EOptionsTab _Tab);

	// _Menu is for the rows that need it: sound sliders are heard as they move,
	// and the output device list is fetched by the menu when it opens
	TArray<FOptionEntryRef> BuildTab(EOptionsTab _Tab, UCoopGameUserSettings* _Settings, UOptionsMenuWidget* _Menu);

	void ResetTab(EOptionsTab _Tab, UCoopGameUserSettings& _Settings);
}
