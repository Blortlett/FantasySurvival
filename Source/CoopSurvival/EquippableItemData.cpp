// Fill out your copyright notice in the Description page of Project Settings.


#include "EquippableItemData.h"
#include "AnimStanceData.h"
#include "Animation/AnimMontage.h"
#include "Engine/StaticMesh.h"

void UEquippableItemData::PostLoad()
{
	Super::PostLoad();

	// Assets saved before the rigs were collapsed carry a montage and a stance
	// per perspective. The body is the rig that still animates itself, so its
	// half of each pair is the one that carries over; the first person halves
	// were authored against a skeleton that is now posed by copying the body.
	//
	// Each field migrates on its own — an item can have been re-saved with a
	// stance already set and still be carrying an old montage.
	if (!IsValid(ActionMontage) && IsValid(TPActionMontage_DEPRECATED))
	{
		ActionMontage = TPActionMontage_DEPRECATED;

		UE_LOG(LogTemp, Warning,
			TEXT("%s: migrated TPActionMontage to ActionMontage. The first person montage was ")
			TEXT("'%s' and has been dropped — the arms copy the body's pose now. Re-save this ")
			TEXT("asset to keep the migration."),
			*GetName(),
			IsValid(FPActionMontage_DEPRECATED) ? *FPActionMontage_DEPRECATED->GetName() : TEXT("none"));
	}

	if (!IsValid(Stance) && IsValid(TPStance_DEPRECATED))
	{
		Stance = TPStance_DEPRECATED;

		UE_LOG(LogTemp, Warning,
			TEXT("%s: migrated TPStance to Stance. The first person stance was '%s' and has been ")
			TEXT("dropped. Re-save this asset to keep the migration."),
			*GetName(),
			IsValid(FPStance_DEPRECATED) ? *FPStance_DEPRECATED->GetName() : TEXT("none"));
	}
}

UStaticMesh* UEquippableItemData::GetPickupMesh() const
{
	if (UStaticMesh* Own = Super::GetPickupMesh())
	{
		return Own;
	}

	return TPStaticMesh;
}
