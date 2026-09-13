// Fill out your copyright notice in the Description page of Project Settings.


#include "FPArmsAnimInstance.h"
#include "AnimStanceData.h"
#include "EquippableItemData.h"

UAnimStanceData* UFPArmsAnimInstance::ResolveStance(const UEquippableItemData* _Item) const
{
	if (IsValid(_Item) && IsValid(_Item->FPStance)) { return _Item->FPStance; }

	return DefaultStance;
}
