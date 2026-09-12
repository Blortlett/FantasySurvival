// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "HealthComponent.h"

#include "TreeBase.generated.h"

UCLASS()
class COOPSURVIVAL_API ATreeBase : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	ATreeBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;


protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	UPROPERTY()
	TObjectPtr<USceneComponent> DefaultRoot;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree")
	TObjectPtr<USkeletalMeshComponent> SkeletalMeshTop;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree")
	TObjectPtr<UStaticMeshComponent> StaticMeshStump;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree")
	TObjectPtr<UStaticMeshComponent> StaticFullMesh;


	//
	// Health
	//

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Health")
	TObjectPtr<UHealthComponent> HealthComponent;

	UPROPERTY(ReplicatedUsing = OnRep_TreeFall, BlueprintReadOnly)
	FVector FallDirection;



	UPROPERTY(Replicated)
	bool IsTreeDead = false;

	UFUNCTION()
	void OnTreeDeath(AActor* _Attacker);

	UFUNCTION(Server, Reliable)
	void ServerFellTree(FVector _Direction);

	UFUNCTION()
	void OnRep_TreeFall();

	UFUNCTION(BlueprintImplementableEvent)
	void TreeFall();

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	bool GetIsTreeDead();

	// Can be nullptr
	UHealthComponent* GetHealthComponent();
};
