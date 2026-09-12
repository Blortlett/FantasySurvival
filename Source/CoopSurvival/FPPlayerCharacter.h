// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "PlayerCharacter.h"
#include "FPPlayerCharacter.generated.h"

class UFPArmsAnimInstance;

/**
 * First person pawn: arms-only rig on the camera, full body left alone.
 *
 * Derives from APlayerCharacter rather than replacing it, so inventory,
 * hotbar, equipment, building, vitals and proximity voice all come along
 * untouched — and every existing Cast<APlayerCharacter> in the controller,
 * enemy spawner and player state keeps working against this pawn.
 *
 * What's different is only the rig:
 *   - ArmsMesh hangs off the camera and is visible to the owner alone. Because
 *     the controller applies look pitch to the camera's relative rotation, the
 *     arms inherit pitch for free and need no aim offset to track the view.
 *   - The inherited full body mesh (GetMesh()) becomes the third person body
 *     and is hidden from the owner. Whatever state it's in, the local player
 *     never sees it.
 */
UCLASS()
class COOPSURVIVAL_API AFPPlayerCharacter : public APlayerCharacter
{
	GENERATED_BODY()

public:
	AFPPlayerCharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float _DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void StartAiming() override;
	virtual void StopAiming() override;

	// The owner is looking at the arms, not the body, so their copy of the
	// animation has to play on a different skeleton from everyone else's.
	// Animating the body on this machine would be work nobody sees.
	virtual UAnimInstance* GetLocalActionAnimInstance() const override;
	virtual UAnimMontage* GetLocalActionMontage(const UEquippableItemData* _Item) const override;

	//
	// Getters — read by UFPArmsAnimInstance every frame
	//

	virtual bool GetIsAiming() const override { return IsAiming; }

	// 0 hip, 1 fully aimed. Smoothed, so it lags IsAiming by AimInterpSpeed.
	virtual float GetAimAlpha() const override { return AimAlpha; }

	USkeletalMeshComponent* GetArmsMesh() const { return ArmsMesh; }
	USkeletalMeshComponent* GetFPWeaponMesh() const { return FPWeaponMesh; }
	UStaticMeshComponent* GetFPToolMesh() const { return FPToolMesh; }

protected:
	//
	// First person rig
	//

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "First Person")
	TObjectPtr<USkeletalMeshComponent> ArmsMesh;

	// The gun the owner sees. Separate from the inherited
	// WeaponStaticMeshComponent, which stays on the third person body for
	// everyone else to look at.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "First Person")
	TObjectPtr<USkeletalMeshComponent> FPWeaponMesh;

	// The axe and anything else the owner holds that isn't rigged. Pairs with
	// FPWeaponMesh the way the body's tool and weapon components pair up —
	// UEquipmentComponent fills whichever one the held item calls for.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "First Person")
	TObjectPtr<UStaticMeshComponent> FPToolMesh;

	// Socket on the arms skeleton the first person weapon rides on. Has to
	// match whatever the imported arms rig actually calls it.
	UPROPERTY(EditDefaultsOnly, Category = "First Person")
	FName FPWeaponSocketName = "WeaponSocket";

	// The sight socket moved onto UWeaponTypeData::SightSocketName — it names a
	// socket on the weapon's own mesh, so it belongs to the weapon.

	// List of bones to hide. Hiding a bone takes its children with it
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "First Person")
	TArray<FName> ArmsHiddenBones = { TEXT("thigh_l"), TEXT("thigh_r"), TEXT("head") };

	// Hides all bones in the hide bones list
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "First Person")
	void ApplyArmsHiddenBones();

	//
	// Aim down sights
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

	// How fast the transition runs. Higher is snappier, ~12 is a normal feel.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	float AimInterpSpeed = 12.0f;

	// Where the arms rig sits relative to the camera holding nothing.
	//
	// This is a property of the arms mesh rather than of anything held. The rig
	// is a full body with the thighs and head hidden (see ArmsHiddenBones), so
	// its skeleton origin is down at the character's feet — without a large
	// negative Z here the hands end up above the camera and the legs hang
	// through the floor.
	//
	// Per-weapon tuning is layered on top of this as an offset, so a gun that
	// needs no adjustment can leave its fields at zero.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FVector ArmsRestLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FRotator ArmsRestRotation = FRotator::ZeroRotator;

	// Auto align the equipped gun's sight in editor at runtime. Writes straight
	// into the weapon data asset — SAVE THE ASSET AFTERWARDS or the solve is
	// lost when PIE ends.
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Aim")
	void SolveADSAlignment();

	// Set this once the arms have a real ADS pose animation. The transform
	// lerp above is the stand-in for a pack that doesn't ship one — running
	// both at once double-counts the movement.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	bool UseAnimationDrivenADS = false;

	// Smoothed aim state, driven in Tick
	float AimAlpha = 0.0f;

	void UpdateAim(float _DeltaTime);

	//
	// Debug
	//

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

	UPROPERTY()
	TObjectPtr<UFPArmsAnimInstance> ArmsAnimInstance;

	// What ApplyArmsHiddenBones actually hid last time. Tracked rather than
	// re-read from ArmsHiddenBones so that a name removed from the array can
	// still be unhidden.
	UPROPERTY(Transient)
	TArray<FName> AppliedHiddenBones;
};
