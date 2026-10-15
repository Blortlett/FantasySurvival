// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ArmourItemData.h"
#include "ArmourComponent.generated.h"

class UHotbarComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class COOPSURVIVAL_API UArmourComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UArmourComponent();
	
	UFUNCTION(Server, Reliable)
	void Server_EquipArmour(int32 _SlotIndex);
	
	UFUNCTION(BlueprintPure, Category = "Armour")
	UArmourItemData* GetEquippedArmour(EArmourEquipmentSlot _Slot) const;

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
	TObjectPtr<UHotbarComponent> Hotbar;
	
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
