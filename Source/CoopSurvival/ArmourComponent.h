// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ArmourItemData.h"
#include "ArmourComponent.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class UInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnArmourChanged);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class COOPSURVIVAL_API UArmourComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UArmourComponent();
	
	UFUNCTION(Server, Reliable)
	void Server_EquipArmour(UInventoryComponent* _SourceInventory, int32 _SourceSlotIndex);
	
	UFUNCTION(Server, Reliable)
	void Server_UnequipArmour(EArmourEquipmentSlot _ArmourSlot, UInventoryComponent* _DestinationInventory, int32 _DestinationSlotIndex);
	
	UFUNCTION(BlueprintPure, Category = "Armour")
	UArmourItemData* GetEquippedArmour(EArmourEquipmentSlot _Slot) const;
	
	UPROPERTY(BlueprintAssignable, Category = "Armour")
	FOnArmourChanged OnArmourChanged;
	
	UFUNCTION(BlueprintPure, Category = "Armour")
	float GetColdResistance() const;
	
	UFUNCTION(BlueprintPure, Category = "Armour")
	float GetArmourPool() const;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	
	UPROPERTY(ReplicatedUsing = OnRep_EquippedArmour, VisibleInstanceOnly, BlueprintReadOnly, Category = "Armour")
	TArray<TObjectPtr<UArmourItemData>> EquippedArmour;
	
	UFUNCTION()
	void OnRep_EquippedArmour();
	
private:
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> CharMesh;
	
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ArmourStaticMeshes;
	
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> ArmourSkeletalMeshes;
	
	void RefreshArmourMeshes();
	int32 GetSlotIndex(EArmourEquipmentSlot _Slot) const;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

		
};
