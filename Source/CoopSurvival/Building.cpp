// Fill out your copyright notice in the Description page of Project Settings.


#include "Building.h"

#include "Net/UnrealNetwork.h"

// Sets default values
ABuilding::ABuilding()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;

	StaticMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StaticMesh"));
	RootComponent = StaticMesh;

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

}

void ABuilding::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ABuilding, BuildingAsset);
}

// Called when the game starts or when spawned
void ABuilding::BeginPlay()
{
	Super::BeginPlay();
}

void ABuilding::OnRep_UpdateBuildingAsset()
{
	SetBuildingAsset(BuildingAsset);
}

// Called every frame
void ABuilding::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void ABuilding::SetBuildingAsset(TObjectPtr<UBuildableAsset> _BuildingAsset)
{
	// Holds the buildings asset data
	BuildingAsset = _BuildingAsset;

	// Sets static mesh and material
	StaticMesh->SetStaticMesh(BuildingAsset->StaticMesh);

	// If material not set then ignore
	if (IsValid(BuildingAsset->Material))
	{
		StaticMesh->SetMaterial(0, BuildingAsset->Material);
	}
}

// Overlaps if blueprint otherwise blocks
void ABuilding::SetBlueprintMode(bool _IsBlueprint, UMaterialInterface* _OverlayMaterial)
{
	StaticMesh->SetCollisionProfileName(_IsBlueprint ? TEXT("OverlapAll") : TEXT("BlockAll"));
	// Disables damage in in blueprint mode
	HealthComponent->SetDamageEnabled(!_IsBlueprint);

	if (_OverlayMaterial != nullptr)
	{
		// Set overlay material
		StaticMesh->SetOverlayMaterial(_OverlayMaterial);
	}
	else
	{
		// Remove overlay material
		StaticMesh->SetOverlayMaterial(nullptr);
	}
}

void ABuilding::SetVisibility(bool _IsVisible)
{
	StaticMesh->SetVisibility(_IsVisible);
}

