// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "WeatherTypes.h"
#include "TimerManager.h"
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

	UFUNCTION(BlueprintPure, Category = "Weather")
	EWeatherType GetCurrentWeather() const { return CurrentWeather; }

	UFUNCTION(BlueprintCallable, Category = "Weather")
	//Called by the server's weather cycle. Clients cannot change shared weather.
	void SetCurrentWeather(EWeatherType _Weather);

protected:
	virtual void BeginPlay() override;
	// The party's shared quest progress. Here rather than on the character
	// because it has to survive a death and respawn, and because one player
	// flicking the lever finishes the game for everyone.
	//
	// Set its QuestLine on BP_CoopGameState.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Quest")
	TObjectPtr<UQuestComponent> QuestComponent;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentWeather, BlueprintReadOnly, Category = "Weather")
	EWeatherType CurrentWeather = EWeatherType::Clear;

	UFUNCTION()
	void OnRep_CurrentWeather();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	//Weather
	void ChooseNextWeather();
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	//Change to 0.35f for a 35% chance.
	float RainChance = 1.f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "1.0"))
	//TODO: Change to 300.f if it works
	float MinWeatherDuration = 5.f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "1.0"))
	//TODO: Change to 600.f if it works
	float MaxWeatherDuration = 10.f;
	
	FTimerHandle WeatherTimerHandle;

public:
	UFUNCTION(BlueprintPure, Category = "Quest")
	UQuestComponent* GetQuestComponent() const { return QuestComponent; }
};
