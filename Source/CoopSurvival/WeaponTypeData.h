// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "EquippableItemData.h"
#include "Sound/SoundCue.h"

#include "WeaponTypeData.generated.h"

UENUM(BlueprintType)
enum class EFireMode : uint8
{
	BoltAction,
	SemiAutomatic,
	Automatic
};

/**
 * A weapon. Equippable, so it inherits the held mesh and attach socket and
 * only has to add the things that make it a weapon.
 */
UCLASS()
class COOPSURVIVAL_API UWeaponTypeData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	// A click fires this
	virtual void UsePrimary(APlayerCharacter* _User) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString Name;

	// Potentially differen't ammo can change damage
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float BaseDamage;

	// How much force when shooting bullet
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float BasePower;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float MagazineCapacity;

	// How far a shot carries before it stops looking for something to hit, in
	// centimetres. Lives here rather than on the character so a wand and a rifle
	// can disagree — it used to be one number on APlayerCharacter, which gave
	// everything rifle range.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Range = 50000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EFireMode FireMode;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sounds")
	TObjectPtr<USoundCue> FireSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sounds")
	TObjectPtr<USoundCue> ReloadSound;

	// When last bullet is fired and gun becomes empty it makes that click/ping sound of the slide lock
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sounds")
	TObjectPtr<USoundCue> SlideLockSound;

	// When nothings in the chamber and you try to fire
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sounds")
	TObjectPtr<USoundCue> EmptySound;

	//
	// Aim down sights
	//

	// Where the arms go when aiming is authored in the stance's aim pose, not
	// here. A gun whose sight doesn't line up is retuned in that animation —
	// there is no transform on the weapon or the character to nudge.

	// Socket on this weapon's mesh that should land on the view axis when
	// aimed. Nothing drives the rig onto it; the ADS debug overlay reports how
	// far off it currently sits, so the aim pose can be scrubbed until it reads
	// zero rather than judged by eye against the crosshair.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FName SightSocketName = "Socket_EndOfSight";
};
