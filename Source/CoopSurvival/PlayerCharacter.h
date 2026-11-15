// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CastMontageSet.h"
#include "MagicTypes.h"
#include "Chaos/ChaosEngineInterface.h"
#include "GameFramework/Character.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Sound/SoundAttenuation.h"
#include "GameplayTagContainer.h"
#include "VitalsComponent.h"
#include "PlayerCharacterAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "PlacementComponent.h"
#include "InventoryComponent.h"
#include "HotbarComponent.h"
#include "EquipmentComponent.h"
#include "FoliageType.h"
#include "FoliageType_InstancedStaticMesh.h"
#include "InstancedFoliageActor.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h" 
#include "SoundReplicationComponent.h"
#include "Sound/SoundBase.h"
#include "ArmourComponent.h"
#include "WeatherTypes.h"

#include "PlayerCharacter.generated.h"

class ACorpse;
class AResourceNode;
class UHarvestableComponent;
class UInstancedStaticMeshComponent;
class UCraftingComponent;
class ALootBag;
class AItemPickup;
class AInteractableContainer;
class UInventoryComponent;
class UItemDefinition;
class APlayerCameraManager;
class UAttackTypeData;
class UAudioComponent;
class UCameraShakeBase;
class UEquippableItemData;
class URuneItemData;
class UToolItemData;
class UWandItemData;
class UWeaponTypeData;

// Fired when the spell chosen for any hotbar slot changes, on the server and on
// every client that receives the replicated change
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSpellSelectionChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnChargingChanged);

/**
 * The spell chosen for the casting weapon in one hotbar slot.
 *
 * Kept per slot rather than per weapon asset, so two of the same staff on the
 * hotbar remember a spell each. Any change to the slot forgets it: moving the
 * weapon, dropping it, or anything else that touches what the slot holds.
 */
USTRUCT()
struct FHotbarSpellChoice
{
	GENERATED_BODY()

	UPROPERTY()
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY()
	TObjectPtr<UAttackTypeData> Attack;
};

/**
 * The running state of one of a casting weapon's two abilities, on one machine.
 *
 * Kept twice over — once for the client, whose copy gates the local feedback so
 * a spell that will be refused never plays its montage, and once for the
 * server, whose copy is the one that decides. They are separate rather than
 * shared because a listen server host runs both halves on the same object, and
 * a single copy would have the client half setting the cooldown that the server
 * half then tests.
 */
struct FCastSlotState
{
	// World seconds the last cast through this ability went out. Started far
	// enough in the past that the first cast is never on cooldown.
	float LastCastTime = -1000.0f;

	// World seconds the cast currently standing on this button started.
	// Meaningful only while bSustaining.
	float SustainStartTime = 0.0f;

	// Whether a cast is standing on this button: a wind-up running, or a
	// delivery that goes off on the press and then lasts until the release. A
	// charged delivery spends nothing on the press, so for one of those this is
	// the whole record that a press happened at all.
	bool bSustaining = false;

	// Whether the runes are still unspent because the delivery is waiting for
	// its Spell Cast notify — see UAttackTypeData::bCastOnAnimNotify. Cleared by
	// the cast going out, so a second notify in one montage casts once.
	//
	// A press supersedes one of these rather than being refused by it. A notify
	// that never arrives costs its own cast and nothing more, where refusing the
	// press would strand the button on a single missed one.
	bool bAwaitingCastNotify = false;

	// Which step of the weapon's chain the next cast plays, and when the last
	// one went out — see FCastMontageSet::Cycle.
	//
	// Meaningful in the local copy alone. The montage a swing picks travels to
	// every other machine by reference through MulticastPlayMontage, so no
	// machine but the caster's has to know where the chain had got to, and there
	// is no index to replicate and none to disagree about.
	//
	// Timed separately from LastCastTime because that one is stamped before the
	// feedback runs, so by the time a swing is chosen it already reads as now.
	int32 CycleIndex = 0;

	float CycleLastSwingTime = -1000.0f;

	// Whether this ability's button is down, as the machine holding it knows.
	//
	// A chain's recovery waits on this. The swing blending out says only that
	// the clip is over, not that the player has finished — and it fires before
	// the cooldown has run, so without this the way out of a swing plays in the
	// gap between every pair of them.
	bool bButtonDown = false;
};

/**
 * Which part of a held cast's animation is playing — see FCastMontageSet.
 *
 * Tracked rather than read back off the anim instance because what has to be
 * known is which of the three montages the one playing is, and Montage_IsPlaying
 * would have to be asked about each of them in turn to find out.
 */
UENUM(BlueprintType)
enum class ECastPhase : uint8
{
	// No held cast is animating. A one-shot montage at the cast moment leaves
	// the phase here, since there is nothing after it to sequence.
	None,

	// The wind-up, playing once. Blending out of it is what starts the loop.
	Start,

	// The loop, running until the cast ends
	Hold,

	// The release, playing itself out. Nothing follows it — the rig lands back
	// on the stance's hold pose as it blends out.
	End,

	// One swing of a chain. Blending out of it uninterrupted is what plays the
	// recovery; a cast arriving first interrupts it into the next swing.
	Swing,

	// The way out of a chain, playing itself out. Ends the chain as it blends
	// out, and is interrupted back into a swing by a cast arriving during it.
	Recover
};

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

/**
 * First person player pawn: one animated body, shown two ways.
 *
 * The inherited body mesh (GetMesh()) is the only rig that animates. It is what
 * every other player sees, and it is hidden from its owner. ArmsMesh hangs off
 * it, copies its pose and warps that copy for first person framing, so the owner
 * is looking at the same animation from the inside — one skeleton, one animation
 * set, one stance and one montage per item.
 *
 * The two are separate components because they are rendered differently rather
 * than animated differently: the arms are scaled towards the camera and
 * depth-tested on their own range so they cannot punch through a wall, while the
 * body stays in world space where everyone else can see it.
 *
 * The camera hangs off the arms rig's own head, so wherever the warp rig puts
 * that head is where the view goes and the arms frame themselves. Its rotation
 * still comes from the control rotation, so only the position is inherited from
 * the animation.
 *
 * Inventory, hotbar, equipment, building, vitals and proximity voice all hang
 * off this one class, so there is a single pawn for every Cast<APlayerCharacter>
 * in the controller, enemy spawner, quest component and player state to find.
 */
UCLASS()
class COOPSURVIVAL_API APlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties.
	//
	// Takes the initializer because ACharacter builds its movement component in
	// its own constructor, and swapping in a subclass of it means saying which
	// class that named default subobject is before the base constructor runs.
	APlayerCharacter(const FObjectInitializer& ObjectInitializer);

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

	// Runs on every machine whenever the controller changes, including when
	// it replicates to a client. Re-gates the first person arms.
	virtual void NotifyControllerChanged() override;
	
	//
	// Harvesting, shared by tools and harvesting spells
	//

	// Swaps a painted foliage instance for the resource node it stands for and
	// returns the node. Null for scenery that is not named in the harvest
	// settings, and for an instance further than _Reach from this player. A
	// negative _Reach skips that check. Server only.
	AResourceNode* StandUpFoliageNode(UInstancedStaticMeshComponent* _FoliageComponent, int32 _FoliageInstanceIndex,
		float _Reach);

	// Works _Target for what it is made of: applies the sweet spot, damages it
	// through _Harvestable so this player is paid, and throws the material's
	// chips. _Damage already has the caller's gather rate in it. Server only.
	//
	// _bSwingerSpawnedEffect says whether this player's machine already threw
	// the chips for the hit itself.
	void HarvestNode(AActor* _Target, UHarvestableComponent* _Harvestable, float _Damage,
		const FVector& _ImpactPoint, bool _bSwingerSpawnedEffect);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UInventoryComponent> InventoryComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UHotbarComponent> HotbarComponent;

	// Does the equipping and eating so this class doesn't have to
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UEquipmentComponent> EquipmentComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crafting")
	TObjectPtr<UCraftingComponent> CraftingComponent;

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

	// Range moved onto UWeaponTypeData, so each weapon carries its own

	//
	// First person rig
	//
	
	//Armour components
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UArmourComponent> ArmourComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "First Person")
	TObjectPtr<USkeletalMeshComponent> ArmsMesh;

	// The gun the owner sees. Separate from WeaponStaticMeshComponent, which
	// stays on the third person body for everyone else to look at.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "First Person")
	TObjectPtr<USkeletalMeshComponent> FPWeaponMesh;

	// The axe and anything else the owner holds that isn't rigged. Pairs with
	// FPWeaponMesh the way the body's tool and weapon components pair up —
	// UEquipmentComponent fills whichever one the held item calls for.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "First Person")
	TObjectPtr<UStaticMeshComponent> FPToolMesh;

	// Socket the first person weapon rides on. The arms share the body's
	// skeleton, so this can name the same socket the body uses.
	UPROPERTY(EditDefaultsOnly, Category = "First Person")
	FName FPWeaponSocketName = "WeaponSocket";


	//
	// Sound
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundReplicationComponent> SoundReplicationComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USceneComponent> SoundPlayLocation;

	// Carries a wand's charge loop. Started and stopped by
	// UpdateChargeFeedback, never auto-activated.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<UAudioComponent> ChargeAudio;

	// Carries a wand's full-charge loop, layered over ChargeAudio from the
	// moment the charge is full. Started and stopped the same way.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<UAudioComponent> ChargeReadyAudio;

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

	// Overrides the whole surface lookup for this pawn, on every surface. Left
	// empty in the normal case, where what's underfoot picks the cue; set it to
	// give one character a fixed sound regardless of where it walks.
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

	// Works out what the foot came down on and plays the matching cue. Played
	// straight to this machine's audio device — every machine runs footsteps for
	// every pawn, so replicating it would stack duplicates.
	void PlayFootstep(const FVector& _FeetLocation);

	// Traces down for the ground and reports its physical surface.
	// SurfaceType_Default covers both untagged geometry and finding no ground.
	EPhysicalSurface FindSurfaceUnderFoot(const FVector& _FeetLocation) const;

	// How far the point sits below a water surface, or a negative depth when it
	// is above one or there is no water here.
	float GetWaterImmersionDepth(const FVector& _Location) const;

	// Whether the local listener is close enough for a footfall here to be worth
	// resolving at all. False on a dedicated server, which has no listener.
	bool IsWithinEarshot(const FVector& _Location) const;

	// Distance travelled since the last footfall
	float DistanceSinceFootstep = 0.0f;

	//
	// Particle effects
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ParticleFX")
	TObjectPtr<UNiagaraComponent> MuzzleFlash;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ParticleFX")
	TObjectPtr<UNiagaraSystem> HitParticleEffect;

	// Damage, reach and gather rates live on UToolItemData, and which node a
	// painted instance stands up as lives in UHarvestSettings. The pawn swings
	// and reports what it hit; nothing about trees or rock is known here.

	// What empty hands swing: the fists. A tool like any other, so a punch takes
	// the same trace, server check and gather math as an axe, with its own reach,
	// rates and montage. Only used when the active hotbar slot is empty. Holding
	// food or a building plan is not empty hands. See Docs/UnarmedPunchPlan.md.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
	TObjectPtr<UToolItemData> UnarmedTool;


	// Puts building pieces and deployables into the world
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Building")
	TObjectPtr<UPlacementComponent> PlacementComponent;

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

	// What the player leaves on the ground when they die. Assign BP_LootBag.
	// Left unset, nothing is dropped and the player keeps everything through
	// the respawn, which is the old behaviour.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death")
	TSubclassOf<ALootBag> LootBagClass;

	// Server side, called once from OnDeath. Spawns a bag at the body's feet
	// and empties the backpack and the hotbar into it, each into its own half.
	//
	// A player who died empty-handed leaves nothing — checked before the bag is
	// spawned rather than after, so there is never an empty one to walk up to.
	void DropLootBag();

	// Server only. Spawns an empty bag at the player's feet with the given slot
	// counts, or null if there is no LootBagClass to spawn.
	ALootBag* SpawnLootBag(int32 _BackpackSlots, int32 _HotbarSlots);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement")
	float WalkSpeed = 300.0f;

	//
	// Sprint
	//
	// Both speeds are authored here and handed to the movement component in
	// BeginPlay, which is the thing GetMaxSpeed reads on every machine. Nothing
	// stores "the current speed" — sprint is a flag on the move, and the speed
	// follows from it wherever that move is simulated.

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sprint")
	float SprintSpeed = 600.0f;

	//
	// Crouch
	//
	// Rides the engine's own crouch: bWantsToCrouch travels in the saved move
	// like the sprint flag does, and bIsCrouched replicates to simulated proxies.
	// The capsule height is the movement component's CrouchedHalfHeight.

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crouch")
	float CrouchSpeed = 150.0f;

	//
	// Charging
	//
	// A wind-up slows the caster, as a flag on the move like sprint. The owning
	// client raises it from its own cast state, so the slow starts on the frame
	// the button goes down with no correction. The server holds the client to
	// it: a wind-up it is timing, arriving in moves that do not carry the flag
	// for longer than ChargeMovementGraceSeconds, is cancelled.

	// Fraction of the ground speed kept while winding up, handed to the
	// movement component in BeginPlay
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charging")
	float ChargingSpeedMultiplier = 0.5f;

	// How long the server lets a wind-up run in moves without the charge flag
	// before cancelling it. Covers the press reaching the server ahead of the
	// first move that carries the flag.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Charging")
	float ChargeMovementGraceSeconds = 0.3f;

	// Seconds the server has seen this pawn winding up in moves without the flag
	float UnflaggedChargeSeconds = 0.0f;

	// Raises the charge flag on the owning client, and on the server checks a
	// remote client's moves against the wind-up it is timing
	void UpdateChargeMovement(float _DeltaTime);

	//
	// Aim down sights
	//
	// Two halves. The weapon is brought to the eye by the stance's aim pose,
	// blended on AimAlpha inside the anim graph, and the view closes in by
	// lerping the two fields of view below. Nothing here moves a component by
	// hand — where the gun ends up is authored in the animation, so a weapon
	// that sits wrong is retuned in its pose rather than in a transform on the
	// character.
	//

	// Replicated so remote players can see you shoulder the weapon. The local
	// player never waits on it — StartAiming sets it before the RPC goes out.
	UPROPERTY(ReplicatedUsing = OnRep_IsAiming, BlueprintReadOnly, Category = "Aim")
	bool IsAiming = false;

	UFUNCTION()
	void OnRep_IsAiming();

	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool _NewAiming);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	float HipFOV = 90.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	float AimFOV = 60.0f;

	// The same pair for the first person primitives, which render on their own
	// field of view. These have to move with the world's or the gun stays wide
	// while the scene closes in around it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	float HipFirstPersonFOV = 70.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	float AimFirstPersonFOV = 47.0f;

	// How fast the transition runs. Higher is snappier, ~12 is a normal feel.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	float AimInterpSpeed = 12.0f;

	// Smoothed aim state, driven in Tick
	float AimAlpha = 0.0f;

	void UpdateAim(float _DeltaTime);

	// On-screen ADS readout during PIE. EditAnywhere so it can be flipped on a
	// placed instance mid-game, and default off so it can't end up on screen
	// during a demo.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim|Debug")
	bool ShowADSDebug = false;

	void DrawADSDebug() const;

	// One-shot startup checks for the two rig mistakes that fail silently: a
	// HipFOV that doesn't match the camera's authored FOV, and an
	// FPWeaponSocketName the arms skeleton doesn't actually have.
	void ValidateFPRig(float _AuthoredCameraFOV) const;

	// Whether either list below is handed out at all. Off, so a pawn that ships
	// with a demo loadout still authored on it spawns empty until someone asks
	// for it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Debug")
	bool bGiveDebugItems = false;

	// Handed to the player on spawn, into the hotbar only. AddItem fills empty
	// slots in order, so the list order is the hotbar order — put the axe first
	// and it lands on key 1.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Debug")
	TArray<FDebugItemGrant> HotbarTestItemGrants;

	// Handed to the player on spawn, into the backpack only. The two lists are
	// filled independently, so an item wanted in both places is listed in both.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Debug")
	TArray<FDebugItemGrant> InventoryTestItemGrants;

	// Fills the hotbar from HotbarTestItemGrants and the backpack from
	// InventoryTestItemGrants, and does nothing at all unless bGiveDebugItems is
	// set. Server only, since the slots replicate down from there.
	void GiveDebugItems();

public:
	// Server only. Empties the hotbar and backpack, then fills them from the two
	// debug lists. Ignores bGiveDebugItems, which governs the spawn grant only.
	// Dev mode's Numpad 1 lands here once the server has allowed it.
	void ReplaceWithDebugLoadout();

protected:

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

	// Applies a landed swing, whatever it landed on.
	//
	// One entry point for every target a tool can meet, because the checks in
	// front of the damage are the same for all of them: the tool comes from the
	// server's own hotbar rather than off the wire, so a client cannot name its
	// own damage number, and the reach is measured again here because the trace
	// that chose the target ran on the client.
	//
	// What differs is only which component the target carries, and that is read
	// from the target rather than decided by the caller — a node is harvested,
	// anything else with a health pool is damaged. Three RPCs that each
	// re-derived the same preamble collapsed into this one.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_ToolHit(AActor* _Target, FVector_NetQuantize _ImpactPoint);

	// A swing that landed on a painted foliage instance, which has no actor to
	// hit yet. The server stands the node up in its place and puts this swing
	// into it, so the first blow costs the same as every one after it.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_ToolHitFoliage(UInstancedStaticMeshComponent* _FoliageComponent, int32 _FoliageInstanceIndex, FVector_NetQuantize _ImpactPoint);

	// Applies a shot's damage, on the same terms as Server_ToolHit
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_ShootActor(AActor* _Target);

	// Shared by both of the above: the reach check and the damage, once the
	// target is an actor the server is holding.
	//
	// _bSwingerSpawnedEffect says whether the swinging client already threw the
	// chips for this hit itself. It couldn't for the first swing at a painted
	// node, whose material it didn't know yet.
	void ApplyToolHitToActor(AActor* _Target, UToolItemData* _Tool, const FVector& _ImpactPoint,
		bool _bSwingerSpawnedEffect = true);

	// Throws the chips for a landed harvest hit on every machine but the one
	// that already did. Unreliable — a lost one costs a puff of chips. The
	// normal isn't sent; remote machines aim the burst back at the swinger.
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_ToolImpactEffect(FVector_NetQuantize _ImpactPoint, FGameplayTag _ResourceType, bool _bSwingerSpawnedEffect);

	// Spawns the material's chip effect from UHarvestSettings::ImpactEffects,
	// or nothing for a material with no entry. Cosmetic and local.
	void SpawnToolImpactEffect(FGameplayTag _ResourceType, const FVector& _Location, const FVector& _Normal);

	// What a swing landed on, as a Harvest.* tag. A node names its own material;
	// anything else is sorted into flesh or ground by whether it can be hurt.
	//
	// The one key both halves of a tool's tuning are looked up by — how fast it
	// works the material, and what it sounds like doing so.
	static FGameplayTag ResolveImpactTag(const AActor* _Target);

	// Plays the tool's sound for the material struck, falling back to its
	// single hit sound when the map names nothing for it.
	void PlayToolImpactSound(const UToolItemData* _Tool, FGameplayTag _ResourceType);

	//
	// Magic
	//

	// The left-button spell chosen for each hotbar slot that has one chosen. A
	// slot with no entry casts its weapon's first listed spell.
	//
	// Lives on the pawn rather than the player state because Respawn moves the
	// pawn rather than replacing it, and this keeps the state next to the
	// aiming and death state it is read alongside.
	//
	// Replicated to everyone rather than to the owner alone: every machine
	// animates every player's casts, and which montages a cast plays is the
	// spell's to say.
	//
	// The server casts from its own copy of this, never from a spell named in a
	// client's message. A client that could name its own spell could name one
	// its weapon does not have.
	UPROPERTY(ReplicatedUsing = OnRep_HotbarSpellChoices)
	TArray<FHotbarSpellChoice> HotbarSpellChoices;

	UFUNCTION()
	void OnRep_HotbarSpellChoices();

	// Server only. Forgets the choice for a hotbar slot whose contents changed,
	// or every choice for INDEX_NONE.
	UFUNCTION()
	void HandleHotbarSlotChanged(int32 _SlotIndex);

	// Writes _Attack as the choice for _SlotIndex, replacing any already there
	void SetHotbarSpellChoice(int32 _SlotIndex, UAttackTypeData* _Attack);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SelectPrimaryAttack(UAttackTypeData* _Attack);

	// Whether a cast is standing on a button, and which button it is: a staff
	// winding up, or a shield being held out.
	//
	// Replicated to everyone rather than to the owner alone. This is the tell
	// for a staff about to throw a charged bolt, and at 64 players a charged
	// bolt with no tell is a death nobody can explain. It is also what carries
	// the held cast animation to every machine, which is why a shield raises it
	// as well as a wind-up — see BeginCastAnim.
	//
	// Set locally on the casting machine as well as by the server, the way
	// IsAiming is, so the caster's own wind-up starts on the frame they pressed
	// rather than a round trip later.
	UPROPERTY(ReplicatedUsing = OnRep_CastSustained, BlueprintReadOnly, Category = "Magic")
	bool bCastSustained = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Magic")
	ECastSlot SustainSlot = ECastSlot::Primary;

	UFUNCTION()
	void OnRep_CastSustained();

	// When the cast now standing started, in world seconds on this machine.
	//
	// Not replicated. The owner stamps it on the press and everyone else stamps
	// it when bCastSustained arrives, which is the same moment give or take the
	// trip — and a wind-up effect a fraction of a second out of step is not
	// something a player can see. What the charge is worth is measured on the
	// server and never from this.
	float SustainSinceTime = 0.0f;

	// Raises or drops the standing cast state, starts or ends the animation for
	// it, and tells anything listening
	void SetCastSustained(bool _Sustained, ECastSlot _Slot);

	//
	// The held cast animation
	//

	ECastPhase CastPhase = ECastPhase::None;

	// World time the current swing's montage started, on the swinging machine.
	// SwingTool measures UToolItemData::RecoveryTime from here.
	double LastSwingStartTime = -1.0;

	ECastSlot CastAnimSlot = ECastSlot::Primary;

	// The montages the cast now animating started with, copied off the weapon
	// rather than looked up again each time.
	//
	// Putting a weapon away mid-cast is one of the things that ends a cast, and
	// by the time that is noticed the weapon holding the montages is no longer
	// in the player's hands. Without a copy there would be no release to play
	// and no loop to stop, and the loop would run until something else took the
	// slot.
	FCastMontageSet ActiveCastMontages;

	// Starts the animation for a cast standing on _Slot: the weapon's wind-up,
	// or its loop where there is no wind-up authored.
	//
	// A weapon with no held phases for that button keeps the single montage it
	// has always played, which goes off at the moment the cast does rather than
	// here.
	void BeginCastAnim(ECastSlot _Slot);

	// Starts the loop, and leaves the phase where it is when there is no loop
	// authored — a wind-up on its own plays itself out and waits there for the
	// release.
	void PlayCastHold();

	// The montage for a cast going out on _Slot, and the whole of what the three
	// animation shapes choose between.
	//
	// An ability animated in phases is already running its own animation by the
	// time the cast happens, so this leaves it alone. A chain plays its next
	// swing. Anything else plays the item's single montage, which is where it
	// has always been played.
	//
	// Also what stamps CastAnimSlot, so a delivery deferring its cast to a
	// notify has a button for the notify to find.
	void PlayCastMontage(UWandItemData* _Wand, UAttackTypeData* _Attack, ECastSlot _Slot);

	// Plays the recovery for the swing that just finished, or ends the chain
	// where none is authored
	void PlayCastRecover();

	// How fast to play a swing so it fills the spell's cooldown, clamped to the
	// set's bounds. One where the set asks for no scaling, where the clip is
	// empty, or where the spell has no cooldown to fill.
	float GetCyclePlayRate(const UAttackTypeData* _Attack, const UAnimMontage* _Swing, float _StartTime) const;

	// Which step of ActiveCastMontages.Cycle is playing, so the swing blending
	// out can find its own recovery. INDEX_NONE while no chain is running.
	int32 ActiveCycleStep = INDEX_NONE;

	// Ends it, wherever it had got to. The release plays on every ending,
	// including one that cast nothing, so the rig always has a way back to the
	// carry pose.
	void EndCastAnim();

	// Bound to each phase blending out: the wind-up's is what starts the loop,
	// and the release's is what puts the phase back to none.
	//
	// A phase interrupted was interrupted by the next one, which has already
	// set the phase it wants, so those are left alone.
	void OnCastMontageBlendOut(UAnimMontage* _Montage, bool _bInterrupted);

	// The montages for the spell on one button of the weapon in hand, or an
	// empty set when what is held casts nothing
	const FCastMontageSet& GetCastMontages(ECastSlot _Slot) const;

	// The button going down and coming back up, as the server hears them.
	//
	// They carry a slot and nothing else. The spell and the weapon are both
	// read from the server's own copy of this pawn, the same way
	// Server_ToolHit reads the axe from the server's own hotbar, and the slot
	// only says which of the weapon's two buttons was pressed — see ECastSlot.
	//
	// What a press means is decided here rather than on the client: an instant
	// delivery casts, a charged one starts a wind-up the server times itself,
	// and the release fires that wind-up and lowers anything still standing.
	//
	// Every check the client already made is made again. A client that lies can
	// fake the montage and the sound on its own screen and gets nothing else —
	// no projectile is spawned and no runes are spent.
	//
	// Automatic fire sends one Server_BeginCast per bolt rather than one per
	// frame: the client's own cooldown refuses the frames in between.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_BeginCast(ECastSlot _Slot);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_EndCast(ECastSlot _Slot);

	// The wind-up reaching the frame the spell leaves the hands, for a delivery
	// that waits for it — see UAttackTypeData::bCastOnAnimNotify.
	//
	// Carries a slot and nothing else, like the two above, and is refused
	// unless that slot is standing a cast that is still waiting. A client that
	// never sends it gets no spell, which costs it its own cast and nothing
	// else.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SpellCast(ECastSlot _Slot);

	// Spends the runes and runs the delivery, on the server. Returns whether
	// the cast went out, refusing an unaffordable cost or a cooldown that has
	// not run.
	//
	// _bRateAlreadySettled is for a cast whose rate was judged at the press
	// rather than here — a delivery deferred to its notify, which is paid off
	// later than it was allowed. It skips the cooldown and leaves the stamp
	// where the press put it.
	bool ServerCast(ECastSlot _Slot, UAttackTypeData* _AttackType, float _ChargeSeconds, bool _bRateAlreadySettled = false);

	// Drops everything a cast left standing: wind-ups in progress, shields still
	// up, and the animation for either.
	//
	// Runs on every machine, and splits by what each half is for. The local
	// state and the animation are cleared everywhere, since every machine is
	// showing the cast; the deliveries are released and the runes' side of it
	// settled on the server alone.
	//
	// Called on death and on the hotbar's active slot changing, so neither a
	// corpse nor a player who swapped to an axe is left holding a spell.
	void CancelCasts();

	// Bound to the hotbar's active slot changing, which broadcasts on every
	// machine
	UFUNCTION()
	void HandleActiveSlotChanged(int32 _NewSlotIndex, int32 _OldSlotIndex);

	// One state per ability per machine, indexed by ECastSlot — see
	// FCastSlotState.
	//
	// A timer per button rather than one shared between them. A shared timer
	// would have raising a shield eat the next bolt, which is a rule nobody
	// would guess; one per button keeps it to "you just used this, wait",
	// which is a rule a player can state about the button they are holding.
	FCastSlotState LocalCastState[2];
	FCastSlotState ServerCastState[2];

	FCastSlotState& LocalState(ECastSlot _Slot) { return LocalCastState[static_cast<uint8>(_Slot)]; }
	FCastSlotState& ServerState(ECastSlot _Slot) { return ServerCastState[static_cast<uint8>(_Slot)]; }

	// Whether the player is carrying enough of _Attack's rune to pay for it.
	// False for a spell with no rune set.
	bool CanAffordCast(const UAttackTypeData* _Attack) const;

	// The single-shot path: local checks, local feedback, one message. Returns
	// whether it went, so the press can fizzle on a refusal and the hold can
	// stay quiet about one.
	bool TryCast(UWandItemData* _Wand, ECastSlot _Slot);

	// The montage, the sound and the muzzle burst, played on the casting
	// machine before the server has answered — the same way FireWeapon puts the
	// flash and the report on screen and sends only the damage.
	//
	// _ChargeAlpha is how full the wind-up was when it was released, 0 to 1,
	// and zero for a cast that did not charge. It scales the caster's camera
	// kick and nothing anyone else sees.
	void PlayCastFeedback(UWandItemData* _Wand, UAttackTypeData* _Attack, ECastSlot _Slot, float _ChargeAlpha = 0.0f);

	// The half of that feedback which is not the animation: the spell's noise
	// and the burst at the hands, tinted by its colour.
	//
	// Split out for a delivery that defers its cast to a notify, where the
	// animation starts on the press and these wait for the frame the spell
	// actually leaves.
	void PlayCastEffects(UAttackTypeData* _Attack);

	// The caster's camera kick for a cast going out: the spell's shake, scaled
	// by the charge, and the field of view snapping wide out of the wind-up's
	// zoom. Owner only.
	void PlayCastCameraKick(UAttackTypeData* _Attack, float _ChargeAlpha);

	// The camera manager of the controller possessing this pawn, or null on any
	// machine but the one playing it
	APlayerCameraManager* GetLocalCameraManager() const;

	//
	// Charge feedback
	//
	// Worked out by every machine from the sustain state it already has, so it
	// costs no RPC: the loop and the ready sound on every machine with ears,
	// the camera on the caster's alone. Driven from the tick rather than from
	// the edges of the sustain, so anything that ends a wind-up — the release,
	// death, a weapon swap — stops the feedback with it.

	void UpdateChargeFeedback(float _DeltaTime);

	// Starts or stops the loop and the looping shake together
	void StartChargeFeedback(UAttackTypeData* _Attack);
	void StopChargeFeedback();

	// Whether the feedback for the wind-up now running has been started, and
	// whether it has reached full charge yet. Per machine, never replicated.
	bool bChargeFeedbackActive = false;
	bool bChargeReadyPlayed = false;

	// SustainSinceTime of the wind-up the feedback was started for, so a new
	// one beginning on the frame the last one ended is still noticed
	float ChargeFeedbackStartTime = 0.0f;

	// How long the loop takes to fade when the wind-up ends, rather than
	// cutting off mid-waveform
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Magic")
	float ChargeAudioFadeOutSeconds = 0.08f;

	// The looping shake running on the caster's camera through a wind-up
	UPROPERTY(Transient)
	TObjectPtr<UCameraShakeBase> ChargeShakeInstance;

	// Degrees added to the world's field of view on the caster's camera:
	// negative while a wind-up closes the view in, positive for a moment after
	// a release kicks it out. Read by UpdateAim.
	float CastFOVOffset = 0.0f;

	// From the options menu, set by ApplyCameraOptions. The field of view as a
	// multiple of HipFOV, which AimFOV is scaled by too so aiming zooms by the
	// same ratio at any setting, and the camera shake multiplier.
	float OptionsFOVScale = 1.0f;
	float OptionsShakeScale = 1.0f;

	// How fast CastFOVOffset settles towards its target, copied from the spell
	// on each kick so the recovery outlives the weapon being put away
	float CastFOVRecoverSpeed = 10.0f;

	// Whether _Cooldown seconds have passed since _LastCastTime
	bool IsCastOffCooldown(float _LastCastTime, float _Cooldown) const;

	// How far in front of the eye the spell's cast burst is played, in
	// centimetres. Roughly where the wand tip sits in view; there is no socket
	// involved, because the tip the caster sees and the tip everyone else sees
	// belong to two different meshes in two different places.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Magic")
	float CastEffectDistance = 60.0f;

	// The owner's "that did not work" — no runes, or the cooldown still
	// running. Played on the casting machine alone, since a spell that never
	// happened is nobody else's business.
	void PlayCastFizzle(const UAttackTypeData* _Attack) const;

	// Server only. Spends _Count of _Rune across the same two, backpack first
	// so the stack the player can see on the hotbar is the last to go.
	//
	// All or nothing, like the ConsumeItem it is built out of: the total is
	// checked before either component is touched, so a cast can never half pay.
	bool SpendRunes(URuneItemData* _Rune, int32 _Count);

	//
	// Weapons and equipment
	//


public:
	void StartSprinting();
	void StopSprinting();

	// Held, not toggled. Releasing under a low ceiling leaves the capsule
	// crouched until there is room, which the movement component retries itself.
	void StartCrouching();
	void StopCrouching();


	//
	// Attack options
	//

	// What the primary click does, decided by what's in the player's hands.
	// Forwards to the item, which is the thing that knows — see
	// UEquippableItemData::UsePrimary. Empty hands do nothing.
	void UsePrimary();

	// The rest of that press, and the pair right click makes of it. Each one
	// asks the held item the same way UsePrimary does.
	//
	// The two releases run even while dead: a press that landed before dying
	// still has to be let go of, or whatever it started stays started on a
	// corpse.
	void HoldPrimary();
	void ReleasePrimary();
	void UseSecondary();
	void ReleaseSecondary();

	// Whether the held item answers to right click. Asked by the controller,
	// which has the building ring and the sights wanting the same press — see
	// UEquippableItemData::HasSecondaryUse.
	bool HasSecondaryUse() const;

	// The routines the held items call back into. Public for that reason: an
	// item asked to be used drives the character from here.
	void SwingTool(UToolItemData* _Tool);
	void FireWeapon(UWeaponTypeData* _Weapon);

	//
	// Moving items by hand
	//

	// Throws the whole stack in _SlotIndex out in front of the player as a
	// pickup. Sent when a drag is released on UWorldDropZoneWidget.
	//
	// _Inventory may be the player's own backpack or hotbar, or a container
	// they have open. See ThrowPickup.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_DropItem(UInventoryComponent* _Inventory, int32 _SlotIndex);

	// A right-click quick-move whose countdown finished. The server picks the
	// destination from its own state; see Docs/SlicePolishPass1.md.
	//
	// _ExpectedItem is what the client saw in the slot. The move is refused if
	// the slot holds anything else by the time this arrives, so a slot that
	// changed during the countdown never moves the wrong thing.
	//
	// _OpenContainer is the container the client has open, or null. Trusted
	// only as far as the container's own CanBeAccessedBy says.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_QuickMoveItem(UInventoryComponent* _Source, int32 _SlotIndex, UItemDefinition* _ExpectedItem, AInteractableContainer* _OpenContainer);

	//
	// Magic
	//

	// A casting weapon's button going down, staying down and coming back up.
	// Called by UWandItemData on the machine that clicked.
	//
	// The press casts outright for an instant delivery and starts a wind-up for
	// a charged one. The hold casts again, and again, for a delivery that
	// repeats, with the cooldown setting the rate. The release fires a wind-up
	// and lowers anything the press left standing.
	//
	// All three run the affordability and cooldown checks locally first and
	// play the montage and sound before the server has answered, so a cast
	// feels instant. The server repeats every check against its own state
	// before anything actually happens — see Server_BeginCast.
	void BeginCast(UWandItemData* _Wand, ECastSlot _Slot);
	void HoldCast(UWandItemData* _Wand, ECastSlot _Slot);
	void EndCast(UWandItemData* _Wand, ECastSlot _Slot);

	// Sets the left-button spell for the weapon in the active hotbar slot.
	// Refused unless that weapon lists _Attack, or while a cast is standing.
	//
	// Applied here at once and sent to the server, which checks it again
	// against its own copy of the weapon. The two messages travel in order, so
	// a cast pressed straight after choosing is cast as the new spell on both
	// machines.
	UFUNCTION(BlueprintCallable, Category = "Magic")
	void SelectPrimaryAttack(UAttackTypeData* _Attack);

	// The wand in the player's hands, or null if they are holding anything
	// else. What decides whether there is anything to cast with.
	UFUNCTION(BlueprintPure, Category = "Magic")
	UWandItemData* GetEquippedWand() const;

	// The spell a button of the weapon in hand casts. The left button's is the
	// one chosen for the active hotbar slot, or the weapon's first spell with
	// none chosen. Null with no casting weapon held.
	//
	// Correct on every machine, which is what lets other players' machines
	// animate this player's casts as the right spell.
	UFUNCTION(BlueprintPure, Category = "Magic")
	UAttackTypeData* GetCastAttack(ECastSlot _Slot) const;

	// How many of _Rune the player is carrying, hotbar and backpack together.
	//
	// Both, because the hotbar is an inventory like any other and a player may
	// well keep their runes on it. Counting the backpack alone would tell a
	// player holding a visible stack of ten that they cannot afford a cast,
	// which is the worst kind of refusal — one the screen contradicts.
	//
	// Safe to call on clients: both components replicate their slots.
	UFUNCTION(BlueprintPure, Category = "Magic")
	int32 CountCarriedRunes(const URuneItemData* _Rune) const;

	UPROPERTY(BlueprintAssignable, Category = "Magic")
	FOnSpellSelectionChanged OnSpellSelectionChanged;

	// Whether this player is winding a spell up, for anyone who can see them.
	//
	// Narrower than the state behind it: a shield stands on the same flag
	// without charging, and it has no wind-up to show and no bar to fill.
	UFUNCTION(BlueprintPure, Category = "Magic")
	bool IsCharging() const;

	// Whether a cast of any kind is standing on a button — a wind-up or a
	// shield. What the animation runs off.
	UFUNCTION(BlueprintPure, Category = "Magic")
	bool IsCastSustained() const { return bCastSustained; }

	// How far along that wind-up is, from 0 to 1, for the effect that has to
	// grow with it. Zero when nothing is charging.
	//
	// Readable on every machine: the weapon replicates with the equipment, so
	// a player watching someone else charge can ask their wand how long a full
	// charge takes.
	UFUNCTION(BlueprintPure, Category = "Magic")
	float GetChargeAlpha() const;

	UPROPERTY(BlueprintAssignable, Category = "Magic")
	FOnChargingChanged OnChargingChanged;

	// A delivery that ended on its own, without the button coming up: a shield
	// hitting its duration cap, or one lowered because the weapon granting it
	// was put away.
	//
	// Ends the cast standing on whichever of the weapon's buttons grants
	// _Delivery, so the animation stops with the thing it was animating. The
	// duration lives on the delivery alone and the animation is told about it,
	// rather than the two keeping a copy each and drifting apart.
	//
	// Server only, and does nothing when that button has already let go — the
	// ordinary release lowers the barrier too, and by then there is nothing
	// left standing to end.
	void NotifyDeliveryFinished(UAttackTypeData* _Delivery);

	// The trace half of a swing, run from the montage's notify so the damage
	// lands on the frame the axe connects rather than on the click. Reads the
	// tool from the hotbar, since a notify carries nothing with it.
	void PerformToolHit();

	// The cast half of a wind-up, run from the montage's notify so a shield
	// arrives on the frame the gesture raising it finishes rather than on the
	// press. Reads the weapon and the slot from the cast standing on this pawn,
	// since a notify carries nothing with it.
	//
	// Kept to the machine that pressed the button, which then asks the server —
	// the same shape as PerformToolHit, and for the same reason: a dedicated
	// server cannot be relied on to tick the mesh the notify is on.
	void PerformSpellCast();

	// Plays an item's use animation on this pawn's body, and tells every other
	// machine to do the same. The owner's copy is played here rather than waited
	// for over the wire, so a swing starts on the frame it was clicked.
	void PlayActionMontage(UEquippableItemData* _Item);

	//
	// The held cast animation
	//

	// Which part of a held cast is playing, and which button it belongs to.
	//
	// Every machine runs this for itself off the replicated cast state rather
	// than being sent each montage, so a held cast costs no RPC at all — the
	// press and the release are already on the wire.
	ECastPhase GetCastPhase() const { return CastPhase; }

	// The body's anim instance and the item's montage. Both perspectives run
	// through these: the arms carry no montage of their own and show this one by
	// copying the pose it produces.
	UAnimInstance* GetActionAnimInstance() const;

	// Ticks the first person arms on the machine controlling this pawn and
	// stops them everywhere else, where they are never drawn and nothing reads
	// their pose. The body keeps ticking on every machine: the local arms copy
	// its pose and its montages carry the hit notifies.
	void UpdateArmsTickForLocalControl();
	UAnimMontage* GetActionMontage(const UEquippableItemData* _Item) const;

	// Which grip the rig should be holding, read every frame by
	// UPlayerCharacterAnimInstance
	EEquippedCategory GetEquippedCategory() const;

	// Whatever is in the player's hands, of any kind. Read by the anim
	// instances to find the pose the item is carried in.
	UEquippableItemData* GetEquippedItem() const;

	// The weapon in the player's hands, or null if they're holding anything
	// else. What decides whether there are sights to look down.
	UWeaponTypeData* GetEquippedWeapon() const;

	// What a swing is thrown with: the held tool, or UnarmedTool when the
	// active hotbar slot is empty. Null while holding anything that isn't a tool.
	// Read on both sides, so the server judges a hit by its own hotbar.
	UToolItemData* GetSwingTool() const;

	// Whether the active hotbar slot is empty
	bool HasEmptyHands() const;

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

	// Aim down sights. Bound to press and release, so they arrive in pairs and
	// it's safe to treat them as a state toggle.
	void StartAiming();
	void StopAiming();

	// Re-reads field of view and camera shake from UCoopGameUserSettings. On
	// BeginPlay and whenever the options are applied.
	void ApplyCameraOptions();

	// Running at sprint speed right now, which needs the input to point forward
	bool GetIsSprinting() const;

	// The sprint key's state, held or toggled on, whatever direction is pressed
	bool GetWantsToSprint() const;

	//
	// Getters — read by UPlayerCharacterAnimInstance every frame
	//

	bool GetIsAiming() const { return IsAiming; }

	// 0 hip, 1 fully aimed. Smoothed, so it lags IsAiming by AimInterpSpeed.
	float GetAimAlpha() const { return AimAlpha; }

	USkeletalMeshComponent* GetArmsMesh() const { return ArmsMesh; }
	USkeletalMeshComponent* GetFPWeaponMesh() const { return FPWeaponMesh; }
	UStaticMeshComponent* GetFPToolMesh() const { return FPToolMesh; }

	// Look pitch in degrees, positive up. Valid on every machine — see
	// UpdateViewPitch for where each one gets it from.
	UFUNCTION(BlueprintPure, Category = "Camera")
	float GetViewPitch() const { return ViewPitch; }

protected:
	//
	// Look pitch
	//

	// Resolves ViewPitch from whichever source this machine has. The camera aims
	// itself off the control rotation, so this feeds the body's aim offset
	// rather than the view.
	void UpdateViewPitch(float _DeltaTime);

	// RemoteViewPitch arrives at the net update rate rather than per frame, so
	// proxies interpolate towards it instead of stepping.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera")
	float ViewPitchInterpSpeed = 15.0f;

	float ViewPitch = 0.0f;

	//
	// Standing on other players
	//

	// How far off vertical the capsule's dome still counts as floor, degrees.
	// Measured from the top of the dome, so this is the half angle of the cap
	// another player can stand on: at 70 the landing sticks anywhere inside
	// sin(70) of the radius, which is most of the shoulders. Pushing it to 90
	// would take in the near vertical band at the dome's edge and let players
	// scramble up each other's sides.
	UPROPERTY(EditDefaultsOnly, Category = "Collision")
	float HeadStandSlopeAngle = 70.0f;

	virtual void Landed(const FHitResult& Hit) override;

	UPROPERTY()
	TObjectPtr<UPlayerCharacterAnimInstance> PlayerAnimInstance;

	// _StartTime travels with the clip so a swing entered partway through is
	// entered at the same frame everywhere — see FCastSwingStep::ContinuedStartSeconds.
	UFUNCTION(Server, Reliable)
	void ServerPlayMontage(UAnimMontage* _Montage, float _PlayRate, float _StartTime = 0.0f);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlayMontage(UAnimMontage* _Montage, float _PlayRate, float _StartTime = 0.0f);

public:

	//
	// Getters
	//
	UCameraComponent* GetCamera();
	USceneComponent* GetVoiceLocationComponent();
	USoundAttenuation* GetVoiceAttenuationSettings();
	UVitalsComponent* GetVitalsComponent();

	UPlacementComponent* GetPlacementComponent();
	USoundReplicationComponent* GetSoundComponent();

	FVector GetSoundLocation();

	UInventoryComponent* GetInventoryComponent();
	UHotbarComponent* GetHotbarComponent();

	// The one way items are handed to the player without a slot being named:
	// harvesting, crafting output and refunds. Quick-move out of a container
	// follows the same order through GetStowOrder.
	//
	// Stacks of the item already carried are topped up first, on the preferred
	// side and then the other; only then are empty slots filled, in the same
	// order. The preferred side is the hotbar for an item that PrefersHotbar
	// (anything held in hand) and the backpack for everything else.
	//
	// With _bAnnounce a pickup notification goes up on the player's screen
	// naming the item, what arrived and what they now hold — for things the
	// player did on purpose, like harvesting and crafting. Refunds arrive
	// quietly.
	//
	// Server only. Returns how many fitted nowhere, for the caller to drop or log.
	int32 StowItem(UItemDefinition* _ItemDef, int32 _Quantity, bool _bAnnounce);

	// The backpack and hotbar in the order _ItemDef prefers them. Null
	// components are left out.
	TArray<UInventoryComponent*, TInlineAllocator<2>> GetStowOrder(const UItemDefinition* _ItemDef) const;

	// Server only. Throws each entry of _Items out as a pickup. Does nothing for
	// an empty list.
	void DropItemsAtFeet(const TArray<TPair<UItemDefinition*, int32>>& _Items);

	// Server only. Throws _Quantity of _ItemDef out in front of the player along
	// their view, the way Rust does. The arc is traced here and the pickup is
	// placed where it lands; a pickup of the same item already lying within
	// UInventorySettings::DropMergeRadius of that spot takes it instead.
	// Returns how many could not be put on the ground, which is only ever all
	// or nothing.
	int32 ThrowPickup(UItemDefinition* _ItemDef, int32 _Quantity);

	// How many of _ItemDef the backpack and hotbar hold together. Safe on
	// clients, which read the replicated slots.
	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 CountCarriedItem(const UItemDefinition* _ItemDef) const;

	// Server only. Spends _Count of _ItemDef, backpack first. All or nothing.
	bool SpendCarriedItem(UItemDefinition* _ItemDef, int32 _Count);

	UCraftingComponent* GetCraftingComponent() const { return CraftingComponent; }

	void TriggerJump();

	UFUNCTION(BlueprintPure, Category = "Player")
	bool IsDead() const { return bIsDead; }

	// Server only. Puts the player back on their feet at a player start with
	// full health and full vitals, and empty-handed — whatever they were
	// carrying is in the bag their body left behind, back where they died.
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

	// Weather system.
	// Refreshes this player's local weather visuals.
	UFUNCTION(BlueprintImplementableEvent, Category = "Weather")
	void RefreshWeatherEffects(EWeatherType _Weather);
};
