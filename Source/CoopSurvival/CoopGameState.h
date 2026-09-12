// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"

#include "Engine/DirectionalLight.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/SkyAtmosphereComponent.h"

#include "CoopGameState.generated.h"

class UQuestComponent;

/**
 *
 */
UCLASS()
class COOPSURVIVAL_API ACoopGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ACoopGameState();

	virtual void BeginPlay() override;

	virtual void Tick(float DeltaTime) override;


protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// The party's shared quest progress. Here rather than on the character
	// because it has to survive a death and respawn, and because one player
	// flicking the lever finishes the game for everyone.
	//
	// Set its QuestLine on BP_CoopGameState.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Quest")
	TObjectPtr<UQuestComponent> QuestComponent;

	// In seconds
	UPROPERTY(EditDefaultsOnly)
	float DaySpeed = 0.05f;

	UPROPERTY(EditDefaultsOnly)
	float NightSpeed = 5.0f;

	TObjectPtr<ADirectionalLight> DirectionalLightSun;
	UPROPERTY(EditDefaultsOnly)
	float BaseSunIntensity = 2.0f;
	UPROPERTY(EditDefaultsOnly)
	float MaxSunIntensity = 15.0f;

	TObjectPtr<ADirectionalLight> DirectionalLightMoon;
	TObjectPtr<AVolumetricCloud> VolumetricCloud;
	TObjectPtr<ASkyAtmosphere> SkyAtmosphere;

	// 0 to 1
	UPROPERTY(ReplicatedUsing = OnRep_TimeOfDay)
	float TimeOfDay;

	UPROPERTY(Replicated)
	bool IsDay;

	// Updates time of day on all clients
	UFUNCTION()
	void OnRep_TimeOfDay();

	UFUNCTION()
	void UpdateSunPosition();

public:
	UFUNCTION(BlueprintCallable)
	float GetTimeOfDay();

	UFUNCTION(BlueprintPure, Category = "Quest")
	UQuestComponent* GetQuestComponent() const { return QuestComponent; }
};
