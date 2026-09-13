// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerCharacter.h"
#include "CoopGameState.h"
#include "CoopPlayerState.h"
#include "Corpse.h"
#include "QuestComponent.h"
#include "EquippableItemData.h"
#include "FPArmsAnimInstance.h"
#include "InteractionInterface.h"
#include "ItemDefinition.h"
#include "PlayerCharacterController.h"
#include "ToolItemData.h"
#include "WeaponTypeData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkinnedMeshComponent.h"	// EPhysBodyOp, for HideBoneByName
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "AnimalCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

// Sets default values
APlayerCharacter::APlayerCharacter()
{
 	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

	bReplicates = true;
	SetReplicateMovement(true);

	CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	CameraComponent->SetupAttachment(RootComponent);

	// The camera takes its rotation from the controller rather than being aimed
	// by hand. That makes the control rotation the single source of view
	// direction, which is what ServerMove and RemoteViewPitch already carry
	// between machines.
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

	VoiceLocation = CreateDefaultSubobject<USceneComponent>(TEXT("VoiceLocation"));
	VoiceLocation->SetupAttachment(RootComponent);

	SoundPlayLocation = CreateDefaultSubobject<USceneComponent>(TEXT("SoundPlayLocation"));
	SoundPlayLocation->SetupAttachment(RootComponent);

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

	//
	// First person arms
	//

	// On the camera, not the capsule. The controller writes look pitch to the
	// camera's relative rotation, so this is what makes the arms follow the
	// view up and down without an aim offset.
	ArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ArmsMesh"));
	ArmsMesh->SetupAttachment(CameraComponent);
	ArmsMesh->SetOnlyOwnerSee(true);
	ArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Rendered on its own depth range rather than in the world's. This is what
	// stops the arms punching through a wall the player stands against — the
	// geometry is still there, it just isn't depth-tested against the room.
	ArmsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;

	// Arms sit inches from the camera. Shadows from them are all artefact.
	ArmsMesh->bCastDynamicShadow = false;
	ArmsMesh->CastShadow = false;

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
	}

	// bOwnerNoSee is per component and doesn't travel down the attachment
	// chain, so the body's weapons need saying separately. Without this the
	// owner sees their own third person rifle hanging in front of the camera
	// alongside the first person one.
	WeaponStaticMeshComponent->SetOwnerNoSee(true);
	ToolStaticMeshComponent->SetOwnerNoSee(true);

	BuildingComponent = CreateDefaultSubobject<UBuildingComponent>(TEXT("BuildingComponent"));

	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComponent"));

	HotbarComponent = CreateDefaultSubobject<UHotbarComponent>(TEXT("HotbarComponent"));

	EquipmentComponent = CreateDefaultSubobject<UEquipmentComponent>(TEXT("EquipmentComponent"));

	if (IsValid(VitalsComponent))
	{
		VitalsComponent->OnDeath.AddDynamic(this, &APlayerCharacter::OnDeath);
	}
}

// Called when the game starts or when spawned
void APlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Set up anim instance
	PlayerAnimInstance = Cast<UPlayerCharacterAnimInstance>(GetMesh()->GetAnimInstance());

	if (IsValid(ArmsMesh))
	{
		ArmsAnimInstance = Cast<UFPArmsAnimInstance>(ArmsMesh->GetAnimInstance());

		// An arms anim Blueprint parented to UPlayerCharacterAnimInstance rather
		// than UFPArmsAnimInstance casts to nothing here, and the only symptom is
		// that the owner's own animations never play — the arms keep posing from
		// locomotion, so the rig looks alive while every montage goes nowhere.
		if (!IsValid(ArmsAnimInstance))
		{
			UAnimInstance* Found = ArmsMesh->GetAnimInstance();

			UE_LOG(LogTemp, Warning,
				TEXT("APlayerCharacter: the arms mesh's anim instance is '%s', which is not a ")
				TEXT("UFPArmsAnimInstance. No first person montage will play. Reparent the arms ")
				TEXT("anim Blueprint to FPArmsAnimInstance."),
				IsValid(Found) ? *Found->GetClass()->GetName() : TEXT("none"));
		}
	}

	// Read this before the priming call below, which overwrites the camera's FOV
	// with the HipFOV/AimFOV lerp
	const float AuthoredCameraFOV = IsValid(CameraComponent) ? CameraComponent->FieldOfView : 0.0f;
	ValidateFPRig(AuthoredCameraFOV);

	ApplyArmsHiddenBones();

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

void APlayerCharacter::GiveDebugItems()
{
	for (const FDebugItemGrant& Grant : TestItemGrants)
	{
		if (!IsValid(Grant.ItemDef) || Grant.Count <= 0) { continue; }

		int32 HotbarRemainder = 0;
		const bool AddedToHotbar = IsValid(HotbarComponent)
			&& HotbarComponent->AddItem(Grant.ItemDef, Grant.Count, HotbarRemainder);

		int32 InventoryRemainder = 0;
		const bool AddedToInventory = IsValid(InventoryComponent)
			&& InventoryComponent->AddItem(Grant.ItemDef, Grant.Count, InventoryRemainder);
	}
}

// Called every frame
void APlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateViewPitch(DeltaTime);
	UpdateFootsteps(DeltaTime);
	UpdateAim(DeltaTime);

	if (ShowADSDebug && IsLocallyControlled())
	{
		DrawADSDebug();
	}
}

void APlayerCharacter::UpdateFootsteps(float _DeltaTime)
{
	if (!IsValid(FootstepSound)) { return; }

	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!IsValid(Movement)) { return; }

	// A body that is dead, airborne or swimming isn't putting feet down. The
	// accumulator resets rather than holds, so the first step after landing is a
	// full stride away instead of arriving on top of the landing sound.
	if (bIsDead || !Movement->IsMovingOnGround())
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
	// chest. Played straight to this machine's audio device — every machine runs
	// this for every pawn, so replicating it would stack duplicates.
	FVector FeetLocation = GetActorLocation();
	if (const UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		FeetLocation.Z -= Capsule->GetScaledCapsuleHalfHeight();
	}

	UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, FeetLocation);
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

void APlayerCharacter::ServerReplaceFoliageTree_Implementation(UInstancedStaticMeshComponent* _FoliageComponent, int32 _FoliageInstanceIndex)
{
	// Just in case this function gets called directly
	if (!HasAuthority()) return;

	UE_LOG(LogTemp, Warning, TEXT("Server Replace call"));

	// Calls on all clients and host
	MulticastReplaceFoliageTree(_FoliageComponent, _FoliageInstanceIndex);

	UE_LOG(LogTemp, Warning, TEXT("Server Replace call success"));
}

void APlayerCharacter::MulticastReplaceFoliageTree_Implementation(UInstancedStaticMeshComponent* _FoliageComponent, int32 _FoliageInstanceIndex)
{

	UE_LOG(LogTemp, Warning, TEXT("Multicast Replace call"));

	//
	// Gets foliage instance
	//

	// Gets foliage instance for whole level
	AInstancedFoliageActor* LevelInstancedFoliageActor = AInstancedFoliageActor::GetInstancedFoliageActorForLevel(GetWorld()->GetCurrentLevel());

	FTransform FoliageInstanceTransform;
	if (!_FoliageComponent->GetInstanceTransform(_FoliageInstanceIndex, FoliageInstanceTransform, true))
	{
		UE_LOG(LogTemp, Error, TEXT("Foliage replacement fail! Could could not find transform"));
		return;
	}

	//
	// Spawns new tree
	//

	if (HasAuthority())
	{
		UE_LOG(LogTemp, Warning, TEXT("Spawn treeeeeeeee"));
		// Creates new tree in same location as foliage instance
		ATreeBase* NewTree = GetWorld()->SpawnActor<ATreeBase>(TreeBaseActor, FoliageInstanceTransform);

		if (IsValid(NewTree))
		{
			// Sets scale
			NewTree->SetActorScale3D(FVector(FoliageInstanceTransform.GetScale3D()));

			UE_LOG(LogTemp, Error, TEXT("Spawn tree success"));
			UE_LOG(LogTemp, Warning, TEXT("Actor Location: %s"), *NewTree->GetActorLocation().ToString());
		}
	}



	//
	// Remove the foliage instance
	//

	_FoliageComponent->RemoveInstance(_FoliageInstanceIndex);

	UE_LOG(LogTemp, Error, TEXT("Multicast Replace call success"));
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

	ApplyDeadState();

	if (APlayerCharacterController* PlayerController = GetController<APlayerCharacterController>())
	{
		PlayerController->Client_ShowDeathScreen();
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

	// Falls back to where the body is if the level has no player start, so a
	// level missing one respawns in place rather than at the world origin.
	FVector RespawnLocation = GetActorLocation();
	FRotator RespawnRotation = GetActorRotation();

	if (AGameModeBase* GameMode = GetWorld()->GetAuthGameMode<AGameModeBase>())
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
	IsSprinting = true;
	GetCharacterMovement()->MaxWalkSpeed = SprintSpeed;
}

void APlayerCharacter::StopSprinting()
{
	IsSprinting = false;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void APlayerCharacter::MulticastPlayMontage_Implementation(UAnimMontage* _Montage)
{
	// Skips player that called it
	if (!IsLocallyControlled() && IsValid(PlayerAnimInstance))
	{
		PlayerAnimInstance->PlayMontage(_Montage);
	}
}

void APlayerCharacter::UsePrimary()
{
	if (bIsDead) { return; }

	if (!IsValid(EquipmentComponent)) { return; }

	UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable();

	// What the item is decides what the click does. Empty hands, or a plain
	// equippable that is neither, fall through and do nothing.
	if (UToolItemData* Tool = Cast<UToolItemData>(Equipped))
	{
		SwingAxe(Tool);
	}
	else if (UWeaponTypeData* Weapon = Cast<UWeaponTypeData>(Equipped))
	{
		Shoot(Weapon);
	}
}

EEquippedCategory APlayerCharacter::GetEquippedCategory() const
{
	if (!IsValid(EquipmentComponent)) { return EEquippedCategory::None; }

	const UEquippableItemData* Equipped = EquipmentComponent->GetActiveEquippable();
	if (!Equipped) { return EEquippedCategory::None; }

	if (Equipped->IsA<UToolItemData>()) { return EEquippedCategory::Tool; }
	if (Equipped->IsA<UWeaponTypeData>()) { return EEquippedCategory::Weapon; }

	return EEquippedCategory::None;
}

UEquippableItemData* APlayerCharacter::GetEquippedItem() const
{
	return IsValid(EquipmentComponent) ? EquipmentComponent->GetActiveEquippable() : nullptr;
}

UWeaponTypeData* APlayerCharacter::GetEquippedWeapon() const
{
	return IsValid(EquipmentComponent)
		? Cast<UWeaponTypeData>(EquipmentComponent->GetActiveEquippable())
		: nullptr;
}

UAnimInstance* APlayerCharacter::GetLocalActionAnimInstance() const
{
	// The owner is looking at the arms, not the body, so their copy of the
	// animation has to play on a different skeleton from everyone else's.
	// Animating the body on this machine would be work nobody sees.
	return ArmsAnimInstance;
}

UAnimMontage* APlayerCharacter::GetLocalActionMontage(const UEquippableItemData* _Item) const
{
	return IsValid(_Item) ? _Item->FPActionMontage : nullptr;
}

void APlayerCharacter::PlayActionMontage(UEquippableItemData* _Item)
{
	if (!IsValid(_Item)) { return; }

	UAnimInstance* LocalAnimInstance = GetLocalActionAnimInstance();
	UAnimMontage* LocalMontage = GetLocalActionMontage(_Item);

	if (IsValid(LocalAnimInstance) && LocalMontage)
	{
		LocalAnimInstance->Montage_Play(LocalMontage);
	}

	// Multicast skips the locally controlled pawn, so this doesn't double up
	ServerPlayMontage(_Item->TPActionMontage);
}

void APlayerCharacter::SwingAxe(UToolItemData* _Tool)
{
	if (!IsValid(_Tool)) { return; }

	//
	// Animation
	//

	UAnimInstance* LocalAnimInstance = GetLocalActionAnimInstance();
	UAnimMontage* LocalMontage = GetLocalActionMontage(_Tool);

	// One swing at a time. Clicking again mid-montage would restart it from the
	// top and put a second hit notify in front of the one already coming.
	if (IsValid(LocalAnimInstance) && LocalMontage && LocalAnimInstance->Montage_IsPlaying(LocalMontage))
	{
		return;
	}

	PlayActionMontage(_Tool);

	// Sound
	SoundReplicationComponent->PlaySoundAtLocation(_Tool->SwingSound, SoundPlayLocation->GetComponentLocation());

	// The hit itself waits for the montage's notify, so it lands on the frame
	// the axe reaches the tree. A tool with no montage on this rig has no notify
	// coming, so it connects as it's thrown instead of never.
	if (!LocalMontage)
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
	UToolItemData* Tool = Cast<UToolItemData>(GetEquippedItem());
	if (!IsValid(Tool)) { return; }

	//
	// Linetrace for foliage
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

	// Look for tree actor
	if (ATreeBase* TreeActor = Cast<ATreeBase>(HitResult.GetActor()))
	{
		UE_LOG(LogTemp, Error, TEXT("Hit tree"));

		if (!TreeActor->GetIsTreeDead())
		{
			// The sound is chosen from this machine's copy of the tree's health,
			// which can be a net update behind the server's. Worst case the
			// felling blow sounds like an ordinary one — not worth a round trip
			// to get right, and waiting for the server would delay every chop.
			if (UHealthComponent* TreeHealthComponent = TreeActor->GetHealthComponent())
			{
				const bool WillFell = TreeHealthComponent->GetHealth() <= Tool->Damage;

				SoundReplicationComponent->PlaySoundAtLocation(
					WillFell ? Tool->FellingSound : Tool->HitSound,
					SoundPlayLocation->GetComponentLocation());
			}

			// The damage itself belongs to the server. Applying it here would
			// only move this machine's copy of the health, which the next
			// replication overwrites.
			Server_ChopTree(TreeActor);
		}
	}
	// Look for a body to butcher
	else if (ACorpse* CorpseActor = Cast<ACorpse>(HitResult.GetActor()))
	{
		// The same hit sound a tree gets. Without it nothing tells the player the
		// swing connected — the corpse doesn't change as it's stripped, and how
		// far through it is never leaves the server.
		SoundReplicationComponent->PlaySoundAtLocation(Tool->HitSound, SoundPlayLocation->GetComponentLocation());

		Server_HarvestCorpse(CorpseActor);
	}
	// Look for foliage tree
	else if (UInstancedStaticMeshComponent* FoliageComponent = Cast<UInstancedStaticMeshComponent>(HitResult.Component.Get()))
	{
		UE_LOG(LogTemp, Error, TEXT("Hit foliage"));

		// Get the hit foliage instance index
		int32 FoliageInstanceIndex = HitResult.Item;

		if (HasAuthority())
		{
			MulticastReplaceFoliageTree(FoliageComponent, FoliageInstanceIndex);
		}
		else
		{
			ServerReplaceFoliageTree(FoliageComponent, FoliageInstanceIndex);
		}

		SoundReplicationComponent->PlaySoundAtLocation(Tool->HitSound, SoundPlayLocation->GetComponentLocation());
	}
}

void APlayerCharacter::Shoot(UWeaponTypeData* _Weapon)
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
	FVector EndPosition = StartPosition + (CameraComponent->GetForwardVector() * WeaponTraceRange);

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
		// Look for tree actor
		if (AAnimalCharacter* AnimalActor = Cast<AAnimalCharacter>(HitResult.GetActor()))
		{
			// Server owns the kill — see Server_ShootActor
			Server_ShootActor(AnimalActor);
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

bool APlayerCharacter::Server_ChopTree_Validate(ATreeBase* _Tree)
{
	// Only structurally impossible requests are rejected here — a false return
	// disconnects the client. Out of reach is an ordinary miss.
	return true;
}

void APlayerCharacter::Server_ChopTree_Implementation(ATreeBase* _Tree)
{
	if (!IsValid(_Tree) || _Tree->GetIsTreeDead()) { return; }

	// Read from the server's own hotbar. Trusting a tool sent up from the
	// client would let it name any damage number it liked.
	UToolItemData* Tool = IsValid(EquipmentComponent)
		? Cast<UToolItemData>(EquipmentComponent->GetActiveEquippable())
		: nullptr;

	if (!Tool) { return; }

	// The client chose the target a round trip ago, so the reach is measured
	// again here — actor to actor rather than a repeat of the trace, since the
	// server's camera lags the client's and would miss fair swings.
	const float ReachSquared = FMath::Square(Tool->Reach + InteractionRangeTolerance);

	if (FVector::DistSquared(GetActorLocation(), _Tree->GetActorLocation()) > ReachSquared) { return; }

	if (UHealthComponent* TreeHealthComponent = _Tree->GetHealthComponent())
	{
		TreeHealthComponent->DamageActor(Tool->Damage, this);
	}
}

bool APlayerCharacter::Server_HarvestCorpse_Validate(ACorpse* _Corpse)
{
	// Only structurally impossible requests are rejected here — a false return
	// disconnects the client. Out of reach is an ordinary miss.
	return true;
}

void APlayerCharacter::Server_HarvestCorpse_Implementation(ACorpse* _Corpse)
{
	if (!IsValid(_Corpse)) { return; }

	// Read from the server's own hotbar. Trusting a tool sent up from the client
	// would let it name any damage number it liked, and on a corpse the damage
	// number is the payout.
	UToolItemData* Tool = IsValid(EquipmentComponent)
		? Cast<UToolItemData>(EquipmentComponent->GetActiveEquippable())
		: nullptr;

	if (!Tool) { return; }

	// Not a repeat of the trace, for the same reason as Server_ChopTree — the
	// server's camera lags the client's and would reject fair swings.
	//
	// Measured to the body's bounds rather than to its origin, which is where
	// this differs from the tree. A tree's origin is at its base and the player
	// is stood against it; a corpse's origin is on the ground under an animal
	// that may be metres long, while the player's is at their waist. Origin to
	// origin spends most of the allowance on the height difference alone, before
	// the player has moved an inch — a bear can be visibly under the axe and
	// still fail the check.
	const float ReachSquared = FMath::Square(Tool->Reach + InteractionRangeTolerance);

	// Non-colliding included: a corpse mesh missing its physics asset has no
	// collision bodies, and an empty box here would reject every swing on top of
	// the trace already passing through it.
	const FBox CorpseBounds = _Corpse->GetComponentsBoundingBox(/*bNonColliding=*/ true);

	if (CorpseBounds.ComputeSquaredDistanceToPoint(GetActorLocation()) > ReachSquared) { return; }

	_Corpse->Harvest(this, Tool->Damage);
}

bool APlayerCharacter::Server_ShootActor_Validate(AActor* _Target)
{
	return true;
}

void APlayerCharacter::Server_ShootActor_Implementation(AActor* _Target)
{
	AAnimalCharacter* Animal = Cast<AAnimalCharacter>(_Target);
	if (!IsValid(Animal)) { return; }

	UWeaponTypeData* Weapon = GetEquippedWeapon();
	if (!Weapon) { return; }

	// Loose by the standards of the axe check — a rifle reaches most of the
	// map, so this only rejects a target the client couldn't have seen at all
	const float RangeSquared = FMath::Square(WeaponTraceRange + InteractionRangeTolerance);

	if (FVector::DistSquared(GetActorLocation(), Animal->GetActorLocation()) > RangeSquared) { return; }

	if (UHealthComponent* AnimalHealth = Animal->GetHealthComponent())
	{
		AnimalHealth->DamageActor(Weapon->BaseDamage, this);
	}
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
		CameraComponent->SetFieldOfView(FMath::Lerp(HipFOV, AimFOV, AimAlpha));
		CameraComponent->FirstPersonFieldOfView = FMath::Lerp(HipFirstPersonFOV, AimFirstPersonFOV, AimAlpha);
	}

	// Once there's a real ADS animation, the pose moves the arms and this
	// would fight it
	if (UseAnimationDrivenADS) { return; }

	if (IsValid(ArmsMesh))
	{
		// Everything is measured from the rig's rest placement. Empty hands and
		// tools add nothing to it and simply stay there, which is what keeps the
		// arms at eye level instead of collapsing onto the camera.
		const FVector HipLocation = ArmsRestLocation + (Weapon ? Weapon->HipArmsOffset : FVector::ZeroVector);
		const FRotator HipRotation = ArmsRestRotation + (Weapon ? Weapon->HipArmsRotationOffset : FRotator::ZeroRotator);
		const FVector AimLocation = ArmsRestLocation + (Weapon ? Weapon->AimArmsOffset : FVector::ZeroVector);
		const FRotator AimRotation = ArmsRestRotation + (Weapon ? Weapon->AimArmsRotationOffset : FRotator::ZeroRotator);

		ArmsMesh->SetRelativeLocation(FMath::Lerp(HipLocation, AimLocation, AimAlpha));
		ArmsMesh->SetRelativeRotation(FMath::Lerp(HipRotation, AimRotation, AimAlpha));
	}
}

void APlayerCharacter::ApplyArmsHiddenBones()
{
	if (!IsValid(ArmsMesh) || ArmsMesh->GetSkeletalMeshAsset() == nullptr) { return; }

	for (const FName& Bone : AppliedHiddenBones)
	{
		ArmsMesh->UnHideBoneByName(Bone);
	}
	AppliedHiddenBones.Reset();

	for (const FName& Bone : ArmsHiddenBones)
	{
		if (Bone.IsNone()) { continue; }

		if (ArmsMesh->GetBoneIndex(Bone) == INDEX_NONE)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("APlayerCharacter: ArmsHiddenBones lists '%s', which this arms skeleton ")
				TEXT("doesn't have. Skipped — check the name against the skeleton's bone tree."),
				*Bone.ToString());
			continue;
		}

		// PBO_None rather than PBO_Term: the arms mesh has collision off and no
		// physics simulating, and its physics asset is shared with the third
		// person body. Terminating bodies here would reach across to a mesh
		// that isn't ours to change.
		ArmsMesh->HideBoneByName(Bone, PBO_None);
		AppliedHiddenBones.Add(Bone);
	}
}

void APlayerCharacter::Landed(const FHitResult& Hit)
{
	SoundReplicationComponent->PlaySoundAtLocation(LandSound, GetActorLocation());
}

void APlayerCharacter::ServerPlayMontage_Implementation(UAnimMontage* _Montage)
{
	MulticastPlayMontage(_Montage);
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

UBuildingComponent* APlayerCharacter::GetBuildingComponent()
{
	return BuildingComponent;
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

int32 APlayerCharacter::GrantItem(UItemDefinition* _ItemDef, int32 _Quantity)
{
	// The slots replicate down from the server, so a client running this would
	// only move its own copy of numbers the next update overwrites
	if (!HasAuthority()) { return _Quantity; }

	if (!IsValid(_ItemDef) || _Quantity <= 0 || !IsValid(InventoryComponent)) { return _Quantity; }

	int32 Remainder = _Quantity;
	InventoryComponent->AddItem(_ItemDef, _Quantity, Remainder);

	const int32 Granted = _Quantity - Remainder;

	// A full pack doesn't get to claim a pickup it dropped on the floor
	if (Granted <= 0) { return Remainder; }

	// Backpack plus hotbar. What the player is carrying is the useful number and
	// it is not what either component reports on its own.
	int32 NewTotal = InventoryComponent->GetItemCount(_ItemDef);

	if (IsValid(HotbarComponent))
	{
		NewTotal += HotbarComponent->GetItemCount(_ItemDef);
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

void APlayerCharacter::SolveADSAlignment()
{
	if (!IsValid(ArmsMesh) || !IsValid(FPWeaponMesh) || !IsValid(CameraComponent))
	{
		UE_LOG(LogTemp, Warning, TEXT("SolveADSAlignment: rig incomplete, nothing to solve."));
		return;
	}

	UWeaponTypeData* Weapon = GetEquippedWeapon();
	if (!Weapon)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("SolveADSAlignment: no weapon equipped. Select the gun's hotbar slot first — ")
			TEXT("the solve is written to the weapon's data asset."));
		return;
	}

	if (!FPWeaponMesh->DoesSocketExist(Weapon->SightSocketName))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("SolveADSAlignment: the weapon has no socket named '%s'."),
			*Weapon->SightSocketName.ToString());
		return;
	}

	// The sight has to be measured in the pose it will be viewed in, not in
	// whatever pose the arms are lerped to right now. The weapon hangs off a
	// socket far from the arms' root — which sits down at the rig's feet — so
	// the sight swings vertically by centimetres for every degree between the
	// hip and aim rotators. Posing the arms at the aim endpoint first makes the
	// answer the same whether or not the player is holding aim.
	const FVector SavedLocation = ArmsMesh->GetRelativeLocation();
	const FRotator SavedRotation = ArmsMesh->GetRelativeRotation();

	const FVector AimLocation = ArmsRestLocation + Weapon->AimArmsOffset;
	const FRotator AimRotation = ArmsRestRotation + Weapon->AimArmsRotationOffset;
	ArmsMesh->SetRelativeLocation(AimLocation);
	ArmsMesh->SetRelativeRotation(AimRotation);

	// Where the sight lands in that pose, expressed in camera space. On the view
	// axis means Y and Z are both zero — X is how far down the barrel it sits
	// and is left alone.
	const FVector SightWorld = FPWeaponMesh->GetSocketLocation(Weapon->SightSocketName);
	const FVector SightInCameraSpace = CameraComponent->GetComponentTransform().InverseTransformPosition(SightWorld);

	// Tick owns the arms transform, so the probe pose is handed back before it
	// runs again
	ArmsMesh->SetRelativeLocation(SavedLocation);
	ArmsMesh->SetRelativeRotation(SavedRotation);

	// The weapon rides on the arms, so shifting the arms shifts the sight by the
	// same amount. That makes the correction a straight subtraction rather than
	// anything iterative.
	const FVector Correction(0.0f, -SightInCameraSpace.Y, -SightInCameraSpace.Z);

	// The weapon stores a nudge from the rig's rest placement, so the solved
	// absolute has to have that rest taken back off it before it's saved
	const FVector SolvedAbsolute = AimLocation + Correction;
	const FVector SolvedOffset = SolvedAbsolute - ArmsRestLocation;

	UE_LOG(LogTemp, Log,
		TEXT("SolveADSAlignment: sight was off by Y=%.2f Z=%.2f. ")
		TEXT("%s AimArmsOffset %s -> %s. Save the asset — ending PIE won't."),
		SightInCameraSpace.Y, SightInCameraSpace.Z,
		*Weapon->GetName(),
		*Weapon->AimArmsOffset.ToCompactString(), *SolvedOffset.ToCompactString());

	Weapon->AimArmsOffset = SolvedOffset;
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
	// the component root, and the arms' root sits on the camera — so the held
	// item ends up inside the near clip plane and renders as nothing at all.
	if (!ArmsMesh->DoesSocketExist(FPWeaponSocketName))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("APlayerCharacter: the arms skeleton has no socket named '%s'. Held items ")
			TEXT("will attach to the arms' root, which is on the camera, and be clipped out ")
			TEXT("of view. Check the name against the skeleton's socket list."),
			*FPWeaponSocketName.ToString());
	}

	// The sight socket check moved out: which socket matters now depends on
	// which weapon is equipped, and nothing is equipped this early.
	// SolveADSAlignment reports a missing sight socket when it's actually asked
	// to solve one.
}

void APlayerCharacter::DrawADSDebug() const
{
	if (!GEngine) { return; }

	// Fixed keys so each line rewrites itself in place instead of scrolling
	constexpr int32 KeyBase = 8100;
	constexpr float Duration = 0.0f;

	const FColor Heading = FColor::Yellow;
	const FColor Value = FColor::Cyan;

	GEngine->AddOnScreenDebugMessage(KeyBase + 0, Duration, Heading,
		FString::Printf(TEXT("[ADS]  Aiming: %s   Alpha: %.3f"),
			IsAiming ? TEXT("YES") : TEXT("no"), AimAlpha));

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

	// The camera measured against the capsule. Nothing in the game writes this
	// location, so it should never change — if the view seems to sink or rise on
	// an equip while this line holds still, it's the arms rig moving, not the
	// camera.
	if (IsValid(CameraComponent))
	{
		GEngine->AddOnScreenDebugMessage(KeyBase + 9, Duration, Value,
			FString::Printf(TEXT("  CAM   loc %s from capsule   pitch %.1f"),
				*CameraComponent->GetRelativeLocation().ToCompactString(),
				CameraComponent->GetRelativeRotation().Pitch));
	}

	// The endpoints are what actually gets saved back onto the weapon asset, so
	// they print alongside the live value rather than the live value alone.
	const UWeaponTypeData* Weapon = GetEquippedWeapon();

	// The rest placement is the reference everything else is measured from, so
	// it prints whether or not a gun is in hand. A zero here with a full body
	// arms rig is the tell for the whole rig sitting on the camera.
	GEngine->AddOnScreenDebugMessage(KeyBase + 2, Duration,
		ArmsRestLocation.IsNearlyZero() ? FColor::Orange : Value,
		FString::Printf(TEXT("  REST  loc %s   rot %s%s"),
			*ArmsRestLocation.ToCompactString(), *ArmsRestRotation.ToCompactString(),
			ArmsRestLocation.IsNearlyZero() ? TEXT("   <- unset?") : TEXT("")));

	if (Weapon)
	{
		GEngine->AddOnScreenDebugMessage(KeyBase + 3, Duration, Value,
			FString::Printf(TEXT("  OFFS  hip %s   aim %s   (added to REST)"),
				*Weapon->HipArmsOffset.ToCompactString(), *Weapon->AimArmsOffset.ToCompactString()));
	}
	else
	{
		GEngine->AddOnScreenDebugMessage(KeyBase + 3, Duration, Value,
			TEXT("  OFFS  no weapon equipped — arms sit at REST, ADS disabled"));
	}

	if (IsValid(ArmsMesh))
	{
		GEngine->AddOnScreenDebugMessage(KeyBase + 4, Duration, Value,
			FString::Printf(TEXT("  LIVE  loc %s   rot %s"),
				*ArmsMesh->GetRelativeLocation().ToCompactString(),
				*ArmsMesh->GetRelativeRotation().ToCompactString()));
	}

	// Live sight error, so the transform can be scrubbed until both numbers read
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
		FString::Printf(TEXT("  RIG   arms:%s  socket '%s':%s  animDriven:%s"),
			HasArms ? TEXT("set") : TEXT("EMPTY"),
			*FPWeaponSocketName.ToString(),
			HasArms ? (SocketOK ? TEXT("found") : TEXT("MISSING — items clip into the camera")) : TEXT("n/a"),
			UseAnimationDrivenADS ? TEXT("on") : TEXT("off")));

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
