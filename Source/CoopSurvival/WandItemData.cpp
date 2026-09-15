// Fill out your copyright notice in the Description page of Project Settings.


#include "WandItemData.h"

#include "AttackTypeData.h"
#include "PlayerCharacter.h"

void UWandItemData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->CastSpell(this);
}

bool UWandItemData::AllowsAttackType(const UAttackTypeData* _AttackType) const
{
	if (!IsValid(_AttackType)) { return false; }

	return AllowedAttackTypes.Contains(_AttackType);
}
