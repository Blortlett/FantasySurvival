// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "CraftingLevelWidget.generated.h"

class UTextBlock;

/**
 * The crafting level line in the bottom-right corner, under the building
 * privilege line: "Crafting Level N" while the player stands within range of a
 * workbench, where N is the highest level of workbench in range, and nothing
 * at all away from one.
 *
 * Client side, one per local player. Answered from the workbench registry on
 * UBuildingSubsystem, which every machine keeps, so there is no RPC behind it.
 */
UCLASS()
class COOPSURVIVAL_API UCraftingLevelWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// Anchor this bottom-right, below the privilege panel. Clear its text in the
	// designer — the first refresh fills it in.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> LevelText;

	// {Level} is replaced with the workbench level in range
	UPROPERTY(EditDefaultsOnly, Category = "Crafting Level")
	FText LevelFormat = NSLOCTEXT("CraftingLevel", "Format", "Crafting Level {Level}");

	UPROPERTY(EditDefaultsOnly, Category = "Crafting Level")
	FSlateColor LevelColor = FSlateColor(FLinearColor(0.35f, 0.9f, 0.35f));

	// How often the level is re-read. It changes only when the player crosses a
	// workbench's radius or one is placed or destroyed.
	UPROPERTY(EditDefaultsOnly, Category = "Crafting Level", meta = (ClampMin = "0.01"))
	float RefreshInterval = 0.25f;

private:
	// Shows or collapses the panel and writes the line into it
	void Refresh();

	FTimerHandle RefreshTimer;

	// The level last written, so the text is only rebuilt when it changes
	int32 ShownLevel = 0;
};
