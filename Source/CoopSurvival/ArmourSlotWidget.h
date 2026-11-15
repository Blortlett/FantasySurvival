// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ArmourItemData.h"
#include "SlotWidget.h"
#include "ArmourSlotWidget.generated.h"

/**
 * 
 */

enum class EArmourEquipmentSlot : uint8;
class UArmourComponent;
class UTextBlock;
UCLASS()
class COOPSURVIVAL_API UArmourSlotWidget : public USlotWidget
{
	GENERATED_BODY()
	
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, category = "Armour")
	EArmourEquipmentSlot  EquipmentType = EArmourEquipmentSlot::Head;
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ColdResistanceText;
	
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DamageResistanceText;
	
protected:
	virtual bool NativeOnDrop(const FGeometry& _Geometry, const FDragDropEvent& _Event, UDragDropOperation* _Operation) override;
	virtual void NativeOnDragDetected(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent, UDragDropOperation*& _OutOperation) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent) override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	
private:
	UPROPERTY(Transient)
	TObjectPtr<UArmourComponent> ArmourComponent;
	
	UFUNCTION()
	void HandleArmourChanged();
	void RefreshEquippedItem();
};
