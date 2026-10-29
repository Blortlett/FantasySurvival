// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class UCoopGameUserSettings;
class UInputMappingContext;
class UObject;
struct FRebindableAction;

/**
 * Key rebinding on top of a plain mapping context.
 *
 * The context asset is never changed. The player controller adds a copy built
 * by BuildRuntimeContext, with the player's overrides from
 * UCoopGameUserSettings applied, and builds a new copy whenever settings are
 * applied. A secondary key is a second mapping cloned from the first, so it
 * keeps the same modifiers (the Negate and Swizzle that make S and A move
 * backwards and sideways).
 *
 * Bindings are the ones listed in UOptionsSettings::RebindableActions. Any
 * other mapping keeps its key, and its key cannot be taken by a binding.
 */
class COOPSURVIVAL_API FKeyBindings
{
public:
	// The bindings that can be shown, in the order listed. A listed binding
	// is left out when its action is not in the context, or when its default
	// key is an axis (the mouse wheel, the mouse itself).
	static TArray<const FRebindableAction*> GetRebindableActions();

	static const FRebindableAction* FindAction(FName _Id);

	static FKey GetDefaultKey(const FRebindableAction& _Action);

	// The player's keys if they changed this binding, otherwise the default
	// and no secondary
	static void GetBoundKeys(const UCoopGameUserSettings& _Settings, FName _Id, FKey& _OutPrimary, FKey& _OutSecondary);

	// Drops the override when the keys are back to the default
	static void SetBoundKeys(UCoopGameUserSettings& _Settings, FName _Id, const FKey& _Primary, const FKey& _Secondary);

	// The binding that already uses this key, other than _ExcludeId, and in
	// which slot (0 primary, 1 secondary). NAME_None when there is none.
	static FName FindBindingUsingKey(const UCoopGameUserSettings& _Settings, const FKey& _Key, FName _ExcludeId, int32& _OutSlot);

	// Keys a binding may never take: UOptionsSettings::ReservedKeys, and any
	// key a mapping outside the rebindable list already uses
	static bool IsKeyReserved(const FKey& _Key);

	// A transient copy of _Source with the player's keys swapped in
	static UInputMappingContext* BuildRuntimeContext(const UInputMappingContext* _Source, const UCoopGameUserSettings* _Settings, UObject* _Outer);
};
