// Fill out your copyright notice in the Description page of Project Settings.


#include "WeaponTypeData.h"
#include "PlayerCharacter.h"

void UWeaponTypeData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->FireWeapon(this);
}
