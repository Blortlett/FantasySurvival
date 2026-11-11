// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AnimalAttack.generated.h"

class UAnimSequenceBase;
class UProjectileAttackData;

UENUM(BlueprintType)
enum class EAnimalAttackKind : uint8
{
	// Damage is applied directly to the target at the strike
	MELEE,

	// A projectile is thrown at the strike and does the damage itself
	RANGED
};

/**
 * One attack an animal can make.
 *
 * An animal carries an ordered list of these on AAnimalCharacter::Attacks. Each
 * decision, the controller takes the first entry that is off its cooldown and
 * has the target inside [MinRange, MaxRange], so list order is priority. A
 * thrower lists its throw ahead of its melee: it throws from range, and closes
 * in to melee while the throw is on cooldown.
 *
 * Every number lives here rather than on the controller, so two species with
 * the same controller fight differently.
 */
USTRUCT(BlueprintType)
struct COOPSURVIVAL_API FAnimalAttack
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
	EAnimalAttackKind Kind = EAnimalAttackKind::MELEE;

	// The closest the target can be for this attack to be started
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float MinRange = 0.0f;

	// The furthest the target can be for this attack to be started
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float MaxRange = 200.0f;

	// Delay between the attack starting and the blow landing or the projectile
	// leaving the hand
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float Windup = 0.5f;

	// Rest after the strike, standing and facing the target. Nothing else
	// starts until it is over, so attacks never overlap. Usually the rest of
	// the animation after the strike.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float Recovery = 2.0f;

	// Time from the strike until this attack can be chosen again. Other
	// attacks are free once Recovery is over, so a long Cooldown on a throw
	// leaves the animal free to close in and melee meanwhile.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float Cooldown = 2.0f;

	// Played on every machine when the attack starts. A montage or a plain
	// sequence. Left empty, the anim instance's own attack animation plays.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack")
	TObjectPtr<UAnimSequenceBase> Animation;

	//
	// Melee
	//

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0.0", EditCondition = "Kind == EAnimalAttackKind::MELEE", EditConditionHides))
	float Damage = 35.0f;

	// How far away the target can be when the blow lands and still be hit.
	// Never shorter than MaxRange, so 0 leaves it equal to MaxRange.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0.0", EditCondition = "Kind == EAnimalAttackKind::MELEE", EditConditionHides))
	float Reach = 0.0f;

	// How far off dead-ahead the target may be at the strike and still be hit,
	// in degrees either side
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0.0", ClampMax = "180.0", EditCondition = "Kind == EAnimalAttackKind::MELEE", EditConditionHides))
	float AngleTolerance = 45.0f;

	// Speed the animal keeps moving at towards its target during the windup.
	// 0 stands it still from the moment the attack starts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Melee", meta = (ClampMin = "0.0", EditCondition = "Kind == EAnimalAttackKind::MELEE", EditConditionHides))
	float LungeSpeed = 0.0f;

	//
	// Ranged
	//

	// The projectile class, damage and splash. Its spawn distance and automatic
	// fire settings are player-only and ignored here.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "Kind == EAnimalAttackKind::RANGED", EditConditionHides))
	TObjectPtr<UProjectileAttackData> Projectile;

	// Mesh socket the projectile leaves from. Falls back to the eyes when the
	// mesh has no such socket.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "Kind == EAnimalAttackKind::RANGED", EditConditionHides))
	FName ReleaseSocket = NAME_None;

	// Thrown in an arc that lands on the target rather than straight at it.
	// Needs a projectile Blueprint with a gravity scale above 0; without one
	// the throw goes straight.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ranged", meta = (EditCondition = "Kind == EAnimalAttackKind::RANGED", EditConditionHides))
	bool bLobbed = false;

	// Furthest the target can be at the strike for a melee blow to land
	float GetStrikeReach() const { return FMath::Max(Reach, MaxRange); }
};
