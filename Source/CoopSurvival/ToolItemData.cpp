// Fill out your copyright notice in the Description page of Project Settings.


#include "ToolItemData.h"
#include "PlayerCharacter.h"

void UToolItemData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	_User->SwingTool(this);
}
