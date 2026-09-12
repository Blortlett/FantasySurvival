// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ColdIndicatorWidget.generated.h"

class UTextBlock;

/**
 * The freezing warning in the bottom-right corner: one line of text, on screen
 * only while the player is actually cold.
 *
 * Collapsed rather than faded when the player is warm, so a well-supplied
 * player's HUD is empty and the panel appearing is itself the warning. There is
 * no bar — the number is the whole message.
 *
 * Client side, one per local player. Reads the pawn's own UVitalsComponent,
 * whose temperature the server replicates down, so nothing here asks the server
 * anything and there is no RPC behind it.
 */
UCLASS()
class COOPSURVIVAL_API UColdIndicatorWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// Anchor this bottom-right. Clear its text in the designer — the first
	// refresh fills it in, and anything left in there shows for one frame on a
	// warm player before the panel collapses.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ColdText;

	// {0} is the temperature, already rounded to a whole degree
	UPROPERTY(EditDefaultsOnly, Category = "Cold")
	FText ColdFormat = NSLOCTEXT("Cold", "TooCold", "Too cold {0}°");

	// How often the temperature is re-read. The text only changes on whole
	// degrees and the temperature moves at a degree or two a second at most, so
	// a frame-rate poll would be rebuilding the same string hundreds of times
	// over.
	UPROPERTY(EditDefaultsOnly, Category = "Cold", meta = (ClampMin = "0.01"))
	float RefreshInterval = 0.25f;

private:
	// Shows or collapses the panel and writes the degrees into it
	void Refresh();

	FTimerHandle RefreshTimer;
};
