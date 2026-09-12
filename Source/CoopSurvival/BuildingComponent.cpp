// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingComponent.h"
#include "PlayerCharacter.h"
#include "Net/UnrealNetwork.h"

#include "Landscape.h"

// Sets default values for this component's properties
UBuildingComponent::UBuildingComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	SetIsReplicatedByDefault(true);
}

// Called when the game starts
void UBuildingComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
	// Create building and set invisible
	if (CurrentBlueprintBuilding = GetWorld()->SpawnActor<ABuilding>(ABuilding::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator))
	{
		CurrentBlueprintBuilding->SetVisibility(false);
		CurrentBlueprintBuilding->SetBlueprintMode(true);
	}
}

// Called every frame
void UBuildingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (IsInBuildMode)
	{
		APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());
		if (IsValid(Player))
		{
			UpdateBuildingPlacement(Player->GetCamera());
		}

	}
}

void UBuildingComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

}

void UBuildingComponent::ToggleBuildMode()
{
	IsInBuildMode = !IsInBuildMode;

	if (!IsValid(CurrentBlueprintBuilding)) { return; }

	if (IsInBuildMode)
	{
		CurrentBlueprintBuilding->SetVisibility(true);
		CurrentBlueprintBuilding->SetBuildingAsset(SelectedBuildingAsset);
	}
	else
	{
		CurrentBlueprintBuilding->SetVisibility(false);
	}
}

// Returns true if successfull
bool UBuildingComponent::PlaceBuilding()
{
	if (!IsValid(CurrentBlueprintBuilding) || !IsInBuildMode) { return false; }

	// Get overlapping actors array
	TArray<AActor*> OverlappingActors;
	CurrentBlueprintBuilding->GetOverlappingActors(OverlappingActors);

	// Only proceed is overlapping with nothing except for landscapes
	for (AActor* OverlappedActor : OverlappingActors)
	{
		if (!OverlappedActor->IsA<ALandscape>()) { return false; }
	}



	//
	// Play build sound
	//

	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());
	if (IsValid(Player))
	{
		Player->GetSoundComponent()->PlaySoundAtLocation(BuildingPlaceSound, CurrentBlueprintBuilding->GetActorLocation());
	}


	//
	// Spawn building
	//

	ServerSpawnBuilding(SelectedBuildingAsset, CurrentBlueprintBuilding->GetActorLocation(), CurrentBlueprintBuilding->GetActorRotation());

	return true;
}

void UBuildingComponent::SnapRotateBuilding(bool _IsClockwise)
{
	// Return if there is no building to move
	if (!IsValid(CurrentBlueprintBuilding)) { return; }
	
	FRotator Rotation = CurrentBlueprintBuilding->GetActorRotation();

	// Adds rotation
	Rotation.Add(0.0f, _IsClockwise ? SnapRotateAngleIncrement : -SnapRotateAngleIncrement, 0.0f);

	// Sets new rotation
	CurrentBlueprintBuilding->SetActorRotation(Rotation);
}

void UBuildingComponent::ServerSpawnBuilding_Implementation(UBuildableAsset* _BuildingAsset, FVector _Location, FRotator _Rotation)
{
	// Just in case this function gets called directly
	if (!GetOwner()->HasAuthority()) { return; };

	// Creates new building in same location as placed
	ABuildingReplicated* NewBuilding = GetWorld()->SpawnActor<ABuildingReplicated>(_Location, _Rotation);

	NewBuilding->SetBlueprintMode(false);
	NewBuilding->SetBuildingAsset(_BuildingAsset);
}

// Linetraces out from camera to get placement Location
void UBuildingComponent::UpdateBuildingPlacement(UCameraComponent* _Camera)
{
	// Return if there is no building to move
	if (!IsValid(CurrentBlueprintBuilding)) { return; }

	FVector StartPosition = _Camera->GetComponentLocation();
	FVector EndPosition = StartPosition + (_Camera->GetForwardVector() * MaxBuildDistance);

	FHitResult HitResult;
	FCollisionQueryParams QueryParams;

	// Ignores player
	QueryParams.AddIgnoredActor(GetOwner());
	// Ignores building thats being moved
	QueryParams.AddIgnoredActor(CurrentBlueprintBuilding);

	// Line trace to find placement location
	GetWorld()->LineTraceSingleByChannel(
		HitResult,
		StartPosition,
		EndPosition,
		ECC_Visibility,
		QueryParams
	);

	// Return if hit nothing
	if (!HitResult.bBlockingHit) { return; }

	// Only move actor if hit landscape
	if (HitResult.GetActor()->IsA<ALandscape>())
	{
		CurrentBlueprintBuilding->SetActorLocation(HitResult.ImpactPoint);
	}
}

