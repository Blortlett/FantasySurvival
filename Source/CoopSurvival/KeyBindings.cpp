// Fill out your copyright notice in the Description page of Project Settings.


#include "KeyBindings.h"

#include "CoopGameUserSettings.h"
#include "OptionsSettings.h"

#include "InputAction.h"
#include "InputMappingContext.h"

namespace
{
    const UInputMappingContext* GetBindingContext()
    {
        return UOptionsSettings::Get().KeyBindingContext.LoadSynchronous();
    }

    // The context's mappings, plus one for each rebindable action the context
    // has no mapping for at all, on that action's DefaultKey. That is how an
    // action like push to talk gets a key without editing the context asset.
    TArray<FEnhancedActionKeyMapping> GetMappings(const UInputMappingContext* _Context)
    {
        TArray<FEnhancedActionKeyMapping> Mappings;
        if (_Context == nullptr) { return Mappings; }

        Mappings = _Context->GetMappings();

        for (const FRebindableAction& Rebindable : UOptionsSettings::Get().RebindableActions)
        {
            const UInputAction* Action = Rebindable.Action.LoadSynchronous();
            if (Action == nullptr || !Rebindable.DefaultKey.IsValid()) { continue; }

            const bool bMapped = Mappings.ContainsByPredicate(
                [Action](const FEnhancedActionKeyMapping& _Mapping) { return _Mapping.Action == Action; });

            if (!bMapped)
            {
                Mappings.Add(FEnhancedActionKeyMapping(Action, Rebindable.DefaultKey));
            }
        }

        return Mappings;
    }

    // For each mapping, the rebindable action it belongs to, or null. An action
    // listed with no DefaultKey takes its first mapping.
    TArray<const FRebindableAction*> MatchMappings(const TArray<FEnhancedActionKeyMapping>& Mappings)
    {
        TArray<const FRebindableAction*> Matches;
        Matches.SetNumZeroed(Mappings.Num());

        for (const FRebindableAction& Rebindable : UOptionsSettings::Get().RebindableActions)
        {
            const UInputAction* Action = Rebindable.Action.LoadSynchronous();
            if (Action == nullptr) { continue; }

            for (int32 Index = 0; Index < Mappings.Num(); ++Index)
            {
                if (Matches[Index] != nullptr || Mappings[Index].Action != Action) { continue; }

                if (!Rebindable.DefaultKey.IsValid() || Mappings[Index].Key == Rebindable.DefaultKey)
                {
                    Matches[Index] = &Rebindable;
                    break;
                }
            }
        }

        return Matches;
    }

    const FKeyBindOverride* FindOverride(const UCoopGameUserSettings& _Settings, FName _Id)
    {
        return _Settings.Input.KeyBinds.FindByPredicate([_Id](const FKeyBindOverride& _Override) { return _Override.Id == _Id; });
    }
}

TArray<const FRebindableAction*> FKeyBindings::GetRebindableActions()
{
    const TArray<FEnhancedActionKeyMapping> Mappings = GetMappings(GetBindingContext());
    const TArray<const FRebindableAction*> Matches = MatchMappings(Mappings);

    TArray<const FRebindableAction*> Result;

    for (const FRebindableAction& Rebindable : UOptionsSettings::Get().RebindableActions)
    {
        const int32 MappingIndex = Matches.Find(&Rebindable);
        if (MappingIndex == INDEX_NONE) { continue; }

        // An axis has no single key to press in its place
        if (Mappings[MappingIndex].Key.IsAnalog()) { continue; }

        Result.Add(&Rebindable);
    }

    return Result;
}

const FRebindableAction* FKeyBindings::FindAction(FName _Id)
{
    return UOptionsSettings::Get().RebindableActions.FindByPredicate(
        [_Id](const FRebindableAction& _Action) { return _Action.Id == _Id; });
}

FKey FKeyBindings::GetDefaultKey(const FRebindableAction& _Action)
{
    const TArray<FEnhancedActionKeyMapping> Mappings = GetMappings(GetBindingContext());
    const TArray<const FRebindableAction*> Matches = MatchMappings(Mappings);

    const int32 MappingIndex = Matches.Find(&_Action);
    return MappingIndex != INDEX_NONE ? Mappings[MappingIndex].Key : EKeys::Invalid;
}

void FKeyBindings::GetBoundKeys(const UCoopGameUserSettings& _Settings, FName _Id, FKey& _OutPrimary, FKey& _OutSecondary)
{
    if (const FKeyBindOverride* Override = FindOverride(_Settings, _Id))
    {
        _OutPrimary = Override->Primary;
        _OutSecondary = Override->Secondary;
        return;
    }

    const FRebindableAction* Action = FindAction(_Id);
    _OutPrimary = Action != nullptr ? GetDefaultKey(*Action) : EKeys::Invalid;
    _OutSecondary = EKeys::Invalid;
}

void FKeyBindings::SetBoundKeys(UCoopGameUserSettings& _Settings, FName _Id, const FKey& _Primary, const FKey& _Secondary)
{
    TArray<FKeyBindOverride>& Overrides = _Settings.Input.KeyBinds;
    Overrides.RemoveAll([_Id](const FKeyBindOverride& _Override) { return _Override.Id == _Id; });

    const FRebindableAction* Action = FindAction(_Id);
    const bool bIsDefault = Action != nullptr && _Primary == GetDefaultKey(*Action) && !_Secondary.IsValid();
    if (bIsDefault) { return; }

    FKeyBindOverride& Override = Overrides.AddDefaulted_GetRef();
    Override.Id = _Id;
    Override.Primary = _Primary;
    Override.Secondary = _Secondary;
}

FName FKeyBindings::FindBindingUsingKey(const UCoopGameUserSettings& _Settings, const FKey& _Key, FName _ExcludeId, int32& _OutSlot)
{
    _OutSlot = INDEX_NONE;
    if (!_Key.IsValid()) { return NAME_None; }

    for (const FRebindableAction* Action : GetRebindableActions())
    {
        if (Action->Id == _ExcludeId) { continue; }

        FKey Primary, Secondary;
        GetBoundKeys(_Settings, Action->Id, Primary, Secondary);

        if (Primary == _Key) { _OutSlot = 0; return Action->Id; }
        if (Secondary == _Key) { _OutSlot = 1; return Action->Id; }
    }

    return NAME_None;
}

bool FKeyBindings::IsKeyReserved(const FKey& _Key)
{
    if (UOptionsSettings::Get().ReservedKeys.Contains(_Key)) { return true; }

    const TArray<FEnhancedActionKeyMapping> Mappings = GetMappings(GetBindingContext());
    const TArray<const FRebindableAction*> Matches = MatchMappings(Mappings);

    for (int32 Index = 0; Index < Mappings.Num(); ++Index)
    {
        if (Matches[Index] == nullptr && Mappings[Index].Key == _Key) { return true; }
    }

    return false;
}

UInputMappingContext* FKeyBindings::BuildRuntimeContext(const UInputMappingContext* _Source, const UCoopGameUserSettings* _Settings, UObject* _Outer)
{
    if (_Source == nullptr) { return nullptr; }

    // Duplicated rather than built from scratch so the copy owns its own
    // modifier and trigger instances, and nothing on the asset is shared
    UInputMappingContext* Copy = DuplicateObject<UInputMappingContext>(_Source, _Outer);
    Copy->SetFlags(RF_Transient);

    const TArray<FEnhancedActionKeyMapping> Original = GetMappings(Copy);
    const TArray<const FRebindableAction*> Matches = MatchMappings(Original);

    Copy->UnmapAll();

    auto AddMapping = [Copy](const FEnhancedActionKeyMapping& _Mapping, const FKey& _Key)
    {
        FEnhancedActionKeyMapping& Added = Copy->MapKey(_Mapping.Action, _Key);
        Added = _Mapping;
        Added.Key = _Key;
    };

    for (int32 Index = 0; Index < Original.Num(); ++Index)
    {
        const FRebindableAction* Rebindable = Matches.IsValidIndex(Index) ? Matches[Index] : nullptr;
        if (Rebindable == nullptr)
        {
            AddMapping(Original[Index], Original[Index].Key);
            continue;
        }

        FKey Primary = Original[Index].Key;
        FKey Secondary;
        if (_Settings != nullptr)
        {
            GetBoundKeys(*_Settings, Rebindable->Id, Primary, Secondary);
        }

        if (Primary.IsValid()) { AddMapping(Original[Index], Primary); }
        if (Secondary.IsValid()) { AddMapping(Original[Index], Secondary); }
    }

    return Copy;
}
