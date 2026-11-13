// Fill out your copyright notice in the Description page of Project Settings.


#include "EquipmentComponent.h"

#include "ConsumableItemData.h"
#include "EquippableItemData.h"
#include "HotbarComponent.h"
#include "ItemDefinition.h"
#include "VitalsComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// Puts a freshly dressed mesh where the item wants it. The snap zeroes the
	// relative transform, so the item's offset is applied on top of it rather
	// than added to whatever the component was left at.
	//
	// A socket the parent doesn't have would silently attach to the parent's
	// root — for the first person view that root is on the camera, so the item
	// renders as nothing at all. A bad item socket therefore falls back to the
	// view's default, and either way a missing socket is said out loud.
	void AttachAtSocket(USceneComponent* _Component, FName _Socket, FName _FallbackSocket, const FTransform& _Offset)
	{
		USceneComponent* AttachParent = _Component->GetAttachParent();
		if (!IsValid(AttachParent)) { return; }

		FName Socket = _Socket;

		if (Socket != NAME_None && Socket != _FallbackSocket && !AttachParent->DoesSocketExist(Socket))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("EquipmentComponent: '%s' has no socket named '%s' — the item asked for it. ")
				TEXT("Falling back to the view's default socket '%s'."),
				*AttachParent->GetName(), *Socket.ToString(), *_FallbackSocket.ToString());

			Socket = _FallbackSocket;
		}

		if (Socket != NAME_None && !AttachParent->DoesSocketExist(Socket))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("EquipmentComponent: '%s' has no socket named '%s'. The held item will sit ")
				TEXT("on the component root — check the skeleton's socket list."),
				*AttachParent->GetName(), *Socket.ToString());
		}

		_Component->AttachToComponent(
			AttachParent,
			FAttachmentTransformRules::SnapToTargetNotIncludingScale,
			Socket);

		_Component->SetRelativeTransform(_Offset);
	}
}

UEquipmentComponent::UEquipmentComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
}

void UEquipmentComponent::Initialise(UHotbarComponent* _Hotbar)
{
	if (Hotbar != _Hotbar)
	{
		UnbindFromHotbar();
		Hotbar = _Hotbar;
		BindToHotbar();
	}

	// The hotbar may already have an active slot if we bound late
	RefreshHeldMeshes();
}

void UEquipmentComponent::RegisterView(UStaticMeshComponent* _StaticMesh, USkeletalMeshComponent* _SkeletalMesh,
	FName _DefaultSocket, bool _IsFirstPerson)
{
	if (!IsValid(_StaticMesh) && !IsValid(_SkeletalMesh)) { return; }

	FEquipmentView View;
	View.StaticMesh = _StaticMesh;
	View.SkeletalMesh = _SkeletalMesh;
	View.DefaultSocket = _DefaultSocket;
	View.IsFirstPerson = _IsFirstPerson;

	// A perspective can only be dressed once. Re-registering replaces, so a
	// character that re-runs its setup doesn't end up with two entries fighting
	// over the same components.
	const int32 Existing = Views.IndexOfByPredicate(
		[_IsFirstPerson](const FEquipmentView& Candidate) { return Candidate.IsFirstPerson == _IsFirstPerson; });

	if (Existing != INDEX_NONE)
	{
		Views[Existing] = View;
	}
	else
	{
		Views.Add(View);
	}

	// Views can be registered after the hotbar already has something active
	ApplyItemToView(View, GetActiveEquippable());
}

UEquippableItemData* UEquipmentComponent::GetActiveEquippable() const
{
	return IsValid(Hotbar) ? Cast<UEquippableItemData>(Hotbar->GetActiveItem()) : nullptr;
}

void UEquipmentComponent::BeginPlay()
{
	Super::BeginPlay();

	// Start with empty hands until the hotbar says otherwise
	RefreshHeldMeshes();
}

void UEquipmentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindFromHotbar();

	Super::EndPlay(EndPlayReason);
}

void UEquipmentComponent::BindToHotbar()
{
	if (!IsValid(Hotbar)) { return; }

	Hotbar->OnActiveSlotChanged.AddDynamic(this, &UEquipmentComponent::HandleActiveSlotChanged);
	Hotbar->OnSlotChanged.AddDynamic(this, &UEquipmentComponent::HandleHotbarSlotChanged);
	Hotbar->OnItemUsed.AddDynamic(this, &UEquipmentComponent::HandleItemUsed);
}

void UEquipmentComponent::UnbindFromHotbar()
{
	if (!IsValid(Hotbar)) { return; }

	Hotbar->OnActiveSlotChanged.RemoveDynamic(this, &UEquipmentComponent::HandleActiveSlotChanged);
	Hotbar->OnSlotChanged.RemoveDynamic(this, &UEquipmentComponent::HandleHotbarSlotChanged);
	Hotbar->OnItemUsed.RemoveDynamic(this, &UEquipmentComponent::HandleItemUsed);
}

void UEquipmentComponent::HandleActiveSlotChanged(int32 NewSlotIndex, int32 OldSlotIndex)
{
	RefreshHeldMeshes();
}

void UEquipmentComponent::HandleHotbarSlotChanged(int32 SlotIndex)
{
	if (IsValid(Hotbar) && SlotIndex == Hotbar->GetActiveSlotIndex())
	{
		RefreshHeldMeshes();
	}
}

void UEquipmentComponent::RefreshHeldMeshes()
{
	UEquippableItemData* Equippable = GetActiveEquippable();

	for (const FEquipmentView& View : Views)
	{
		ApplyItemToView(View, Equippable);
	}
}

void UEquipmentComponent::ApplyItemToView(const FEquipmentView& _View, UEquippableItemData* _Equippable) const
{
	// Read the half of the item that belongs to this perspective. Nothing held
	// leaves these at their empty-handed values and both components get cleared.
	UStaticMesh* StaticAsset = nullptr;
	USkeletalMesh* SkeletalAsset = nullptr;
	FName Socket = _View.DefaultSocket;
	FTransform Offset = FTransform::Identity;

	if (_Equippable)
	{
		StaticAsset = _View.IsFirstPerson ? _Equippable->FPStaticMesh : _Equippable->TPStaticMesh;
		SkeletalAsset = _View.IsFirstPerson ? _Equippable->FPSkeletalMesh : _Equippable->TPSkeletalMesh;

		// Most items sit on the view's default socket, but an item can name its
		// own if it hangs somewhere else
		const FName ItemSocket = _View.IsFirstPerson ? _Equippable->FPAttachSocket : _Equippable->TPAttachSocket;
		if (ItemSocket != NAME_None)
		{
			Socket = ItemSocket;
		}

		Offset = _View.IsFirstPerson ? _Equippable->FPAttachOffset : _Equippable->TPAttachOffset;
	}

	if (UStaticMeshComponent* StaticComponent = _View.StaticMesh)
	{
		StaticComponent->SetStaticMesh(StaticAsset);

		if (StaticAsset)
		{
			AttachAtSocket(StaticComponent, Socket, _View.DefaultSocket, Offset);
		}

		StaticComponent->SetVisibility(StaticAsset != nullptr);
	}

	if (USkeletalMeshComponent* SkeletalComponent = _View.SkeletalMesh)
	{
		SkeletalComponent->SetSkeletalMeshAsset(SkeletalAsset);

		if (SkeletalAsset)
		{
			AttachAtSocket(SkeletalComponent, Socket, _View.DefaultSocket, Offset);
		}

		SkeletalComponent->SetVisibility(SkeletalAsset != nullptr);
	}
}

void UEquipmentComponent::HandleItemUsed(UItemDefinition* ItemDef, int32 SlotIndex)
{
	UConsumableItemData* Consumable = Cast<UConsumableItemData>(ItemDef);
	if (!Consumable) { return; }

	AActor* Owner = GetOwner();

	// The hotbar only broadcasts this on the server, but the effects below are
	// server-authoritative either way
	if (!IsValid(Owner) || !Owner->HasAuthority()) { return; }

	if (UVitalsComponent* Vitals = Owner->FindComponentByClass<UVitalsComponent>())
	{
		if (Consumable->HungerRestore != 0.0f)
		{
			Vitals->Eat(Consumable->HungerRestore);
		}

		if (Consumable->HealAmount > 0.0f)
		{
			Vitals->AddHealOverTime(Consumable->HealAmount, Consumable->HealDuration);
		}
	}

	if (Consumable->ConsumeSound)
	{
		MulticastPlayConsumeSound(Consumable->ConsumeSound);
	}
}

void UEquipmentComponent::MulticastPlayConsumeSound_Implementation(USoundBase* _Sound)
{
	AActor* Owner = GetOwner();
	if (!_Sound || !IsValid(Owner)) { return; }

	UGameplayStatics::PlaySoundAtLocation(Owner, _Sound, Owner->GetActorLocation());
}
