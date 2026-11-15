// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "BuildPrivilegeWidget.generated.h"

class APawn;
class UTextBlock;

/**
 * The building privilege line in the bottom-right corner: green whenever the
 * player stands on ground they may build on, red on ground a ward stone they are
 * not on claims or a build restriction volume covers, and nothing at all on
 * unclaimed ground. The red line shows only while a building plan or hammer is
 * in hand, so a player walking through a monument or past someone's base is not
 * told about it for no reason.
 *
 * Client side, one per local player. Answered from the ward stones the client
 * can see and the player state's own list of which of them name this player, so
 * there is no RPC behind it.
 */
UCLASS()
class COOPSURVIVAL_API UBuildPrivilegeWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// Anchor this bottom-right. Clear its text in the designer — the first
	// refresh fills it in.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PrivilegeText;

	UPROPERTY(EditDefaultsOnly, Category = "Build Privilege")
	FText AuthorizedText = NSLOCTEXT("BuildPrivilege", "Authorized", "Building Privilege");

	UPROPERTY(EditDefaultsOnly, Category = "Build Privilege")
	FText BlockedText = NSLOCTEXT("BuildPrivilege", "Blocked", "Building Blocked");

	UPROPERTY(EditDefaultsOnly, Category = "Build Privilege")
	FSlateColor AuthorizedColor = FSlateColor(FLinearColor(0.35f, 0.9f, 0.35f));

	UPROPERTY(EditDefaultsOnly, Category = "Build Privilege")
	FSlateColor BlockedColor = FSlateColor(FLinearColor(0.95f, 0.3f, 0.25f));

	// How often the privilege is re-read. It changes when the player crosses a
	// zone's edge or a list changes, neither of which needs a frame-rate answer.
	UPROPERTY(EditDefaultsOnly, Category = "Build Privilege", meta = (ClampMin = "0.01"))
	float RefreshInterval = 0.25f;

private:
	// Shows or collapses the panel and writes the line into it
	void Refresh();

	// Whether the pawn has a building plan or hammer in its hands
	static bool IsHoldingBuildTool(const APawn* _Pawn);

	FTimerHandle RefreshTimer;
};
