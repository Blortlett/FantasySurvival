// Fill out your copyright notice in the Description page of Project Settings.


#include "ArmourComponent.h"

#include "HotbarComponent.h"
#include "ArmourItemData.h"
#include "CoopPlayerState.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "Misc/MapErrors.h"
#include "Net/UnrealNetwork.h"

// Sets default values for this component's properties
UArmourComponent::UArmourComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
	//Amount of armour slots
	EquippedArmour.SetNum(5);

	// ...
	
}

void UArmourComponent::Server_EquipArmour_Implementation(int32 _SlotIndex)
{
	UE_LOG(
		LogTemp,
		Warning,
		TEXT("[ArmourDebug] Server_EquipArmour called. Authority: %d, Slot: %d"),
		GetOwner() ? GetOwner()->HasAuthority() : false,
		_SlotIndex
	);

	
	if (!IsValid(Hotbar) || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	
	if (_SlotIndex != Hotbar->GetActiveSlotIndex())
	{
		return;
	}
	
	UArmourItemData* Armour = Cast<UArmourItemData>(Hotbar->GetActiveItem());
	
	if (!IsValid(Armour))
	{
		return;
	}
	
	const int32 Index = GetSlotIndex(Armour->EquipmentSlot);
	
	if (!EquippedArmour.IsValidIndex(Index))
	{
		return;
	}
	
	//TODO: Replace armour currently occupying the slot (this needs to be reworked later)
	EquippedArmour[Index] = Armour;
	
	RefreshArmourMeshes();
}

UArmourItemData* UArmourComponent::GetEquippedArmour(EArmourEquipmentSlot _Slot) const
{
	const int32 Index = GetSlotIndex(_Slot);
	
	
	return EquippedArmour.IsValidIndex(Index) ? EquippedArmour[Index].Get() : nullptr;
}

void UArmourComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(UArmourComponent, EquippedArmour);
}

void UArmourComponent::OnRep_EquippedArmour()
{
	RefreshArmourMeshes();
}

void UArmourComponent::RefreshArmourMeshes()
{
	if (!IsValid(CharMesh))
	{
		return;
	}
	
	for (int32 i = 0; i < 5; i++)
	{
		if (!ArmourStaticMeshes.IsValidIndex(i) || !ArmourSkeletalMeshes.IsValidIndex(i))
		{
			continue;
		}
		
		
		UStaticMeshComponent* StaticComponent = ArmourStaticMeshes[i];
		
		USkeletalMeshComponent* SkeletalComponent = ArmourSkeletalMeshes[i];
		
		if (!IsValid(StaticComponent) || !IsValid(SkeletalComponent))
		{
			continue;
		}
		
		//Clear both component types before applying the new item
		StaticComponent->SetStaticMesh(nullptr);
		StaticComponent->SetVisibility(false);
		
		SkeletalComponent->SetSkeletalMesh(nullptr);
		SkeletalComponent->SetVisibility(false);
		
		if (!EquippedArmour.IsValidIndex(i))
		{
			continue;
		}
		
		UArmourItemData* Armour = EquippedArmour[i];
		
		if (!IsValid(Armour))
		{
			continue;
		}
		
		UE_LOG(
	LogTemp,
	Warning,
	TEXT("[ArmourDebug] Slot index: %d | EquipmentSlot: %d | StaticMesh: %s"),
	i,
	static_cast<int32>(Armour->EquipmentSlot),
	IsValid(Armour->StaticMesh)
		? *Armour->StaticMesh->GetName()
		: TEXT("None")
);
		
		//Prioritise using skeletal meshes
		if (IsValid(Armour->SkeletalMesh))
		{
			SkeletalComponent->SetSkeletalMeshAsset(Armour->SkeletalMesh);
			SkeletalComponent->SetLeaderPoseComponent(CharMesh);
			SkeletalComponent->SetVisibility(true);
		}
		else if (IsValid(Armour->StaticMesh))
		{
			StaticComponent->SetStaticMesh(Armour->StaticMesh);
			//Might not be necessary, but just in case, relative transform the helmet
			if (i == GetSlotIndex(EArmourEquipmentSlot::Head))
			{
				StaticComponent->AttachToComponent(CharMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("head"));
				
				StaticComponent->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
			}
		}
		else
		{
			StaticComponent->AttachToComponent(CharMesh, FAttachmentTransformRules::KeepRelativeTransform);
		}
		
		StaticComponent->SetVisibility(true);
	}
}

int32 UArmourComponent::GetSlotIndex(EArmourEquipmentSlot _Slot) const
{
	return static_cast<int32>(_Slot);
}


// Called when the game starts
void UArmourComponent::BeginPlay()
{
	Super::BeginPlay();
	
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	
	if (!IsValid(Character))
	{
		UE_LOG(LogTemp, Warning, TEXT("ArmourComponent: Owner is not ACharacter"));
		
		return;
	}
	
	CharMesh = Character->GetMesh();
	Hotbar = Character->FindComponentByClass<UHotbarComponent>();
	
	if (!IsValid(CharMesh))
	{
		UE_LOG(LogTemp, Warning, TEXT("ArmourComponent: Character has no body mesh"));
	}
	
	ArmourStaticMeshes.SetNum(5);
	ArmourSkeletalMeshes.SetNum(5);
	
	for (int32 i = 0; i < 5; i++)
	{
		//Static mesh assignment
		UStaticMeshComponent* StaticComponent = NewObject<UStaticMeshComponent>(GetOwner(), *FString::Printf(TEXT("ArmourStatic_%d"), i));
		
		StaticComponent->SetupAttachment(CharMesh);
		StaticComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StaticComponent->SetGenerateOverlapEvents(false);
		StaticComponent->SetVisibility(false);
		StaticComponent->SetOwnerNoSee(false);
		StaticComponent->SetOnlyOwnerSee(false);
		
		StaticComponent->RegisterComponent();
		
		ArmourStaticMeshes[i] = StaticComponent;
		
		//Skeletal mesh assignment (anything that should follow body animation)
		USkeletalMeshComponent* SkeletalComponent = NewObject<USkeletalMeshComponent>(GetOwner(), *FString::Printf(TEXT("SkeletalMesh_%d"), i));
		
		SkeletalComponent->SetupAttachment(CharMesh);
		SkeletalComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkeletalComponent->SetGenerateOverlapEvents(false);
		SkeletalComponent->SetVisibility(false);
		SkeletalComponent->SetOwnerNoSee(false);
		SkeletalComponent->SetOnlyOwnerSee(false);
		
		SkeletalComponent->SetLeaderPoseComponent(CharMesh);
		
		SkeletalComponent->RegisterComponent();
		
		ArmourSkeletalMeshes[i] = SkeletalComponent;
	}
	
	RefreshArmourMeshes();

	// ...
	
}


// Called every frame
void UArmourComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

