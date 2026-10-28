// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RuneAmmoWidget.generated.h"

class UImage;
class UTextBlock;
class URuneItemData;

/**
 * The ammo readout in the bottom-left corner: the icon of the rune the chosen
 * spell costs, and how many of it the player is carrying.
 *
 * Collapsed whenever the item in hand casts nothing, so the corner is empty
 * while the player holds a tool, a plan or nothing at all.
 *
 * Client side, one per local player. Counts the pawn's own backpack and
 * hotbar, whose slots the server replicates down, so nothing here asks the
 * server anything and there is no RPC behind it.
 */
UCLASS()
class COOPSURVIVAL_API URuneAmmoWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> RuneIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> RuneCountText;

	// How often the count is re-read. A cast spends runes a few times a second
	// at most, and the read is a walk over two small inventories.
	UPROPERTY(EditDefaultsOnly, Category = "Rune Ammo", meta = (ClampMin = "0.01"))
	float RefreshInterval = 0.1f;

private:
	// Shows or collapses the panel and writes the rune and count into it
	void Refresh();

	FTimerHandle RefreshTimer;

	// What is on screen now, so a refresh that finds nothing changed rewrites
	// nothing
	TWeakObjectPtr<const URuneItemData> ShownRune;
	int32 ShownCount = INDEX_NONE;
};
