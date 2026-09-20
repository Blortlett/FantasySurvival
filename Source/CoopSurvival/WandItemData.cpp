// Fill out your copyright notice in the Description page of Project Settings.


#include "WandItemData.h"

#include "AttackTypeData.h"
#include "PlayerCharacter.h"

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

UAttackTypeData* UWandItemData::GetAttackType(ECastSlot _Slot) const
{
	return _Slot == ECastSlot::Primary ? PrimaryAttackType : SecondaryAttackType;
}

const FCastMontageSet& UWandItemData::GetCastMontages(ECastSlot _Slot) const
{
	return _Slot == ECastSlot::Primary ? PrimaryCastMontages : SecondaryCastMontages;
}
