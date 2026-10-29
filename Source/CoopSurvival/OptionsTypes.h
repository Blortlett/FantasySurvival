// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

enum class EOptionKind : uint8
{
	// A heading over a group of rows
	Header,
	// ◀ value ▶ over a fixed list
	Choice,
	Slider,
	Toggle,
	// A row whose control is one button, like Auto-detect
	Button,
	KeyBind
};

/**
 * One row of the options menu, described in code.
 *
 * The tabs are lists of these built by OptionsCatalog, and the row widgets
 * only draw them. Every getter reads straight from UCoopGameUserSettings and
 * every setter writes straight to it, so a row never holds a value of its own
 * and refreshing a row is calling its getter again.
 *
 * Only the members for the row's Kind are used.
 */
struct FOptionEntry
{
	EOptionKind Kind = EOptionKind::Header;

	FText Label;

	// Shown in the side panel while the row is hovered
	FText Description;

	// Greys the row out, e.g. resolution while borderless
	TFunction<bool()> IsEnabled;

	// Choice
	TFunction<TArray<FText>()> GetChoices;
	TFunction<int32()> GetChoiceIndex;
	TFunction<void(int32)> SetChoiceIndex;

	// Slider
	float Min = 0.f;
	float Max = 1.f;
	float Step = 0.f;
	TFunction<float()> GetValue;
	TFunction<void(float)> SetValue;
	TFunction<FText(float)> FormatValue;

	// Toggle
	TFunction<bool()> GetBool;
	TFunction<void(bool)> SetBool;

	// Button
	FText ButtonText;
	TFunction<void()> OnPressed;

	// KeyBind: FRebindableAction::Id
	FName BindingId;
};

using FOptionEntryRef = TSharedRef<FOptionEntry>;

enum class EOptionsTab : uint8
{
	Display,
	Sound,
	Gameplay,
	Input,
	Accessibility,
	Count
};
