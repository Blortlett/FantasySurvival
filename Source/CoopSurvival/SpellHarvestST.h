// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpellHarvestST.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class APlayerCharacter;
class USceneComponent;

UCLASS()
class COOPSURVIVAL_API ASpellHarvestST : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	ASpellHarvestST();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SpellMesh;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> SpellHitbox;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SwingPivot;
	
	UPROPERTY(EditDefaultsOnly, Category = "Harvesting")
	float SwingDuration = 0.5f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Harvesting")
	float SwingAngle = 90.f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Harvesting")
	float HarvestDamage = 25.f;

private:
	float ElapsedTime = 0.f;
	
	FRotator StartingRotation;
	
	TSet<AActor*> HitActors;
	
	void PerformHitDetection();
public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

};
