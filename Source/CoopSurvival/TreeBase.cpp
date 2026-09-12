// Fill out your copyright notice in the Description page of Project Settings.


#include "TreeBase.h"
#include "Net/UnrealNetwork.h"

// Sets default values
ATreeBase::ATreeBase()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;

	DefaultRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(DefaultRoot);

	SkeletalMeshTop = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("TreeTop"));
	SkeletalMeshTop->SetupAttachment(RootComponent);

	SkeletalMeshTop->SetVisibility(false, true);

	StaticMeshStump = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TreeStump"));
	StaticMeshStump->SetupAttachment(RootComponent);

	StaticMeshStump->SetVisibility(false, true);

	StaticFullMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TreeFull"));
	StaticFullMesh->SetupAttachment(RootComponent);

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
}

void ATreeBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATreeBase, IsTreeDead);
	DOREPLIFETIME(ATreeBase, FallDirection);
}

// Called when the game starts or when spawned
void ATreeBase::BeginPlay()
{
	Super::BeginPlay();
	
	// Binds on death function
	HealthComponent->OnDeath.AddDynamic(this, &ATreeBase::OnTreeDeath);
}

void ATreeBase::ServerFellTree_Implementation(FVector _Direction)
{
	if (!HasAuthority()) { return; }

	UE_LOG(LogTemp, Warning, TEXT("ServerFellTree_Implementation"));

	IsTreeDead = true;
	FallDirection = _Direction;
}

void ATreeBase::OnTreeDeath(AActor* _Attacker)
{
	// Switched off rather than destroyed. A felled tree takes no more damage
	// either way, but the harvest component is bound to this component's
	// delegates and is broadcast to from inside this very call — destroying it
	// here makes the last swing's wood depend on which handler was registered
	// first.
	HealthComponent->SetDamageEnabled(false);

	StaticMeshStump->SetVisibility(true, true);
	SkeletalMeshTop->SetVisibility(true, true);
	StaticFullMesh->SetVisibility(false, false);

	UE_LOG(LogTemp, Warning, TEXT("OnTreeDeath"));

	// Fall in opposite direction of attacker
	ServerFellTree(-_Attacker->GetActorForwardVector());
}

void ATreeBase::OnRep_TreeFall()
{
	UE_LOG(LogTemp, Warning, TEXT("OnRep Tree fall"));
	TreeFall();
}

// Called every frame
void ATreeBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

bool ATreeBase::GetIsTreeDead()
{
	return IsTreeDead;
}

UHealthComponent* ATreeBase::GetHealthComponent()
{
	return HealthComponent;
}

