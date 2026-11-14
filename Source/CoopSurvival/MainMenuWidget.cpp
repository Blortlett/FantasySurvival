// Fill out your copyright notice in the Description page of Project Settings.


#include "MainMenuWidget.h"

#include "OptionsMenuWidget.h"

#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MainMenu"

void UMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetIsFocusable(true);

	PlayButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandlePlayClicked);
	OptionsButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandleOptionsClicked);
	QuitButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandleQuitClicked);
	HostButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandleHostClicked);
	FindButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandleFindClicked);
	BackButton->OnClicked.AddUniqueDynamic(this, &UMainMenuWidget::HandleBackClicked);
	OptionsMenu->OnClosed.AddUniqueDynamic(this, &UMainMenuWidget::HandleOptionsClosed);

	OptionsMenu->SetVisibility(ESlateVisibility::Collapsed);

	if (StatusText != nullptr)
	{
		StatusText->SetText(FText::GetEmpty());
	}

	if (UNetworkedGameInstance* GameInstance = GetNetworkedGameInstance())
	{
		SessionResultsHandle = GameInstance->OnSessionResultsChanged.AddUObject(this, &UMainMenuWidget::HandleSessionResultsChanged);
	}
}

void UMainMenuWidget::NativeDestruct()
{
	if (UNetworkedGameInstance* GameInstance = GetNetworkedGameInstance())
	{
		GameInstance->OnSessionResultsChanged.Remove(SessionResultsHandle);
	}
	SessionResultsHandle.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PageFadeTimer);
	}

	Super::NativeDestruct();
}

void UMainMenuWidget::Open()
{
	OptionsMenu->SetVisibility(ESlateVisibility::Collapsed);
	PageSwitcher->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ShowPage(TitlePage);
}

bool UMainMenuWidget::HandleBack()
{
	if (OptionsMenu->IsVisible())
	{
		OptionsMenu->HandleBack();
		return true;
	}

	if (PageSwitcher->GetActiveWidget() != TitlePage)
	{
		ShowPage(TitlePage);
		return true;
	}

	return false;
}

void UMainMenuWidget::StepPageFade()
{
	UWidget* Page = FadingPage.Get();
	UWorld* World = GetWorld();
	if (Page == nullptr || World == nullptr)
	{
		if (World != nullptr) { World->GetTimerManager().ClearTimer(PageFadeTimer); }
		return;
	}

	// Real time, so the fade is unaffected by time dilation or pause
	const double Elapsed = World->GetRealTimeSeconds() - FadeStartTime;
	const float Alpha = PageFadeTime > 0.f ? FMath::Clamp(static_cast<float>(Elapsed / PageFadeTime), 0.f, 1.f) : 1.f;

	// Ease out so the page arrives quickly and settles
	Page->SetRenderOpacity(1.f - FMath::Square(1.f - Alpha));

	if (Alpha >= 1.f)
	{
		FadingPage.Reset();
		World->GetTimerManager().ClearTimer(PageFadeTimer);
	}
}

FReply UMainMenuWidget::NativeOnKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent)
{
	// The options menu takes its own Escape while it has focus, so this only
	// sees Escape for the pages
	if (_InKeyEvent.GetKey() == EKeys::Escape)
	{
		HandleBack();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(_InGeometry, _InKeyEvent);
}

void UMainMenuWidget::HandlePlayClicked()
{
	ShowPage(ServerPage);
}

void UMainMenuWidget::HandleOptionsClicked()
{
	PageSwitcher->SetVisibility(ESlateVisibility::Collapsed);
	OptionsMenu->SetVisibility(ESlateVisibility::Visible);
	OptionsMenu->Open();
}

void UMainMenuWidget::HandleQuitClicked()
{
	if (UNetworkedGameInstance* GameInstance = GetNetworkedGameInstance())
	{
		GameInstance->QuitGame();
	}
}

void UMainMenuWidget::HandleHostClicked()
{
	if (UNetworkedGameInstance* GameInstance = GetNetworkedGameInstance())
	{
		GameInstance->StartGame();
	}
}

void UMainMenuWidget::HandleFindClicked()
{
	if (StatusText != nullptr)
	{
		StatusText->SetText(LOCTEXT("Searching", "Searching..."));
	}

	ServerList->ClearChildren();

	if (UNetworkedGameInstance* GameInstance = GetNetworkedGameInstance())
	{
		GameInstance->FindGames();
	}
}

void UMainMenuWidget::HandleBackClicked()
{
	ShowPage(TitlePage);
}

void UMainMenuWidget::HandleOptionsClosed()
{
	OptionsMenu->SetVisibility(ESlateVisibility::Collapsed);
	PageSwitcher->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ShowPage(TitlePage);
}

void UMainMenuWidget::ShowPage(UWidget* _Page)
{
	PageSwitcher->SetActiveWidget(_Page);
	SetKeyboardFocus();

	UWorld* World = GetWorld();
	if (World == nullptr || PageFadeTime <= 0.f)
	{
		_Page->SetRenderOpacity(1.f);
		return;
	}

	_Page->SetRenderOpacity(0.f);
	FadingPage = _Page;
	FadeStartTime = World->GetRealTimeSeconds();
	World->GetTimerManager().SetTimer(PageFadeTimer, this, &UMainMenuWidget::StepPageFade, 1.f / 60.f, true);
}

void UMainMenuWidget::HandleSessionResultsChanged()
{
	UNetworkedGameInstance* GameInstance = GetNetworkedGameInstance();
	if (GameInstance == nullptr) { return; }

	const TArray<FSessionResult>& Results = GameInstance->GetSessionResults();

	if (StatusText != nullptr)
	{
		StatusText->SetText(Results.IsEmpty() ? LOCTEXT("NoServers", "No servers found") : FText::GetEmpty());
	}

	ServerList->ClearChildren();
	RefreshServerList(Results);
}

UNetworkedGameInstance* UMainMenuWidget::GetNetworkedGameInstance() const
{
	return GetGameInstance<UNetworkedGameInstance>();
}

#undef LOCTEXT_NAMESPACE
