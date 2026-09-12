// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Sound/SoundAttenuation.h"
#include "VitalsComponent.h"
#include "PlayerCharacterAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "BuildingComponent.h"
#include "InventoryComponent.h"
#include "HotbarComponent.h"
#include "EquipmentComponent.h"
#include "FoliageType.h"
#include "FoliageType_InstancedStaticMesh.h"
#include "InstancedFoliageActor.h"
#include "TreeBase.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h" 
#include "SoundReplicationComponent.h"
#include "Sound/SoundBase.h"


#include "PlayerCharacter.generated.h"

class ACorpse;
class UEquippableItemData;
class UToolItemData;
class UWeaponTypeData;

/**
 * One line of the debug loadout. Count is per item because stack sizes differ —
 * asking for three axes when an axe stacks to one spreads them across three
 * hotbar slots and buries everything else.
 */
USTRUCT(BlueprintType)
struct FDebugItemGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Debug")
	TObjectPtr<UItemDefinition> ItemDef;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Debug")
	int32 Count = 1;
};

UCLASS()
class COOPSURVIVAL_API APlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	APlayerCharacter();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// For setting up proximity voice making sure its replicated
	virtual void PossessedBy(AController* _Controller) override;
	virtual void OnRep_PlayerState() override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UInventoryComponent> InventoryComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UHotbarComponent> HotbarComponent;

	// Does the equipping and eating so this class doesn't have to
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UEquipmentComponent> EquipmentComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	TObjectPtr<UCameraComponent> CameraComponent;

	// Weapon mesh
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> ToolStaticMeshComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<USkeletalMeshComponent> WeaponStaticMeshComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<USceneComponent> BulletSpawnLocation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	FName WeaponSocketName = "HandGrip_R";

	// How far a shot carries before it stops looking for something to hit
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon")
	float WeaponTraceRange = 50000.0f;


	//
	// Sound
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundReplicationComponent> SoundReplicationComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USceneComponent> SoundPlayLocation;

	// The swing, hit and felling sounds moved onto UToolItemData, and the
	// gunshot onto UWeaponTypeData::FireSound — they belong to what's being
	// held rather than to whoever is holding it. What's left here is the
	// character's own noise and the noise the world makes back.

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> JumpSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> LandSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> TempImpactSound;

	//
	// Footsteps
	//

	// Point this at a cue that picks its own variation per play — every footfall
	// on this pawn goes through this one asset.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound|Footsteps")
	TObjectPtr<USoundBase> FootstepSound;

	// Ground covered between one footfall and the next at WalkSpeed
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound|Footsteps")
	float WalkStrideLength = 150.0f;

	// The same distance at SprintSpeed. Strides lengthen with pace, so the gap
	// between footfalls shortens by less than the speed increase alone.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound|Footsteps")
	float SprintStrideLength = 220.0f;

	// Ground speed below which nothing is audible. Covers the residual drift of
	// a stopped character and the slow scrape of walking into a wall.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound|Footsteps")
	float FootstepMinSpeed = 20.0f;

	// Accumulates ground distance and fires a footfall each time a stride's
	// worth has gone by. Runs on every machine for every player — velocity is
	// known locally on proxies too, so nothing about this travels over the wire.
	void UpdateFootsteps(float _DeltaTime);

	// Distance travelled since the last footfall
	float DistanceSinceFootstep = 0.0f;

	//
	// Particle effects
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ParticleFX")
	TObjectPtr<UNiagaraComponent> MuzzleFlash;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ParticleFX")
	TObjectPtr<UNiagaraSystem> HitParticleEffect;

	//
	// Tree cutting
	//

	// Damage and reach live on UToolItemData now, so a better axe can hit
	// harder without the character knowing anything about it

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TreeCutting")
	TObjectPtr<UFoliageType> TreeFoliageType;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "TreeCutting")
	TSubclassOf<ATreeBase> TreeBaseActor;

	// Removes tree for everyone
	// IMPORTANT index may not be the same if removal of foliage is not handled by server
	UFUNCTION(Server, Reliable)
	void ServerReplaceFoliageTree(UInstancedStaticMeshComponent* _FoliageComponent, int32 _FoliageInstanceIndex);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastReplaceFoliageTree(UInstancedStaticMeshComponent* _FoliageComponent, int32 _FoliageInstanceIndex);



	// Building component
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Building")
	TObjectPtr<UBuildingComponent> BuildingComponent;

	//
	// Proximity voice
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Voice")
	TObjectPtr<USceneComponent> VoiceLocation;

	UPROPERTY(EditDefaultsOnly, Category = "Voice")
	TObjectPtr<USoundAttenuation> VoiceAttenuationSettings;



	// Health, hunger and thirst
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Health")
	TObjectPtr<UVitalsComponent> VitalsComponent;

	// Bound to the vitals component. Server side — the one place the player is
	// declared dead, whatever emptied the health pool.
	UFUNCTION()
	void OnDeath(AActor* _Attacker);

	// Whether the body is down. The pawn is never destroyed, so this is the
	// only thing separating a dead player from a live one.
	UPROPERTY(ReplicatedUsing = OnRep_IsDead)
	bool bIsDead = false;

	UFUNCTION()
	void OnRep_IsDead();

	// Freezes or unfreezes the body to match bIsDead. Runs on every machine —
	// the server from OnDeath and Respawn, clients from OnRep_IsDead, since
	// OnRep never runs on the machine that made the change and a listen-server
	// host would otherwise die and carry on walking.
	void ApplyDeadState();

	// Ragdoll, a death sound, whatever the body does. Implemented in Blueprint.
	UFUNCTION(BlueprintImplementableEvent, Category = "Player")
	void OnDeathStateChanged(bool _bDead);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement")
	float WalkSpeed = 300.0f;

	//
	// Sprint
	//

	bool IsSprinting = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sprint")
	float SprintSpeed = 600.0f;

	// Handed to the player on spawn, into the hotbar and the backpack both.
	// AddItem fills empty slots in order, so the list order is the hotbar order
	// — put the axe first and it lands on key 1.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Debug")
	TArray<FDebugItemGrant> TestItemGrants;

	// Fills the hotbar and inventory from TestItemGrants. Server only, since
	// the slots replicate down from there.
	void GiveDebugItems();

	//
	// Interaction
	//

	// How far the player can reach
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Interaction")
	float InteractionRange = 250.0f;

	// Slack on the server's own reach check. The client traced against its copy
	// of the world a round trip ago, so the two machines won't agree exactly on
	// where the player was standing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Interaction")
	float InteractionRangeTolerance = 100.0f;

	// Runs the interaction the client asked for. The target arrives from the
	// client, so the reach is checked again here before anything happens.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_Interact(AActor* _Target);

	// Applies a swing's damage. The client picked the tree, so reach is
	// measured again here, and the tool is read from the server's own hotbar
	// rather than sent — a client can't claim to be swinging something it
	// isn't holding.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_ChopTree(ATreeBase* _Tree);

	// Takes a swing out of a carcass, on the same terms as Server_ChopTree — the
	// client picked the body, the server reads the tool and re-checks the reach.
	// A client that names its own damage number would be naming its own yield.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_HarvestCorpse(ACorpse* _Corpse);

	// Applies a shot's damage, on the same terms as Server_ChopTree
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_ShootActor(AActor* _Target);

	//
	// Weapons and equipment
	//


public:
	void StartSprinting();
	void StopSprinting();


	//
	// Attack options
	//

	// What the primary click does, decided by what's in the player's hands.
	// A tool swings, a weapon fires, empty hands do nothing.
	void UsePrimary();

	void SwingAxe(UToolItemData* _Tool);
	void Shoot(UWeaponTypeData* _Weapon);

	// The trace half of a swing, run from the montage's notify so the damage
	// lands on the frame the axe connects rather than on the click. Reads the
	// tool from the hotbar, since a notify carries nothing with it.
	void PerformToolHit();

	// Plays an item's use animation on whichever rig this machine is looking
	// at, and tells every other machine to animate this pawn's body.
	virtual void PlayActionMontage(UEquippableItemData* _Item);

	// The rig this machine is looking at, and the half of the item's montage
	// pair authored for it. The base pawn only has the body; AFPPlayerCharacter
	// answers with the arms, which are all the owner can see of themselves.
	virtual UAnimInstance* GetLocalActionAnimInstance() const;
	virtual UAnimMontage* GetLocalActionMontage(const UEquippableItemData* _Item) const;

	// Which grip the rigs should be holding, read every frame by
	// UPlayerCharacterAnimInstance
	EEquippedCategory GetEquippedCategory() const;

	// Whatever is in the player's hands, of any kind. Read by the anim
	// instances to find the pose the item is carried in.
	UEquippableItemData* GetEquippedItem() const;

	// The weapon in the player's hands, or null if they're holding anything
	// else. What decides whether there are sights to look down.
	UWeaponTypeData* GetEquippedWeapon() const;

	// Looks for something interactable in front of the camera and asks the
	// server to run it. Call on the owning client — the trace only means
	// anything on the machine driving the camera.
	void TryInteract();

	// Whatever interactable the camera is pointed at within reach, or null.
	// Traces on the calling machine, so like TryInteract it only answers on the
	// one driving the camera — anywhere else it returns null.
	//
	// The prompt on the HUD and the interact key both go through this, so what
	// the player is told they can reach and what the key actually reaches for
	// are the same trace rather than two that can disagree.
	UFUNCTION(BlueprintPure, Category = "Interaction")
	AActor* FindInteractableInView() const;

	// Aim down sights. The base pawn has no ADS of its own — AFPPlayerCharacter
	// is what implements these. Bound to press and release, so they arrive in
	// pairs and it's safe to treat them as a state toggle.
	virtual void StartAiming();
	virtual void StopAiming();

	bool GetIsSprinting() const { return IsSprinting; }

	// ADS state. Overridden by AFPPlayerCharacter, which is where the aim lives.
	virtual bool GetIsAiming() const { return false; }
	virtual float GetAimAlpha() const { return 0.0f; }

	// Look pitch in degrees, positive up. Valid on every machine — see
	// UpdateViewPitch for where each one gets it from.
	UFUNCTION(BlueprintPure, Category = "Camera")
	float GetViewPitch() const { return ViewPitch; }

protected:
	//
	// Look pitch
	//

	// Resolves ViewPitch from whichever source this machine has, and mirrors it
	// onto the camera so view-direction code reads the same everywhere.
	void UpdateViewPitch(float _DeltaTime);

	// RemoteViewPitch arrives at the net update rate rather than per frame, so
	// proxies interpolate towards it instead of stepping.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera")
	float ViewPitchInterpSpeed = 15.0f;

	float ViewPitch = 0.0f;

	virtual void Landed(const FHitResult& Hit) override;

	UPROPERTY()
	TObjectPtr<UPlayerCharacterAnimInstance> PlayerAnimInstance;

	UFUNCTION(Server, Reliable)
	void ServerPlayMontage(UAnimMontage* _Montage);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlayMontage(UAnimMontage* _Montage);

public:

	//
	// Getters
	//
	UCameraComponent* GetCamera();
	USceneComponent* GetVoiceLocationComponent();
	USoundAttenuation* GetVoiceAttenuationSettings();
	UVitalsComponent* GetVitalsComponent();

	UBuildingComponent* GetBuildingComponent();
	USoundReplicationComponent* GetSoundComponent();

	FVector GetSoundLocation();

	UInventoryComponent* GetInventoryComponent();
	UHotbarComponent* GetHotbarComponent();

	// Gives the player items and tells them so — a pickup notification goes up on
	// their screen naming the item, what arrived and what they now hold.
	//
	// This is the acquisition path: harvesting, and picking things up off the
	// ground once drops exist. Anything that should arrive quietly — a starting
	// kit, a machine's output, an item the player dragged out of a chest
	// themselves — calls AddItem on the component instead and is never announced.
	//
	// Server only. Returns how many could not be fitted, so the caller can drop
	// or log the overflow the way it always could.
	int32 GrantItem(UItemDefinition* _ItemDef, int32 _Quantity);

	void TriggerJump();

	UFUNCTION(BlueprintPure, Category = "Player")
	bool IsDead() const { return bIsDead; }

	// Server only. Puts the player back on their feet at a player start with
	// full health and full vitals, still carrying everything they had.
	//
	// The pawn is moved rather than replaced. Destroying and respawning it
	// would take the inventory and the hotbar with it, which in a co-op game
	// means dying on the way home loses the party the key — and the fresh pawn
	// would arrive with a different inventory component, so anything bound to
	// the old one silently stops listening.
	void Respawn();

	// Asked for by the RESPAWN button, through the owning controller. Ignored
	// unless the player is actually dead, so a held button is harmless.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_RequestRespawn();
};
