// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"
#include "ArmourItemData.generated.h"

/**
 * Armour Item Data asset.
 * This stores all the relevant fields for player equippable armour
 */

class UStaticMesh;
class USkeletalMesh;

UENUM(BlueprintType)
enum class EArmourEquipmentSlot : uint8
{
	Head,
	Torso,
	Legs,
	Feet,
	Hands
};

UCLASS(BlueprintType)
class COOPSURVIVAL_API UArmourItemData : public UItemDefinition
{
	GENERATED_BODY()
	
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Armour")
	EArmourEquipmentSlot EquipmentSlot = EArmourEquipmentSlot::Head;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Armour")
	float ArmourPool = 0.f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Armour")
	float ColdResistance = 0.f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Armour|Mesh")
	TObjectPtr<UStaticMesh> StaticMesh = nullptr;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Armour|Mesh")
	TObjectPtr<USkeletalMesh> SkeletalMesh = nullptr;
	
};
