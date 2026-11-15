// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerCharacter.h"
#include "Bed.h"
#include "BuildingPiece.h"
#include "DeployableComponent.h"
#include "CraftingComponent.h"
#include "CoopGameState.h"
#include "FootstepSettings.h"
#include "WaterBodyComponent.h"
#include "WaterBodyManager.h"
#include "WaterBodyTypes.h"
#include "CoopPlayerState.h"
#include "QuestComponent.h"
#include "EquippableItemData.h"
#include "InteractionInterface.h"
#include "ItemDefinition.h"
#include "LootBag.h"
#include "ContainerInventoryComponent.h"
#include "HotbarComponent.h"
#include "InventorySettings.h"
#include "InventoryTypes.h"
#include "PlayerCharacterController.h"
#include "AttackTypeData.h"
#include "RuneItemData.h"
#include "HarvestableComponent.h"
#include "HarvestSettings.h"
#include "ResourceNode.h"
#include "ResourceRespawnSubsystem.h"
#include "ToolItemData.h"
#include "WandItemData.h"
#include "WeaponTypeData.h"
#include "NiagaraSystem.h"
#include "Animation/AnimMontage.h"
#include "CoopCharacterMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "ArmourItemData.h"
#include "ItemPickup.h"
#include "Kismet/GameplayStaticsTypes.h"
#include "Engine/OverlapResult.h"
#include "CoopGameUserSettings.h"

// Where the view sits inside the arms rig's head, taken from the UE first
// person template. The rotation orients the component against the head bone's
// axes; bUsePawnControlRotation overwrites the world rotation every frame, so
// what survives to runtime is the location.
static const FName CameraHeadSocket = TEXT("head");
static const FVector CameraHeadOffset(-2.8f, 5.89f, 0.0f);
static const FRotator CameraHeadRotation(0.0f, 90.0f, -90.0f);

// Sets default values
APlayerCharacter::APlayerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UCoopCharacterMovementComponent>(
		ACharacter::CharacterMovementComponentName))
{
 	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

	bReplicates = true;
	SetReplicateMovement(true);

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->NavAgentProps.bCanCrouch = true;
		Movement->SetCrouchedHalfHeight(60.0f);
		Movement->bCanWalkOffLedgesWhenCrouching = true;
	}

	// Every swing, shot and interaction in this project traces on
	// ECC_Visibility, and the capsule's default Pawn profile ignores that
	// channel — a trace aimed at a player passes through them and lands on
	// whatever stands behind. AnimalCharacter, ACorpse, ALockedDoor and
	// APowerLever all opt back in the same way; without this line the player is
	// the one target an axe or a rifle cannot reach, and PvP runs on spell
	// projectiles alone because those collide by object type instead of tracing.
	//
	// The body mesh is no substitute: CharacterMesh ignores Visibility too.
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}

	// The camera is built further down, once the arms rig it hangs off exists

	VoiceLocation = CreateDefaultSubobject<USceneComponent>(TEXT("VoiceLocation"));
	VoiceLocation->SetupAttachment(RootComponent);

	SoundPlayLocation = CreateDefaultSubobject<USceneComponent>(TEXT("SoundPlayLocation"));
	SoundPlayLocation->SetupAttachment(RootComponent);

	ChargeAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("ChargeAudio"));
	ChargeAudio->SetupAttachment(SoundPlayLocation);
	ChargeAudio->bAutoActivate = false;

	ChargeReadyAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("ChargeReadyAudio"));
	ChargeReadyAudio->SetupAttachment(SoundPlayLocation);
	ChargeReadyAudio->bAutoActivate = false;

	VitalsComponent = CreateDefaultSubobject<UVitalsComponent>(TEXT("VitalsComponent"));

	SoundReplicationComponent = CreateDefaultSubobject<USoundReplicationComponent>(TEXT("SoundReplicationComponent"));

	//
	// Attach weapon to skeletal mesh
	//

	WeaponStaticMeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponStaticMeshComponent"));
	WeaponStaticMeshComponent->SetupAttachment(GetMesh(), WeaponSocketName);

	BulletSpawnLocation = CreateDefaultSubobject<USceneComponent>(TEXT("BulletSpawnLocation"));
	BulletSpawnLocation->SetupAttachment(WeaponStaticMeshComponent);

	MuzzleFlash = CreateDefaultSubobject<UNiagaraComponent>(TEXT("MuzzleFlash"));
	MuzzleFlash->SetupAttachment(WeaponStaticMeshComponent);

	ToolStaticMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ToolStaticMeshComponent"));
	ToolStaticMeshComponent->SetupAttachment(GetMesh(), WeaponSocketName);
	
	//Creating the Armour Component
	ArmourComponent = CreateDefaultSubobject<UArmourComponent>(TEXT("ArmourComponent"));

	//
	// First person arms
	//

	// On the body, not the camera. The arms are a copy of the body's pose, so
	// they have to stand in the same space as the rig they copy — the first
	// person framing comes from the warp rig inside the anim graph rather than
	// from where this component hangs.
	ArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ArmsMesh"));
	ArmsMesh->SetupAttachment(GetMesh());
	ArmsMesh->SetOnlyOwnerSee(true);
	ArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Rendered on its own depth range rather than in the world's. This is what
	// stops the arms punching through a wall the player stands against — the
	// geometry is still there, it just isn't depth-tested against the room.
	ArmsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;

	// Arms sit inches from the camera. Shadows from them are all artefact.
	ArmsMesh->bCastDynamicShadow = false;
	ArmsMesh->CastShadow = false;

	// The view rides the arms rig's own head. That is what lets the warp rig
	// frame the first person view: its job is to place the head, and the camera
	// goes wherever the head goes, so the arms are framed by construction
	// instead of by matching two things up by hand.
	//
	// Rotation still comes from the control rotation — bUsePawnControlRotation
	// overwrites it every frame — so only the location is inherited from the
	// bone, and look direction stays the value every machine already agrees on.
	CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	CameraComponent->SetupAttachment(ArmsMesh, CameraHeadSocket);
	CameraComponent->SetRelativeLocationAndRotation(CameraHeadOffset, CameraHeadRotation);
	CameraComponent->bUsePawnControlRotation = true;

	// Everything tagged EFirstPersonPrimitiveType::FirstPerson is rendered
	// through these two instead of the world lens.
	//
	// The scale is what keeps the arms out of the walls: it shrinks the rig
	// towards the camera on the GPU until it is small enough not to intersect
	// the scene, while the field of view undoes the foreshortening that
	// shrinking would otherwise cause. Neither works without the other — a
	// scaled rig at the world FOV looks like a doll's hands, and an unscaled rig
	// at any FOV still occupies the room it is standing in.
	CameraComponent->bEnableFirstPersonFieldOfView = true;
	CameraComponent->FirstPersonFieldOfView = HipFirstPersonFOV;

	CameraComponent->bEnableFirstPersonScale = true;
	CameraComponent->FirstPersonScale = 0.6f;

	FPWeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FPWeaponMesh"));
	FPWeaponMesh->SetupAttachment(ArmsMesh, FPWeaponSocketName);
	FPWeaponMesh->SetOnlyOwnerSee(true);
	FPWeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FPWeaponMesh->bCastDynamicShadow = false;
	FPWeaponMesh->CastShadow = false;
	FPWeaponMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;

	FPToolMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FPToolMesh"));
	FPToolMesh->SetupAttachment(ArmsMesh, FPWeaponSocketName);
	FPToolMesh->SetOnlyOwnerSee(true);
	FPToolMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FPToolMesh->bCastDynamicShadow = false;
	FPToolMesh->CastShadow = false;
	FPToolMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;

	//
	// Third person body
	//

	// Hidden from the local player but shown to all other players. Marked as the
	// world space half of the pair so it keeps being depth-tested against the
	// room the way any other actor is.
	if (USkeletalMeshComponent* BodyMesh = GetMesh())
	{
		BodyMesh->SetOwnerNoSee(true);
		BodyMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;

		// The owner never renders this mesh, and the owner is the one machine
		// whose arms are copied from it. A visibility-gated tick option stops
		// posing a mesh that isn't being drawn, which here would freeze the
		// first person rig on the local player alone while every other machine
		// saw the body animate normally.
		BodyMesh->VisibilityBasedAnimTickOption =
			EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}

	// bOwnerNoSee is per component and doesn't travel down the attachment
	// chain, so the body's weapons need saying separately. Without this the
	// owner sees their own third person rifle hanging in front of the camera
	// alongside the first person one.
	WeaponStaticMeshComponent->SetOwnerNoSee(true);
	ToolStaticMeshComponent->SetOwnerNoSee(true);

	PlacementComponent = CreateDefaultSubobject<UPlacementComponent>(TEXT("PlacementComponent"));

	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComponent"));

	HotbarComponent = CreateDefaultSubobject<UHotbarComponent>(TEXT("HotbarComponent"));

	EquipmentComponent = CreateDefaultSubobject<UEquipmentComponent>(TEXT("EquipmentComponent"));

	CraftingComponent = CreateDefaultSubobject<UCraftingComponent>(TEXT("CraftingComponent"));

	if (IsValid(VitalsComponent))
	{
		VitalsComponent->OnDeath.AddDynamic(this, &APlayerCharacter::OnDeath);
	}
}

// Called when the game starts or when spawned
void APlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	ApplyCameraOptions();

	// Applied here rather than in the constructor. Both of these are properties
	// of the capsule itself, so a Blueprint saved against the old values keeps
	// serializing them over any C++ default — the same way the arms' parent does
	// below. Doing it on load also means HeadStandSlopeAngle is read after the
	// Blueprint's own value has been applied, so editing it there takes effect.
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		// ACharacter turns this off on its own capsule, which is what makes a
		// player who walks into another one slide along them. The step itself
		// still has to fit inside MaxStepHeight, so this doesn't let anyone
		// climb a player from the ground — a standing capsule is far too tall.
		Capsule->CanCharacterStepUpOn = ECB_Yes;

		// The floor test refuses any hit whose normal leans further from
		// vertical than the walkable angle, and a capsule's dome only points
		// straight up at the single point on top — so a landing arrives on a
		// surface the mover has already decided isn't floor, and slides off.
		// Relaxing the limit for this component widens the standable region to
		// most of the dome; every other surface keeps the default angle.
		Capsule->SetWalkableSlopeOverride(
			FWalkableSlopeOverride(WalkableSlope_Increase, HeadStandSlopeAngle));
	}

	// Both speeds live on the movement component, because GetMaxSpeed is what the
	// simulation asks and it runs on the server and on the owning client alike.
	// Applied here rather than in the constructor for the same reason as the
	// capsule above: a Blueprint's own WalkSpeed and SprintSpeed are in place by
	// now, and the constructor would only ever see the C++ defaults.
	if (UCoopCharacterMovementComponent* Movement = Cast<UCoopCharacterMovementComponent>(GetCharacterMovement()))
	{
		Movement->MaxWalkSpeed = WalkSpeed;
		Movement->MaxSprintSpeed = SprintSpeed;
		Movement->MaxWalkSpeedCrouched = CrouchSpeed;
		Movement->ChargingSpeedMultiplier = ChargingSpeedMultiplier;
	}

	// Set up anim instance
	PlayerAnimInstance = Cast<UPlayerCharacterAnimInstance>(GetMesh()->GetAnimInstance());

	if (IsValid(ArmsMesh) && IsValid(GetMesh()))
	{
		// Re-attached here rather than left to the constructor. SetupAttachment
		// only writes the C++ default, and the Blueprint was saved while the
		// arms hung off the camera — that serialized parent wins on load. The
		// symptom is specific: the rig's feet sit at eye height, because the
		// camera has none of the mesh's -88 drop, and it faces ninety degrees
		// off, because it has none of the mesh's -90 yaw either. Snapping also
		// clears the relative transform, which has to be identity: the arms are
		// a copy of the body and have to stand exactly where the body stands.
		ArmsMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetIncludingScale);

		// The arms copy the body's pose, which is only the pose the body has
		// already evaluated this frame. Without this the copy reads whatever was
		// left from the previous frame and the first person rig trails by one.
		ArmsMesh->AddTickPrerequisiteComponent(GetMesh());

		// Re-attached for the same reason the arms are: SetupAttachment writes
		// the C++ default and nothing else, and the Blueprint was saved while
		// the camera hung off the capsule. Snapping clears the placement that
		// came with it, and the offset then puts the view inside the rig's head.
		if (IsValid(CameraComponent))
		{
			CameraComponent->AttachToComponent(ArmsMesh,
				FAttachmentTransformRules::SnapToTargetIncludingScale, CameraHeadSocket);

			CameraComponent->SetRelativeLocationAndRotation(CameraHeadOffset, CameraHeadRotation);
		}

		// A client's own pawn usually arrives before its controller does, so this
		// starts it switched off and NotifyControllerChanged turns it back on
		UpdateArmsTickForLocalControl();
	}

	// Read this before the priming call below, which overwrites the camera's FOV
	// with the HipFOV/AimFOV lerp
	const float AuthoredCameraFOV = IsValid(CameraComponent) ? CameraComponent->FieldOfView : 0.0f;
	ValidateFPRig(AuthoredCameraFOV);

	// Broadcast on every machine, so every one of them drops the cast the old
	// weapon was holding up
	if (IsValid(HotbarComponent))
	{
		HotbarComponent->OnActiveSlotChanged.AddDynamic(this, &APlayerCharacter::HandleActiveSlotChanged);

		// The server keeps the spell choices; clients receive them already pruned
		if (HasAuthority())
		{
			HotbarComponent->OnSlotChanged.AddDynamic(this, &APlayerCharacter::HandleHotbarSlotChanged);
		}
	}

	// Hand the equipment component what it drives. Everything past this point —
	// showing the held item, eating — happens over there.
	if (IsValid(EquipmentComponent))
	{
		EquipmentComponent->Initialise(HotbarComponent);

		// The body, which every other player sees
		EquipmentComponent->RegisterView(
			ToolStaticMeshComponent,
			WeaponStaticMeshComponent,
			WeaponSocketName,
			/*IsFirstPerson=*/ false);

		// The arms, seen by the owner alone. Both perspectives get dressed from
		// whatever the hotbar has active.
		//
		// This also settles where the first person meshes hang: SetupAttachment
		// in the constructor captured whatever FPWeaponSocketName held at
		// construction — the C++ default — and editing the property in the
		// Blueprint changes the property and nothing else. The equipment
		// component re-attaches on every refresh, which is what makes the
		// configured value take effect.
		EquipmentComponent->RegisterView(
			FPToolMesh,
			FPWeaponMesh,
			FPWeaponSocketName,
			/*IsFirstPerson=*/ true);
	}

	// Start at the hip pose rather than wherever the component was left in the
	// Blueprint viewport
	AimAlpha = 0.0f;
	UpdateAim(0.0f);


	if (HasAuthority())
	{
		GiveDebugItems();

		// The pawn pushes itself into the party the quest goals are counted
		// over. Done here rather than by the quest component looking for
		// players, because a respawn hands over a different inventory component
		// and this is the moment that component exists.
		if (ACoopGameState* GameState = GetWorld()->GetGameState<ACoopGameState>())
		{
			if (UQuestComponent* Quests = GameState->GetQuestComponent())
			{
				Quests->WatchPlayer(this);
			}
		}
	}
}

// Runs one debug loadout list into one container. Blank and zero-count lines
// are skipped so a half-filled row in the editor doesn't stop the rest of the
// list, and the remainder is dropped — what won't fit the slots isn't carried
// anywhere else.
static void ApplyDebugGrants(UInventoryComponent* _Target, const TArray<FDebugItemGrant>& _Grants)
{
	if (!IsValid(_Target)) { return; }

	for (const FDebugItemGrant& Grant : _Grants)
	{
		if (!IsValid(Grant.ItemDef) || Grant.Count <= 0) { continue; }

		int32 Remainder = 0;
		_Target->AddItem(Grant.ItemDef, Grant.Count, Remainder);
	}
}

void APlayerCharacter::GiveDebugItems()
{
	// The gate is here rather than at the call, so both containers are covered
	// by the one check and a second caller cannot hand out a loadout the pawn
	// was set not to give
	if (!bGiveDebugItems) { return; }

	ApplyDebugGrants(HotbarComponent, HotbarTestItemGrants);
	ApplyDebugGrants(InventoryComponent, InventoryTestItemGrants);
}

// Removes every stack in the container. Each slot goes through RemoveItem so
// the usual slot-changed broadcast runs, which is what puts away a held item
// whose hotbar slot has just emptied.
static void EmptyInventory(UInventoryComponent* _Target)
{
	if (!IsValid(_Target)) { return; }

	for (int32 SlotIndex = 0; SlotIndex < _Target->GetNumSlots(); ++SlotIndex)
	{
		const FInventorySlot* Slot = _Target->GetSlot(SlotIndex);
		if (Slot == nullptr || Slot->IsEmpty()) { continue; }

		_Target->RemoveItem(SlotIndex, Slot->Quantity);
	}
}

void APlayerCharacter::ReplaceWithDebugLoadout()
{
	if (!HasAuthority()) { return; }

	EmptyInventory(HotbarComponent);
	EmptyInventory(InventoryComponent);

	ApplyDebugGrants(HotbarComponent, HotbarTestItemGrants);
	ApplyDebugGrants(InventoryComponent, InventoryTestItemGrants);
}

// Called every frame
void APlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateViewPitch(DeltaTime);
	UpdateFootsteps(DeltaTime);
	UpdateChargeFeedback(DeltaTime);
	UpdateChargeMovement(DeltaTime);
	UpdateAim(DeltaTime);


	if (ShowADSDebug && IsLocallyControlled())
	{
		DrawADSDebug();
	}
}

void APlayerCharacter::UpdateFootsteps(float _DeltaTime)
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!IsValid(Movement)) { return; }

	// A body that is dead, airborne or swimming isn't putting feet down, and a
	// crouched one is sneaking and makes no footfalls. bIsCrouched replicates, so
	// proxies go quiet too. The accumulator resets rather than holds, so the first
	// step after landing or standing up is a full stride away.
	if (bIsDead || bIsCrouched || !Movement->IsMovingOnGround())
	{
		DistanceSinceFootstep = 0.0f;
		return;
	}

	const float GroundSpeed = Movement->Velocity.Size2D();
	if (GroundSpeed < FootstepMinSpeed)
	{
		DistanceSinceFootstep = 0.0f;
		return;
	}

	DistanceSinceFootstep += GroundSpeed * _DeltaTime;

	// Stride is interpolated across the walk-to-sprint speed range rather than
	// switched on a sprint flag — analogue stick input lands between the two,
	// and proxies only ever have the replicated velocity to go on.
	const float SpeedRange = SprintSpeed - WalkSpeed;
	const float SpeedAlpha = (SpeedRange > UE_KINDA_SMALL_NUMBER)
		? FMath::Clamp((GroundSpeed - WalkSpeed) / SpeedRange, 0.0f, 1.0f)
		: 0.0f;

	const float StrideLength = FMath::Max(FMath::Lerp(WalkStrideLength, SprintStrideLength, SpeedAlpha), 1.0f);

	if (DistanceSinceFootstep < StrideLength) { return; }

	// Carries the overshoot into the next stride so cadence doesn't drift with
	// frame rate
	DistanceSinceFootstep -= StrideLength;

	// At the capsule's base, so the sound comes from the feet rather than the
	// chest.
	FVector FeetLocation = GetActorLocation();
	if (const UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		FeetLocation.Z -= Capsule->GetScaledCapsuleHalfHeight();
	}

	PlayFootstep(FeetLocation);
}

void APlayerCharacter::PlayFootstep(const FVector& _FeetLocation)
{
	// Ahead of the trace and the water query, both of which are only ever spent
	// on something audible
	if (!IsWithinEarshot(_FeetLocation)) { return; }

	const UFootstepSettings& Settings = UFootstepSettings::Get();

	// A pawn with its own cue takes it on every surface, so nothing below needs
	// working out
	if (IsValid(FootstepSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, _FeetLocation);
		return;
	}

	TSoftObjectPtr<USoundBase> Sound = Settings.DefaultSound;

	// Water is decided before the surface and overrides it. Wading through the
	// shallows sounds like water whatever the foot is actually resting on, while
	// a jetty over the same water sits above the surface and keeps its own sound.
	const float ImmersionDepth = GetWaterImmersionDepth(_FeetLocation);
	if (ImmersionDepth > 0.0f)
	{
		// Chest-deep and still walking rather than swimming. The steps are
		// inaudible from the surface and the character is mostly floating.
		if (ImmersionDepth > Settings.MaxWadingDepth) { return; }

		Sound = Settings.WaterSound;
	}
	else
	{
		const EPhysicalSurface Surface = FindSurfaceUnderFoot(_FeetLocation);
		if (const TSoftObjectPtr<USoundBase>* SurfaceSound = Settings.SurfaceSounds.Find(Surface))
		{
			Sound = *SurfaceSound;
		}
	}

	// Returns what's already resident after the first footfall on a surface, so
	// the load cost lands once
	USoundBase* Resolved = Sound.LoadSynchronous();
	if (!IsValid(Resolved)) { return; }

	UGameplayStatics::PlaySoundAtLocation(this, Resolved, _FeetLocation);
}

EPhysicalSurface APlayerCharacter::FindSurfaceUnderFoot(const FVector& _FeetLocation) const
{
	const UWorld* World = GetWorld();
	if (!IsValid(World)) { return SurfaceType_Default; }

	const UFootstepSettings& Settings = UFootstepSettings::Get();

	// Starts above the feet so a foot planted slightly inside a slope or a step
	// still finds the surface it's standing on
	const FVector TraceStart = _FeetLocation + FVector(0.0f, 0.0f, Settings.TraceStartHeight);
	const FVector TraceEnd = _FeetLocation - FVector(0.0f, 0.0f, Settings.TraceDepth);

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);

	// The whole point of the trace. Landscape collision bakes a dominant
	// physical material out of its painted layers and a mesh carries one on its
	// material and its body setup, so both answer here in the same field.
	QueryParams.bReturnPhysicalMaterial = true;

	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, QueryParams))
	{
		return SurfaceType_Default;
	}

	return UGameplayStatics::GetSurfaceType(Hit);
}

float APlayerCharacter::GetWaterImmersionDepth(const FVector& _Location) const
{
	const UWorld* World = GetWorld();
	if (!IsValid(World)) { return -1.0f; }

	float Depth = -1.0f;

	// Walked through the manager rather than a list cached at BeginPlay because
	// the island is World Partition: water bodies stream in and out, and the
	// manager is what tracks their registration.
	FWaterBodyManager::ForEachWaterBodyComponent(World,
		[&_Location, &Depth](UWaterBodyComponent* _WaterBody)
		{
			if (!IsValid(_WaterBody)) { return true; }

			const EWaterBodyQueryFlags QueryFlags =
				EWaterBodyQueryFlags::ComputeImmersionDepth
				| EWaterBodyQueryFlags::IncludeWaves
				| EWaterBodyQueryFlags::SimpleWaves;

			auto Query = _WaterBody->TryQueryWaterInfoClosestToWorldLocation(_Location, QueryFlags);
			if (Query.HasError()) { return true; }

			const FWaterBodyQueryResult& Result = Query.GetValue();

			// An exclusion volume is a hole cut in the water — a harbour wall,
			// the inside of a hull. The query still reports a surface there.
			if (Result.IsInExclusionVolume() || !Result.IsInWater()) { return true; }

			// Deepest wins where bodies overlap, so a river mouth running into
			// the sea doesn't read as ankle deep
			Depth = FMath::Max(Depth, Result.GetImmersionDepth());
			return true;
		});

	return Depth;
}

bool APlayerCharacter::IsWithinEarshot(const FVector& _Location) const
{
	const UWorld* World = GetWorld();
	if (!IsValid(World) || GEngine == nullptr) { return false; }

	// No local controller means no audio device to play to, which is the
	// dedicated server's answer to every footfall in the game.
	const APlayerController* Listener = GEngine->GetFirstLocalPlayerController(World);
	if (!IsValid(Listener)) { return false; }

	// The listener's own position rather than its pawn's — in first person they
	// are close, but the camera is what the attenuation is measured from.
	FVector ListenerLocation;
	FVector ListenerFront;
	FVector ListenerRight;
	Listener->GetAudioListenerPosition(ListenerLocation, ListenerFront, ListenerRight);

	const float MaxDistance = UFootstepSettings::Get().MaxAudibleDistance;
	return FVector::DistSquared(ListenerLocation, _Location) <= FMath::Square(MaxDistance);
}

void APlayerCharacter::UpdateViewPitch(float _DeltaTime)
{
	// The camera aims itself from the control rotation, so what's left here is
	// the number the body's aim offset reads — which every machine has to agree
	// on, including the ones with no camera worth looking through.

	// Anywhere a controller exists, its rotation is already the answer: the
	// owning client writes it, and ServerMove carries it to the server.
	if (const AController* OwningController = GetController())
	{
		ViewPitch = FRotator::NormalizeAxis(OwningController->GetControlRotation().Pitch);
		return;
	}

	// Simulated proxy: all that reached us is the compressed pitch on the pawn,
	// and it arrives at the net update rate rather than per frame — so this
	// eases towards it instead of stepping once per update.
	const float TargetPitch = FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(GetRemoteViewPitch()));

	ViewPitch = (_DeltaTime > 0.0f)
		? FMath::FInterpTo(ViewPitch, TargetPitch, _DeltaTime, ViewPitchInterpSpeed)
		: TargetPitch;
}

void APlayerCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(APlayerCharacter, bIsDead);

	// The owner already knows — it set the value before asking the server
	DOREPLIFETIME_CONDITION(APlayerCharacter, IsAiming, COND_SkipOwner);

	// To everyone rather than to the owner alone: every machine animates this
	// player's casts, and the chosen spell decides which montages that is
	DOREPLIFETIME(APlayerCharacter, HotbarSpellChoices);
	DOREPLIFETIME(APlayerCharacter, bCastSustained);
	DOREPLIFETIME(APlayerCharacter, SustainSlot);
}

void APlayerCharacter::PossessedBy(AController* _Controller)
{
	Super::PossessedBy(_Controller);

	UE_LOG(LogTemp, Warning, TEXT("Voice Player Possessed"));

	// Gets the owning player state
	if (ACoopPlayerState* CurrentPlayerState = GetPlayerState<ACoopPlayerState>())
	{
		CurrentPlayerState->SetupVoiceComponent(this);
		UE_LOG(LogTemp, Warning, TEXT("Voice Player Possessed Success"));
	}
}

void APlayerCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	UpdateArmsTickForLocalControl();
}

void APlayerCharacter::UpdateArmsTickForLocalControl()
{
	if (!IsValid(ArmsMesh)) { return; }

	const bool bLocal = IsLocallyControlled();

	ArmsMesh->SetComponentTickEnabled(bLocal);

	// The camera hangs off the arms' head socket and the owner never sees the
	// body, so on the owning machine the arms must pose whether or not the
	// renderer counts them as visible. Elsewhere they are owner-only and never
	// rendered, so the visibility gate keeps them still even if something turns
	// the tick back on.
	ArmsMesh->VisibilityBasedAnimTickOption = bLocal
		? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
		: EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}

void APlayerCharacter::OnRep_PlayerState()
{
	UE_LOG(LogTemp, Warning, TEXT("Voice Player State Replicated"));
	// Gets the owning player state
	if (ACoopPlayerState* CurrentPlayerState = GetPlayerState<ACoopPlayerState>())
	{
		CurrentPlayerState->SetupVoiceComponent(this);
		UE_LOG(LogTemp, Warning, TEXT("Voice Player State Replicated Success"));
	}
}

void APlayerCharacter::OnDeath(AActor* _Attacker)
{
	if (!HasAuthority() || bIsDead) { return; }

	bIsDead = true;

	// Damage is refused from here until the respawn turns it back on, so a bear
	// still swinging at the body cannot drive health further down or reach any
	// of this a second time.
	if (IsValid(VitalsComponent))
	{
		VitalsComponent->SetDamageEnabled(false);
	}

	// Before the dead state, so a shield still up comes down with the player
	// rather than standing over the body
	CancelCasts();

	ApplyDeadState();

	// Refunded before the bag is filled, so the queued resources go in it
	if (IsValid(CraftingComponent))
	{
		CraftingComponent->CancelAll();
	}

	// Before the death screen goes up, so the bag is already standing there on
	// the screen the player is looking at while they decide to respawn
	DropLootBag();

	if (APlayerCharacterController* PlayerController = GetController<APlayerCharacterController>())
	{
		PlayerController->Client_ShowDeathScreen();
	}
}

void APlayerCharacter::DropLootBag()
{
	if (!HasAuthority()) { return; }
	if (!IsValid(InventoryComponent) || !IsValid(HotbarComponent)) { return; }

	if (!IsValid(LootBagClass))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("%s died with no LootBagClass set, so nothing was dropped. Assign BP_LootBag on the pawn."),
			*GetName());
		return;
	}

	// Nothing to drop is no bag at all
	if (InventoryComponent->IsEmpty() && HotbarComponent->IsEmpty()) { return; }

	ALootBag* Bag = SpawnLootBag(InventoryComponent->GetNumSlots(), HotbarComponent->GetNumSlots());
	if (!IsValid(Bag)) { return; }

	// After the slots exist, so there is somewhere for any of this to land
	Bag->TakeContentsFrom(InventoryComponent, HotbarComponent);
}

ALootBag* APlayerCharacter::SpawnLootBag(int32 _BackpackSlots, int32 _HotbarSlots)
{
	if (!HasAuthority() || !IsValid(LootBagClass)) { return nullptr; }

	UWorld* World = GetWorld();
	if (!IsValid(World)) { return nullptr; }

	// The pawn's origin is the middle of its capsule, and a bag belongs on the
	// floor. Yaw only — a bag inheriting the pitch of a body that fell over
	// would stand on its corner.
	const float CapsuleHalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.0f;
	const FTransform SpawnTransform(
		FRotator(0.0f, GetActorRotation().Yaw, 0.0f),
		GetActorLocation() - FVector(0.0f, 0.0f, CapsuleHalfHeight));

	// Deferred, because a bag has to be sized to what it is about to hold and
	// its slots are built the moment it finishes spawning. No owner: ownership
	// decides whose connection an actor's RPCs route through, and a container
	// that answers to one player is not what this is.
	ALootBag* Bag = World->SpawnActorDeferred<ALootBag>(
		LootBagClass,
		SpawnTransform,
		/*Owner=*/ nullptr,
		/*Instigator=*/ nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);

	if (!IsValid(Bag)) { return nullptr; }

	Bag->PrepareForContents(_BackpackSlots, _HotbarSlots);
	Bag->FinishSpawning(SpawnTransform);

	return Bag;
}

void APlayerCharacter::DropItemsAtFeet(const TArray<TPair<UItemDefinition*, int32>>& _Items)
{
	if (!HasAuthority()) { return; }

	for (const TPair<UItemDefinition*, int32>& Item : _Items)
	{
		if (!IsValid(Item.Key) || Item.Value <= 0) { continue; }

		if (ThrowPickup(Item.Key, Item.Value) > 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s could not drop %d x %s, so it was lost."),
				*GetName(), Item.Value, *GetNameSafe(Item.Key));
		}
	}
}

int32 APlayerCharacter::ThrowPickup(UItemDefinition* _ItemDef, int32 _Quantity)
{
	if (!HasAuthority() || !IsValid(_ItemDef) || _Quantity <= 0) { return _Quantity; }

	UWorld* World = GetWorld();
	if (!IsValid(World)) { return _Quantity; }

	const UInventorySettings& Settings = UInventorySettings::Get();

	// Out of the player's hands along where they're looking. A little spread on
	// each throw, so several items dropped at once don't land in one pile.
	const FRotator Aim = GetBaseAimRotation() + FRotator(0.0f, FMath::FRandRange(-8.0f, 8.0f), 0.0f);
	const FVector Forward = Aim.Vector();

	const FVector Origin = GetPawnViewLocation() + Forward * 40.0f - FVector(0.0f, 0.0f, 30.0f);
	const FVector Velocity = Forward * Settings.ThrowSpeed * FMath::FRandRange(0.9f, 1.1f)
		+ FVector(0.0f, 0.0f, Settings.ThrowLift);

	FPredictProjectilePathParams PathParams(/*Radius=*/ 8.0f, Origin, Velocity, /*MaxSimTime=*/ 3.0f, ECC_Visibility, this);
	PathParams.SimFrequency = 20.0f;

	FPredictProjectilePathResult Path;
	UGameplayStatics::PredictProjectilePath(this, PathParams, Path);

	FVector Landing = Path.LastTraceDestination.Location;
	const float FlightSeconds = Path.LastTraceDestination.Time;

	// A throw into a wall stops against it, then drops to whatever floor is
	// beneath that point
	const FVector DropStart = Path.HitResult.bBlockingHit
		? Path.HitResult.ImpactPoint + Path.HitResult.ImpactNormal * 15.0f
		: Landing;

	FHitResult Floor;
	FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(PickupFloor), false, this);

	if (World->LineTraceSingleByChannel(Floor, DropStart + FVector(0.0f, 0.0f, 20.0f), DropStart - FVector(0.0f, 0.0f, 2000.0f), ECC_Visibility, FloorParams))
	{
		Landing = Floor.ImpactPoint;
	}

	// Topped up rather than a second actor, when the same item is already
	// lying where this one lands
	if (Settings.DropMergeRadius > 0.0f)
	{
		TArray<FOverlapResult> Overlaps;
		World->OverlapMultiByChannel(Overlaps, Landing, FQuat::Identity, ECC_Visibility,
			FCollisionShape::MakeSphere(Settings.DropMergeRadius));

		for (const FOverlapResult& Overlap : Overlaps)
		{
			AItemPickup* Existing = Cast<AItemPickup>(Overlap.GetActor());

			if (IsValid(Existing) && Existing->GetItem() == _ItemDef)
			{
				Existing->AddQuantity(_Quantity);
				return 0;
			}
		}
	}

	UClass* PickupClass = Settings.PickupClass.LoadSynchronous();

	if (!PickupClass)
	{
		PickupClass = AItemPickup::StaticClass();
	}

	const FTransform SpawnTransform(FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f), Landing);

	// Deferred so the item and the throw are set before the first replication.
	// No owner: anyone may pick it up.
	AItemPickup* Pickup = World->SpawnActorDeferred<AItemPickup>(
		PickupClass,
		SpawnTransform,
		/*Owner=*/ nullptr,
		/*Instigator=*/ nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	if (!IsValid(Pickup)) { return _Quantity; }

	Pickup->Initialise(_ItemDef, _Quantity, Origin, Velocity, FlightSeconds);
	Pickup->FinishSpawning(SpawnTransform);

	return 0;
}

bool APlayerCharacter::Server_DropItem_Validate(UInventoryComponent* _Inventory, int32 _SlotIndex)
{
	// Only structurally impossible requests are rejected here — a false return
	// disconnects the client. A slot that emptied on the way is an ordinary
	// miss, handled in the implementation.
	return _SlotIndex >= 0;
}

void APlayerCharacter::Server_DropItem_Implementation(UInventoryComponent* _Inventory, int32 _SlotIndex)
{
	if (bIsDead || !IsValid(_Inventory)) { return; }

	// The player's own two inventories, or a container that says this player
	// may reach into it right now
	const bool bOwn = _Inventory == InventoryComponent || _Inventory == HotbarComponent;
	if (!bOwn && !_Inventory->CanBeAccessedBy(this)) { return; }

	const FInventorySlot* Slot = _Inventory->GetSlot(_SlotIndex);
	if (!Slot || Slot->IsEmpty()) { return; }

	UItemDefinition* ItemDef = Slot->ItemDef;
	const int32 Quantity = Slot->Quantity;

	if (!_Inventory->RemoveItem(_SlotIndex, Quantity)) { return; }

	const int32 Remainder = ThrowPickup(ItemDef, Quantity);

	// Nowhere to put it, so it goes back where it came from rather than out of
	// the game
	if (Remainder > 0)
	{
		int32 Unplaced = 0;
		_Inventory->AddItem(ItemDef, Remainder, Unplaced);
	}
}

bool APlayerCharacter::Server_QuickMoveItem_Validate(UInventoryComponent* _Source, int32 _SlotIndex, UItemDefinition* _ExpectedItem, AInteractableContainer* _OpenContainer)
{
	return _SlotIndex >= 0;
}

void APlayerCharacter::Server_QuickMoveItem_Implementation(UInventoryComponent* _Source, int32 _SlotIndex, UItemDefinition* _ExpectedItem, AInteractableContainer* _OpenContainer)
{
	if (bIsDead || !IsValid(_Source) || !IsValid(_ExpectedItem)) { return; }

	const FInventorySlot* Slot = _Source->GetSlot(_SlotIndex);
	if (!Slot || Slot->IsEmpty() || Slot->ItemDef != _ExpectedItem) { return; }

	const bool bFromOwn = _Source == InventoryComponent || _Source == HotbarComponent;
	
	if (bFromOwn && Cast<UArmourItemData>(_ExpectedItem))
	{
		if (IsValid(ArmourComponent))
		{
			ArmourComponent->Server_EquipArmour(_Source, _SlotIndex);
		}
		
		return;
	}

	// Where the stack goes, in order. Each destination still decides for itself
	// whether it takes the item, through MoveSlotInto's CanTransferFrom and the
	// slot filters.
	TArray<UInventoryComponent*, TInlineAllocator<2>> Destinations;

	if (!bFromOwn)
	{
		// Out of a container, by the same order StowItem uses
		if (!_Source->CanBeAccessedBy(this)) { return; }

		Destinations = GetStowOrder(_ExpectedItem);
	}
	else if (IsValid(_OpenContainer))
	{
		// Into whatever the player has open. A loot bag lists both its halves,
		// and refuses deposits into either.
		for (UContainerInventoryComponent* ContainerInventory : _OpenContainer->GetInventories())
		{
			if (IsValid(ContainerInventory) && ContainerInventory->CanBeAccessedBy(this))
			{
				Destinations.Add(ContainerInventory);
			}
		}
	}
	else if (_Source == InventoryComponent)
	{
		Destinations.Add(HotbarComponent);
	}
	else
	{
		Destinations.Add(InventoryComponent);
	}

	// Stacks in every destination are topped up before an empty slot is used in
	// any of them
	for (const EStackFill Fill : { EStackFill::TopUpOnly, EStackFill::EmptyOnly })
	{
		for (UInventoryComponent* Dest : Destinations)
		{
			if (!IsValid(Dest)) { continue; }

			_Source->MoveSlotInto(_SlotIndex, *Dest, Fill);

			const FInventorySlot* After = _Source->GetSlot(_SlotIndex);
			if (!After || After->IsEmpty()) { return; }
		}
	}
}

void APlayerCharacter::OnRep_IsDead()
{
	ApplyDeadState();
}

void APlayerCharacter::ApplyDeadState()
{
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		if (bIsDead)
		{
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
		else
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}

	// Off while dead so the body is not a wall the other player has to walk
	// around, and so the respawn teleport cannot be blocked by whatever the
	// player happened to die inside.
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(bIsDead
			? ECollisionEnabled::NoCollision
			: ECollisionEnabled::QueryAndPhysics);
	}

	// Move and look are refused through the controller's ignore counters rather
	// than by pulling the input component, because the bindings live on
	// APlayerCharacterController and disabling the pawn's own input component
	// would stop nothing. Reset rather than cleared one for one, so an
	// unbalanced pair can never leave a live player unable to move.
	//
	// This runs on every machine, which is what it needs: a client applies its
	// own moves locally, so the server refusing them alone would still let the
	// corpse walk around on the screen that matters.
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		if (bIsDead)
		{
			PlayerController->SetIgnoreMoveInput(true);
			PlayerController->SetIgnoreLookInput(true);
		}
		else
		{
			PlayerController->ResetIgnoreMoveInput();
			PlayerController->ResetIgnoreLookInput();
		}
	}

	OnDeathStateChanged(bIsDead);
}

void APlayerCharacter::Respawn()
{
	if (!HasAuthority() || !bIsDead) { return; }

	AController* OwningController = GetController();

	// The player's own bed first, a player start second, and where the body is
	// last, so a level missing both respawns in place rather than at the world
	// origin.
	FVector RespawnLocation = GetActorLocation();
	FRotator RespawnRotation = GetActorRotation();

	// Read off the server's own state rather than sent up with the request:
	// Server_RequestRespawn carries no payload at all, so a client has nothing
	// it could name as its spawn.
	const ACoopPlayerState* CoopState = GetPlayerState<ACoopPlayerState>();
	const ABed* HomeBed = CoopState != nullptr ? CoopState->GetHomeBed() : nullptr;

	if (HomeBed != nullptr)
	{
		// The bed names where a player's feet go and the capsule is positioned
		// by its middle, so the pawn's own half-height is what turns one into
		// the other.
		const float CapsuleHalfHeight =
			GetCapsuleComponent() != nullptr ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.0f;

		RespawnLocation = HomeBed->GetRespawnLocation() + FVector(0.0f, 0.0f, CapsuleHalfHeight);
		RespawnRotation = FRotator(0.0f, HomeBed->GetRespawnYaw(), 0.0f);
	}
	else if (AGameModeBase* GameMode = GetWorld()->GetAuthGameMode<AGameModeBase>())
	{
		if (const AActor* PlayerStart = GameMode->FindPlayerStart(OwningController))
		{
			RespawnLocation = PlayerStart->GetActorLocation();
			RespawnRotation = PlayerStart->GetActorRotation();
		}
	}

	if (IsValid(VitalsComponent))
	{
		VitalsComponent->SetDamageEnabled(true);
		VitalsComponent->ResetVitals();
		VitalsComponent->HealActor(VitalsComponent->GetMaxHealth());
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}

	// Moved while the capsule is still off, so the teleport cannot be refused
	// by geometry at either end
	SetActorLocationAndRotation(RespawnLocation, RespawnRotation, false, nullptr, ETeleportType::TeleportPhysics);

	// The view follows the control rotation rather than the body's, so moving
	// the pawn alone leaves the player looking wherever they were killed
	if (IsValid(OwningController))
	{
		OwningController->SetControlRotation(RespawnRotation);
	}

	bIsDead = false;
	ApplyDeadState();

	if (APlayerCharacterController* PlayerController = Cast<APlayerCharacterController>(OwningController))
	{
		PlayerController->Client_HideDeathScreen();
	}
}

bool APlayerCharacter::Server_RequestRespawn_Validate()
{
	// Asking to respawn while alive is an ordinary miss rather than a
	// structurally impossible request, so it is dropped in the implementation
	// instead of disconnecting the client.
	return true;
}

void APlayerCharacter::Server_RequestRespawn_Implementation()
{
	Respawn();
}

void APlayerCharacter::StartSprinting()
{
	// Raises an intent, not a speed. The flag is packed into every move this
	// client sends from here on, so the server applies it to the same moves the
	// client already applied it to and the two positions agree.
	if (UCoopCharacterMovementComponent* Movement = Cast<UCoopCharacterMovementComponent>(GetCharacterMovement()))
	{
		Movement->SetWantsToSprint(true);
	}
}

void APlayerCharacter::StopSprinting()
{
	if (UCoopCharacterMovementComponent* Movement = Cast<UCoopCharacterMovementComponent>(GetCharacterMovement()))
	{
		Movement->SetWantsToSprint(false);
	}
}

void APlayerCharacter::StartCrouching()
{
	Crouch();
}

void APlayerCharacter::StopCrouching()
{
	UnCrouch();
}

bool APlayerCharacter::GetIsSprinting() const
{
	const UCoopCharacterMovementComponent* Movement = Cast<UCoopCharacterMovementComponent>(GetCharacterMovement());
	if (Movement == nullptr)
	{
		return false;
	}

	// The flag only means anything where the move it belongs to is simulated: the
	// owning client, which sets it, and the server, which unpacks it. A simulated
	// proxy is handed positions instead of moves, so the pace it is drawn at is
	// read back out of the velocity those positions imply — the midpoint between
	// the two speeds is the only threshold that can't be reached by the other.
	if (GetLocalRole() == ROLE_SimulatedProxy)
	{
		const FVector GroundVelocity(GetVelocity().X, GetVelocity().Y, 0.0f);
		return GroundVelocity.Size() > (WalkSpeed + SprintSpeed) * 0.5f;
	}

	return Movement->IsSprinting();
}

bool APlayerCharacter::GetWantsToSprint() const
{
	const UCoopCharacterMovementComponent* Movement = Cast<UCoopCharacterMovementComponent>(GetCharacterMovement());
	return Movement != nullptr && Movement->GetWantsToSprint();
}

void APlayerCharacter::MulticastPlayMontage_Implementation(UAnimMontage* _Montage, float _PlayRate, float _StartTime)
{
	// Skips player that called it
	if (!IsLocallyControlled() && IsValid(PlayerAnimInstance))
	{
		PlayerAnimInstance->PlayMontage(_Montage, _PlayRate, _StartTime);
	}
}

void APlayerCharacter::UsePrimary()
{
	UE_LOG(LogTemp, Warning, TEXT("[ArmourDebug] UsePrimary called"));
	if (bIsDead) { return; }
	
	//TODO: Temporary armour equip bind
	//Selecting armour in the hotbar and left-clicking it equips it
	if (IsValid(HotbarComponent) && IsValid(ArmourComponent))
	{
		UObject* ActiveItem = HotbarComponent->GetActiveItem();
		
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[ArmourDebug] Active item: %s | Slot: %d"),
			IsValid(ActiveItem) ? *ActiveItem->GetName() : TEXT("None"),
			HotbarComponent->GetActiveSlotIndex()
		);
		
		if (Cast<UArmourItemData>(ActiveItem))
		{
			UE_LOG(LogTemp, Warning, TEXT("[ArmourDebug] Armour detected; requesting equip"));
			
			ArmourComponent->Server_EquipArmour(HotbarComponent, HotbarComponent->GetActiveSlotIndex());
			
			return;
		}
	}
	else
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[ArmourDebug] HotbarComponent or ArmourComponent is invalid")
		);
	}

	if (!IsValid(EquipmentComponent)) { return; }

	// The item decides what the click does. Empty hands ask the fists, and an
	// equippable with no use of its own does nothing.
	if (UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable())
	{
		Equipped->UsePrimary(this);
	}
	else if (IsValid(UnarmedTool) && HasEmptyHands())
	{
		UnarmedTool->UsePrimary(this);
	}
}

void APlayerCharacter::HoldPrimary()
{
	if (bIsDead) { return; }

	if (!IsValid(EquipmentComponent)) { return; }

	if (UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable())
	{
		Equipped->HoldPrimary(this);
	}
	else if (IsValid(UnarmedTool) && HasEmptyHands())
	{
		UnarmedTool->HoldPrimary(this);
	}
}

void APlayerCharacter::ReleasePrimary()
{
	if (!IsValid(EquipmentComponent)) { return; }

	if (UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable())
	{
		Equipped->ReleasePrimary(this);
	}
}

void APlayerCharacter::UseSecondary()
{
	if (bIsDead) { return; }

	if (!IsValid(EquipmentComponent)) { return; }

	if (UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable())
	{
		Equipped->UseSecondary(this);
	}
}

void APlayerCharacter::ReleaseSecondary()
{
	if (!IsValid(EquipmentComponent)) { return; }

	if (UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable())
	{
		Equipped->ReleaseSecondary(this);
	}
}

bool APlayerCharacter::HasSecondaryUse() const
{
	if (!IsValid(EquipmentComponent)) { return false; }

	const UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable();

	return Equipped && Equipped->HasSecondaryUse();
}

EEquippedCategory APlayerCharacter::GetEquippedCategory() const
{
	if (!IsValid(EquipmentComponent)) { return EEquippedCategory::None; }

	const UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable();
	if (!Equipped) { return EEquippedCategory::None; }

	if (Equipped->IsA<UToolItemData>()) { return EEquippedCategory::Tool; }
	if (Equipped->IsA<UWeaponTypeData>()) { return EEquippedCategory::Weapon; }
	if (Equipped->IsA<UWandItemData>()) { return EEquippedCategory::Wand; }

	return EEquippedCategory::None;
}

UEquippableItemData* APlayerCharacter::GetEquippedItem() const
{
	return IsValid(EquipmentComponent) ? EquipmentComponent->GetActiveEquippable() : nullptr;
}

bool APlayerCharacter::HasEmptyHands() const
{
	return IsValid(HotbarComponent) && HotbarComponent->GetActiveItem() == nullptr;
}

UToolItemData* APlayerCharacter::GetSwingTool() const
{
	if (UEquippableItemData* Equipped = GetEquippedItem())
	{
		return Cast<UToolItemData>(Equipped);
	}

	return HasEmptyHands() ? UnarmedTool.Get() : nullptr;
}

UWeaponTypeData* APlayerCharacter::GetEquippedWeapon() const
{
	return IsValid(EquipmentComponent)
		? Cast<UWeaponTypeData>(EquipmentComponent->GetActiveEquippable())
		: nullptr;
}

UAnimInstance* APlayerCharacter::GetActionAnimInstance() const
{
	// The body is the rig that plays animations on every machine, the owner's
	// included. The owner doesn't render it, but their arms copy its pose — so
	// animating it here is what puts the montage in front of them.
	return PlayerAnimInstance;
}

UAnimMontage* APlayerCharacter::GetActionMontage(const UEquippableItemData* _Item) const
{
	return IsValid(_Item) ? _Item->ActionMontage : nullptr;
}

void APlayerCharacter::PlayActionMontage(UEquippableItemData* _Item)
{
	if (!IsValid(_Item)) { return; }

	UAnimInstance* AnimInstance = GetActionAnimInstance();
	UAnimMontage* Montage = GetActionMontage(_Item);

	if (IsValid(AnimInstance) && Montage)
	{
		AnimInstance->Montage_Play(Montage);
	}

	// Multicast skips the locally controlled pawn, so this doesn't double up
	ServerPlayMontage(Montage, 1.0f);
}

const FCastMontageSet& APlayerCharacter::GetCastMontages(ECastSlot _Slot) const
{
	static const FCastMontageSet Empty;

	const UAttackTypeData* Attack = GetCastAttack(_Slot);

	return IsValid(Attack) ? Attack->CastMontages : Empty;
}

void APlayerCharacter::BeginCastAnim(ECastSlot _Slot)
{
	const FCastMontageSet& Montages = GetCastMontages(_Slot);

	// Nothing held authored for this button. The weapon's single montage goes
	// off at the moment the cast does instead, which is where it has always
	// gone off — see PlayCastFeedback.
	if (!Montages.HasHeldPhase()) { return; }

	UAnimInstance* AnimInstance = GetActionAnimInstance();
	if (!IsValid(AnimInstance)) { return; }

	CastAnimSlot = _Slot;
	ActiveCastMontages = Montages;

	if (!Montages.Start)
	{
		PlayCastHold();
		return;
	}

	CastPhase = ECastPhase::Start;

	AnimInstance->Montage_Play(Montages.Start);

	// The wind-up blending out is what starts the loop, so the seam between the
	// two is the wind-up's own blend out time rather than a second number kept
	// beside it.
	FOnMontageBlendingOutStarted BlendingOut;
	BlendingOut.BindUObject(this, &APlayerCharacter::OnCastMontageBlendOut);

	AnimInstance->Montage_SetBlendingOutDelegate(BlendingOut, Montages.Start);
}

void APlayerCharacter::PlayCastHold()
{
	UAnimInstance* AnimInstance = GetActionAnimInstance();

	// A wind-up with no loop behind it plays itself out and waits there. The
	// phase is left where it was, so the release still has something to end.
	if (!IsValid(AnimInstance) || !ActiveCastMontages.Hold) { return; }

	CastPhase = ECastPhase::Hold;

	AnimInstance->Montage_Play(ActiveCastMontages.Hold);

	// Pointed back at itself here rather than in the asset, so the montage
	// needs no sections and no next-section wiring of its own to loop.
	const FName FirstSection = ActiveCastMontages.Hold->GetSectionName(0);

	AnimInstance->Montage_SetNextSection(FirstSection, FirstSection, ActiveCastMontages.Hold);
}

void APlayerCharacter::PlayCastMontage(UWandItemData* _Wand, UAttackTypeData* _Attack, ECastSlot _Slot)
{
	if (!IsValid(_Wand) || !IsValid(_Attack)) { return; }

	const FCastMontageSet& Montages = _Attack->CastMontages;

	// The button the notify belongs to. A notify carries nothing with it, so the
	// slot the animation was started for is how PerformSpellCast finds one.
	CastAnimSlot = _Slot;

	if (!Montages.HasCycle())
	{
		// An ability animated in phases started its animation on the press and is
		// still running it. The cast landing partway through is not a moment it
		// animates.
		if (Montages.HasHeldPhase()) { return; }

		PlayActionMontage(_Wand);
		return;
	}

	UAnimInstance* AnimInstance = GetActionAnimInstance();
	if (!IsValid(AnimInstance)) { return; }

	FCastSlotState& State = LocalState(_Slot);

	const float Now = GetWorld()->GetTimeSeconds();

	// A gap long enough for the arm to have come home starts the chain again
	// from the top. Anything shorter continues it, because the hand is still on
	// whichever side the last swing left it — including a press that arrives
	// while the recovery is still playing.
	const bool bFromRest = Now - State.CycleLastSwingTime > Montages.CycleResetSeconds;

	if (bFromRest)
	{
		State.CycleIndex = 0;
	}

	State.CycleLastSwingTime = Now;

	const int32 Step = State.CycleIndex % Montages.Cycle.Num();

	State.CycleIndex = (Step + 1) % Montages.Cycle.Num();

	UAnimMontage* Swing = Montages.Cycle[Step].Swing;
	if (!Swing) { return; }

	ActiveCastMontages = Montages;
	ActiveCycleStep = Step;
	CastPhase = ECastPhase::Swing;

	// A clip authored from the carry pose opens by winding the arm back, which
	// the arm has already done when the chain reaches this step in motion. Only
	// a chain starting fresh plays those frames; a continued one enters past
	// them, at the pose the last swing left behind.
	const float StartTime = bFromRest
		? 0.0f
		: FMath::Clamp(Montages.Cycle[Step].ContinuedStartSeconds, 0.0f, Swing->GetPlayLength());

	const float PlayRate = GetCyclePlayRate(_Attack, Swing, StartTime);

	AnimInstance->Montage_Play(Swing, PlayRate, EMontagePlayReturnType::MontageLength, StartTime);

	// Only the caster runs the chain — every other machine is told which clip to
	// play and plays it, at the same rate and from the same frame so the swing
	// lasts as long there as it does here. The multicast skips the pawn that
	// sent it, so this does not double up on the caster's own screen.
	ServerPlayMontage(Swing, PlayRate, StartTime);

	// The swing blending out with nothing following it is what plays the
	// recovery. Interrupted means the next swing is already going.
	FOnMontageBlendingOutStarted BlendingOut;
	BlendingOut.BindUObject(this, &APlayerCharacter::OnCastMontageBlendOut);

	AnimInstance->Montage_SetBlendingOutDelegate(BlendingOut, Swing);
}

float APlayerCharacter::GetCyclePlayRate(const UAttackTypeData* _Attack, const UAnimMontage* _Swing, float _StartTime) const
{
	if (!IsValid(_Attack) || !_Swing) { return 1.0f; }

	const FCastMontageSet& Montages = _Attack->CastMontages;

	if (!Montages.bScaleCycleToCooldown) { return 1.0f; }

	if (_Attack->Cooldown <= 0.0f) { return 1.0f; }

	// Measured over the part that plays rather than the whole clip. A swing
	// entered partway through has less left to fill the cooldown with, and
	// scaling the whole length would have it finish early by however much was cut.
	const float SwingLength = _Swing->GetPlayLength() - _StartTime;
	if (SwingLength <= 0.0f) { return 1.0f; }

	// The longest blend in among the cycle's swings. Whichever swing follows this
	// one cross-fades over it for that long, so this one is stretched to outlast
	// the cooldown by it and still carries weight when the next arrives.
	float Overlap = 0.0f;

	for (const FCastSwingStep& Step : Montages.Cycle)
	{
		if (Step.Swing)
		{
			Overlap = FMath::Max(Overlap, Step.Swing->BlendIn.GetBlendTime());
		}
	}

	Overlap = FMath::Min(Overlap, _Attack->Cooldown);

	// Stretched to the cooldown plus that overlap, so the chain has no dead air
	// between swings. Outside the bounds the clip keeps its own speed and the
	// seam shows instead.
	return FMath::Clamp(SwingLength / (_Attack->Cooldown + Overlap), Montages.MinCyclePlayRate, Montages.MaxCyclePlayRate);
}

void APlayerCharacter::PlayCastRecover()
{
	// The button is still down, so the chain is not over — the cooldown is
	// simply not up yet. The swing's own tail covers the gap until the next one
	// blends in over it, where a recovery here would be a return to idle between
	// every pair of swings.
	if (LocalState(CastAnimSlot).bButtonDown)
	{
		CastPhase = ECastPhase::None;
		ActiveCycleStep = INDEX_NONE;
		return;
	}

	UAnimMontage* Recover =
		ActiveCastMontages.Cycle.IsValidIndex(ActiveCycleStep)
			? ActiveCastMontages.Cycle[ActiveCycleStep].Recover
			: nullptr;

	UAnimInstance* AnimInstance = GetActionAnimInstance();

	// Nothing authored for the way out. The swing has already blended back to
	// the carry pose by itself, so the chain is simply over.
	if (!Recover || !IsValid(AnimInstance))
	{
		CastPhase = ECastPhase::None;
		ActiveCycleStep = INDEX_NONE;
		return;
	}

	CastPhase = ECastPhase::Recover;

	// A montage with no animation in it never starts, and the blending out
	// delegate that would clear the phase never fires. Taken as the chain being
	// over, the same as no recovery authored at all.
	if (AnimInstance->Montage_Play(Recover) <= 0.0f)
	{
		CastPhase = ECastPhase::None;
		ActiveCycleStep = INDEX_NONE;
		return;
	}

	ServerPlayMontage(Recover, 1.0f);

	FOnMontageBlendingOutStarted BlendingOut;
	BlendingOut.BindUObject(this, &APlayerCharacter::OnCastMontageBlendOut);

	AnimInstance->Montage_SetBlendingOutDelegate(BlendingOut, Recover);
}

void APlayerCharacter::EndCastAnim()
{
	if (CastPhase == ECastPhase::None) { return; }

	CastPhase = ECastPhase::End;

	UAnimInstance* AnimInstance = GetActionAnimInstance();

	if (!IsValid(AnimInstance))
	{
		CastPhase = ECastPhase::None;
		return;
	}

	// A chain has no release of its own: the swing or the recovery playing is
	// the whole of it, and stopping that is all there is to end.
	if (ActiveCastMontages.HasCycle())
	{
		if (ActiveCastMontages.Cycle.IsValidIndex(ActiveCycleStep))
		{
			const FCastSwingStep& Step = ActiveCastMontages.Cycle[ActiveCycleStep];

			for (UAnimMontage* Montage : { Step.Swing.Get(), Step.Recover.Get() })
			{
				if (Montage && AnimInstance->Montage_IsPlaying(Montage))
				{
					AnimInstance->Montage_Stop(ActiveCastMontages.EndBlendOutTime, Montage);
				}
			}
		}

		CastPhase = ECastPhase::None;
		ActiveCycleStep = INDEX_NONE;
		return;
	}

	// The loop has to be told to stop. It was pointed back at itself, so it
	// would otherwise run until something else took the slot.
	if (ActiveCastMontages.Hold && AnimInstance->Montage_IsPlaying(ActiveCastMontages.Hold))
	{
		AnimInstance->Montage_Stop(ActiveCastMontages.EndBlendOutTime, ActiveCastMontages.Hold);
	}

	if (ActiveCastMontages.Start && AnimInstance->Montage_IsPlaying(ActiveCastMontages.Start))
	{
		AnimInstance->Montage_Stop(ActiveCastMontages.EndBlendOutTime, ActiveCastMontages.Start);
	}

	// Played on every ending, including one that cast nothing. A release below
	// the minimum charge still lowers the staff — skipping it would leave the
	// arms in the wind-up with nothing to bring them out of it.
	if (!ActiveCastMontages.End)
	{
		CastPhase = ECastPhase::None;
		return;
	}

	AnimInstance->Montage_Play(ActiveCastMontages.End);

	FOnMontageBlendingOutStarted BlendingOut;
	BlendingOut.BindUObject(this, &APlayerCharacter::OnCastMontageBlendOut);

	AnimInstance->Montage_SetBlendingOutDelegate(BlendingOut, ActiveCastMontages.End);
}

void APlayerCharacter::OnCastMontageBlendOut(UAnimMontage* _Montage, bool _bInterrupted)
{
	// Interrupted means the next phase is already playing and has already set
	// the phase it wants
	if (_bInterrupted) { return; }

	if (CastPhase == ECastPhase::Start)
	{
		PlayCastHold();
		return;
	}

	// A swing that nothing followed. The chain keeps its index either way — a
	// cast arriving during the recovery interrupts it and continues from the
	// side the hand is on, and only the gap in PlayCastMontage starts it again.
	if (CastPhase == ECastPhase::Swing)
	{
		PlayCastRecover();
		return;
	}

	if (CastPhase == ECastPhase::Recover)
	{
		CastPhase = ECastPhase::None;
		ActiveCycleStep = INDEX_NONE;
		return;
	}

	if (CastPhase == ECastPhase::End)
	{
		CastPhase = ECastPhase::None;
	}
}

void APlayerCharacter::SwingTool(UToolItemData* _Tool)
{
	if (!IsValid(_Tool)) { return; }

	//
	// Animation
	//

	UAnimInstance* AnimInstance = GetActionAnimInstance();
	UAnimMontage* Montage = GetActionMontage(_Tool);

	// One swing at a time. Clicking again mid-montage would restart it from the
	// top and put a second hit notify in front of the one already coming. Once
	// the tool's recovery time has passed, the hit is behind it and only the
	// tail is left (the fists' guard), so a new swing may cut that short.
	const double Now = GetWorld()->GetTimeSeconds();

	if (IsValid(AnimInstance) && Montage && AnimInstance->Montage_IsPlaying(Montage))
	{
		const bool bRecovered = _Tool->RecoveryTime > 0.0f
			&& LastSwingStartTime >= 0.0
			&& Now - LastSwingStartTime >= _Tool->RecoveryTime;

		if (!bRecovered) { return; }
	}

	LastSwingStartTime = Now;

	PlayActionMontage(_Tool);

	// Sound
	SoundReplicationComponent->PlaySoundAtLocation(_Tool->SwingSound, SoundPlayLocation->GetComponentLocation());

	// The hit itself waits for the montage's notify, so it lands on the frame
	// the axe reaches the tree. A tool with no montage has no notify coming, so
	// it connects as it's thrown instead of never.
	if (!Montage)
	{
		PerformToolHit();
	}
}

void APlayerCharacter::PerformToolHit()
{
	// Every machine runs the montage, so every machine reaches this. Only the
	// one that swung has a camera worth tracing from — the damage behind it is
	// a server RPC either way, and letting proxies trace would multiply it.
	if (!IsLocallyControlled()) { return; }

	// A notify carries nothing with it, and the hotbar is what the swing was
	// thrown with anyway. Swapping items mid-swing lands the hit with whatever
	// is in hand when it connects.
	UToolItemData* Tool = GetSwingTool();
	if (!IsValid(Tool)) { return; }

	//
	// Linetrace for whatever the swing reaches
	//

	FVector StartPosition = CameraComponent->GetComponentLocation();
	FVector EndPosition = StartPosition + (CameraComponent->GetForwardVector() * Tool->Reach);

	FHitResult HitResult;
	FCollisionQueryParams QueryParams;

	// The pawn, not its owner. GetOwner() on a player character is the controller,
	// which has no geometry — so this used to ignore nothing, and the swing could
	// stop dead on the player's own third person axe, which hangs off the hand
	// socket right where a downward trace goes.
	QueryParams.AddIgnoredActor(this);

	// Line trace to find placement location
	GetWorld()->LineTraceSingleByChannel(
		HitResult,
		StartPosition,
		EndPosition,
		ECC_Visibility,
		QueryParams
	);

	// Return if hit nothing
	if (!HitResult.bBlockingHit) { UE_LOG(LogTemp, Warning, TEXT("Hit Nothing")); return; }

	// Names what the swing actually landed on. The failure modes here all look
	// identical from inside the game — the swing sound plays either way — so this
	// is the difference between "out of reach", "hit the wrong actor" and "hit
	// the right actor and the server said no".
	UE_LOG(LogTemp, Log, TEXT("PerformToolHit: hit %s (%s) on component %s, %.0fcm from the camera"),
		*GetNameSafe(HitResult.GetActor()),
		HitResult.GetActor() ? *HitResult.GetActor()->GetClass()->GetName() : TEXT("none"),
		*GetNameSafe(HitResult.GetComponent()),
		HitResult.Distance);

	AActor* HitActor = HitResult.GetActor();

	// A spent node still stands for a few seconds while it falls. It is not
	// hittable in that time and the server would refuse the swing anyway, so
	// this is only here to keep it from making a sound.
	if (const AResourceNode* Node = Cast<AResourceNode>(HitActor))
	{
		if (Node->IsDepleted()) { return; }
	}

	UHealthComponent* TargetHealth = IsValid(HitActor)
		? HitActor->FindComponentByClass<UHealthComponent>()
		: nullptr;

	// Something that can be worked down or fought. Checked ahead of the foliage
	// branch below, because plenty of things that are not foliage are drawn from
	// instanced meshes — a building piece, a placed prop — and testing the
	// component first would route swings at them into the swap and never damage
	// anything.
	if (IsValid(TargetHealth))
	{
		const UHarvestableComponent* Harvestable = HitActor->FindComponentByClass<UHarvestableComponent>();

		// What was struck, as the tools understand it. Drives the impact sound
		// here and the gather rate on the server, both off the one tag.
		const FGameplayTag ResourceType = ResolveImpactTag(HitActor);

		// Which of the two sounds, decided from this machine's copy of the pool.
		// That copy can be a net update behind the server's, so worst case the
		// last blow sounds like an ordinary one — not worth a round trip, and
		// waiting for the server would put a delay on every swing.
		//
		// Scaled by the gather rate, or a pickaxe tapping at a tree would
		// announce every swing as the one that fells it.
		const bool bWillDeplete = Harvestable != nullptr
			&& TargetHealth->GetHealth() <= Tool->Damage * Tool->GetGatherRate(ResourceType);

		if (bWillDeplete && Tool->FellingSound)
		{
			SoundReplicationComponent->PlaySoundAtLocation(Tool->FellingSound,
				SoundPlayLocation->GetComponentLocation());
		}
		else
		{
			PlayToolImpactSound(Tool, ResourceType);
		}

		// Thrown here rather than waiting on the server, so the chips leave the
		// trunk on the frame the axe meets it. The server's copy goes to
		// everyone else.
		if (Harvestable != nullptr)
		{
			SpawnToolImpactEffect(ResourceType, HitResult.ImpactPoint, HitResult.ImpactNormal);
		}

		Server_ToolHit(HitActor, HitResult.ImpactPoint);
		return;
	}

	// A painted instance has no actor to hit yet, so the server is asked to
	// stand one up and put this swing into it
	if (UInstancedStaticMeshComponent* FoliageComponent =
		Cast<UInstancedStaticMeshComponent>(HitResult.GetComponent()))
	{
		// The material is not known until the node exists, so the first swing at
		// a painted tree gets the tool's plain hit sound and every swing after
		// it gets the wood one
		PlayToolImpactSound(Tool, FGameplayTag::EmptyTag);

		Server_ToolHitFoliage(FoliageComponent, HitResult.Item, HitResult.ImpactPoint);
		return;
	}

	// Nothing to take down. The ground, a rock face that is only scenery —
	// swinging at it is a sound and nothing more.
	PlayToolImpactSound(Tool, ResolveImpactTag(HitActor));
}

FGameplayTag APlayerCharacter::ResolveImpactTag(const AActor* _Target)
{
	if (!IsValid(_Target)) { return FGameplayTag::EmptyTag; }

	// A node names its own material, which is the case the tools actually tune
	// against. Returned even when it is unset, because this has to agree with
	// what ApplyToolHitToActor keys the gather rate off on the server — falling
	// through to Flesh for an untagged node would have the two disagree about
	// how many swings are left and pick the wrong sound for the last one.
	if (const UHarvestableComponent* Harvestable = _Target->FindComponentByClass<UHarvestableComponent>())
	{
		return Harvestable->GetResourceType();
	}

	// Something alive but with nothing in it worth gathering. Only ever used for
	// the sound — a swing at a player or a bear is combat, and combat damage is
	// not scaled by a gather rate.
	if (_Target->FindComponentByClass<UHealthComponent>())
	{
		return FGameplayTag::RequestGameplayTag(TEXT("Harvest.Flesh"), /*ErrorIfNotFound=*/ false);
	}

	return FGameplayTag::RequestGameplayTag(TEXT("Harvest.Ground"), /*ErrorIfNotFound=*/ false);
}

void APlayerCharacter::Multicast_ToolImpactEffect_Implementation(FVector_NetQuantize _ImpactPoint,
	FGameplayTag _ResourceType, bool _bSwingerSpawnedEffect)
{
	// Nobody is looking on a dedicated server
	if (GetNetMode() == NM_DedicatedServer) { return; }

	if (_bSwingerSpawnedEffect && IsLocallyControlled()) { return; }

	// The swinger is on the side of the node the chips come off
	const FVector TowardSwinger = (GetActorLocation() - _ImpactPoint).GetSafeNormal();

	SpawnToolImpactEffect(_ResourceType, _ImpactPoint, TowardSwinger);
}

void APlayerCharacter::SpawnToolImpactEffect(FGameplayTag _ResourceType, const FVector& _Location, const FVector& _Normal)
{
	const TSoftObjectPtr<UNiagaraSystem>* Entry = UHarvestSettings::Get().ImpactEffects.Find(_ResourceType);
	if (!Entry) { return; }

	// Loaded on first use. There are two of these and each is small.
	UNiagaraSystem* Effect = Entry->LoadSynchronous();
	if (!IsValid(Effect)) { return; }

	UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		GetWorld(),
		Effect,
		_Location,
		_Normal.Rotation(),
		FVector(1.0f),
		/*bAutoDestroy=*/ true,
		/*bAutoActivate=*/ true,
		ENCPoolMethod::AutoRelease);
}

void APlayerCharacter::PlayToolImpactSound(const UToolItemData* _Tool, FGameplayTag _ResourceType)
{
	if (!IsValid(_Tool) || !IsValid(SoundReplicationComponent) || !IsValid(SoundPlayLocation)) { return; }

	// Falls back to the tool's single hit sound, so a tool with an empty impact
	// map sounds exactly as it does today
	if (USoundBase* ImpactSound = _Tool->GetImpactSound(_ResourceType))
	{
		SoundReplicationComponent->PlaySoundAtLocation(ImpactSound, SoundPlayLocation->GetComponentLocation());
	}
}

void APlayerCharacter::FireWeapon(UWeaponTypeData* _Weapon)
{
	if (!IsValid(_Weapon)) { return; }

	//
	// Animation
	//

	PlayActionMontage(_Weapon);

	//
	// Linetrace for shooting
	//

	// From the camera rather than down the barrel. In first person the body's
	// rifle is hidden from the owner and lags the view, so tracing from it
	// sends the shot somewhere the player isn't looking.
	FVector StartPosition = CameraComponent->GetComponentLocation();
	FVector EndPosition = StartPosition + (CameraComponent->GetForwardVector() * _Weapon->Range);

	FHitResult HitResult;
	FCollisionQueryParams QueryParams;

	// The pawn, not its owner — see the note in PerformToolHit. A shot could stop
	// on the player's own third person rifle.
	QueryParams.AddIgnoredActor(this);

	// Line trace to find placement location
	GetWorld()->LineTraceSingleByChannel(
		HitResult,
		StartPosition,
		EndPosition,
		ECC_Visibility,
		QueryParams
	);

	if (HitResult.bBlockingHit)
	{
		// Anything carrying health is a target, rather than one named class.
		// The server checks the reach and applies the damage — see
		// Server_ShootActor.
		AActor* HitActor = HitResult.GetActor();

		if (IsValid(HitActor) && HitActor->FindComponentByClass<UHealthComponent>())
		{
			Server_ShootActor(HitActor);
		}


		// Impact effect
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			HitParticleEffect,
			HitResult.ImpactPoint,
			HitResult.Normal.Rotation(),
			FVector(5.0f),
			true,
			true,
			ENCPoolMethod::AutoRelease,
			true
		);

		// Impact sound
		SoundReplicationComponent->PlaySoundAtLocation(TempImpactSound, HitResult.ImpactPoint);
	}

	// Flash effect
	MuzzleFlash->Activate();

	// Shot sound
	SoundReplicationComponent->PlaySoundAtLocation(_Weapon->FireSound, SoundPlayLocation->GetComponentLocation());
}

AActor* APlayerCharacter::FindInteractableInView() const
{
	// The trace has to run against the camera the player is actually looking
	// through, which only exists on the machine driving it
	if (!IsLocallyControlled() || !IsValid(CameraComponent)) { return nullptr; }

	// A dead player is looking at the world through the death screen. Nothing
	// in front of the camera is in reach, so nothing is offered.
	if (bIsDead) { return nullptr; }

	const UWorld* World = GetWorld();
	if (!IsValid(World)) { return nullptr; }

	const FVector StartPosition = CameraComponent->GetComponentLocation();
	const FVector EndPosition = StartPosition + (CameraComponent->GetForwardVector() * InteractionRange);

	FHitResult HitResult;
	FCollisionQueryParams QueryParams;

	// Ignores player
	QueryParams.AddIgnoredActor(this);

	World->LineTraceSingleByChannel(
		HitResult,
		StartPosition,
		EndPosition,
		ECC_Visibility,
		QueryParams
	);

	AActor* HitActor = HitResult.GetActor();
	if (!IsValid(HitActor) || !HitActor->Implements<UInteractionInterface>()) { return nullptr; }

	return HitActor;
}

void APlayerCharacter::TryInteract()
{
	AActor* Target = FindInteractableInView();
	if (!IsValid(Target)) { return; }

	// Nothing happens locally. Whatever this is, the server owns it — we've
	// only worked out what the player is pointing at.
	Server_Interact(Target);
}

bool APlayerCharacter::Server_Interact_Validate(AActor* _Target)
{
	// Only structurally impossible requests are rejected here — a false return
	// disconnects the client. Out of reach is an ordinary miss, so it's handled
	// in the implementation, which can just ignore it.
	return true;
}

void APlayerCharacter::Server_Interact_Implementation(AActor* _Target)
{
	// Checked here rather than only in TryInteract, since the trace that chose
	// the target ran on the client and a dead player looting a chest through
	// the death screen would otherwise be a client-side decision.
	if (bIsDead) { return; }

	if (!IsValid(_Target) || !_Target->Implements<UInteractionInterface>()) { return; }

	// The client chose the target, so the reach is measured again here. Actor
	// to actor rather than a repeat of the trace — the server's copy of the
	// camera lags the client's, and a trace from it would miss fair interacts.
	const float ReachSquared = FMath::Square(InteractionRange + InteractionRangeTolerance);

	if (FVector::DistSquared(GetActorLocation(), _Target->GetActorLocation()) > ReachSquared) { return; }

	IInteractionInterface::Execute_OnInteract(_Target, this);
}

bool APlayerCharacter::Server_ToolHit_Validate(AActor* _Target, FVector_NetQuantize _ImpactPoint)
{
	// Only structurally impossible requests are rejected here — a false return
	// disconnects the client. Out of reach is an ordinary miss.
	return true;
}

void APlayerCharacter::Server_ToolHit_Implementation(AActor* _Target, FVector_NetQuantize _ImpactPoint)
{
	if (!IsValid(_Target) || _Target == this) { return; }

	// Read from the server's own hotbar. Trusting a tool sent up from the client
	// would let it name any damage number it liked — and on a node the damage
	// number is the payout.
	UToolItemData* Tool = GetSwingTool();

	if (!Tool) { return; }

	ApplyToolHitToActor(_Target, Tool, _ImpactPoint);
}

bool APlayerCharacter::Server_ToolHitFoliage_Validate(UInstancedStaticMeshComponent* _FoliageComponent,
	int32 _FoliageInstanceIndex, FVector_NetQuantize _ImpactPoint)
{
	return true;
}

void APlayerCharacter::Server_ToolHitFoliage_Implementation(UInstancedStaticMeshComponent* _FoliageComponent,
	int32 _FoliageInstanceIndex, FVector_NetQuantize _ImpactPoint)
{
	if (!IsValid(_FoliageComponent) || _FoliageInstanceIndex == INDEX_NONE) { return; }

	UToolItemData* Tool = GetSwingTool();

	if (!Tool) { return; }

	AResourceNode* Node = StandUpFoliageNode(_FoliageComponent, _FoliageInstanceIndex, Tool->Reach);
	if (!IsValid(Node)) { return; }

	// The swing that stood it up counts. Without this the first blow on every
	// painted tree does nothing but spawn it, and the player pays a swing for
	// no wood.
	//
	// The swinger threw no chips for it, not knowing yet what it was made of,
	// so they take the server's copy along with everyone else.
	ApplyToolHitToActor(Node, Tool, _ImpactPoint, /*_bSwingerSpawnedEffect=*/ false);
}

AResourceNode* APlayerCharacter::StandUpFoliageNode(UInstancedStaticMeshComponent* _FoliageComponent,
	int32 _FoliageInstanceIndex, float _Reach)
{
	if (!HasAuthority() || !IsValid(_FoliageComponent) || _FoliageInstanceIndex == INDEX_NONE) { return nullptr; }

	UWorld* World = GetWorld();
	if (!IsValid(World)) { return nullptr; }

	UResourceRespawnSubsystem* Respawns = World->GetSubsystem<UResourceRespawnSubsystem>();
	if (!IsValid(Respawns)) { return nullptr; }

	// Anything painted and not named in the harvest settings is scenery. Grass
	// and rubble take the swing and give nothing back.
	const TSubclassOf<AResourceNode> NodeClass = Respawns->ResolveNodeClass(_FoliageComponent);
	if (NodeClass == nullptr) { return nullptr; }

	if (_Reach >= 0.0f)
	{
		// The reach is checked against the instance, because the node it becomes
		// does not exist yet. Measured to the instance's bounds rather than its
		// origin, on the same terms as ApplyToolHitToActor: a painted tree's origin
		// is at its base and the player's is at their waist, so origin to origin
		// spends most of the allowance on the height difference alone.
		FTransform InstanceTransform;
		if (!_FoliageComponent->GetInstanceTransform(_FoliageInstanceIndex, InstanceTransform,
			/*bWorldSpace=*/ true))
		{
			return nullptr;
		}

		const UStaticMesh* InstancedMesh = _FoliageComponent->GetStaticMesh();
		if (InstancedMesh == nullptr) { return nullptr; }

		const float ReachSquared = FMath::Square(_Reach + InteractionRangeTolerance);
		const FBox InstanceBounds = InstancedMesh->GetBounds().GetBox().TransformBy(InstanceTransform);

		if (InstanceBounds.ComputeSquaredDistanceToPoint(GetActorLocation()) > ReachSquared) { return nullptr; }
	}

	AActor* SpawnedNode = Respawns->ReplaceFoliageInstance(_FoliageComponent, _FoliageInstanceIndex, NodeClass);

	AResourceNode* Node = Cast<AResourceNode>(SpawnedNode);
	if (!IsValid(Node)) { return nullptr; }

	// So the node can hand the instance back when it goes, rather than leaving
	// a hole in the foliage where it stood
	Node->SetFoliageOrigin(_FoliageComponent, _FoliageInstanceIndex);

	return Node;
}

void APlayerCharacter::HarvestNode(AActor* _Target, UHarvestableComponent* _Harvestable, float _Damage,
	const FVector& _ImpactPoint, bool _bSwingerSpawnedEffect)
{
	if (!HasAuthority() || !IsValid(_Target) || !IsValid(_Harvestable) || _Damage <= 0.0f) { return; }

	float SweetSpotMulti = 1.f;
	if (AResourceNode* ResourceNode = Cast<AResourceNode>(_Target))
	{
		SweetSpotMulti = ResourceNode->ProcessSweetSpot(this, _ImpactPoint);
	}

	_Harvestable->ApplyHarvestHit(_Damage * SweetSpotMulti, this);

	// Asked here so a material with no effect costs no message at all
	const FGameplayTag ResourceType = _Harvestable->GetResourceType();
	if (UHarvestSettings::Get().ImpactEffects.Contains(ResourceType))
	{
		Multicast_ToolImpactEffect(_ImpactPoint, ResourceType, _bSwingerSpawnedEffect);
	}
}

void APlayerCharacter::ApplyToolHitToActor(AActor* _Target, UToolItemData* _Tool, const FVector& _ImpactPoint,
                                           bool _bSwingerSpawnedEffect)
{
	if (!IsValid(_Target) || !IsValid(_Tool)) { return; }

	// The client chose the target a round trip ago, so the reach is measured
	// again here — actor to actor rather than a repeat of the trace, since the
	// server's camera lags the client's and a re-traced swing would miss fair
	// hits.
	//
	// Measured to the target's bounds rather than its origin. A standing
	// player's origin is at their waist and an animal's is on the floor beneath
	// a body that may be metres long, so origin to origin spends the whole
	// allowance on the height difference before anyone has moved — a bear can be
	// visibly under the axe and still fail the check.
	const float ReachSquared = FMath::Square(_Tool->Reach + InteractionRangeTolerance);
	const FBox TargetBounds = _Target->GetComponentsBoundingBox(/*bNonColliding=*/ true);

	if (TargetBounds.ComputeSquaredDistanceToPoint(GetActorLocation()) > ReachSquared) { return; }

	UHealthComponent* TargetHealth = _Target->FindComponentByClass<UHealthComponent>();
	if (!IsValid(TargetHealth)) { return; }

	// Branching on what the target carries rather than on what it is. A node is
	// worked for what it is made of; anything else with a pool is fought. This
	// is the whole of what the three separate chop, butcher and hit RPCs used to
	// disagree about, and it is why a rock needed no code here to be minable.
	if (UHarvestableComponent* Harvestable = _Target->FindComponentByClass<UHarvestableComponent>())
	{
		// A tool is deliberately good at one material and poor at the rest. The
		// rate only changes how many swings this takes: the yield is paid out
		// against how far down the pool has gone, so a pickaxe on a tree spends
		// seven times the swings and collects exactly the same wood.
		const float GatherRate = _Tool->GetGatherRate(Harvestable->GetResourceType());
		if (GatherRate <= 0.0f) { return; }

		HarvestNode(_Target, Harvestable, _Tool->Damage * GatherRate, _ImpactPoint, _bSwingerSpawnedEffect);
		return;
	}

	// Building pieces and deployables take the tool's structure damage
	if (_Target->IsA<ABuildingPiece>() || _Target->FindComponentByClass<UDeployableComponent>() != nullptr)
	{
		TargetHealth->DamageActor(_Tool->StructureDamage, this);
		return;
	}

	// Separate from Damage because a tool is a poor weapon on purpose — it
	// should fell a tree in a few swings and still lose a fight against magic
	TargetHealth->DamageActor(_Tool->CombatDamage, this);
}

bool APlayerCharacter::Server_ShootActor_Validate(AActor* _Target)
{
	return true;
}

void APlayerCharacter::Server_ShootActor_Implementation(AActor* _Target)
{
	if (!IsValid(_Target)) { return; }

	// A shot that came back to whoever fired it isn't one
	if (_Target == this) { return; }

	UWeaponTypeData* Weapon = GetEquippedWeapon();
	if (!Weapon) { return; }

	// Loose by the standards of the axe check — a rifle reaches most of the
	// map, so this only rejects a target the client couldn't have seen at all
	const float RangeSquared = FMath::Square(Weapon->Range + InteractionRangeTolerance);

	if (FVector::DistSquared(GetActorLocation(), _Target->GetActorLocation()) > RangeSquared) { return; }

	// Whatever carries health takes the damage, rather than one named class.
	// Animals, other players and anything that grows a health component later
	// all arrive here on the same path — UVitalsComponent is a UHealthComponent,
	// so a player is already a valid target without anything being added.
	if (UHealthComponent* TargetHealth = _Target->FindComponentByClass<UHealthComponent>())
	{
		TargetHealth->DamageActor(Weapon->BaseDamage, this);
	}
}

//
// Magic
//

UWandItemData* APlayerCharacter::GetEquippedWand() const
{
	return IsValid(EquipmentComponent)
		? Cast<UWandItemData>(EquipmentComponent->GetActiveEquippable())
		: nullptr;
}

UAttackTypeData* APlayerCharacter::GetCastAttack(ECastSlot _Slot) const
{
	const UWandItemData* Wand = GetEquippedWand();
	if (!Wand) { return nullptr; }

	if (_Slot == ECastSlot::Secondary) { return Wand->SecondaryAttackType; }

	const int32 ActiveSlot = IsValid(HotbarComponent) ? HotbarComponent->GetActiveSlotIndex() : INDEX_NONE;

	// A choice is only good for the weapon it was made with. One left behind
	// for a weapon that no longer lists it is passed over rather than cast.
	for (const FHotbarSpellChoice& Choice : HotbarSpellChoices)
	{
		if (Choice.SlotIndex == ActiveSlot && Wand->CanCastPrimary(Choice.Attack))
		{
			return Choice.Attack;
		}
	}

	return Wand->GetDefaultPrimaryAttack();
}

bool APlayerCharacter::CanAffordCast(const UAttackTypeData* _Attack) const
{
	return IsValid(_Attack)
		&& IsValid(_Attack->CostRune)
		&& CountCarriedRunes(_Attack->CostRune) >= _Attack->RuneCost;
}

void APlayerCharacter::SelectPrimaryAttack(UAttackTypeData* _Attack)
{
	const UWandItemData* Wand = GetEquippedWand();
	if (!Wand || !Wand->CanCastPrimary(_Attack)) { return; }

	// A wind-up or a shield started as one spell cannot finish as another
	if (bCastSustained) { return; }

	if (!IsValid(HotbarComponent)) { return; }

	SetHotbarSpellChoice(HotbarComponent->GetActiveSlotIndex(), _Attack);

	if (!HasAuthority())
	{
		Server_SelectPrimaryAttack(_Attack);
	}
}

bool APlayerCharacter::Server_SelectPrimaryAttack_Validate(UAttackTypeData* _Attack)
{
	return true;
}

void APlayerCharacter::Server_SelectPrimaryAttack_Implementation(UAttackTypeData* _Attack)
{
	// Checked against the server's own copy of the weapon in hand. A spell that
	// weapon does not list is refused, however it was asked for.
	const UWandItemData* Wand = GetEquippedWand();
	if (!Wand || !Wand->CanCastPrimary(_Attack)) { return; }

	if (bCastSustained || !IsValid(HotbarComponent)) { return; }

	SetHotbarSpellChoice(HotbarComponent->GetActiveSlotIndex(), _Attack);
}

void APlayerCharacter::SetHotbarSpellChoice(int32 _SlotIndex, UAttackTypeData* _Attack)
{
	if (_SlotIndex == INDEX_NONE) { return; }

	FHotbarSpellChoice* Existing = HotbarSpellChoices.FindByPredicate(
		[_SlotIndex](const FHotbarSpellChoice& Choice) { return Choice.SlotIndex == _SlotIndex; });

	if (!Existing)
	{
		Existing = &HotbarSpellChoices.AddDefaulted_GetRef();
		Existing->SlotIndex = _SlotIndex;
	}

	Existing->Attack = _Attack;

	// An OnRep never runs on the machine that made the change
	OnSpellSelectionChanged.Broadcast();
}

void APlayerCharacter::HandleHotbarSlotChanged(int32 _SlotIndex)
{
	const int32 CountBefore = HotbarSpellChoices.Num();

	if (_SlotIndex == INDEX_NONE)
	{
		HotbarSpellChoices.Reset();
	}
	else
	{
		HotbarSpellChoices.RemoveAll([_SlotIndex](const FHotbarSpellChoice& Choice) { return Choice.SlotIndex == _SlotIndex; });
	}

	if (HotbarSpellChoices.Num() != CountBefore)
	{
		OnSpellSelectionChanged.Broadcast();
	}
}

void APlayerCharacter::OnRep_HotbarSpellChoices()
{
	OnSpellSelectionChanged.Broadcast();
}

int32 APlayerCharacter::CountCarriedRunes(const URuneItemData* _Rune) const
{
	return CountCarriedItem(_Rune);
}

bool APlayerCharacter::SpendRunes(URuneItemData* _Rune, int32 _Count)
{
	return SpendCarriedItem(_Rune, _Count);
}

int32 APlayerCharacter::CountCarriedItem(const UItemDefinition* _ItemDef) const
{
	if (!IsValid(_ItemDef)) { return 0; }

	int32 Count = 0;

	if (IsValid(HotbarComponent)) { Count += HotbarComponent->GetItemCount(_ItemDef); }
	if (IsValid(InventoryComponent)) { Count += InventoryComponent->GetItemCount(_ItemDef); }

	return Count;
}

bool APlayerCharacter::SpendCarriedItem(UItemDefinition* _ItemDef, int32 _Count)
{
	if (!IsValid(_ItemDef) || _Count <= 0) { return false; }

	// Checked across both before either is touched. Each component's own
	// ConsumeItem is all or nothing, but a cost split across the two could
	// still take from one and then fail on the other without this.
	if (CountCarriedItem(_ItemDef) < _Count) { return false; }

	int32 Remaining = _Count;

	// Backpack first, so the stack on the hotbar — the one the player is
	// watching — is the last to run out
	if (IsValid(InventoryComponent))
	{
		const int32 FromBackpack = FMath::Min(Remaining, InventoryComponent->GetItemCount(_ItemDef));

		if (FromBackpack > 0 && InventoryComponent->ConsumeItem(_ItemDef, FromBackpack))
		{
			Remaining -= FromBackpack;
		}
	}

	if (Remaining > 0 && IsValid(HotbarComponent))
	{
		const int32 FromHotbar = FMath::Min(Remaining, HotbarComponent->GetItemCount(_ItemDef));

		if (FromHotbar > 0 && HotbarComponent->ConsumeItem(_ItemDef, FromHotbar))
		{
			Remaining -= FromHotbar;
		}
	}

	return Remaining <= 0;
}

bool APlayerCharacter::IsCastOffCooldown(float _LastCastTime, float _Cooldown) const
{
	const UWorld* World = GetWorld();
	if (!World) { return false; }

	return (World->GetTimeSeconds() - _LastCastTime) >= _Cooldown;
}

void APlayerCharacter::PlayCastFizzle(const UAttackTypeData* _Attack) const
{
	if (!IsLocallyControlled()) { return; }

	if (!IsValid(_Attack) || !IsValid(_Attack->Feedback.FizzleSound)) { return; }

	UGameplayStatics::PlaySoundAtLocation(this, _Attack->Feedback.FizzleSound, GetActorLocation());
}

void APlayerCharacter::PlayCastFeedback(UWandItemData* _Wand, UAttackTypeData* _Attack, ECastSlot _Slot, float _ChargeAlpha)
{
	if (!IsValid(_Wand) || !IsValid(_Attack)) { return; }

	PlayCastMontage(_Wand, _Attack, _Slot);

	PlayCastEffects(_Attack);

	PlayCastCameraKick(_Attack, _ChargeAlpha);
}

void APlayerCharacter::PlayCastCameraKick(UAttackTypeData* _Attack, float _ChargeAlpha)
{
	if (!IsLocallyControlled() || !IsValid(_Attack)) { return; }

	const FCastFeedback& Feedback = _Attack->Feedback;

	if (Feedback.CastCameraShake && OptionsShakeScale > 0.0f)
	{
		if (APlayerCameraManager* CameraManager = GetLocalCameraManager())
		{
			const float ShakeScale = FMath::Lerp(1.0f, Feedback.FullChargeCastShakeScale, _ChargeAlpha) * OptionsShakeScale;

			CameraManager->StartCameraShake(Feedback.CastCameraShake, ShakeScale);
		}
	}

	// Replaces whatever the wind-up's zoom had reached rather than adding to
	// it, so the view jumps from closed in to wide in one frame and
	// UpdateChargeFeedback settles it back from there. An uncharged cast
	// leaves the offset alone.
	if (_ChargeAlpha > 0.0f)
	{
		CastFOVOffset = Feedback.FullChargeFOVKick * _ChargeAlpha;
	}

	CastFOVRecoverSpeed = Feedback.FOVRecoverSpeed;
}

APlayerCameraManager* APlayerCharacter::GetLocalCameraManager() const
{
	if (!IsLocallyControlled()) { return nullptr; }

	const APlayerController* PlayerController = Cast<APlayerController>(GetController());

	return IsValid(PlayerController) ? PlayerController->PlayerCameraManager.Get() : nullptr;
}

void APlayerCharacter::UpdateChargeFeedback(float _DeltaTime)
{
	const bool Charging = !bIsDead && IsCharging();

	UAttackTypeData* Attack = Charging ? GetCastAttack(SustainSlot) : nullptr;

	// A wind-up that ended and another that began between two frames never
	// show as a falling edge, so a new start time is a new wind-up too
	const bool NewWindUp = Charging && bChargeFeedbackActive && SustainSinceTime != ChargeFeedbackStartTime;

	if (NewWindUp || (!Charging && bChargeFeedbackActive))
	{
		StopChargeFeedback();
	}

	if (Charging && !bChargeFeedbackActive)
	{
		StartChargeFeedback(Attack);
	}

	const float ChargeAlpha = Charging ? GetChargeAlpha() : 0.0f;

	if (Charging && IsValid(Attack))
	{
		if (IsValid(ChargeAudio) && ChargeAudio->IsPlaying())
		{
			ChargeAudio->SetFloatParameter(Attack->Feedback.ChargeAlphaParameterName, ChargeAlpha);
		}

		// Squared, so the shake is barely there through the early part of the
		// wind-up and builds into the end of it
		if (IsValid(ChargeShakeInstance))
		{
			ChargeShakeInstance->ShakeScale = ChargeAlpha * ChargeAlpha;
		}

		if (!bChargeReadyPlayed && ChargeAlpha >= 1.0f)
		{
			bChargeReadyPlayed = true;

			if (GetNetMode() != NM_DedicatedServer)
			{
				if (IsValid(Attack->Feedback.ChargeReadySound))
				{
					UGameplayStatics::PlaySoundAtLocation(this, Attack->Feedback.ChargeReadySound, GetSoundLocation());
				}

				if (IsValid(ChargeReadyAudio) && IsValid(Attack->Feedback.ChargeReadyLoopSound))
				{
					ChargeReadyAudio->SetSound(Attack->Feedback.ChargeReadyLoopSound);
					ChargeReadyAudio->FadeIn(Attack->Feedback.ChargeReadyLoopFadeInSeconds);
				}
			}

			if (Attack->Feedback.ChargeReadyCameraShake && OptionsShakeScale > 0.0f)
			{
				if (APlayerCameraManager* CameraManager = GetLocalCameraManager())
				{
					CameraManager->StartCameraShake(Attack->Feedback.ChargeReadyCameraShake, OptionsShakeScale);
				}
			}
		}
	}

	if (!IsLocallyControlled()) { return; }

	// The zoom follows the charge directly while it runs. Once it stops, the
	// offset — the zoom left behind by a fizzle, or a release's kick — settles
	// back to nothing.
	if (Charging && IsValid(Attack))
	{
		CastFOVOffset = -Attack->Feedback.ChargeFOVZoom * ChargeAlpha;
		CastFOVRecoverSpeed = Attack->Feedback.FOVRecoverSpeed;
	}
	else if (_DeltaTime > 0.0f)
	{
		CastFOVOffset = FMath::FInterpTo(CastFOVOffset, 0.0f, _DeltaTime, CastFOVRecoverSpeed);
	}
}

void APlayerCharacter::UpdateChargeMovement(float _DeltaTime)
{
	UCoopCharacterMovementComponent* Movement = Cast<UCoopCharacterMovementComponent>(GetCharacterMovement());
	if (!IsValid(Movement)) { return; }

	const bool Charging = !bIsDead && IsCharging();

	// The machine playing this pawn decides what its moves say, a listen server
	// host included
	if (IsLocallyControlled())
	{
		Movement->SetWantsToCharge(Charging);
		return;
	}

	// A remote client's flag arrives in its moves. The server's own record of
	// the wind-up is what the flag is held against.
	if (!HasAuthority()) { return; }

	if (!Charging || Movement->GetWantsToCharge())
	{
		UnflaggedChargeSeconds = 0.0f;
		return;
	}

	UnflaggedChargeSeconds += _DeltaTime;

	if (UnflaggedChargeSeconds > ChargeMovementGraceSeconds)
	{
		UnflaggedChargeSeconds = 0.0f;

		CancelCasts();
	}
}

void APlayerCharacter::StartChargeFeedback(UAttackTypeData* _Attack)
{
	bChargeFeedbackActive = true;
	bChargeReadyPlayed = false;
	ChargeFeedbackStartTime = SustainSinceTime;

	if (!IsValid(_Attack)) { return; }

	const FCastFeedback& Feedback = _Attack->Feedback;

	// Every machine with ears hears the loop, not only the caster's. It is the
	// warning that a staff is about to fire.
	if (GetNetMode() != NM_DedicatedServer && IsValid(ChargeAudio) && IsValid(Feedback.ChargeLoopSound))
	{
		ChargeAudio->SetSound(Feedback.ChargeLoopSound);
		ChargeAudio->SetFloatParameter(Feedback.ChargeAlphaParameterName, 0.0f);
		ChargeAudio->Play();
	}

	if (Feedback.ChargeCameraShake && OptionsShakeScale > 0.0f)
	{
		if (APlayerCameraManager* CameraManager = GetLocalCameraManager())
		{
			ChargeShakeInstance = CameraManager->StartCameraShake(Feedback.ChargeCameraShake, OptionsShakeScale);
		}
	}
}

void APlayerCharacter::StopChargeFeedback()
{
	bChargeFeedbackActive = false;

	if (IsValid(ChargeAudio) && ChargeAudio->IsPlaying())
	{
		ChargeAudio->FadeOut(ChargeAudioFadeOutSeconds, 0.0f);
	}

	if (IsValid(ChargeReadyAudio) && ChargeReadyAudio->IsPlaying())
	{
		ChargeReadyAudio->FadeOut(ChargeAudioFadeOutSeconds, 0.0f);
	}

	if (IsValid(ChargeShakeInstance))
	{
		if (APlayerCameraManager* CameraManager = GetLocalCameraManager())
		{
			CameraManager->StopCameraShake(ChargeShakeInstance, false);
		}
	}

	ChargeShakeInstance = nullptr;
}

void APlayerCharacter::PlayCastEffects(UAttackTypeData* _Attack)
{
	if (!IsValid(_Attack)) { return; }

	const FCastFeedback& Feedback = _Attack->Feedback;

	if (IsValid(Feedback.CastSound) && IsValid(SoundReplicationComponent))
	{
		SoundReplicationComponent->PlaySoundAtLocation(Feedback.CastSound, GetSoundLocation());
	}

	if (!IsValid(Feedback.CastEffect)) { return; }

	// In front of the view rather than at a socket on the wand. The held mesh
	// the caster sees is the first person copy and the one everyone else sees
	// is the body's, and the two sit in different places; the view is the one
	// thing both machines agree on.
	const FVector EffectLocation =
		GetPawnViewLocation() + (GetBaseAimRotation().Vector() * CastEffectDistance);

	UNiagaraComponent* Burst = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		GetWorld(),
		Feedback.CastEffect,
		EffectLocation,
		GetBaseAimRotation(),
		FVector(1.0f),
		true,
		true,
		ENCPoolMethod::AutoRelease,
		true
	);

	// Coloured by the element, so the caster sees what they are about to throw
	// before it exists
	if (IsValid(Burst))
	{
		Burst->SetVariableLinearColor(Feedback.ColourParameterName, _Attack->GetSpellColour());
	}
}

bool APlayerCharacter::TryCast(UWandItemData* _Wand, ECastSlot _Slot)
{
	UAttackTypeData* AttackType = GetCastAttack(_Slot);

	FCastSlotState& State = LocalState(_Slot);

	// A button the weapon grants nothing on, the cooldown still running, or not
	// enough of the spell's rune. They are one thing from where the player is
	// standing — a cast that did not happen.
	const bool CanCast =
		IsValid(AttackType)
		&& IsCastOffCooldown(State.LastCastTime, AttackType->Cooldown)
		&& CanAffordCast(AttackType);

	if (!CanCast) { return false; }

	State.LastCastTime = GetWorld()->GetTimeSeconds();

	// A delivery that waits for its notify is paid for when the animation
	// reaches the frame the spell leaves the hands. The press still goes to the
	// server, because that is what puts a cast on this button for the notify to
	// claim — see PerformSpellCast.
	//
	// Marked rather than refused when one is already pending: a notify that
	// never arrives costs its own cast, where refusing the press would strand
	// the button on a single missed one.
	State.bAwaitingCastNotify = AttackType->bCastOnAnimNotify;

	// Everything from here to the message is feedback, played without waiting
	// for the server's answer — the same way FireWeapon puts the muzzle flash
	// and the report on screen and sends only the damage. The server decides
	// what actually happens; this is what makes the click feel like it landed
	// on the frame it was pressed.
	//
	// A deferred delivery plays its animation here and the rest of its feedback
	// at the notify, so the sound and the burst land with the spell.
	if (State.bAwaitingCastNotify)
	{
		PlayCastMontage(_Wand, AttackType, _Slot);
	}
	else
	{
		PlayCastFeedback(_Wand, AttackType, _Slot);
	}

	Server_BeginCast(_Slot);

	return true;
}

void APlayerCharacter::BeginCast(UWandItemData* _Wand, ECastSlot _Slot)
{
	if (bIsDead || !IsValid(_Wand)) { return; }

	// Raised before anything can refuse the cast, so it is always the release
	// that lowers it and never a path out of here
	LocalState(_Slot).bButtonDown = true;

	UAttackTypeData* AttackType = GetCastAttack(_Slot);

	// A weapon granting nothing on this button has no fizzle of its own to
	// play, so the press does nothing at all
	if (!IsValid(AttackType)) { return; }

	// A delivery that stands on the button raises the state for it whether or
	// not the press itself casts anything. A wind-up spends nothing and pays on
	// the release; a shield pays now and then stands there. Both are animated
	// by the same three montages, and both are asked here only whether they are
	// worth starting.
	if (AttackType->IsSustained())
	{
		FCastSlotState& State = LocalState(_Slot);

		const bool CanStart =
			IsCastOffCooldown(State.LastCastTime, AttackType->Cooldown)
			&& CanAffordCast(AttackType);

		if (!CanStart)
		{
			PlayCastFizzle(AttackType);
			return;
		}

		State.bSustaining = true;
		State.SustainStartTime = GetWorld()->GetTimeSeconds();
		State.bAwaitingCastNotify = AttackType->bCastOnAnimNotify;

		SetCastSustained(true, _Slot);

		// A wind-up is thrown by the release, and a delivery waiting on its
		// notify by the notify. Either way the press has nothing left to do
		// but tell the server the button went down.
		if (AttackType->GetMaxChargeSeconds() > 0.0f || State.bAwaitingCastNotify)
		{
			Server_BeginCast(_Slot);
			return;
		}

		// Everything else goes off on the press and lasts until the release,
		// so it is cast now, on the same path an instant delivery takes.
		if (!TryCast(_Wand, _Slot))
		{
			State.bSustaining = false;

			SetCastSustained(false, _Slot);

			PlayCastFizzle(AttackType);
		}

		return;
	}

	if (!TryCast(_Wand, _Slot))
	{
		PlayCastFizzle(AttackType);
	}
}

void APlayerCharacter::HoldCast(UWandItemData* _Wand, ECastSlot _Slot)
{
	if (bIsDead || !IsValid(_Wand)) { return; }

	const UAttackTypeData* AttackType = GetCastAttack(_Slot);
	if (!IsValid(AttackType)) { return; }

	// A cast that stands on the button started on the press and is running
	// already. Holding the button is the whole of it, so there is nothing to do
	// on the frames it lasts.
	if (AttackType->IsSustained()) { return; }

	if (!AttackType->RepeatsWhileHeld()) { return; }

	// No fizzle on a refusal. Most frames of holding the button are refused by
	// the cooldown, and a fizzle on each of them would be the whole sound of
	// automatic fire.
	TryCast(_Wand, _Slot);
}

void APlayerCharacter::EndCast(UWandItemData* _Wand, ECastSlot _Slot)
{
	// No death check. A button held when the player died still has to be let
	// go of, or the wind-up it started never ends.
	if (!IsValid(_Wand)) { return; }

	FCastSlotState& State = LocalState(_Slot);

	State.bButtonDown = false;

	if (State.bSustaining)
	{
		State.bSustaining = false;
		State.bAwaitingCastNotify = false;

		SetCastSustained(false, _Slot);

		UAttackTypeData* AttackType = GetCastAttack(_Slot);

		// Only a wind-up is thrown by the release. A delivery that went off on
		// the press has already been paid for and already made its noise, and
		// only has to stop.
		if (IsValid(AttackType) && AttackType->GetMaxChargeSeconds() > 0.0f)
		{
			// The local half of what the release throws. How long the wind-up
			// actually ran is the server's measurement — this one only decides
			// whether the caster hears a cast or a fizzle.
			const float HeldSeconds = GetWorld()->GetTimeSeconds() - State.SustainStartTime;

			if (CanAffordCast(AttackType) && HeldSeconds >= AttackType->GetMinChargeSeconds())
			{
				State.LastCastTime = GetWorld()->GetTimeSeconds();

				const float ChargeAlpha = FMath::Clamp(HeldSeconds / AttackType->GetMaxChargeSeconds(), 0.0f, 1.0f);

				PlayCastFeedback(_Wand, AttackType, _Slot, ChargeAlpha);
			}
			else
			{
				PlayCastFizzle(AttackType);
			}
		}
	}

	Server_EndCast(_Slot);
}

bool APlayerCharacter::ServerCast(ECastSlot _Slot, UAttackTypeData* _AttackType, float _ChargeSeconds, bool _bRateAlreadySettled)
{
	if (!IsValid(_AttackType) || !IsValid(_AttackType->CostRune)) { return false; }

	FCastSlotState& State = ServerState(_Slot);

	if (!_bRateAlreadySettled && !IsCastOffCooldown(State.LastCastTime, _AttackType->Cooldown)) { return false; }

	// Paid for before it happens, and nothing is taken from a player who cannot
	// afford the whole cost
	if (!SpendRunes(_AttackType->CostRune, _AttackType->RuneCost)) { return false; }

	if (!_bRateAlreadySettled)
	{
		State.LastCastTime = GetWorld()->GetTimeSeconds();
	}

	_AttackType->Execute(this, _ChargeSeconds);

	return true;
}

void APlayerCharacter::CancelCasts()
{
	// The local half runs everywhere. Every machine is animating the cast, and
	// the one that pressed the button is also holding the state that decides
	// what its next press does.
	for (uint8 SlotIndex = 0; SlotIndex < 2; ++SlotIndex)
	{
		FCastSlotState& State = LocalState(static_cast<ECastSlot>(SlotIndex));

		State.bSustaining = false;
		State.bAwaitingCastNotify = false;
		State.bButtonDown = false;
	}

	EndCastAnim();

	if (!HasAuthority()) { return; }

	SetCastSustained(false, SustainSlot);

	for (uint8 SlotIndex = 0; SlotIndex < 2; ++SlotIndex)
	{
		const ECastSlot Slot = static_cast<ECastSlot>(SlotIndex);

		FCastSlotState& State = ServerState(Slot);

		State.bSustaining = false;
		State.bAwaitingCastNotify = false;

		if (UAttackTypeData* AttackType = GetCastAttack(Slot))
		{
			AttackType->OnRelease(this);
		}
	}
}

void APlayerCharacter::HandleActiveSlotChanged(int32 _NewSlotIndex, int32 _OldSlotIndex)
{
	// The weapon a cast was started with is no longer in the player's hands, so
	// there is nothing left holding it up. The barrier a shield raised comes
	// down on its own — AShieldBarrier::IsStillGranted stops recognising the
	// weapon — and this is the rest of it: the wind-up, the animation and the
	// local state that would otherwise still think a button was down.
	CancelCasts();
}

bool APlayerCharacter::Server_BeginCast_Validate(ECastSlot _Slot)
{
	// Only structurally impossible requests are rejected here — a false return
	// disconnects the client. An unaffordable or too-early cast is ordinary.
	return true;
}

void APlayerCharacter::Server_BeginCast_Implementation(ECastSlot _Slot)
{
	if (bIsDead) { return; }

	// The request named no spell, so there is nothing in it to trust beyond
	// which button was pressed. What that button means is resolved from the
	// server's own copy of this pawn — the weapon from its equipment component,
	// the element from its replicated selection and its own inventory — the
	// same way Server_ToolHit reads the axe from the server's own hotbar.
	UAttackTypeData* AttackType = GetCastAttack(_Slot);
	if (!IsValid(AttackType)) { return; }

	// A wind-up is timed here and nowhere else. A client that could report how
	// long it had charged could report a full charge on the frame it started.
	if (AttackType->IsSustained())
	{
		FCastSlotState& State = ServerState(_Slot);

		State.bSustaining = true;
		State.SustainStartTime = GetWorld()->GetTimeSeconds();
		State.bAwaitingCastNotify = AttackType->bCastOnAnimNotify;

		SetCastSustained(true, _Slot);

		// A wind-up is paid for by the release and a delivery waiting on its
		// notify by Server_SpellCast. Anything else stands from the press, so
		// it is cast now and lasts until the button comes up.
		if (AttackType->GetMaxChargeSeconds() <= 0.0f && !State.bAwaitingCastNotify)
		{
			ServerCast(_Slot, AttackType, 0.0f);
		}

		return;
	}

	// A delivery that goes off on its notify is owed a cast rather than given
	// one.
	//
	// Rate is enforced here rather than at the payoff, because the notify can
	// sit at a different point in each clip of a chain and the gaps between
	// payoffs are then not the gaps between presses. Checking there would refuse
	// a swing whose notify happens to fall earlier than the last one's.
	//
	// The pending mark is set whether or not the cooldown allowed the cast, so a
	// press supersedes a notify that never arrived and the button cannot be
	// stranded by one.
	if (AttackType->bCastOnAnimNotify)
	{
		FCastSlotState& State = ServerState(_Slot);

		const bool OffCooldown = IsCastOffCooldown(State.LastCastTime, AttackType->Cooldown);

		State.bAwaitingCastNotify = OffCooldown;

		if (OffCooldown)
		{
			State.LastCastTime = GetWorld()->GetTimeSeconds();
		}

		return;
	}

	ServerCast(_Slot, AttackType, 0.0f);
}

bool APlayerCharacter::Server_EndCast_Validate(ECastSlot _Slot)
{
	return true;
}

void APlayerCharacter::Server_EndCast_Implementation(ECastSlot _Slot)
{
	UAttackTypeData* AttackType = GetCastAttack(_Slot);
	if (!IsValid(AttackType)) { return; }

	FCastSlotState& State = ServerState(_Slot);

	if (State.bSustaining)
	{
		State.bSustaining = false;
		State.bAwaitingCastNotify = false;

		SetCastSustained(false, _Slot);

		// Only a wind-up is thrown by the release. Anything else standing on
		// this button was paid for when it went up and has nothing left owing.
		if (AttackType->GetMaxChargeSeconds() > 0.0f)
		{
			// Clamped, so holding the button past a full charge is worth
			// exactly a full charge and no more
			const float HeldSeconds = FMath::Min(
				GetWorld()->GetTimeSeconds() - State.SustainStartTime,
				AttackType->GetMaxChargeSeconds());

			if (!bIsDead && HeldSeconds >= AttackType->GetMinChargeSeconds())
			{
				ServerCast(_Slot, AttackType, HeldSeconds);
			}
		}
	}

	// Runs on every release, whether or not anything was cast: a shield comes
	// down on the button coming up, and it was never a cast that was still
	// pending.
	AttackType->OnRelease(this);
}

void APlayerCharacter::PerformSpellCast()
{
	// Every machine runs the wind-up, so every machine reaches this. Only the
	// one that pressed the button has anything to do about it — a dedicated
	// server cannot be relied on to tick the mesh the notify is on, which is
	// why the cast is asked for over the wire rather than run where it fires.
	if (!IsLocallyControlled()) { return; }

	if (!GetEquippedWand()) { return; }

	// A notify carries nothing with it, and the wind-up playing is the one this
	// pawn started, so the button it belongs to is the one the animation is on.
	const ECastSlot Slot = CastAnimSlot;

	FCastSlotState& State = LocalState(Slot);

	// Nothing is waiting on this button: the notify belongs to a montage that is
	// not a deferred cast, or it is the second one in the same animation.
	//
	// Sustain is not asked about. What it stood in for was a cast pending on
	// this button, which is a smaller thing than standing on it and one a swing
	// in a chain needs too.
	if (!State.bAwaitingCastNotify) { return; }

	State.bAwaitingCastNotify = false;

	// A delivery that came through TryCast stamped the cooldown on the press,
	// and press to press is what sets a chain's rhythm. Stamping again here
	// would push every swing out by however late in the clip the notify sits,
	// opening a hole between them that the arm spends in the carry pose.
	//
	// A sustained delivery never went through TryCast, so the notify is the
	// first chance its cooldown has had to start.
	if (State.bSustaining)
	{
		State.LastCastTime = GetWorld()->GetTimeSeconds();
	}

	// The animation is already running — it is the one this notify fired from.
	// What waited for it is the noise and the burst, so they land with the
	// spell rather than with the press that started the gesture.
	if (UAttackTypeData* AttackType = GetCastAttack(Slot))
	{
		PlayCastEffects(AttackType);

		PlayCastCameraKick(AttackType, 0.0f);
	}

	Server_SpellCast(Slot);
}

bool APlayerCharacter::Server_SpellCast_Validate(ECastSlot _Slot)
{
	return true;
}

void APlayerCharacter::Server_SpellCast_Implementation(ECastSlot _Slot)
{
	if (bIsDead) { return; }

	UAttackTypeData* AttackType = GetCastAttack(_Slot);
	if (!IsValid(AttackType)) { return; }

	FCastSlotState& State = ServerState(_Slot);

	// The server's own record of the press is what says a cast is owed. A notify
	// arriving for a button that is owed nothing, or a second one for a cast
	// already paid for, buys nothing.
	if (!State.bAwaitingCastNotify) { return; }

	State.bAwaitingCastNotify = false;

	// A sustained delivery was not rate limited on the press, so its cooldown
	// starts here. Anything else had that settled by Server_BeginCast.
	ServerCast(_Slot, AttackType, 0.0f, !AttackType->IsSustained());
}

void APlayerCharacter::NotifyDeliveryFinished(UAttackTypeData* _Delivery)
{
	if (!HasAuthority() || !IsValid(_Delivery)) { return; }

	for (uint8 SlotIndex = 0; SlotIndex < 2; ++SlotIndex)
	{
		const ECastSlot Slot = static_cast<ECastSlot>(SlotIndex);

		if (GetCastAttack(Slot) != _Delivery) { continue; }

		FCastSlotState& State = ServerState(Slot);

		// The ordinary release lowers the barrier too, and by then this has
		// already run. A delivery that ends twice ends once.
		if (!State.bSustaining) { continue; }

		State.bSustaining = false;
		State.bAwaitingCastNotify = false;

		SetCastSustained(false, Slot);
	}
}

void APlayerCharacter::SetCastSustained(bool _Sustained, ECastSlot _Slot)
{
	if (bCastSustained == _Sustained && SustainSlot == _Slot) { return; }

	bCastSustained = _Sustained;
	SustainSlot = _Slot;

	if (_Sustained)
	{
		SustainSinceTime = GetWorld()->GetTimeSeconds();

		BeginCastAnim(_Slot);
	}
	else
	{
		EndCastAnim();
	}

	// An OnRep never runs on the machine that made the change, so the machine
	// that did is told here. A listen server host is both.
	OnChargingChanged.Broadcast();
}

void APlayerCharacter::OnRep_CastSustained()
{
	if (bCastSustained)
	{
		SustainSinceTime = GetWorld()->GetTimeSeconds();

		BeginCastAnim(SustainSlot);
	}
	else
	{
		EndCastAnim();
	}

	OnChargingChanged.Broadcast();
}

bool APlayerCharacter::IsCharging() const
{
	if (!bCastSustained) { return false; }

	// A shield stands on the same flag without winding anything up. It has no
	// charge to show and nothing to fill a bar with, so it is not charging.
	const UAttackTypeData* AttackType = GetCastAttack(SustainSlot);

	return IsValid(AttackType) && AttackType->GetMaxChargeSeconds() > 0.0f;
}

float APlayerCharacter::GetChargeAlpha() const
{
	if (!bCastSustained) { return 0.0f; }

	const UAttackTypeData* AttackType = GetCastAttack(SustainSlot);
	if (!IsValid(AttackType)) { return 0.0f; }

	const float MaxSeconds = AttackType->GetMaxChargeSeconds();
	if (MaxSeconds <= 0.0f) { return 0.0f; }

	const UWorld* World = GetWorld();
	if (!World) { return 0.0f; }

	return FMath::Clamp((World->GetTimeSeconds() - SustainSinceTime) / MaxSeconds, 0.0f, 1.0f);
}

void APlayerCharacter::StartAiming()
{
	if (IsAiming) { return; }

	// An axe has no sights to look down
	if (!GetEquippedWeapon()) { return; }

	// Set locally first so the local player gets no round trip delay
	IsAiming = true;

	if (!HasAuthority())
	{
		ServerSetAiming(true);
	}
}

void APlayerCharacter::StopAiming()
{
	if (!IsAiming) { return; }

	IsAiming = false;

	if (!HasAuthority())
	{
		ServerSetAiming(false);
	}
}

void APlayerCharacter::ApplyCameraOptions()
{
	const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
	if (Settings == nullptr) { return; }

	OptionsFOVScale = HipFOV > 0.0f ? Settings->Gameplay.FieldOfView / HipFOV : 1.0f;
	OptionsShakeScale = FMath::Clamp(Settings->Gameplay.CameraShake, 0.0f, 1.0f);
}

void APlayerCharacter::ServerSetAiming_Implementation(bool _NewAiming)
{
	IsAiming = _NewAiming;
}

void APlayerCharacter::OnRep_IsAiming()
{
	// Nothing to do — UpdateAim reads IsAiming every frame and the anim
	// instance reads it from there. This exists so the property replicates
	// with a notify if anything later needs to hook the moment it changes.
}

void APlayerCharacter::UpdateAim(float _DeltaTime)
{
	UWeaponTypeData* Weapon = GetEquippedWeapon();

	// Swapping to the axe mid-aim drops the aim, whether or not the button is
	// still held. Without this the player stays zoomed in on nothing.
	if (!Weapon && IsAiming)
	{
		StopAiming();
	}

	const float TargetAlpha = IsAiming ? 1.0f : 0.0f;

	// FInterpTo with a zero delta returns the current value, so BeginPlay's
	// priming call needs the snap
	if (_DeltaTime <= 0.0f)
	{
		AimAlpha = TargetAlpha;
	}
	else
	{
		AimAlpha = FMath::FInterpTo(AimAlpha, TargetAlpha, _DeltaTime, AimInterpSpeed);
	}

	// FOV is the owner's camera only. Simulated proxies have a camera component
	// too and narrowing theirs would do nothing but cost.
	if (IsLocallyControlled() && IsValid(CameraComponent))
	{
		// Only the world's field of view follows the option. The first-person
		// one is the arms' and stays as authored.
		CameraComponent->SetFieldOfView(FMath::Lerp(HipFOV, AimFOV, AimAlpha) * OptionsFOVScale + CastFOVOffset * OptionsShakeScale);
		CameraComponent->FirstPersonFieldOfView = FMath::Lerp(HipFirstPersonFOV, AimFirstPersonFOV, AimAlpha);
	}

	// The arms are not touched here. AimAlpha reaches the anim graph through
	// UPlayerCharacterAnimInstance and the stance's aim pose does the moving, so
	// writing a transform onto the rig would fight the pose for the same bones.
}

void APlayerCharacter::Landed(const FHitResult& Hit)
{
	SoundReplicationComponent->PlaySoundAtLocation(LandSound, GetActorLocation());
}

void APlayerCharacter::ServerPlayMontage_Implementation(UAnimMontage* _Montage, float _PlayRate, float _StartTime)
{
	MulticastPlayMontage(_Montage, _PlayRate, _StartTime);
}

UCameraComponent* APlayerCharacter::GetCamera()
{
	return CameraComponent;
}

USceneComponent* APlayerCharacter::GetVoiceLocationComponent()
{
	return VoiceLocation;
}

USoundAttenuation* APlayerCharacter::GetVoiceAttenuationSettings()
{
	return VoiceAttenuationSettings;
}

UVitalsComponent* APlayerCharacter::GetVitalsComponent()
{
	return VitalsComponent;
}

UPlacementComponent* APlayerCharacter::GetPlacementComponent()
{
	return PlacementComponent;
}

USoundReplicationComponent* APlayerCharacter::GetSoundComponent()
{
	return SoundReplicationComponent;
}

FVector APlayerCharacter::GetSoundLocation()
{
	return SoundPlayLocation->GetComponentLocation();
}

UInventoryComponent* APlayerCharacter::GetInventoryComponent()
{
	return InventoryComponent;
}

UHotbarComponent* APlayerCharacter::GetHotbarComponent()
{
	return HotbarComponent;
}

TArray<UInventoryComponent*, TInlineAllocator<2>> APlayerCharacter::GetStowOrder(const UItemDefinition* _ItemDef) const
{
	TArray<UInventoryComponent*, TInlineAllocator<2>> Order;

	UInventoryComponent* First  = InventoryComponent;
	UInventoryComponent* Second = HotbarComponent;

	if (IsValid(_ItemDef) && _ItemDef->PrefersHotbar())
	{
		Swap(First, Second);
	}

	for (UInventoryComponent* Inventory : { First, Second })
	{
		if (IsValid(Inventory)) { Order.Add(Inventory); }
	}

	return Order;
}

int32 APlayerCharacter::StowItem(UItemDefinition* _ItemDef, int32 _Quantity, bool _bAnnounce)
{
	// The slots replicate down from the server, so a client running this would
	// only move its own copy of numbers the next update overwrites
	if (!HasAuthority() || !IsValid(_ItemDef) || _Quantity <= 0) { return _Quantity; }

	const TArray<UInventoryComponent*, TInlineAllocator<2>> Order = GetStowOrder(_ItemDef);

	int32 Remainder = _Quantity;

	// Stacks on both sides are topped up before an empty slot is used on either
	for (const EStackFill Fill : { EStackFill::TopUpOnly, EStackFill::EmptyOnly })
	{
		for (UInventoryComponent* Inventory : Order)
		{
			if (Remainder <= 0) { break; }

			Inventory->AddItem(_ItemDef, Remainder, Remainder, Fill);
		}
	}

	const int32 Granted = _Quantity - Remainder;

	// A full pack doesn't get to claim a pickup it couldn't take
	if (!_bAnnounce || Granted <= 0) { return Remainder; }

	// Backpack plus hotbar. What the player is carrying is the useful number and
	// it is not what either component reports on its own.
	int32 NewTotal = 0;

	for (const UInventoryComponent* Inventory : Order)
	{
		NewTotal += Inventory->GetItemCount(_ItemDef);
	}

	// Counted on the server at the moment of the grant, so what goes on screen
	// is a snapshot rather than a figure that keeps up with later changes
	if (APlayerCharacterController* PlayerCharacterController = Cast<APlayerCharacterController>(GetController()))
	{
		PlayerCharacterController->Client_ShowPickupNotification(_ItemDef, Granted, NewTotal);
	}

	return Remainder;
}

void APlayerCharacter::TriggerJump()
{
	// If in air don't jump
	if (GetCharacterMovement()->IsFalling()) { return; }

	SoundReplicationComponent->PlaySoundAtLocation(JumpSound, GetActorLocation());

	Jump();
}

void APlayerCharacter::ValidateFPRig(float _AuthoredCameraFOV) const
{
	if (!IsLocallyControlled()) { return; }

	// A HipFOV that disagrees with the camera means the view jumps on frame one,
	// which during a demo reads as a bug rather than a setting.
	if (_AuthoredCameraFOV > 0.0f && !FMath::IsNearlyEqual(_AuthoredCameraFOV, HipFOV, 0.5f))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("APlayerCharacter: HipFOV is %.1f but the camera is authored at %.1f. ")
			TEXT("The view will snap on the first frame — set HipFOV to %.1f."),
			HipFOV, _AuthoredCameraFOV, _AuthoredCameraFOV);
	}

	// An arms mesh with nothing in it can't have sockets, so the check below
	// would only ever report the missing mesh twice
	if (!IsValid(ArmsMesh) || ArmsMesh->GetSkeletalMeshAsset() == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("APlayerCharacter: ArmsMesh has no skeletal mesh set, so there is no first ")
			TEXT("person rig. Held items will have nothing to hang from."));
		return;
	}

	// The failure this catches is invisible rather than obviously wrong:
	// attaching to a socket the skeleton doesn't have silently falls back to
	// the component root, which sits at the rig's feet — so the held item ends
	// up on the floor under the player rather than in their hands.
	if (!ArmsMesh->DoesSocketExist(FPWeaponSocketName))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("APlayerCharacter: the arms skeleton has no socket named '%s'. Held items ")
			TEXT("will attach to the rig's root, down at its feet, instead of its hand. ")
			TEXT("Check the name against the skeleton's socket list."),
			*FPWeaponSocketName.ToString());
	}

	// The camera hangs off this socket, so a skeleton without it drops the view
	// to the component root — down at the rig's feet — rather than leaving it
	// somewhere merely wrong. Worth its own line from the weapon socket check,
	// since this one takes the whole view with it.
	if (!ArmsMesh->DoesSocketExist(CameraHeadSocket))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("APlayerCharacter: the arms skeleton has no socket named '%s', which is where ")
			TEXT("the camera attaches. The view will sit at the rig's feet."),
			*CameraHeadSocket.ToString());
	}

	// The sight socket isn't checked here: which one matters depends on the
	// equipped weapon, and nothing is equipped this early. The ADS debug
	// overlay reports it once a gun is actually in hand.
}

void APlayerCharacter::DrawADSDebug() const
{
	if (!GEngine) { return; }

	// Every PIE client is locally controlled inside its own world, and GEngine's
	// screen messages are one map shared by all of them — so a single set of
	// keys has each client's pawn overwriting the last one to tick, and every
	// viewport then draws whichever won. Spacing the keys by local player gives
	// each client its own rows, and the heading names which is which.
	int32 LocalPlayerIndex = 0;

	if (APlayerController* OwningController = Cast<APlayerController>(GetController()))
	{
		LocalPlayerIndex = FMath::Max(0, UGameplayStatics::GetPlayerControllerID(OwningController));
	}

	// Fixed keys so each line rewrites itself in place instead of scrolling
	const int32 KeyBase = 8100 + (LocalPlayerIndex * 100);
	constexpr float Duration = 0.0f;

	const FColor Heading = FColor::Yellow;
	const FColor Value = FColor::Cyan;

	GEngine->AddOnScreenDebugMessage(KeyBase + 0, Duration, Heading,
		FString::Printf(TEXT("[ADS] P%d  Aiming: %s   Alpha: %.3f"),
			LocalPlayerIndex, IsAiming ? TEXT("YES") : TEXT("no"), AimAlpha));

	const float CurrentFOV = IsValid(CameraComponent) ? CameraComponent->FieldOfView : 0.0f;
	GEngine->AddOnScreenDebugMessage(KeyBase + 1, Duration, Value,
		FString::Printf(TEXT("  FOV   now %.1f    hip %.1f -> aim %.1f   (interp %.1f)"),
			CurrentFOV, HipFOV, AimFOV, AimInterpSpeed));

	// The world lens and the first person lens are separate, and a gun that
	// won't zoom with the scene is this line disagreeing with the one above.
	const float CurrentFPFOV = IsValid(CameraComponent) ? CameraComponent->FirstPersonFieldOfView : 0.0f;
	GEngine->AddOnScreenDebugMessage(KeyBase + 10, Duration, Value,
		FString::Printf(TEXT("  FPFOV now %.1f    hip %.1f -> aim %.1f"),
			CurrentFPFOV, HipFirstPersonFOV, AimFirstPersonFOV));

	// The camera hangs off the arms rig's head, so its relative location is the
	// fixed offset inside that bone and says nothing about where the player's
	// eye ended up. Height above the capsule's bottom is the number that does:
	// it is what the warp rig moves when it places the head, and what decides
	// whether the character feels the right size standing in a doorway.
	if (IsValid(CameraComponent))
	{
		float EyeHeight = 0.0f;

		if (const UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			const float FeetZ = GetActorLocation().Z - Capsule->GetScaledCapsuleHalfHeight();
			EyeHeight = CameraComponent->GetComponentLocation().Z - FeetZ;
		}

		GEngine->AddOnScreenDebugMessage(KeyBase + 9, Duration, Value,
			FString::Printf(TEXT("  CAM   eye %.1f above feet   in head %s   pitch %.1f"),
				EyeHeight,
				*CameraComponent->GetRelativeLocation().ToCompactString(),
				CameraComponent->GetRelativeRotation().Pitch));
	}

	const UWeaponTypeData* Weapon = GetEquippedWeapon();

	// Where the arms actually ended up. The pose owns this now, so it moving
	// while the CAM line above holds still is the aim pose doing its job — and
	// it holding still through an aim is the tell for a stance with no aim pose
	// authored, which looks identical to ADS being broken.
	if (IsValid(ArmsMesh))
	{
		GEngine->AddOnScreenDebugMessage(KeyBase + 4, Duration, Value,
			FString::Printf(TEXT("  ARMS  hand %s from camera"),
				IsValid(CameraComponent) && ArmsMesh->DoesSocketExist(FPWeaponSocketName)
					? *CameraComponent->GetComponentTransform()
						.InverseTransformPosition(ArmsMesh->GetSocketLocation(FPWeaponSocketName))
						.ToCompactString()
					: TEXT("(no socket)")));
	}

	// Live sight error, so the pose can be scrubbed until both numbers read
	// zero rather than judged by eye against the crosshair.
	if (Weapon && IsValid(FPWeaponMesh) && IsValid(CameraComponent)
		&& FPWeaponMesh->DoesSocketExist(Weapon->SightSocketName))
	{
		const FVector SightInCameraSpace = CameraComponent->GetComponentTransform()
			.InverseTransformPosition(FPWeaponMesh->GetSocketLocation(Weapon->SightSocketName));

		const bool OnAxis = FMath::IsNearlyZero(SightInCameraSpace.Y, 0.25f)
			&& FMath::IsNearlyZero(SightInCameraSpace.Z, 0.25f);

		GEngine->AddOnScreenDebugMessage(KeyBase + 6, Duration,
			OnAxis ? FColor::Green : FColor::Orange,
			FString::Printf(TEXT("  SIGHT off-axis  right %+.2f  up %+.2f   (0,0 = on the crosshair)"),
				SightInCameraSpace.Y, SightInCameraSpace.Z));
	}

	// Rig state — answers "why can't I see anything" without leaving PIE
	const bool HasArms = IsValid(ArmsMesh) && ArmsMesh->GetSkeletalMeshAsset() != nullptr;
	const bool HasFPWeapon = IsValid(FPWeaponMesh) && FPWeaponMesh->GetSkeletalMeshAsset() != nullptr;
	const bool HasFPTool = IsValid(FPToolMesh) && FPToolMesh->GetStaticMesh() != nullptr;
	const bool SocketOK = HasArms && ArmsMesh->DoesSocketExist(FPWeaponSocketName);

	GEngine->AddOnScreenDebugMessage(KeyBase + 5, Duration,
		(!HasArms || !SocketOK) ? FColor::Red : FColor::Green,
		FString::Printf(TEXT("  RIG   arms:%s  socket '%s':%s"),
			HasArms ? TEXT("set") : TEXT("EMPTY"),
			*FPWeaponSocketName.ToString(),
			HasArms ? (SocketOK ? TEXT("found") : TEXT("MISSING — items sit at the rig's feet")) : TEXT("n/a")));

	// What the equipment component actually put in the player's hands. Separates
	// "the item never equipped" from "the item equipped but can't be seen".
	const UEquippableItemData* Equipped = IsValid(EquipmentComponent)
		? EquipmentComponent->GetActiveEquippable()
		: nullptr;

	GEngine->AddOnScreenDebugMessage(KeyBase + 7, Duration,
		(Equipped && !HasFPWeapon && !HasFPTool) ? FColor::Red : FColor::Green,
		FString::Printf(TEXT("  HELD  item:%s  fp static:%s  fp skeletal:%s"),
			Equipped ? *Equipped->GetName() : TEXT("none"),
			HasFPTool ? TEXT("set") : TEXT("empty"),
			HasFPWeapon ? TEXT("set") : TEXT("empty")));

	// Where the meshes ended up, which is the tell for a bad socket name — a
	// held item sitting on top of the camera is one that fell back to the root
	if (Equipped && IsValid(CameraComponent))
	{
		const USceneComponent* Shown = HasFPTool
			? static_cast<const USceneComponent*>(FPToolMesh)
			: static_cast<const USceneComponent*>(FPWeaponMesh);

		if (IsValid(Shown))
		{
			const FVector InCameraSpace = CameraComponent->GetComponentTransform()
				.InverseTransformPosition(Shown->GetComponentLocation());

			GEngine->AddOnScreenDebugMessage(KeyBase + 8, Duration,
				InCameraSpace.SizeSquared() < 1.0f ? FColor::Red : FColor::Cyan,
				FString::Printf(TEXT("  WHERE held mesh is %s from the camera%s"),
					*InCameraSpace.ToCompactString(),
					InCameraSpace.SizeSquared() < 1.0f ? TEXT("  <- on the camera, clipped") : TEXT("")));
		}
	}
}
