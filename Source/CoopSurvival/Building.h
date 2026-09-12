// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "Components/StaticMeshComponent.h"
#include "BuildableAsset.h"
#include "HealthComponent.h"

#include "Building.generated.h"

UCLASS()
class COOPSURVIVAL_API ABuilding : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	ABuilding();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	UPROPERTY(ReplicatedUsing = OnRep_UpdateBuildingAsset)
	TObjectPtr<UBuildableAsset> BuildingAsset;

	UFUNCTION()
	void OnRep_UpdateBuildingAsset();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> StaticMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Health")
	TObjectPtr<UHealthComponent> HealthComponent;

public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	void SetBuildingAsset(TObjectPtr<UBuildableAsset> _BuildingAsset);

	// Overlaps if blueprint otherwise blocks
	void SetBlueprintMode(bool _IsBlueprint, UMaterialInterface* _OverlayMaterial = nullptr);

	void SetVisibility(bool _IsVisible);
};
