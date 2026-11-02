// Fill out your copyright notice in the Description page of Project Settings.


#include "SpellHarvestST.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"

#include "PlayerCharacter.h"
#include "ResourceNode.h"
#include "HarvestableComponent.h"
#include "HealthComponent.h"
#include "GameplayTagContainer.h"


// Sets default values
ASpellHarvestST::ASpellHarvestST()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
	
	bReplicates = true;
	SetReplicateMovement(true);
	
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	
	SwingPivot = CreateDefaultSubobject<USceneComponent>(TEXT("SwingPivot"));
	SwingPivot->SetupAttachment(SceneRoot);
	
	SpellMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SpellMesh"));
	SpellMesh->SetupAttachment(SwingPivot);
	
	SpellHitbox = CreateDefaultSubobject<UBoxComponent>(TEXT("SpellHitbox"));
	SpellHitbox->SetupAttachment(SceneRoot);
	
	SpellHitbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SpellHitbox->SetCollisionResponseToAllChannels(ECR_Ignore);
	//SpellHitbox->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	SpellHitbox->SetGenerateOverlapEvents(true);

}

// Called when the game starts or when spawned
void ASpellHarvestST::BeginPlay()
{
	Super::BeginPlay();
	
	UE_LOG(LogTemp, Warning, TEXT("SpellHarvestST BeginPlay"));
	
	StartingRotation = SwingPivot->GetRelativeRotation();
}

// Called every frame
void ASpellHarvestST::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	
	if (!HasAuthority())
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("SpellHarvestST Tick"));
	
	ElapsedTime += DeltaTime;
	
	const float Alpha = FMath::Clamp(ElapsedTime / SwingDuration, 0.f, 1.f);
	const float CurrentAngle = FMath::Lerp(115.f + SwingAngle * 0.5f, 115.f - SwingAngle * 0.5f, Alpha) - StartingRotation.Yaw;
	SwingPivot->SetRelativeRotation(StartingRotation + FRotator(0.f, CurrentAngle, 0.f));
	
	PerformHitDetection();
	
	if (ElapsedTime >= SwingDuration)
	{
		Destroy();
	}
}

void ASpellHarvestST::PerformHitDetection()
{
    if (!HasAuthority())
    {
        return;
    }

    if (!IsValid(SpellHitbox))
    {
        return;
    }

    APlayerCharacter* Caster = Cast<APlayerCharacter>(GetOwner());

    if (!IsValid(Caster))
    {
        UE_LOG(LogTemp, Warning, TEXT("Harvest: Caster invalid"));
        return;
    }

    const FVector StartPosition = SpellHitbox->GetComponentLocation();
    const FVector EndPosition = StartPosition +
        SpellHitbox->GetForwardVector() * 150.f;

    FHitResult HitResult;
    FCollisionQueryParams QueryParams;
    QueryParams.AddIgnoredActor(this);
    QueryParams.AddIgnoredActor(Caster);

    const bool bHit = GetWorld()->LineTraceSingleByChannel(
        HitResult,
        StartPosition,
        EndPosition,
        ECC_Visibility,
        QueryParams
    );

    if (!bHit || !HitResult.bBlockingHit)
    {
        return;
    }

    AActor* HitActor = HitResult.GetActor();

    UE_LOG(LogTemp, Warning,
        TEXT("Harvest: Hit %s | Component: %s | Instance: %d"),
        *GetNameSafe(HitActor),
        *GetNameSafe(HitResult.GetComponent()),
        HitResult.Item);

    // Case 1: The trace hit an existing resource node.
    if (AResourceNode* ResourceNode = Cast<AResourceNode>(HitActor))
    {
        if (HitActors.Contains(HitActor) || ResourceNode->IsDepleted())
        {
            return;
        }

        UHarvestableComponent* Harvestable =
            HitActor->FindComponentByClass<UHarvestableComponent>();

        UHealthComponent* Health =
            HitActor->FindComponentByClass<UHealthComponent>();

        if (!IsValid(Harvestable) || !IsValid(Health))
        {
            return;
        }

        const FGameplayTag WoodTag =
            FGameplayTag::RequestGameplayTag(TEXT("Harvest.Wood"));

        if (Harvestable->GetResourceType() != WoodTag)
        {
            return;
        }

        HitActors.Add(HitActor);

        const float SweetSpotMultiplier =
            ResourceNode->ProcessSweetSpot(Caster, HitResult.ImpactPoint);

        Health->DamageActor(
            HarvestDamage * SweetSpotMultiplier,
            Caster
        );

        UE_LOG(LogTemp, Warning,
            TEXT("Harvest: Damaged resource node %s"),
            *HitActor->GetName());

        return;
    }

    // Case 2: The trace hit a painted foliage instance.
    UInstancedStaticMeshComponent* FoliageComponent =
        Cast<UInstancedStaticMeshComponent>(HitResult.GetComponent());

    if (IsValid(FoliageComponent) && HitResult.Item != INDEX_NONE)
    {
        Caster->ApplySpellHitToFoliage(
            FoliageComponent,
            HitResult.Item,
            HitResult.ImpactPoint,
            HarvestDamage
        );

        return;
    }
}

