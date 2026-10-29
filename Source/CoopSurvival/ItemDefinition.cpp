// Fill out your copyright notice in the Description page of Project Settings.


#include "ItemDefinition.h"
#include "Engine/StaticMesh.h"

UStaticMesh* UItemDefinition::GetPickupMesh() const
{
    return PickupMesh.LoadSynchronous();
}
