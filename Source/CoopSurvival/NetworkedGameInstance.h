// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"

#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSubsystem.h"
#include "TimerManager.h"

#include "NetworkedGameInstance.generated.h"


USTRUCT(BlueprintType)
struct FSessionResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FString SessionName;

	UPROPERTY(BlueprintReadOnly)
	int32 SearchResultIndex = 0;

	UPROPERTY(BlueprintReadOnly)
	int32 CurrentPlayers = 0;

	UPROPERTY(BlueprintReadOnly)
	int32 MaxPlayers = 0;
};


UCLASS()
class COOPSURVIVAL_API UNetworkedGameInstance : public UGameInstance
{
	GENERATED_BODY()

protected:
	IOnlineSessionPtr SessionInterface;
	virtual void Init() override;

	void OnCreateSessionComplete(FName _SessionName, bool _IsSuccessfull);
	void OnFindSessionsComplete(bool _IsSuccessfull);
	void OnJoinSessionComplete(FName _SessionName, EOnJoinSessionCompleteResult::Type _Result);
	void OnDestroySessionComplete(FName _SessionName, bool _IsSuccessfull);

	TSharedPtr<FOnlineSessionSettings> SessionSettings;
	TSharedPtr<FOnlineSessionSearch> SessionSearch;

	bool HostSession(TSharedPtr<const FUniqueNetId> _UserId, FName _SessionName, bool _IsLAN, bool IsPresence, int32 _MaxNumberOfPlayers);
	void FindSessions(TSharedPtr<const FUniqueNetId> _UserID, bool _IsLAN);
	bool JoinSession(TSharedPtr<const FUniqueNetId> _UserID, FName _SessionName, const FOnlineSessionSearchResult& _SearchResult);

	// Sound volumes are per world, so they are pushed again on every map
	virtual void OnStart() override;
	void HandlePostLoadMap(UWorld* _World);
	void ApplyWorldSettings(UWorld* _World);

	// Set by QuitGame while it waits for the session to close
	bool bQuitAfterSessionDestroyed = false;
	FTimerHandle QuitFallbackTimer;
	void QuitNow();

	UFUNCTION()
	void NetworkFailureHappened(UWorld* _World, UNetDriver* _NetDriver, ENetworkFailure::Type _FailureType, const FString& _ErrorString);

public:
	UNetworkedGameInstance();

	UFUNCTION(BlueprintCallable)
	void StartGame();

	UFUNCTION(BlueprintCallable)
	void FindGames();

	UFUNCTION(BlueprintCallable)
	void JoinGame(int _ServerIndex);

	const TArray<FSessionResult>& GetSessionResults() const { return SessionResults; }

	// Fires when a server search finishes, found or not, so the main menu can
	// rebuild its list and clear "Searching..."
	FSimpleMulticastDelegate OnSessionResultsChanged;

	// Whether a teardown actually started. False when there is no online
	// session to destroy, in which case OnDestroySessionComplete never fires
	// and nothing will travel back to the menu on its own.
	//
	// Public because leaving a game is asked for from outside — the QUIT
	// button, through APlayerCharacterController::ReturnToMainMenu.
	UFUNCTION(BlueprintCallable)
	bool DestroySession();

	// The Exit Game button. Closes the session first if there is one, so a
	// host's clients are told the game ended rather than timing out, then
	// quits. Gives up waiting after a few seconds.
	UFUNCTION(BlueprintCallable)
	void QuitGame();

	UPROPERTY(BlueprintReadWrite)
	FString FindSessionResultText = "";

	UPROPERTY(BlueprintReadWrite)
	FString NumSearchResultsText = "";

	UPROPERTY(BlueprintReadWrite)
	FString JoinSessionResultsText = "";

	UPROPERTY(BlueprintReadWrite)
	FString NetErrorString = "";

	UPROPERTY(BlueprintReadOnly)
	TArray<FSessionResult> SessionResults;

	UFUNCTION(BlueprintImplementableEvent)
	void OnSessionSearchResultsUpdated();

};
