// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CastMontageSet.h"
#include "EquippableItemData.h"
#include "MagicTypes.h"
#include "Sound/SoundBase.h"

#include "WandItemData.generated.h"

class UAttackTypeData;
class UCameraShakeBase;
class UNiagaraSystem;

/**
 * A wand or staff. Equippable, so the meshes, sockets, stance and montage all
 * come from the base and a wand is held and animated like any other item.
 *
 * What it adds is the spells it can cast: a list on the left button, chosen
 * between with the spell radial, and one fixed spell on the right. It is never
 * loaded — the runes that pay for a cast are spent out of the backpack — and it
 * keeps no record of which spell is chosen. That lives on the player, per
 * hotbar slot, so two players holding the same wand are holding the same thing.
 *
 * A staff is this class too. Everything that tells a staff from a wand lives in
 * the spells it lists: hold-to-charge is a property of the bolt, a 360 degree
 * arc is a property of the shield. A staff class would add no field and
 * override no function.
 *
 * Wands carry no damage or cooldown multipliers. A cast lands for the spell's
 * number and nothing else, so two casts of the same spell always land for the
 * same amount and a player who dies to one can say what killed them.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UWandItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	virtual void PostLoad() override;

	// Left button: the chosen offensive spell. The press casts, and the hold
	// and the release matter only for a spell that repeats or charges.
	virtual void UsePrimary(APlayerCharacter* _User) override;
	virtual void HoldPrimary(APlayerCharacter* _User) override;
	virtual void ReleasePrimary(APlayerCharacter* _User) override;

	// Right button: the utility spell, which lasts until the button comes up
	virtual void UseSecondary(APlayerCharacter* _User) override;
	virtual void ReleaseSecondary(APlayerCharacter* _User) override;

	// A wand with no utility spell authored leaves right click to the sights,
	// which is what every other equippable does with it
	virtual bool HasSecondaryUse() const override { return SecondaryAttackType != nullptr; }

	//
	// Spells
	//

	// Every spell the left button can be set to, in the order the radial lays
	// them out. The first is what the button casts until the player chooses
	// another.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Spells")
	TArray<TObjectPtr<UAttackTypeData>> CastableAttacks;

	// The right button's spell. Fixed — there is nothing to choose.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Spells")
	TObjectPtr<UAttackTypeData> SecondaryAttackType;

	// What the left button casts with nothing chosen: the first spell listed.
	// Null for a wand that lists none.
	UFUNCTION(BlueprintPure, Category = "Wand")
	UAttackTypeData* GetDefaultPrimaryAttack() const;

	// Whether _Attack is one of the spells the left button can be set to
	UFUNCTION(BlueprintPure, Category = "Wand")
	bool CanCastPrimary(const UAttackTypeData* _Attack) const;

	//
	// Loot
	//

	// How many runes come with this wand when a loot roll produces it, rolled
	// evenly between the two. The rune is whatever the default spell costs, so
	// a found wand can be fired straight away. Both at zero, none come.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Loot", meta = (ClampMin = "0"))
	int32 LootRunesMin = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Loot", meta = (ClampMin = "0"))
	int32 LootRunesMax = 0;

	virtual void AppendLootExtras(TArray<FLootRollResult>& _OutResults) const override;

#if WITH_EDITORONLY_DATA
	//
	// Pre-Phase 3 fields
	//
	// Where a wand's animation and feedback lived before they moved onto the
	// spells. Hidden, still loaded and saved, and copied onto this wand's
	// spells by PostLoad wherever a spell has none of its own. Delete once every
	// spell asset has been saved with its copy.

	UPROPERTY()
	TObjectPtr<UAttackTypeData> PrimaryAttackType;

	UPROPERTY()
	FCastMontageSet PrimaryCastMontages;

	UPROPERTY()
	FCastMontageSet SecondaryCastMontages;

	UPROPERTY()
	TObjectPtr<USoundBase> CastSound;

	UPROPERTY()
	TObjectPtr<USoundBase> FizzleSound;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> CastEffect;

	UPROPERTY()
	FName ColourParameterName = "SpellColour";

	UPROPERTY()
	TSubclassOf<UCameraShakeBase> CastCameraShake;

	UPROPERTY()
	float FullChargeCastShakeScale = 2.5f;

	UPROPERTY()
	float FullChargeFOVKick = 8.0f;

	UPROPERTY()
	float FOVRecoverSpeed = 10.0f;

	UPROPERTY()
	TObjectPtr<USoundBase> ChargeLoopSound;

	UPROPERTY()
	FName ChargeAlphaParameterName = "ChargeAlpha";

	UPROPERTY()
	TObjectPtr<USoundBase> ChargeReadySound;

	UPROPERTY()
	TObjectPtr<USoundBase> ChargeReadyLoopSound;

	UPROPERTY()
	float ChargeReadyLoopFadeInSeconds = 0.15f;

	UPROPERTY()
	TSubclassOf<UCameraShakeBase> ChargeCameraShake;

	UPROPERTY()
	TSubclassOf<UCameraShakeBase> ChargeReadyCameraShake;

	UPROPERTY()
	float ChargeFOVZoom = 6.0f;
#endif

private:
#if WITH_EDITORONLY_DATA
	// Lists the old primary as the only castable spell, and copies the old
	// montages and feedback onto the spells of a wand whose spells have none
	void MigrateLegacyCastData();
#endif
};
