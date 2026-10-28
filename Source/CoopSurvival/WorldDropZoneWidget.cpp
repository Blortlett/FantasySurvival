// Fill out your copyright notice in the Description page of Project Settings.


#include "WorldDropZoneWidget.h"

#include "InventoryComponent.h"
#include "ItemDragDropOperation.h"
#include "PlayerCharacter.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"

TSharedRef<SWidget> UWorldDropZoneWidget::RebuildWidget()
{
	// An empty user widget has nothing in it to hit-test against. A see-through
	// border fills the screen and gives the drop something to land on.
	if (IsValid(WidgetTree) && !WidgetTree->RootWidget)
	{
		UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DropZoneRoot"));
		Root->SetBrushColor(FLinearColor::Transparent);
		WidgetTree->RootWidget = Root;
	}

	return Super::RebuildWidget();
}

bool UWorldDropZoneWidget::NativeOnDragOver(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	Super::NativeOnDragOver(InGeometry, InDragDropEvent, InOperation);

	return Cast<UItemDragDropOperation>(InOperation) != nullptr;
}

bool UWorldDropZoneWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	Super::NativeOnDrop(InGeometry, InDragDropEvent, InOperation);

	const UItemDragDropOperation* DragOp = Cast<UItemDragDropOperation>(InOperation);
	if (!DragOp) { return false; }

	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwningPlayerPawn());
	UInventoryComponent* Source = DragOp->SourceInventory;

	// The RPC's validation would turn these away too, but a failed validation
	// kicks the client, so they are screened here first
	if (!IsValid(Player) || !IsValid(Source)) { return true; }
	if (DragOp->SourceSlotIndex < 0 || DragOp->SourceSlotIndex >= Source->GetNumSlots()) { return true; }

	Player->Server_DropItem(Source, DragOp->SourceSlotIndex);

	return true;
}
