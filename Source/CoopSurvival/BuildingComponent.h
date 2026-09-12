// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "BuildingReplicated.h"
#include "Camera/CameraComponent.h"

#include "BuildingComponent.generated.h"


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class COOPSURVIVAL_API UBuildingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UBuildingComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	bool IsInBuildMode = false;

	UPROPERTY(EditDefaultsOnly, Category = "Snapping")
	float SnapRotateAngleIncrement = 5.0f;

	// Both can be nullptr when building is not selected
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Building")
	TObjectPtr<UBuildableAsset> SelectedBuildingAsset;

	UPROPERTY()
	TObjectPtr<ABuilding> CurrentBlueprintBuilding;

	UPROPERTY(EditDefaultsOnly, Category = "Building")
	float MaxBuildDistance = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UMaterialInterface> BlueprintModeOverlayMaterial;

	// Spawns building
	UFUNCTION(Server, Reliable)
	void ServerSpawnBuilding(UBuildableAsset* _BuildingAsset, FVector _Location, FRotator _Rotation);

	// Linetraces out from camera to get placement Location
	void UpdateBuildingPlacement(UCameraComponent* _Camera);

	//
	// Sound
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> BuildingPlaceSound;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void ToggleBuildMode();

	// Build mode swallows the primary click, so the caller has to know before
	// deciding whether that click was a swing or a wall
	bool GetIsInBuildMode() const { return IsInBuildMode; }

	// Returns true if successfull
	bool PlaceBuilding();

	void SnapRotateBuilding(bool _IsClockwise);
};
