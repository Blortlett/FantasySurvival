// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"

#include "EquippableItemData.generated.h"

class APlayerCharacter;
class UAnimMontage;
class UAnimStanceData;
class USkeletalMesh;
class UStaticMesh;

/**
 * An item the player holds rather than uses up. Selecting its hotbar slot puts
 * it in the player's hands, selecting the same slot again puts it away.
 *
 * Being this class is what makes an item equippable — UHotbarComponent decides
 * what a key press does by casting, so nothing else has to be configured.
 *
 * The meshes come in pairs, once for the third person body and once for the
 * first person arms. Both rigs share one skeleton now, so the pair is no longer
 * about sockets: the two are rendered differently — the first person copy is
 * scaled towards the camera and depth-tested on its own range — and the owner
 * sees the arms while everyone else sees the body, so both have to be dressed
 * at the same time. A weapon needing no separate first person model can name the
 * same asset in both halves.
 *
 * The animation is not paired. One skeleton means one montage and one stance,
 * which the arms pick up by copying the body's pose.
 *
 * Within a view, fill in the static mesh or the skeletal one. An axe is a lump
 * of geometry and wants the static slot; a rifle with a reload animation wants
 * the skeletal one. UEquipmentComponent shows whichever is set and clears the
 * other, so leaving both filled would hide one behind the other.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UEquippableItemData : public UItemDefinition
{
	GENERATED_BODY()

public:
	//
	// Third person — the body, seen by everyone except the owner
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Third Person")
	TObjectPtr<UStaticMesh> TPStaticMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Third Person")
	TObjectPtr<USkeletalMesh> TPSkeletalMesh;

	// Socket on the body skeleton to hang the mesh from. Left as None, the
	// equipment component falls back to the character's default weapon socket,
	// which is what most items want.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Third Person")
	FName TPAttachSocket = NAME_None;

	// Applied after the snap to the socket. One socket has to serve every item,
	// so each item trims its own grip from there.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Third Person")
	FTransform TPAttachOffset = FTransform::Identity;

	//
	// First person — the arms, seen by the owner alone
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|First Person")
	TObjectPtr<UStaticMesh> FPStaticMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|First Person")
	TObjectPtr<USkeletalMesh> FPSkeletalMesh;

	// Socket to hang the first person mesh from. None falls back to the arms'
	// default weapon socket. Shares the body's skeleton, so the names available
	// here are the same ones the third person half can use.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|First Person")
	FName FPAttachSocket = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|First Person")
	FTransform FPAttachOffset = FTransform::Identity;

	//
	// Animation
	//

	// Played on using the item. One asset for both perspectives: the arms copy
	// the body's pose, so a montage playing on the body arrives on the arms
	// through the copy rather than being played there a second time.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Animation")
	TObjectPtr<UAnimMontage> ActionMontage;

	// How the rig stands, walks and runs while carrying this — see
	// UAnimStanceData. Several items share one stance, so this is a pointer to
	// the animations rather than the animations themselves: every axe-shaped
	// tool names the same asset.
	//
	// Left empty, the rig falls back to the anim instance's DefaultStance and
	// the item is carried in whatever pose empty hands produce.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Animation")
	TObjectPtr<UAnimStanceData> Stance;

	//
	// Use
	//

	// What a primary click does while this item is held.
	//
	// The item answers rather than the character asking what type it is. That
	// keeps APlayerCharacter::UsePrimary to one line however many kinds of held
	// item exist, so a new one — a wand, a staff — is a subclass overriding this
	// rather than another branch threaded through the combat code.
	//
	// Runs on the machine that clicked. Anything the rest of the session has to
	// agree on still goes through the character's server RPCs, which is where
	// the authority checks already live.
	//
	// A plain equippable does nothing — an item with no use is carried and
	// looked at, not swung.
	virtual void UsePrimary(APlayerCharacter* _User) {}

	// The rest of that press: every frame the button stays down, then once as
	// it comes back up.
	//
	// An item that keeps going while the button is held — a wand firing on
	// automatic, a staff winding up, a shield being held out — works out of
	// these two. An item whose use is over on the frame it starts leaves both
	// alone and behaves as a single click.
	//
	// HoldPrimary runs on the tick, so an item that acts from it does its own
	// rate limiting. It is not told how long the button has been down: the
	// server times a charge itself, because a client that could report its own
	// charge could report a full one instantly.
	virtual void HoldPrimary(APlayerCharacter* _User) {}

	virtual void ReleasePrimary(APlayerCharacter* _User) {}

	// What a secondary click does while this item is held, and its release.
	//
	// Right click reaches here only for an item that claims it. The building
	// ring and the sights want the same button, so
	// APlayerCharacterController::AimStarted asks HasSecondaryUse before
	// handing the press over.
	virtual void UseSecondary(APlayerCharacter* _User) {}

	virtual void ReleaseSecondary(APlayerCharacter* _User) {}

	// Whether right click does anything while this item is held.
	//
	// Asked rather than inferred from the item's type, so the controller keeps
	// no list of which classes have a utility ability.
	virtual bool HasSecondaryUse() const { return false; }

	// Anything held in hand belongs on the hotbar
	virtual bool PrefersHotbar() const override { return true; }

	// The item's own PickupMesh, or else the static mesh the body holds
	virtual UStaticMesh* GetPickupMesh() const override;

	// Migrates assets saved under the per-perspective names into the single
	// fields above
	virtual void PostLoad() override;

private:
	// The per-perspective scheme, saved under these names in existing item
	// assets. The _DEPRECATED suffix makes the serializer load the old tags into
	// them without ever saving them back out. PostLoad keeps the third person
	// half of each pair, since the body is the rig that survives and the first
	// person halves were authored against a rig that no longer animates itself.
	UPROPERTY()
	TObjectPtr<UAnimMontage> TPActionMontage_DEPRECATED;

	UPROPERTY()
	TObjectPtr<UAnimMontage> FPActionMontage_DEPRECATED;

	UPROPERTY()
	TObjectPtr<UAnimStanceData> TPStance_DEPRECATED;

	UPROPERTY()
	TObjectPtr<UAnimStanceData> FPStance_DEPRECATED;
};
