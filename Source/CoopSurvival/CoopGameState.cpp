// Fill out your copyright notice in the Description page of Project Settings.


#include "CoopGameState.h"

#include "QuestComponent.h"

#include "SunPosition.h"
#include "Net/UnrealNetwork.h"
#include "Components/DirectionalLightComponent.h"
#include "Kismet/GameplayStatics.h"

ACoopGameState::ACoopGameState()
{
    PrimaryActorTick.bCanEverTick = true;

    // Part of the actor rather than something spawned, so it exists on every
    // machine with no spawning logic behind it
    QuestComponent = CreateDefaultSubobject<UQuestComponent>(TEXT("QuestComponent"));

    TimeOfDay = 0.3f;
    IsDay = true;
}

void ACoopGameState::BeginPlay()
{
    Super::BeginPlay();

    //
    // Find and set directional light as the sun
    //

    TArray<AActor*> DirectionalLights;

    UGameplayStatics::GetAllActorsOfClass(GetWorld(), ADirectionalLight::StaticClass(), DirectionalLights);

    DirectionalLightSun = Cast<ADirectionalLight>(DirectionalLights[0]);
    DirectionalLightSun->SetMobility(EComponentMobility::Movable);

    DirectionalLightMoon = Cast<ADirectionalLight>(DirectionalLights[1]);
    DirectionalLightMoon->SetMobility(EComponentMobility::Movable);

    TArray<AActor*> VolumetricClouds;

    UGameplayStatics::GetAllActorsOfClass(GetWorld(), AVolumetricCloud::StaticClass(), VolumetricClouds);

    VolumetricCloud = Cast<AVolumetricCloud>(VolumetricClouds[0]);


    TArray<AActor*> SkyAtmospheres;

    UGameplayStatics::GetAllActorsOfClass(GetWorld(), ASkyAtmosphere::StaticClass(), SkyAtmospheres);

    SkyAtmosphere = Cast<ASkyAtmosphere>(SkyAtmospheres[0]);
}

void ACoopGameState::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    // Only runs on host
    if (!HasAuthority()) { return; }

    // Increases time of day or night
    TimeOfDay += (IsDay ? DaySpeed : NightSpeed) * DeltaTime * 0.01f;

    // Rolls over after 24 hours
    if (TimeOfDay > 1.0f)
    {
        TimeOfDay -= 1.0f;

        // Toggle day/night
        IsDay = !IsDay;
    }

    // Updates for host
    UpdateSunPosition();
}

void ACoopGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(ACoopGameState, TimeOfDay);
}

void ACoopGameState::OnRep_TimeOfDay()
{
    UpdateSunPosition();
}

void ACoopGameState::UpdateSunPosition()
{
    //
    // Calculates time of day
    //

    float Time = 16.0f + TimeOfDay * 19.0f;

    if (Time > 24.0f)
    {
        Time -= 24.0f;
    }

    int Hours = FMath::FloorToInt(Time);
    float MinutesFloat = (Time - (float)Hours) * 60.0f;
    int Minutes = FMath::FloorToInt(MinutesFloat);
    int Seconds = FMath::FloorToInt((MinutesFloat - (float)Minutes) * 60.0f);

    FSunPositionData SunPositionData;
    USunPositionFunctionLibrary::GetSunPosition(
        63.5211f,
        -154.4239f,
        -9.f,
        false,
        2000, 1, 12,
        Hours, Minutes, Seconds,
        SunPositionData
    );


    //
    // Sets sun rotation
    //

    FRotator TargetSunRotation;
    TargetSunRotation.Pitch = -SunPositionData.Elevation;
    TargetSunRotation.Yaw = SunPositionData.Azimuth;
    TargetSunRotation.Roll = 0.f;

    DirectionalLightSun->SetActorRotation(TargetSunRotation);
    DirectionalLightMoon->SetActorRotation(TargetSunRotation);

    // If sun bellow sky then switch to moon
    if (!IsDay)
    {
        DirectionalLightSun->GetLightComponent()->SetVisibility(false);
        DirectionalLightMoon->GetLightComponent()->SetVisibility(true);

        DirectionalLightSun->GetLightComponent()->SetActive(false);
        DirectionalLightMoon->GetLightComponent()->SetActive(true);

        VolumetricCloud->SetActorHiddenInGame(true);
        SkyAtmosphere->SetActorHiddenInGame(true);
    }
    else
    {
        DirectionalLightSun->GetLightComponent()->SetVisibility(true);
        DirectionalLightMoon->GetLightComponent()->SetVisibility(false);

        DirectionalLightSun->GetLightComponent()->SetActive(true);
        DirectionalLightMoon->GetLightComponent()->SetActive(false);

        VolumetricCloud->SetActorHiddenInGame(false);
        SkyAtmosphere->SetActorHiddenInGame(false);
    }

    // Sets sun instensity
    if (TimeOfDay <= 0.5f)
    {
        DirectionalLightSun->GetLightComponent()->SetIntensity(FMath::Lerp(BaseSunIntensity, MaxSunIntensity, TimeOfDay * 2.0f));
    }
    else
    {
        DirectionalLightSun->GetLightComponent()->SetIntensity(FMath::Lerp(BaseSunIntensity, MaxSunIntensity, 2.0f - (TimeOfDay * 2.0f)));
    }
}

float ACoopGameState::GetTimeOfDay()
{
    return TimeOfDay;
}
