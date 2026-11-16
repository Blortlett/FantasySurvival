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

void UArmourComponent::Server_EquipArmour_Implementation(UInventoryComponent* _SourceInventory, int32 _SourceSlotIndex)
{
	APlayerCharacter* Character = Cast<APlayerCharacter>(GetOwner());
	
	if (!Character || !Character->HasAuthority() || !IsValid(_SourceInventory))
	{
		return;
	}
	//Only accept the players backpack or hotbar
	if (_SourceInventory != Character->GetInventoryComponent() && _SourceInventory != Character->GetHotbarComponent())
	{
		return;
	}
	
	if (_SourceSlotIndex < 0 || _SourceSlotIndex >= _SourceInventory->GetNumSlots())
	{
		return;
	}
	
	const FInventorySlot* SourceSlot = _SourceInventory->GetSlot(_SourceSlotIndex);
	
	if (!SourceSlot || SourceSlot->IsEmpty())
	{
		return;
	}
	
	UArmourItemData* NewArmour = Cast<UArmourItemData>(SourceSlot->ItemDef);
	
	if (!IsValid(NewArmour))
	{
		return;
	}
	
	const int32 ArmourIndex = GetSlotIndex(NewArmour->EquipmentSlot);
	
	if (!EquippedArmour.IsValidIndex(ArmourIndex))
	{
		return;
	}
	
	UArmourItemData* PreviousArmour = EquippedArmour[ArmourIndex];
	
	if (!_SourceInventory->RemoveItem(_SourceSlotIndex, 1))
	{
		return;
	}
	
	if (IsValid(PreviousArmour) && Character->StowItem(PreviousArmour, 1, false) > 0)
	{
		_SourceInventory->AddItemToSlot(_SourceSlotIndex, NewArmour, 1);
		return;
	}
	
	EquippedArmour[ArmourIndex] = NewArmour;
	RefreshArmourMeshes();
	OnArmourChanged.Broadcast();
}

void UArmourComponent::Server_UnequipArmour_Implementation(EArmourEquipmentSlot _ArmourSlot,
	UInventoryComponent* _DestinationInventory, int32 _DestinationSlotIndex)
{
	APlayerCharacter* Character = Cast<APlayerCharacter>(GetOwner());
	
	if (!Character)
	{
		return;
	}
	
	const int32 ArmourIndex = GetSlotIndex(_ArmourSlot);
	if (!EquippedArmour.IsValidIndex(ArmourIndex))
	{
		return;
	}
	
	UArmourItemData* Item = EquippedArmour[ArmourIndex];
	if (!IsValid(Item))
	{
		return;
	}
	
	if (_DestinationSlotIndex == INDEX_NONE)
	{
		if (_DestinationInventory != nullptr || Character->StowItem(Item, 1, false) > 0)
		{
			return;
		}
	}
	else
	{
		if (!IsValid(_DestinationInventory) 
			|| (_DestinationInventory != Character->GetInventoryComponent() && _DestinationInventory != Character->GetHotbarComponent()) 
			|| _DestinationSlotIndex < 0 
			|| _DestinationSlotIndex >= _DestinationInventory->GetNumSlots())
		{
			return;
		}
		//Clear EquippedArmour after confirming the item has moved
		if (_DestinationInventory->AddItemToSlot(_DestinationSlotIndex, Item, 1) != 1)
		{
			return;
		}
	}
	
	EquippedArmour[ArmourIndex] = nullptr;
	RefreshArmourMeshes();
	OnArmourChanged.Broadcast();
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
	OnArmourChanged.Broadcast();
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


float UArmourComponent::GetColdResistance() const
{
	float TotalResistance = 0.f;
	
	for (const UArmourItemData* Armour : EquippedArmour)
	{
		if (IsValid(Armour))
		{
			TotalResistance += Armour->ColdResistance;
		}
	}
	
	return FMath::Clamp(TotalResistance, 0.f, 1.f);
}

float UArmourComponent::GetArmourPool() const
{
	float DamageResistance = 0.f;
	
	for (const UArmourItemData* Armour : EquippedArmour)
	{
		if (IsValid(Armour))
		{
			DamageResistance += Armour->ArmourPool;
		}
	}
	
	return FMath::Clamp(DamageResistance, 0.f, 1.f);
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
		
		// Helmet and chestplate sit around the first person camera, so the
		// owner doesn't render them. Everyone else still sees them.
		const bool bHiddenFromOwner = i == GetSlotIndex(EArmourEquipmentSlot::Head)
			|| i == GetSlotIndex(EArmourEquipmentSlot::Torso);

		StaticComponent->SetupAttachment(CharMesh);
		StaticComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StaticComponent->SetGenerateOverlapEvents(false);
		StaticComponent->SetVisibility(false);
		StaticComponent->SetOwnerNoSee(bHiddenFromOwner);
		StaticComponent->SetOnlyOwnerSee(false);
		
		
		StaticComponent->RegisterComponent();
		
		ArmourStaticMeshes[i] = StaticComponent;
		
		//Skeletal mesh assignment (anything that should follow body animation)
		USkeletalMeshComponent* SkeletalComponent = NewObject<USkeletalMeshComponent>(GetOwner(), *FString::Printf(TEXT("SkeletalMesh_%d"), i));
		
		SkeletalComponent->SetupAttachment(CharMesh);
		SkeletalComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkeletalComponent->SetGenerateOverlapEvents(false);
		SkeletalComponent->SetVisibility(false);
		SkeletalComponent->SetOwnerNoSee(bHiddenFromOwner);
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

