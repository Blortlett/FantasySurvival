// Fill out your copyright notice in the Description page of Project Settings.


#include "WandItemData.h"

#include "AttackTypeData.h"
#include "LootTable.h"
#include "PlayerCharacter.h"
#include "RuneItemData.h"

#if WITH_EDITORONLY_DATA
#include "UObject/LinkerLoad.h"
#endif

void UWandItemData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->BeginCast(this, ECastSlot::Primary);
}

void UWandItemData::HoldPrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->HoldCast(this, ECastSlot::Primary);
}

void UWandItemData::ReleasePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->EndCast(this, ECastSlot::Primary);
}

void UWandItemData::UseSecondary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->BeginCast(this, ECastSlot::Secondary);
}

void UWandItemData::ReleaseSecondary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->EndCast(this, ECastSlot::Secondary);
}

UAttackTypeData* UWandItemData::GetDefaultPrimaryAttack() const
{
	for (UAttackTypeData* Attack : CastableAttacks)
	{
		if (IsValid(Attack)) { return Attack; }
	}

	return nullptr;
}

bool UWandItemData::CanCastPrimary(const UAttackTypeData* _Attack) const
{
	return IsValid(_Attack) && CastableAttacks.Contains(_Attack);
}

void UWandItemData::AppendLootExtras(TArray<FLootRollResult>& _OutResults) const
{
	const UAttackTypeData* Attack = GetDefaultPrimaryAttack();
	if (!IsValid(Attack) || !IsValid(Attack->CostRune)) { return; }

	const int32 Min = FMath::Max(0, LootRunesMin);
	const int32 Max = FMath::Max(Min, LootRunesMax);
	const int32 Quantity = FMath::RandRange(Min, Max);

	if (Quantity <= 0) { return; }

	FLootRollResult& Result = _OutResults.AddDefaulted_GetRef();
	Result.ItemDef = Attack->CostRune;
	Result.Quantity = Quantity;
}

void UWandItemData::PostLoad()
{
	Super::PostLoad();

#if WITH_EDITORONLY_DATA
	MigrateLegacyCastData();
#endif
}

#if WITH_EDITORONLY_DATA
namespace
{
	// Copies whichever half _Attack is missing. A spell that already has
	// montages or feedback of its own keeps them.
	void CopyLegacyCastData(UAttackTypeData* _Attack, const FCastMontageSet& _Montages, const FCastFeedback& _Feedback)
	{
		if (!IsValid(_Attack)) { return; }

		// A spell referenced from this wand may not have been read off disk yet,
		// and reading it later would overwrite the copy
		if (_Attack->HasAnyFlags(RF_NeedLoad))
		{
			if (FLinkerLoad* Linker = _Attack->GetLinker())
			{
				Linker->Preload(_Attack);
			}
		}

		bool bChanged = false;

		if (_Attack->CastMontages.IsEmpty() && !_Montages.IsEmpty())
		{
			_Attack->CastMontages = _Montages;
			bChanged = true;
		}

		if (!_Attack->Feedback.IsAuthored() && _Feedback.IsAuthored())
		{
			_Attack->Feedback = _Feedback;
			bChanged = true;
		}

		if (bChanged)
		{
			_Attack->GetPackage()->SetDirtyFlag(true);
		}
	}
}

void UWandItemData::MigrateLegacyCastData()
{
	if (CastableAttacks.Num() == 0 && PrimaryAttackType)
	{
		CastableAttacks.Add(PrimaryAttackType);
		GetPackage()->SetDirtyFlag(true);
	}

	FCastFeedback LegacyFeedback;
	LegacyFeedback.CastSound = CastSound;
	LegacyFeedback.FizzleSound = FizzleSound;
	LegacyFeedback.CastEffect = CastEffect;
	LegacyFeedback.ColourParameterName = ColourParameterName;
	LegacyFeedback.CastCameraShake = CastCameraShake;
	LegacyFeedback.FullChargeCastShakeScale = FullChargeCastShakeScale;
	LegacyFeedback.FullChargeFOVKick = FullChargeFOVKick;
	LegacyFeedback.FOVRecoverSpeed = FOVRecoverSpeed;
	LegacyFeedback.ChargeLoopSound = ChargeLoopSound;
	LegacyFeedback.ChargeAlphaParameterName = ChargeAlphaParameterName;
	LegacyFeedback.ChargeReadySound = ChargeReadySound;
	LegacyFeedback.ChargeReadyLoopSound = ChargeReadyLoopSound;
	LegacyFeedback.ChargeReadyLoopFadeInSeconds = ChargeReadyLoopFadeInSeconds;
	LegacyFeedback.ChargeCameraShake = ChargeCameraShake;
	LegacyFeedback.ChargeReadyCameraShake = ChargeReadyCameraShake;
	LegacyFeedback.ChargeFOVZoom = ChargeFOVZoom;

	// The wand's one set of feedback played for both of its buttons, so both
	// spells get a copy
	CopyLegacyCastData(PrimaryAttackType, PrimaryCastMontages, LegacyFeedback);
	CopyLegacyCastData(SecondaryAttackType, SecondaryCastMontages, LegacyFeedback);
}
#endif
