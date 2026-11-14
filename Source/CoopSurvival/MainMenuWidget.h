// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "NetworkedGameInstance.h"

#include "MainMenuWidget.generated.h"

class UButton;
class UOptionsMenuWidget;
class UPanelWidget;
class UTextBlock;
class UWidgetSwitcher;

/**
 * The front end shown over the menu scene in L_MainMenu.
 *
 * Two pages in one switcher. The title page has Play, Options and Quit and
 * sits to one side so the scene stays in view. Play opens the server page
 * (Host, Find, the server list and Back) on a see-through panel. The options
 * menu is a child laid over both, the same way the pause menu holds it.
 *
 * Escape steps back one level: options, then the server page, then nothing.
 * Filling the server list stays in Blueprint (RefreshServerList), because the
 * result rows are WBP_ServerResult and are set up there.
 */
UCLASS()
class COOPSURVIVAL_API UMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Shows the title page with focus. Called when the menu first goes up.
	void Open();

	// One step back. False when already on the title page with nothing open.
	bool HandleBack();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent) override;

	// Rebuilds the rows of ServerList from the latest search
	UFUNCTION(BlueprintImplementableEvent, Category = "Main Menu")
	void RefreshServerList(const TArray<FSessionResult>& _Results);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidgetSwitcher> PageSwitcher;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> TitlePage;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> ServerPage;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> PlayButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> OptionsButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> HostButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> FindButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> BackButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UPanelWidget> ServerList;

	// "Searching..." and "No servers found" under the list
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UOptionsMenuWidget> OptionsMenu;

	// Seconds a page takes to fade in when switched to
	UPROPERTY(EditDefaultsOnly, Category = "Main Menu", meta = (ClampMin = "0.0"))
	float PageFadeTime = 0.25f;

	UFUNCTION()
	void HandlePlayClicked();

	UFUNCTION()
	void HandleOptionsClicked();

	UFUNCTION()
	void HandleQuitClicked();

	UFUNCTION()
	void HandleHostClicked();

	UFUNCTION()
	void HandleFindClicked();

	UFUNCTION()
	void HandleBackClicked();

	UFUNCTION()
	void HandleOptionsClosed();

private:
	void ShowPage(UWidget* _Page);
	void StepPageFade();
	void HandleSessionResultsChanged();
	UNetworkedGameInstance* GetNetworkedGameInstance() const;

	FDelegateHandle SessionResultsHandle;

	// UUserWidget carries DisableNativeTick, so the fade runs on a timer
	// that only exists while a page is fading in
	FTimerHandle PageFadeTimer;
	TWeakObjectPtr<UWidget> FadingPage;
	double FadeStartTime = 0.0;
};
