// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopGameState.h"
#include "PlayerCharacter.h"
#include "QuestComponent.h"
#include "Net/UnrealNetwork.h"

ACoopGameState::ACoopGameState()
{
    PrimaryActorTick.bCanEverTick = false;

    // Part of the actor rather than something spawned, so it exists on every
    // machine with no spawning logic behind it
    QuestComponent = CreateDefaultSubobject<UQuestComponent>(TEXT("QuestComponent"));
}

void ACoopGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ACoopGameState, CurrentWeather);
}

void ACoopGameState::ChooseNextWeather()
{
	if (!HasAuthority())
	{
		return;
	}
	
	const float Chance = FMath::Clamp(RainChance, 0.f, 1.f);
	//Currently only supports raining or clear weather
	//TODO: Add other weather effects (such as blizzard for snow biome)
	const EWeatherType NextWeather = FMath::FRand() < Chance ? EWeatherType::Rain : EWeatherType::Clear;
	
	SetCurrentWeather(NextWeather);
	//This ensures MinDuration and MaxDuration are the min and max, just in case of a misapplied change to MinWeatherDuration/MaxWeatherDuration
	const float MinDuration = FMath::Min(MinWeatherDuration, MaxWeatherDuration);
	const float MaxDuration = FMath::Max(MinWeatherDuration, MaxWeatherDuration);
	const float Duration = FMath::FRandRange(MinDuration, MaxDuration);
	
	GetWorldTimerManager().SetTimer(WeatherTimerHandle, this, &ACoopGameState::ChooseNextWeather, Duration, false);
}

void ACoopGameState::SetCurrentWeather(EWeatherType _Weather)
{
	//Rejects the change if not the server or if the proposed weather is the same as the current weather
	if (!HasAuthority() || CurrentWeather == _Weather) { return; }

	CurrentWeather = _Weather;
	
	OnRep_CurrentWeather();
}

void ACoopGameState::BeginPlay()
{
	Super::BeginPlay();
	
	if (HasAuthority())
	{
		ChooseNextWeather();
	}
}

void ACoopGameState::OnRep_CurrentWeather()
{
    APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
    APlayerCharacter* Character = PlayerController ? Cast<APlayerCharacter>(PlayerController->GetPawn()) : nullptr;

    if (IsValid(Character))
    {
        Character->RefreshWeatherEffects(CurrentWeather);
    }
}
