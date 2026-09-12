// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sound/SoundBase.h"

#include "SoundReplicationComponent.generated.h"


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class COOPSURVIVAL_API USoundReplicationComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	USoundReplicationComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

public:
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Sound")
	void PlaySoundAtLocation(USoundBase* _Sound, FVector _Location);

protected:
	UFUNCTION(Server, Reliable)
	void ServerPlaySoundAtLocation(USoundBase* _Sound, FVector _Location);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlaySoundAtLocation(USoundBase* _Sound, FVector _Location);
};
