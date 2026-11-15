// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "BuildingHealthWidget.generated.h"

class ABuildingPiece;
class UProgressBar;
class UTextBlock;

/**
 * The panel at the top middle of the screen naming the building piece the
 * player is looking at, with a bar for its health. Shown only while a hammer is
 * in hand; collapsed while the player is looking at anything else, has a menu
 * open, or is dead.
 *
 * Client side, one per local player. A building piece's health already
 * replicates, so this is a local trace and a read of the piece's health
 * component, with nothing on the server behind it.
 *
 * The panel has a fixed size on screen, so a long piece name or a change in
 * health never resizes it. A name too long for the panel is cut off with an
 * ellipsis.
 */
UCLASS()
class COOPSURVIVAL_API UBuildingHealthWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Centres the panel on ScreenPosition at PanelSize. Called by the owner
	// after AddToViewport, since the viewport slot only exists from then.
	void ApplyViewportLayout();

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PieceNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> HealthBar;

	// "450 / 500". Leave it out of the WBP for a bar with no numbers.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;

	// Where the panel's centre sits on screen, as a fraction of the viewport.
	// Y 0.25 is three quarters of the way up.
	UPROPERTY(EditDefaultsOnly, Category = "Building Health")
	FVector2D ScreenPosition = FVector2D(0.5, 0.25);

	// The panel's size on screen, in slate units. Fixed rather than taken from
	// the contents, so the panel does not grow or shrink with the name.
	UPROPERTY(EditDefaultsOnly, Category = "Building Health", meta = (ClampMin = "1.0"))
	FVector2D PanelSize = FVector2D(300.0, 50.0);

	// How often the trace runs. Health changes arrive by replication at network
	// rate, so a refresh faster than this would mostly redraw the same value.
	UPROPERTY(EditDefaultsOnly, Category = "Building Health", meta = (ClampMin = "0.01"))
	float RefreshInterval = 0.1f;

private:
	// Traces for a piece, then fills in the panel or collapses it
	void Refresh();

	// The building piece under the crosshair within range, or null. Null as
	// well whenever the player is not holding a hammer.
	ABuildingPiece* FindPieceInView() const;

	// "Stone Wall", or "Wall" when the tier has no name
	static FText MakePieceName(const ABuildingPiece* _Piece);

	FTimerHandle RefreshTimer;
};
