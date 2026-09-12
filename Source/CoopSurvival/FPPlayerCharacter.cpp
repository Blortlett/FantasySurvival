// Fill out your copyright notice in the Description page of Project Settings.


#include "FPPlayerCharacter.h"
#include "EquipmentComponent.h"
#include "EquippableItemData.h"
#include "FPArmsAnimInstance.h"
#include "WeaponTypeData.h"
#include "Camera/CameraComponent.h"
#include "Components/SkinnedMeshComponent.h"	// EPhysBodyOp, for HideBoneByName
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Net/UnrealNetwork.h"

AFPPlayerCharacter::AFPPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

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

	// Arms sit inches from the camera. Shadows from them are all artefact.
	ArmsMesh->bCastDynamicShadow = false;
	ArmsMesh->CastShadow = false;

	FPWeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FPWeaponMesh"));
	FPWeaponMesh->SetupAttachment(ArmsMesh, FPWeaponSocketName);
	FPWeaponMesh->SetOnlyOwnerSee(true);
	FPWeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FPWeaponMesh->bCastDynamicShadow = false;
	FPWeaponMesh->CastShadow = false;

	FPToolMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FPToolMesh"));
	FPToolMesh->SetupAttachment(ArmsMesh, FPWeaponSocketName);
	FPToolMesh->SetOnlyOwnerSee(true);
	FPToolMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FPToolMesh->bCastDynamicShadow = false;
	FPToolMesh->CastShadow = false;

	//
	// Third person body
	//

	// Inherited from APlayerCharacter.
	// Hidden from local player but shown to all other players
	if (USkeletalMeshComponent* BodyMesh = GetMesh())
	{
		BodyMesh->SetOwnerNoSee(true);
	}

	// bOwnerNoSee is per component and doesn't travel down the attachment
	// chain, so the body's weapons need saying separately. Without this the
	// owner sees their own third person rifle hanging in front of the camera
	// alongside the first person one.
	if (IsValid(WeaponStaticMeshComponent))
	{
		WeaponStaticMeshComponent->SetOwnerNoSee(true);
	}

	if (IsValid(ToolStaticMeshComponent))
	{
		ToolStaticMeshComponent->SetOwnerNoSee(true);
	}
}

void AFPPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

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
				TEXT("AFPPlayerCharacter: the arms mesh's anim instance is '%s', which is not a ")
				TEXT("UFPArmsAnimInstance. No first person montage will play. Reparent the arms ")
				TEXT("anim Blueprint to FPArmsAnimInstance."),
				IsValid(Found) ? *Found->GetClass()->GetName() : TEXT("none"));
		}
	}

	// Read this before the priming call below, which overwrites the cameras FOV with the HipFOV/AimFOV lerp
	const float AuthoredCameraFOV = IsValid(CameraComponent) ? CameraComponent->FieldOfView : 0.0f;
	ValidateFPRig(AuthoredCameraFOV);

	ApplyArmsHiddenBones();

	// The arms, seen by the owner alone. Super has already registered the body,
	// so both perspectives get dressed from whatever the hotbar has active.
	//
	// This also settles where the first person meshes hang: SetupAttachment in
	// the constructor captured whatever FPWeaponSocketName held at construction
	// — the C++ default — and editing the property in the Blueprint changes the
	// property and nothing else. The equipment component re-attaches on every
	// refresh, which is what makes the configured value take effect.
	if (IsValid(EquipmentComponent))
	{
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
}

void AFPPlayerCharacter::Tick(float _DeltaTime)
{
	Super::Tick(_DeltaTime);

	UpdateAim(_DeltaTime);

	if (ShowADSDebug && IsLocallyControlled())
	{
		DrawADSDebug();
	}
}

void AFPPlayerCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// The owner already knows — it set the value before asking the server
	DOREPLIFETIME_CONDITION(AFPPlayerCharacter, IsAiming, COND_SkipOwner);
}

void AFPPlayerCharacter::StartAiming()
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

void AFPPlayerCharacter::StopAiming()
{
	if (!IsAiming) { return; }

	IsAiming = false;

	if (!HasAuthority())
	{
		ServerSetAiming(false);
	}
}

UAnimInstance* AFPPlayerCharacter::GetLocalActionAnimInstance() const
{
	return ArmsAnimInstance;
}

UAnimMontage* AFPPlayerCharacter::GetLocalActionMontage(const UEquippableItemData* _Item) const
{
	return IsValid(_Item) ? _Item->FPActionMontage : nullptr;
}

void AFPPlayerCharacter::ServerSetAiming_Implementation(bool _NewAiming)
{
	IsAiming = _NewAiming;
}

void AFPPlayerCharacter::OnRep_IsAiming()
{
	// Nothing to do — UpdateAim reads IsAiming every frame and the anim
	// instance reads it from there. This exists so the property replicates
	// with a notify if anything later needs to hook the moment it changes.
}

void AFPPlayerCharacter::UpdateAim(float _DeltaTime)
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

void AFPPlayerCharacter::ApplyArmsHiddenBones()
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
				TEXT("FPPlayerCharacter: ArmsHiddenBones lists '%s', which this arms skeleton ")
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

void AFPPlayerCharacter::SolveADSAlignment()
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

void AFPPlayerCharacter::ValidateFPRig(float _AuthoredCameraFOV) const
{
	if (!IsLocallyControlled()) { return; }

	// A HipFOV that disagrees with the camera means the view jumps on frame one,
	// which during a demo reads as a bug rather than a setting.
	if (_AuthoredCameraFOV > 0.0f && !FMath::IsNearlyEqual(_AuthoredCameraFOV, HipFOV, 0.5f))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("FPPlayerCharacter: HipFOV is %.1f but the camera is authored at %.1f. ")
			TEXT("The view will snap on the first frame — set HipFOV to %.1f."),
			HipFOV, _AuthoredCameraFOV, _AuthoredCameraFOV);
	}

	// An arms mesh with nothing in it can't have sockets, so the check below
	// would only ever report the missing mesh twice
	if (!IsValid(ArmsMesh) || ArmsMesh->GetSkeletalMeshAsset() == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("FPPlayerCharacter: ArmsMesh has no skeletal mesh set, so there is no first ")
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
			TEXT("FPPlayerCharacter: the arms skeleton has no socket named '%s'. Held items ")
			TEXT("will attach to the arms' root, which is on the camera, and be clipped out ")
			TEXT("of view. Check the name against the skeleton's socket list."),
			*FPWeaponSocketName.ToString());
	}

	// The sight socket check moved out: which socket matters now depends on
	// which weapon is equipped, and nothing is equipped this early.
	// SolveADSAlignment reports a missing sight socket when it's actually asked
	// to solve one.
}

void AFPPlayerCharacter::DrawADSDebug() const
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
