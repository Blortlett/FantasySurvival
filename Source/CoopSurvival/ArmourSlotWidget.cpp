// Fill out your copyright notice in the Description page of Project Settings.


#include "ArmourSlotWidget.h"
#include "ArmourItemData.h"
#include "ArmourComponent.h"
#include "ItemDragDropOperation.h"
#include "GameFramework/Pawn.h"
#include "Components/TextBlock.h"

bool UArmourSlotWidget::NativeOnDrop(const FGeometry& _Geometry, const FDragDropEvent& _Event, UDragDropOperation* _Operation)
{
	const auto* Drag = Cast<UItemDragDropOperation>(_Operation);
	const auto* ArmourItem = Drag ? Cast<UArmourItemData>(Drag->ItemDef) : nullptr;
	
	if (!Drag || !ArmourItem || ArmourItem->EquipmentSlot != EquipmentType)
	{
		return false;
	}
	
	//Find the owning player's ArmourComponent and ask it to equip.
	if (!ArmourComponent)
	{
		return false;
	}
	
	ArmourComponent->Server_EquipArmour(Drag->SourceInventory, Drag->SourceSlotIndex);
	
	return true;
}

void UArmourSlotWidget::NativeOnDragDetected(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent,
	UDragDropOperation*& _OutOperation)
{
	Super::NativeOnDragDetected(_InGeometry, _InMouseEvent, _OutOperation);
	
	UItemDragDropOperation* Drag = Cast<UItemDragDropOperation>(_OutOperation);
	if (!Drag)
	{
		return;
	}
	
	//Mark it as an equipped item
	Drag->bIsEquippedArmour = true;
	Drag->ArmourSlot = EquipmentType;
}

FReply UArmourSlotWidget::NativeOnMouseButtonDown(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent)
{
	if (_InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (!IsSlotEmpty() && IsValid(ArmourComponent))
		{
			ArmourComponent->Server_UnequipArmour(EquipmentType, nullptr, INDEX_NONE);
		}
		
		return FReply::Handled();
	}
	
	return Super::NativeOnMouseButtonDown(_InGeometry, _InMouseEvent);
}

void UArmourSlotWidget::NativeConstruct()
{
	Super::NativeConstruct();
	
	APawn* Pawn = GetOwningPlayerPawn();
	ArmourComponent = Pawn ? Pawn->FindComponentByClass<UArmourComponent>() : nullptr;
	
	if (IsValid(ArmourComponent))
	{
		ArmourComponent->OnArmourChanged.AddUniqueDynamic(this, &UArmourSlotWidget::HandleArmourChanged);
	}
	
	RefreshEquippedItem();
}

void UArmourSlotWidget::NativeDestruct()
{
	if (IsValid(ArmourComponent))
	{
		ArmourComponent->OnArmourChanged.RemoveDynamic(this, &UArmourSlotWidget::HandleArmourChanged);
	}
	Super::NativeDestruct();
}

void UArmourSlotWidget::HandleArmourChanged()
{
	RefreshEquippedItem();
}

void UArmourSlotWidget::RefreshEquippedItem()
{
	UArmourItemData* Item = IsValid(ArmourComponent) ? ArmourComponent->GetEquippedArmour(EquipmentType) : nullptr;
	
	SetSlotData(static_cast<int32>(EquipmentType), Item, Item ? 1 : 0);
	
	if (IsValid(ColdResistanceText))
	{
		const int32 DisplayValue = Item ? FMath::RoundToInt(Item->ColdResistance * 100.f) : 0;
		
		ColdResistanceText->SetText(FText::AsNumber(DisplayValue));
		ColdResistanceText->SetVisibility(Item ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}
	
	if (IsValid(DamageResistanceText))
	{
		const int32 DisplayValue = Item ? FMath::RoundToInt(Item->ArmourPool * 100.f) : 0;
		
		DamageResistanceText->SetText(FText::AsNumber(DisplayValue));
		DamageResistanceText->SetVisibility(Item ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}
}
