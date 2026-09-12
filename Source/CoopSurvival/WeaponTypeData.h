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

	// Nudges from where the arms rig normally rests, not absolute positions.
	// The rest placement belongs to the arms mesh and lives on the character as
	// ArmsRestLocation — a weapon only says how it shifts the grip from there.
	//
	// Zero therefore means "hold it exactly where the arms already are", so a
	// weapon with these left blank still sits correctly instead of collapsing
	// the rig onto the camera.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FVector HipArmsOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FRotator HipArmsRotationOffset = FRotator::ZeroRotator;

	// Where the arms travel to when aiming. This is the one that lines the
	// sight up with the crosshair — SolveADSAlignment writes it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FVector AimArmsOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FRotator AimArmsRotationOffset = FRotator::ZeroRotator;

	// Socket on this weapon's mesh that AFPPlayerCharacter::SolveADSAlignment
	// drives onto the view axis
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FName SightSocketName = "Socket_EndOfSight";

	// Migrates assets saved under the old absolute-placement names into the
	// offset fields above
	virtual void PostLoad() override;

private:
	// The pre-offset scheme: absolute arm placements, saved under these names in
	// existing weapon assets. The _DEPRECATED suffix makes the serializer load
	// the old tags into them without ever saving them back out. PostLoad turns
	// them into the offset fields above — the aim offset is the aim-minus-hip
	// delta, and the old hip placement is reported for the character's
	// ArmsRestLocation, where it lives now.
	UPROPERTY()
	FVector HipArmsLocation_DEPRECATED = FVector::ZeroVector;

	UPROPERTY()
	FRotator HipArmsRotation_DEPRECATED = FRotator::ZeroRotator;

	UPROPERTY()
	FVector AimArmsLocation_DEPRECATED = FVector::ZeroVector;

	UPROPERTY()
	FRotator AimArmsRotation_DEPRECATED = FRotator::ZeroRotator;
};
