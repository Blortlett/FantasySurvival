// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerCharacter.h"
#include "CoopGameState.h"
#include "CoopPlayerState.h"
#include "Corpse.h"
#include "QuestComponent.h"
#include "EquippableItemData.h"
#include "InteractionInterface.h"
#include "ItemDefinition.h"
#include "PlayerCharacterController.h"
#include "ToolItemData.h"
#include "WeaponTypeData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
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

	// Hand the equipment component what it drives. Everything past this point —
	// showing the held item, eating — happens over there.
	if (IsValid(EquipmentComponent))
	{
		EquipmentComponent->Initialise(HotbarComponent);

		// The body, which every other player sees. AFPPlayerCharacter adds the
		// arms on top of this after its Super call.
		EquipmentComponent->RegisterView(
			ToolStaticMeshComponent,
			WeaponStaticMeshComponent,
			WeaponSocketName,
			/*IsFirstPerson=*/ false);
	}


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
	// The owner's camera is the original — the controller writes look pitch
	// straight to it, and nothing has to travel for that to be true.
	if (IsLocallyControlled())
	{
		ViewPitch = IsValid(CameraComponent) ? CameraComponent->GetRelativeRotation().Pitch : 0.0f;
		return;
	}

	// Server copy of a client's pawn: ServerMove has already written the client's
	// view into the controller. Simulated proxy: all that reached us is the
	// compressed pitch on the pawn.
	float TargetPitch = 0.0f;
	if (const AController* OwningController = GetController())
	{
		TargetPitch = OwningController->GetControlRotation().Pitch;
	}
	else
	{
		TargetPitch = FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(GetRemoteViewPitch()));
	}

	ViewPitch = (_DeltaTime > 0.0f)
		? FMath::FInterpTo(ViewPitch, TargetPitch, _DeltaTime, ViewPitchInterpSpeed)
		: TargetPitch;

	// Proxies have a camera nobody looks through. Pointing it where this player
	// is looking keeps anything that reads the camera — the anim graph's gun IK —
	// working off one view direction on every machine.
	if (IsValid(CameraComponent))
	{
		const FRotator Current = CameraComponent->GetRelativeRotation();
		if (!FMath::IsNearlyEqual(Current.Pitch, ViewPitch, 0.01f))
		{
			CameraComponent->SetRelativeRotation(FRotator(ViewPitch, Current.Yaw, Current.Roll));
		}
	}
}

void APlayerCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(APlayerCharacter, bIsDead);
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
	// The body is the only rig this pawn has, so it's what the owner is looking
	// at as well as what everyone else sees
	return PlayerAnimInstance;
}

UAnimMontage* APlayerCharacter::GetLocalActionMontage(const UEquippableItemData* _Item) const
{
	return IsValid(_Item) ? _Item->TPActionMontage : nullptr;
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
	// Nothing to aim with on the base pawn
}

void APlayerCharacter::StopAiming()
{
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
