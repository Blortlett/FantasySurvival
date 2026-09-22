// Fill out your copyright notice in the Description page of Project Settings.


#include "DoorPiece.h"

#include "BuildingPieceAsset.h"
#include "BuildingSubsystem.h"

#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"

ADoorPiece::ADoorPiece()
{
	LockSocketType = FGameplayTag::RequestGameplayTag(TEXT("Build.Socket.Door.Lock"), false);
}

void ADoorPiece::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADoorPiece, bIsOpen);
}

int32 ADoorPiece::GetLockOwnerPlayerId() const
{
	const UWorld* World = GetWorld();
	const UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	const UBuildingPieceAsset* Asset = GetAsset();
	if (Subsystem == nullptr || Asset == nullptr || !LockSocketType.IsValid()) { return INDEX_NONE; }

	// A lock is not a special kind of thing the door knows about — it is
	// whatever piece is currently occupying a socket of the lock type. The claim
	// table already answers that, and the placement path already refuses a
	// second piece on a taken socket, so there is at most one.
	for (int32 SocketIndex = 0; SocketIndex < Asset->Sockets.Num(); ++SocketIndex)
	{
		if (Asset->Sockets[SocketIndex].SocketType != LockSocketType) { continue; }

		const uint32 LockPieceId = Subsystem->GetSocketOccupant(GetPieceId(), SocketIndex);
		if (LockPieceId == InvalidPieceId) { continue; }

		const FBuildingPieceRecord* LockRecord = Subsystem->FindRecord(LockPieceId);
		if (LockRecord == nullptr) { continue; }

		return LockRecord->OwnerPlayerId;
	}

	return INDEX_NONE;
}

bool ADoorPiece::CanBeOpenedBy(AActor* _Actor) const
{
	const int32 LockOwner = GetLockOwnerPlayerId();

	// No lock on it, so it is a door and behaves like one
	if (LockOwner == INDEX_NONE) { return true; }

	const APawn* Pawn = Cast<APawn>(_Actor);
	const APlayerState* State = Pawn != nullptr ? Pawn->GetPlayerState() : nullptr;
	if (State == nullptr) { return false; }

	return State->GetPlayerId() == LockOwner;
}

void ADoorPiece::OnInteract_Implementation(AActor* _Instigator)
{
	if (!HasAuthority()) { return; }

	if (!CanBeOpenedBy(_Instigator)) { return; }

	bIsOpen = !bIsOpen;

	// A piece is spawned DORM_Initial and says nothing to a client until it is
	// damaged or upgraded, because a base of three thousand of them should cost
	// the replication graph nothing while nobody is shooting it. Opening is the
	// third thing that changes, so it flushes too — without this the door swings
	// on the server and stays shut everywhere else.
	FlushNetDormancy();

	ApplyOpenState();
}

void ADoorPiece::OnRep_IsOpen()
{
	ApplyOpenState();
}

void ADoorPiece::ApplyOpenState()
{
	OnOpenChanged.Broadcast(bIsOpen);
}
