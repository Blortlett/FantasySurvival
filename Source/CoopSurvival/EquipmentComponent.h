// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sound/SoundBase.h"

#include "EquipmentComponent.generated.h"

class UEquippableItemData;
class UHotbarComponent;
class UItemDefinition;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * One perspective's worth of held-item meshes.
 *
 * A pair rather than a single component because an item is either a lump of
 * geometry or a rigged asset, and the two need different component types.
 * Whichever one the item didn't fill in gets cleared, so the axe can't be left
 * hanging off the hand next to the rifle.
 */
USTRUCT()
struct FEquipmentView
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> StaticMesh;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> SkeletalMesh;

	// Where items hang when they don't name a socket of their own. Differs per
	// view — the arms and the body call their hand sockets different things.
	UPROPERTY()
	FName DefaultSocket = NAME_None;

	// Selects which half of the item's mesh fields this view reads
	UPROPERTY()
	bool IsFirstPerson = false;
};

/**
 * Turns hotbar activity into things that happen to the player: shows the held
 * item's meshes, and applies a consumable's effect when one is used.
 *
 * The owning character registers a view per perspective it has — the base pawn
 * registers the third person body alone, the first person pawn adds the arms.
 * Every registered view is dressed from the same active item, which is what
 * lets the owner see an axe in their arms while everyone else sees the same axe
 * on their body.
 *
 * Showing the mesh is cosmetic and runs on every machine, driven by the
 * hotbar's replicated active slot rather than by anything this component sends.
 *
 * This lives in its own component so the character class stays about movement.
 * The character only has to create it and hand it the pieces it drives.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UEquipmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEquipmentComponent();

	// Called by the owning character once its components exist. Binds to the
	// hotbar. Safe to call more than once.
	void Initialise(UHotbarComponent* _Hotbar);

	// Hands this component a perspective to dress. Pass whichever of the two
	// mesh components that perspective has — a view can carry both, and items
	// pick per view. Registering a perspective twice replaces the earlier entry
	// rather than dressing it twice.
	void RegisterView(UStaticMeshComponent* _StaticMesh, USkeletalMeshComponent* _SkeletalMesh,
		FName _DefaultSocket, bool _IsFirstPerson);

	// The item in the player's hands, or null for empty hands. What decides
	// whether a click swings or shoots — see APlayerCharacter::UsePrimary.
	UEquippableItemData* GetActiveEquippable() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Bound to UHotbarComponent::OnActiveSlotChanged. Runs on every machine, so
	// remote players see the right item in your hands too.
	UFUNCTION()
	void HandleActiveSlotChanged(int32 NewSlotIndex, int32 OldSlotIndex);

	// Bound to the hotbar's inherited OnSlotChanged. Covers a joining client
	// receiving the active slot index before the slot contents it points at,
	// which OnActiveSlotChanged alone would never follow up on.
	UFUNCTION()
	void HandleHotbarSlotChanged(int32 SlotIndex);

	// Bound to UHotbarComponent::OnItemUsed. Server only, since that's the only
	// place the delegate is broadcast.
	UFUNCTION()
	void HandleItemUsed(UItemDefinition* ItemDef, int32 SlotIndex);

	// Plays the eat/drink sound everywhere. USoundReplicationComponent skips
	// the locally controlled pawn, which is wrong here — consuming is triggered
	// on the server, so the player doing it has nothing playing locally yet.
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayConsumeSound(USoundBase* _Sound);

private:
	UPROPERTY()
	TObjectPtr<UHotbarComponent> Hotbar;

	UPROPERTY()
	TArray<FEquipmentView> Views;

	// Shows the active item across every registered view, or empties every
	// hand if nothing is held
	void RefreshHeldMeshes();

	// Dresses one view from one item. A null item empties it.
	void ApplyItemToView(const FEquipmentView& _View, UEquippableItemData* _Equippable) const;

	void BindToHotbar();
	void UnbindFromHotbar();
};
