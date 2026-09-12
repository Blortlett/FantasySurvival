// Fill out your copyright notice in the Description page of Project Settings.


#include "WeaponTypeData.h"

void UWeaponTypeData::PostLoad()
{
	Super::PostLoad();

	// Assets saved before the offset scheme carry absolute arm placements under
	// the old names. In that scheme the hip placement doubled as the rig's rest
	// pose, so it translates as: the rest belongs on the character
	// (ArmsRestLocation), the hip offset is zero by definition, and the aim
	// offset is however far the aim pose sat from the hip pose.
	const bool HasOldData = !HipArmsLocation_DEPRECATED.IsNearlyZero()
		|| !AimArmsLocation_DEPRECATED.IsNearlyZero()
		|| !HipArmsRotation_DEPRECATED.IsNearlyZero()
		|| !AimArmsRotation_DEPRECATED.IsNearlyZero();

	// Only an asset whose new fields are all untouched migrates — one re-tuned
	// and re-saved under the offset scheme is left alone
	const bool NewFieldsUntouched = HipArmsOffset.IsNearlyZero()
		&& AimArmsOffset.IsNearlyZero()
		&& HipArmsRotationOffset.IsNearlyZero()
		&& AimArmsRotationOffset.IsNearlyZero();

	if (!HasOldData || !NewFieldsUntouched) { return; }

	AimArmsOffset = AimArmsLocation_DEPRECATED - HipArmsLocation_DEPRECATED;
	AimArmsRotationOffset = AimArmsRotation_DEPRECATED - HipArmsRotation_DEPRECATED;

	UE_LOG(LogTemp, Warning,
		TEXT("%s: migrated ADS arm placement from the old absolute properties. ")
		TEXT("AimArmsOffset is now %s. The old hip placement was %s / %s — that value ")
		TEXT("belongs on the FP character Blueprint as ArmsRestLocation/Rotation if it ")
		TEXT("isn't tuned there already. Re-save this asset to keep the migration."),
		*GetName(), *AimArmsOffset.ToCompactString(),
		*HipArmsLocation_DEPRECATED.ToCompactString(), *HipArmsRotation_DEPRECATED.ToCompactString());
}
