// Fill out your copyright notice in the Description page of Project Settings.


#include "NetworkedGameInstance.h"
#include <Online/OnlineSessionNames.h>
#include "OnlineSessionSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "CoopGameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UObject/UObjectGlobals.h"

void UNetworkedGameInstance::Init()
{
    Super::Init();

    UE_LOG(LogTemp, Error, TEXT("NETWORK GAME INSTANCE STARTED"));

    GEngine->OnNetworkFailure().AddUObject(this, &UNetworkedGameInstance::NetworkFailureHappened);

    FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UNetworkedGameInstance::HandlePostLoadMap);

    if (IOnlineSubsystem* const Online = IOnlineSubsystem::Get())
    {
        SessionInterface = Online->GetSessionInterface();

        UE_LOG(LogTemp, Warning, TEXT("Default OSS = %s"), *Online->GetSubsystemName().ToString());

        if (SessionInterface.IsValid())
        {
            SessionInterface->OnCreateSessionCompleteDelegates.AddUObject(
                this, &UNetworkedGameInstance::OnCreateSessionComplete);

            SessionInterface->OnFindSessionsCompleteDelegates.AddUObject(
                this, &UNetworkedGameInstance::OnFindSessionsComplete);

            SessionInterface->OnJoinSessionCompleteDelegates.AddUObject(
                this, &UNetworkedGameInstance::OnJoinSessionComplete);

            SessionInterface->OnDestroySessionCompleteDelegates.AddUObject(
                this, &UNetworkedGameInstance::OnDestroySessionComplete);
        }
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("No OSS loaded"));
    }

    if (IOnlineSubsystem* const Online = IOnlineSubsystem::Get(STEAM_SUBSYSTEM))
    {
        UE_LOG(LogTemp, Warning, TEXT("Steam subsystem found!"));
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("Steam subsystem NOT found - check DefaultEngine.ini"));
    }
}

void UNetworkedGameInstance::OnCreateSessionComplete(FName _SessionName, bool _IsSuccessfull)
{
    UE_LOG(LogTemp, Warning, TEXT("OnCreateSessionComplete %s, Success=%d"), *_SessionName.ToString(), _IsSuccessfull);

    if (!_IsSuccessfull || !SessionSettings.IsValid())
    {
        return;
    }

    FString LevelOptions = "/Game/Levels/L_Island?listen";
    if (SessionSettings->bIsLANMatch)
    {
        LevelOptions.Append("?IsLanMatch=1");
    }

    GetWorld()->ServerTravel(LevelOptions);
}

void UNetworkedGameInstance::OnFindSessionsComplete(bool _IsSuccessfull)
{
    GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor::Red, FString::Printf(TEXT("OnFindSessionsComplete IsSuccessfull: %d"), _IsSuccessfull));
    if (!SessionInterface.IsValid() || !SessionSearch.IsValid() || !_IsSuccessfull)
    {
        SessionResults.Empty();
        OnSessionResultsChanged.Broadcast();
        return;
    }

    GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor::Red, FString::Printf(TEXT("Number Of Search Results: %d"), SessionSearch->SearchResults.Num()));

    SessionResults.Empty();

    if (SessionSearch->SearchResults.Num() > 0)
    {
        for (int i = 0; i < SessionSearch->SearchResults.Num(); i++)
        {
            const FOnlineSessionSearchResult& Result = SessionSearch->SearchResults[i];

            FSessionResult Session;
            Session.SessionName = Result.Session.OwningUserName;
            Session.SearchResultIndex = i;
            Session.MaxPlayers = Result.Session.SessionSettings.NumPublicConnections;
            Session.CurrentPlayers = Session.MaxPlayers - Result.Session.NumOpenPublicConnections;

            SessionResults.Add(Session);

            FindSessionResultText = FString::Printf(TEXT("Session Number: %d | Session Name: %s"), i + 1,
                *SessionSearch->SearchResults[i].Session.OwningUserName);

            GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor::Red, FindSessionResultText);
        }
    }

    OnSessionSearchResultsUpdated();
    OnSessionResultsChanged.Broadcast();
}

void UNetworkedGameInstance::OnJoinSessionComplete(FName _SessionName, EOnJoinSessionCompleteResult::Type _Result)
{
    GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor::Red, FString::Printf(TEXT("OnJoinSessionComplete %s, %d"),
        *_SessionName.ToString(), static_cast<int32>(_Result)));
    if (!SessionInterface.IsValid()) return;

    APlayerController* const PlayerController = GetFirstLocalPlayerController();

    FString TravelURL;

    if (PlayerController && SessionInterface->GetResolvedConnectString(_SessionName, TravelURL))
    {

        PlayerController->ClientTravel(TravelURL, ETravelType::TRAVEL_Absolute);
    }
}

void UNetworkedGameInstance::OnDestroySessionComplete(FName _SessionName, bool _IsSuccessfull)
{
    UE_LOG(LogTemp, Warning, TEXT("OnDestroySessionComplete %s, Success=%d"), *_SessionName.ToString(), _IsSuccessfull);
    GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor::Red, FString::Printf(TEXT("OnDestroySessionComplete %s, %d"),
        *_SessionName.ToString(), _IsSuccessfull));

    if (bQuitAfterSessionDestroyed)
    {
        QuitNow();
        return;
    }

    if (!SessionInterface.IsValid()) return;

    UGameplayStatics::OpenLevel(GetWorld(), "L_MainMenu", true);
}

void UNetworkedGameInstance::OnStart()
{
    Super::OnStart();

    if (UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get(); Settings != nullptr && !IsDedicatedServerInstance())
    {
        Settings->ApplyLocalOptions();
    }

    // The first world of a run, which PostLoadMapWithWorld does not report
    // in the editor
    ApplyWorldSettings(GetWorld());
}

void UNetworkedGameInstance::HandlePostLoadMap(UWorld* _World)
{
    ApplyWorldSettings(_World);
}

void UNetworkedGameInstance::ApplyWorldSettings(UWorld* _World)
{
    if (_World == nullptr || IsDedicatedServerInstance()) { return; }

    if (UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get())
    {
        Settings->ApplySoundSettings(_World);
    }
}

void UNetworkedGameInstance::QuitGame()
{
    if (bQuitAfterSessionDestroyed) { return; }

    if (!DestroySession())
    {
        QuitNow();
        return;
    }

    bQuitAfterSessionDestroyed = true;
    GetTimerManager().SetTimer(QuitFallbackTimer, this, &UNetworkedGameInstance::QuitNow, 3.f, false);
}

void UNetworkedGameInstance::QuitNow()
{
    GetTimerManager().ClearTimer(QuitFallbackTimer);

    UKismetSystemLibrary::QuitGame(GetWorld(), GetFirstLocalPlayerController(), EQuitPreference::Quit, /*bIgnorePlatformRestrictions=*/ false);
}

void UNetworkedGameInstance::StartGame()
{
    ULocalPlayer* const Player = GetFirstGamePlayer();
    if (!Player)
    {
        UE_LOG(LogTemp, Warning, TEXT("Player is null"));
        return;
    }

    TSharedPtr<const FUniqueNetId> NetId = Player->GetPreferredUniqueNetId().GetUniqueNetId();
    if (!NetId.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("NetId null"));
        return;
    }

    HostSession(NetId, NAME_GameSession, false, true, 8);
}

void UNetworkedGameInstance::FindGames()
{
    ULocalPlayer* const Player = GetFirstGamePlayer();
    TSharedPtr<const FUniqueNetId> NetId = Player ? Player->GetPreferredUniqueNetId().GetUniqueNetId() : nullptr;

    // FindSessions reports a missing id as a failed search, which clears the
    // menu's "Searching..."
    FindSessions(NetId, false);
}

void UNetworkedGameInstance::JoinGame(int _ServerIndex)
{
    ULocalPlayer* const Player = GetFirstGamePlayer();
    if (!Player || !SessionSearch.IsValid()) return;

    TSharedPtr<const FUniqueNetId> NetId = Player->GetPreferredUniqueNetId().GetUniqueNetId();
    if (!NetId.IsValid()) return;

    if (SessionSearch->SearchResults.Num() > _ServerIndex)
    {
        FOnlineSessionSearchResult SearchResult = SessionSearch->SearchResults[_ServerIndex];
        JoinSession(NetId, NAME_GameSession, SearchResult);
    }
}

bool UNetworkedGameInstance::HostSession(TSharedPtr<const FUniqueNetId> _UserId, FName _SessionName, bool _IsLAN, bool IsPresence, int32 _MaxNumberOfPlayers)
{
    if (!SessionInterface.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("SessionInterface invalid"));
        return false;
    }

    if (!_UserId.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("UserId invalid"));
        return false;
    }

    SessionSettings = MakeShareable(new FOnlineSessionSettings());

    SessionSettings->bIsLANMatch = _IsLAN;
    SessionSettings->bUsesPresence = IsPresence;
    SessionSettings->NumPublicConnections = _MaxNumberOfPlayers;
    SessionSettings->NumPrivateConnections = 0;
    SessionSettings->bAllowInvites = true;
    SessionSettings->bAllowJoinInProgress = true;
    SessionSettings->bShouldAdvertise = true;
    SessionSettings->bAllowJoinViaPresence = IsPresence;
    SessionSettings->bAllowJoinViaPresenceFriendsOnly = false;
    SessionSettings->bUseLobbiesIfAvailable = true;

    SessionSettings->Set(SETTING_MAPNAME, FString("L_Island"), EOnlineDataAdvertisementType::ViaOnlineService);
    SessionSettings->Set(SEARCH_KEYWORDS, FString("CUSTOMTest298432"), EOnlineDataAdvertisementType::ViaOnlineService);

    return SessionInterface->CreateSession(*_UserId, _SessionName, *SessionSettings);
}

void UNetworkedGameInstance::FindSessions(TSharedPtr<const FUniqueNetId> _UserID, bool _IsLAN)
{
    if (!SessionInterface.IsValid() || !_UserID.IsValid())
    {
        OnFindSessionsComplete(false);
        return;
    }

    SessionSearch = MakeShareable(new FOnlineSessionSearch());

    SessionSearch->bIsLanQuery = _IsLAN;
    SessionSearch->MaxSearchResults = 10000;
    SessionSearch->PingBucketSize = 50;
    SessionSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);
    SessionSearch->QuerySettings.Set(SEARCH_KEYWORDS, FString("CUSTOMTest298432"), EOnlineComparisonOp::Equals);

    SessionInterface->FindSessions(*_UserID, SessionSearch.ToSharedRef());
}

bool UNetworkedGameInstance::JoinSession(TSharedPtr<const FUniqueNetId> _UserID, FName _SessionName, const FOnlineSessionSearchResult& _SearchResult)
{
    if (!SessionInterface.IsValid())
    {
        return false;
    }

    return SessionInterface->JoinSession(*_UserID, _SessionName, _SearchResult);
}

bool UNetworkedGameInstance::DestroySession()
{
    UE_LOG(LogTemp, Warning, TEXT("DestroySession called"));

    // False means nothing was torn down and OnDestroySessionComplete will never
    // fire, so a caller waiting on it to travel has to get there itself.
    if (!SessionInterface.IsValid()) return false;

    SessionInterface->DestroySession(NAME_GameSession);
    return true;
}

void UNetworkedGameInstance::NetworkFailureHappened(UWorld* _World, UNetDriver* _NetDriver, ENetworkFailure::Type _FailureType, const FString& _ErrorString)
{
    FString FailureTypeStr = UEnum::GetValueAsString(_FailureType);
    UE_LOG(LogTemp, Error, TEXT("NetworkFailureHappened Type=%s Error=[%s]"), *FailureTypeStr, *_ErrorString);
    GEngine->AddOnScreenDebugMessage(-1, 30.f, FColor::Yellow, FString::Printf(TEXT("NetFail %s [%s]"), *FailureTypeStr, *_ErrorString));

    NetErrorString = _ErrorString;
    DestroySession();
}

UNetworkedGameInstance::UNetworkedGameInstance()
{
}