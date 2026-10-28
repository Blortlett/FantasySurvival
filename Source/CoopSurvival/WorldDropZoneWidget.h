// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WorldDropZoneWidget.generated.h"

/**
 * An invisible, full-screen catch for items dragged out of the inventory. A
 * drag released on it is a stack put down on the ground.
 *
 * A drag released over nothing is cancelled, and so is one the player escapes
 * out of, and the two can't be told apart from inside the drag. So a drop on
 * the world has to land on something, and this is it.
 *
 * Sits in the viewport below the hotbar and the inventory, so a drop over any
 * of their slots lands on the slot and never reaches here. Hit-testable only
 * while an inventory panel is open; the controller collapses it the rest of the
 * time.
 *
 * Needs no WBP. The class builds its own root.
 */
UCLASS()
class COOPSURVIVAL_API UWorldDropZoneWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual bool NativeOnDragOver(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
};
