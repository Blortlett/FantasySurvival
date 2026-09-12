// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ItemDefinition.h"

#include "EquippableItemData.generated.h"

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
 * first person arms. Two reasons they can't be one field: the two skeletons
 * name their hand sockets differently, and the owner sees the arms while
 * everyone else sees the body, so both have to be dressed at the same time.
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

	// Socket on the arms skeleton, which calls it something different from the
	// body's. None falls back to the arms' default weapon socket.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|First Person")
	FName FPAttachSocket = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|First Person")
	FTransform FPAttachOffset = FTransform::Identity;

	//
	// Animation
	//

	// Played on using the item. Two assets rather than one because the arms and
	// the body are separate skeletons — a montage authored for one won't play
	// on the other.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Animation")
	TObjectPtr<UAnimMontage> TPActionMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Animation")
	TObjectPtr<UAnimMontage> FPActionMontage;

	// How the rig stands, walks and runs while carrying this — see
	// UAnimStanceData. Several items share one stance, so this is a pointer to
	// the animations rather than the animations themselves: every axe-shaped
	// tool names the same asset.
	//
	// Left empty, the rig falls back to the anim instance's DefaultStance and
	// the item is carried in whatever pose empty hands produce.
	//
	// Paired per perspective for the same reason the montages are: the arms and
	// the body are separate skeletons. Both are SK_Mannequin today, so one asset
	// can sit in both fields until the arms get animations of their own.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Animation")
	TObjectPtr<UAnimStanceData> TPStance;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equippable|Animation")
	TObjectPtr<UAnimStanceData> FPStance;
};
