// Fill out your copyright notice in the Description page of Project Settings.


#include "DeployableComponent.h"

#include "Net/UnrealNetwork.h"

UDeployableComponent::UDeployableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDeployableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UDeployableComponent, DeployableId);
	DOREPLIFETIME(UDeployableComponent, CatalogIndex);
}

void UDeployableComponent::InitialiseFromRecord(uint32 _DeployableId, int32 _CatalogIndex)
{
	DeployableId = _DeployableId;
	CatalogIndex = _CatalogIndex;
}
