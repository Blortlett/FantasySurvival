// Fill out your copyright notice in the Description page of Project Settings.


#include "ToolItemData.h"
#include "PlayerCharacter.h"

void UToolItemData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->SwingTool(this);
}

void UToolItemData::HoldPrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	// A tool with no montage lands its hit the moment it is swung, so nothing
	// would hold the next swing back and the hold would hit every frame
	if (!_User->GetActionMontage(this)) { return; }

	_User->SwingTool(this);
}

float UToolItemData::GetGatherRate(FGameplayTag _ResourceType) const
{
	// An untagged node is one nobody filled a ResourceType in on — a corpse
	// being butchered, or content that predates the tags. Worked at full rate
	// rather than at the penalty: the penalty is for a material this tool is
	// wrong for, and a node that has not said what it is made of has not said
	// this tool is wrong for it.
	if (!_ResourceType.IsValid()) { return 1.0f; }

	if (const float* Rate = GatherRates.Find(_ResourceType))
	{
		return FMath::Max(0.0f, *Rate);
	}

	return DefaultGatherRate;
}

USoundBase* UToolItemData::GetImpactSound(FGameplayTag _ResourceType) const
{
	if (_ResourceType.IsValid())
	{
		if (const TObjectPtr<USoundBase>* Sound = ImpactSounds.Find(_ResourceType))
		{
			if (*Sound) { return *Sound; }
		}
	}

	return HitSound;
}
