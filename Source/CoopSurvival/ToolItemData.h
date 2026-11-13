// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EquippableItemData.h"
#include "GameplayTagContainer.h"
#include "Sound/SoundBase.h"

#include "ToolItemData.generated.h"

/**
 * A held item that is swung at the world rather than fired — the axe today.
 *
 * Equippable, so the meshes, sockets and montages all come from the base. What
 * this adds is what a swing costs the thing it lands on, and the sounds that
 * sell the hit. Those used to sit on APlayerCharacter, which meant one damage
 * number and one set of sounds no matter what the player was holding.
 *
 * Both of those are keyed by what was struck rather than being one number. A
 * swing resolves the target to a Harvest.* tag and looks it up here twice: once
 * for how fast this tool works that material, once for what it sounds like. An
 * axe is an axe because of what its two maps say, not because of its class.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UToolItemData : public UEquippableItemData
{
	GENERATED_BODY()

public:
	// A click swings this at whatever is in front of the player
	virtual void UsePrimary(APlayerCharacter* _User) override;

	// Holding the button swings again each time the last swing's montage ends.
	// SwingTool refuses while one is playing, so this asks every frame and gets
	// one swing per montage.
	virtual void HoldPrimary(APlayerCharacter* _User) override;

	// Taken off a node's health per landed swing before the gather rate for what
	// was struck is applied, and the size of a corpse's payout per swing when
	// butchering
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
	float Damage = 25.0f;

	// Taken off a living thing — a player, an animal — per landed swing.
	//
	// Separate from Damage because a tool is deliberately a poor weapon: it
	// should fell a tree in a few swings and still lose a fight against magic.
	// Tuning the two together would mean a better axe was also a better sword.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
	float CombatDamage = 15.0f;

	// Taken off a building piece or a deployable per landed swing
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
	float StructureDamage = 1.0f;

	// How far in front of the camera the swing reaches, in centimetres
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
	float Reach = 60.0f;

	// Seconds from the start of a swing until another swing may cut its montage
	// short and start again from the top. Set to the moment the strike itself has
	// played out, so whatever the montage holds after it (the fists' guard) can
	// be interrupted while the hit notify can't be.
	//
	// 0 waits for the whole montage to finish.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool", meta = (ClampMin = "0.0"))
	float RecoveryTime = 0.0f;

	//
	// Gathering
	//

	// Damage multiplier per material struck, keyed by the node's ResourceType.
	// An axe lists Harvest.Wood at 1.0; a pickaxe lists Harvest.Stone at 1.0.
	//
	// This only changes how many swings a node takes. A node pays out against
	// how far through its health pool is, so a pickaxe sees a tree through in
	// seven times the swings and walks away with exactly the same wood — the
	// yield belongs to the tree, not to what was swung at it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Gathering")
	TMap<FGameplayTag, float> GatherRates;

	// Applied to a named material this tool has no entry for. Low rather than
	// zero, so the wrong tool is slow rather than useless.
	//
	// Not applied to a node with no ResourceType set at all — see GetGatherRate.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Gathering",
		meta = (ClampMin = "0.0"))
	float DefaultGatherRate = 0.15f;

	// How fast this tool works the named material. Exact matches only — the tags
	// are leaves, and a tool that listed Harvest and expected it to cover both
	// wood and stone would be saying it works everything at one rate, which is
	// what DefaultGatherRate already says more clearly.
	UFUNCTION(BlueprintPure, Category = "Tool|Gathering")
	float GetGatherRate(FGameplayTag _ResourceType) const;

	// Played on every swing, hit or miss
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Sounds")
	TObjectPtr<USoundBase> SwingSound;

	// Played when a swing lands on something that survives it, for any material
	// the map below does not name
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Sounds")
	TObjectPtr<USoundBase> HitSound;

	// Played instead of HitSound on the swing that empties a node — the tree
	// coming down, the last of a rock breaking up.
	//
	// Still called FellingSound now that rocks deplete too. The name is the one
	// DA_Axe already stores its value under, and renaming the property would
	// orphan that value without a CoreRedirects entry to carry it across.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Sounds")
	TObjectPtr<USoundBase> FellingSound;

	// What this tool sounds like hitting each material, keyed the same way as
	// GatherRates so one tag drives both.
	//
	// On the tool rather than on the node because there are a handful of tools
	// and tens of thousands of nodes, and because the tool is the half that
	// varies interestingly — a stone axe and a steel one hitting the same trunk
	// should not sound alike, and only the tool knows which it is.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Sounds")
	TMap<FGameplayTag, TObjectPtr<USoundBase>> ImpactSounds;

	// The sound for landing on the named material, falling back to HitSound.
	// Left empty, the map costs nothing and every hit sounds as it does today.
	UFUNCTION(BlueprintPure, Category = "Tool|Sounds")
	USoundBase* GetImpactSound(FGameplayTag _ResourceType) const;
};
