// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "BuildingCatalog.generated.h"

class UBuildingPieceAsset;
class UDeployableAsset;

/**
 * Every building piece in the game, in a fixed order.
 *
 * A record identifies its piece by the index into this array rather than by an
 * asset pointer. Two bytes instead of sixteen matters at a hundred thousand
 * pieces, and an index is something a save file and a network packet can both
 * carry without resolving a name.
 *
 * The cost of that is an ordering contract: **entries are append-only.**
 * Reordering this array silently rewrites what every already-placed piece in
 * every save is. Retiring a piece means leaving a null hole, not closing the
 * gap.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UBuildingCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UBuildingPieceAsset>> Pieces;

	// Deployables, numbered separately from the pieces above.
	//
	// A second array rather than one array of UPlaceableAsset, because merging
	// them would renumber every piece already standing in every save. Two index
	// spaces cost a record knowing which kind it is, which it knows anyway.
	//
	// Append-only on the same terms as Pieces.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
	TArray<TObjectPtr<UDeployableAsset>> Deployables;

	UBuildingPieceAsset* Get(int32 _Index) const
	{
		return Pieces.IsValidIndex(_Index) ? Pieces[_Index].Get() : nullptr;
	}

	// INDEX_NONE if the asset is not catalogued, which is the placement path's
	// signal that a client named something that cannot be built
	int32 IndexOf(const UBuildingPieceAsset* _Asset) const
	{
		return Pieces.IndexOfByPredicate(
			[_Asset](const TObjectPtr<UBuildingPieceAsset>& _Entry) { return _Entry.Get() == _Asset; });
	}

	int32 Num() const { return Pieces.Num(); }

	UDeployableAsset* GetDeployable(int32 _Index) const
	{
		return Deployables.IsValidIndex(_Index) ? Deployables[_Index].Get() : nullptr;
	}

	int32 IndexOfDeployable(const UDeployableAsset* _Asset) const
	{
		return Deployables.IndexOfByPredicate(
			[_Asset](const TObjectPtr<UDeployableAsset>& _Entry) { return _Entry.Get() == _Asset; });
	}

	int32 NumDeployables() const { return Deployables.Num(); }
};
