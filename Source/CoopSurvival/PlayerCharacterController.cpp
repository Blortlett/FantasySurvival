// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerCharacterController.h"
#include "PlayerCharacter.h"

#include "BuildPrivilegeWidget.h"
#include "CraftingLevelWidget.h"
#include "BuildingHealthWidget.h"
#include "ColdIndicatorWidget.h"
#include "RuneAmmoWidget.h"
#include "WorldDropZoneWidget.h"
#include "QuickMoveComponent.h"
#include "ContainerInventoryComponent.h"
#include "HotbarComponent.h"
#include "HotbarWidget.h"
#include "InventoryWidget.h"
#include "CraftingWidget.h"
#include "CraftingComponent.h"
#include "PickupNotificationListWidget.h"
#include "QuestPanelWidget.h"
#include "ChatWidget.h"
#include "ChatSettings.h"
#include "Campfire.h"
#include "RuneAltar.h"
#include "WardStone.h"
#include "Dragon.h"
#include "EngineUtils.h"
#include "InteractableContainer.h"
#include "CrosshairWidget.h"
#include "InteractionInterface.h"
#include "NetworkedGameInstance.h"
#include "PauseMenuWidget.h"
#include "CoopGameUserSettings.h"
#include "KeyBindings.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/CheatManagerDefines.h"
#include "Blueprint/UserWidget.h"

#include "CoopPlayerState.h"
#include "CoopPlayerCameraManager.h"
#include "RadialMenuComponent.h"
#include "BuildingPlanItemData.h"
#include "BuildingPieceAsset.h"
#include "BuildingPiece.h"
#include "HammerItemData.h"
#include "WandItemData.h"
#include "AttackTypeData.h"
#include "RuneItemData.h"
#include "ItemDefinition.h"
#include "InventoryComponent.h"

namespace
{
    // One cost line for the centre of the ring: what is needed, then what is
    // carried in brackets
    FText DescribeCostLine(int32 _Count, const FText& _ItemName, int32 _Carried)
    {
        return FText::Format(NSLOCTEXT("RadialMenu", "CostLine", "{0} x {1} ({2})"), _Count, _ItemName, _Carried);
    }

    // One line per material
    FText DescribeBuildingCost(const TArray<FBuildingCost>& _Cost, const UInventoryComponent* _Inventory)
    {
        TArray<FText> Lines;

        for (const FBuildingCost& Line : _Cost)
        {
            if (Line.Item == nullptr) { continue; }

            const int32 Carried = _Inventory != nullptr ? _Inventory->GetItemCount(Line.Item) : 0;

            Lines.Add(DescribeCostLine(Line.Count, Line.Item->DisplayName, Carried));
        }

        return FText::Join(FText::FromString(TEXT("\n")), Lines);
    }
}

APlayerCharacterController::APlayerCharacterController()
{
	// Set here rather than on the game mode Blueprint so every controller gets
	// the pitch clamp, including ones spawned by a game mode that forgot to
	// name a camera manager.
	PlayerCameraManagerClass = ACoopPlayerCameraManager::StaticClass();

	// On the controller rather than the pawn: the ring is a piece of this
	// player's screen, and it has to survive a respawn swapping the pawn out
	// from under it.
	RadialMenu = CreateDefaultSubobject<URadialMenuComponent>(TEXT("RadialMenu"));

	// Here for the same reason: the countdowns belong to this player's panels,
	// which outlive the pawn
	QuickMove = CreateDefaultSubobject<UQuickMoveComponent>(TEXT("QuickMove"));
}

void APlayerCharacterController::BeginPlay()
{
    Super::BeginPlay();

    // Everything below belongs to one player's own screen and input. A listen
    // server owns a controller for every remote client as well as its own, and
    // those run BeginPlay here too — with no local player to read input from and
    // no viewport of their own to put a widget in. CreateWidget says so out
    // loud, logging "Only Local Player Controllers can be assigned to widgets"
    // into the PIE message log, which is what surfaces when the session ends.
    if (!IsLocalController())
    {
        return;
    }

    // The mapping context and voice mode come with the rest of the settings
    // at the end, once the widgets they configure exist
    if (UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get())
    {
        SettingsAppliedHandle = Settings->OnSettingsApplied.AddUObject(this, &APlayerCharacterController::HandleSettingsApplied);
    }

    if (IsValid(RadialMenu))
    {
        RadialMenu->OnOptionChosen.AddUniqueDynamic(this, &APlayerCharacterController::HandleRadialOptionChosen);
    }

    //
    // Sets input mode and locks mouse to screen
    //

    bShowMouseCursor = false;
    SetInputMode(FInputModeGameOnly());

    if (GEngine && GEngine->GameViewport)
    {
        GEngine->GameViewport->SetMouseLockMode(EMouseLockMode::LockAlways);
    }

    //
    // Create pause menu widget
    //

    if (IsValid(PauseMenuWidgetClass))
    {

        PauseMenuWidget = CreateWidget<UUserWidget>(this, PauseMenuWidgetClass);

        if (IsValid(PauseMenuWidget))
        {
            // Above the inventory and the hotbar, both of which are on screen
            // when this opens
            PauseMenuWidget->AddToViewport(/*ZOrder=*/ 20);
            PauseMenuWidget->SetVisibility(ESlateVisibility::Hidden);
        }
    }

    //
    // Create the death and win screens
    //

    // Both are built hidden and kept for the session, above the pause menu at
    // 20. Neither is created at the moment it is wanted — the death screen goes
    // up on the frame something killed the player, which is the worst possible
    // time to be constructing a widget.

    if (IsValid(DeathScreenWidgetClass))
    {
        DeathScreenWidget = CreateWidget<UUserWidget>(this, DeathScreenWidgetClass);

        if (IsValid(DeathScreenWidget))
        {
            DeathScreenWidget->AddToViewport(/*ZOrder=*/ 30);
            DeathScreenWidget->SetVisibility(ESlateVisibility::Hidden);
        }
    }

    if (IsValid(WinScreenWidgetClass))
    {
        WinScreenWidget = CreateWidget<UUserWidget>(this, WinScreenWidgetClass);

        if (IsValid(WinScreenWidget))
        {
            WinScreenWidget->AddToViewport(/*ZOrder=*/ 30);
            WinScreenWidget->SetVisibility(ESlateVisibility::Hidden);
        }
    }

    // Only create inventory widget for local player & Validity check
    if (IsValid(InventoryWidgetClass))
    {
        PlayerInventoryWidget = CreateWidget<UInventoryWidget>(this, InventoryWidgetClass);
        if (IsValid(PlayerInventoryWidget))
        {
            PlayerInventoryWidget->AddToViewport(/*ZOrder=*/ 10); // above HUD
            PlayerInventoryWidget->SetVisibility(ESlateVisibility::Collapsed);
        }
    }

    if (IsValid(CraftingWidgetClass))
    {
        PlayerCraftingWidget = CreateWidget<UCraftingWidget>(this, CraftingWidgetClass);
        if (IsValid(PlayerCraftingWidget))
        {
            PlayerCraftingWidget->AddToViewport(/*ZOrder=*/ 10);
            PlayerCraftingWidget->SetVisibility(ESlateVisibility::Collapsed);
        }
    }

    // Container panels are built the first time something asks for one — which
    // one to build isn't known until a container is opened

    // The hotbar stays up permanently, under the inventory so dragging an item
    // out of the backpack passes over the hotbar's slots rather than behind them
    if (IsValid(HotbarWidgetClass))
    {
        PlayerHotbarWidget = CreateWidget<UHotbarWidget>(this, HotbarWidgetClass);
        if (IsValid(PlayerHotbarWidget))
        {
            PlayerHotbarWidget->AddToViewport(/*ZOrder=*/ 5);
        }
    }

    // Above the hotbar so a notification is never drawn behind a slot, below the
    // inventory so an open backpack covers the corner rather than the other way
    // round
    if (IsValid(PickupNotificationWidgetClass))
    {
        PickupNotificationWidget = CreateWidget<UPickupNotificationListWidget>(this, PickupNotificationWidgetClass);
        if (IsValid(PickupNotificationWidget))
        {
            PickupNotificationWidget->AddToViewport(/*ZOrder=*/ 6);
        }
    }

    // Level with the pickup notifications it shares the bottom-right corner
    // with, and below the inventory for the same reason they are
    if (IsValid(ColdIndicatorWidgetClass))
    {
        ColdIndicatorWidget = CreateWidget<UColdIndicatorWidget>(this, ColdIndicatorWidgetClass);
        if (IsValid(ColdIndicatorWidget))
        {
            ColdIndicatorWidget->AddToViewport(/*ZOrder=*/ 6);
        }
    }

    // Under the hotbar (5) and the inventory (10), so a drop over any of their
    // slots lands on the slot and only a drop on bare screen reaches the zone
    WorldDropZoneWidget = CreateWidget<UWorldDropZoneWidget>(this, UWorldDropZoneWidget::StaticClass());
    if (IsValid(WorldDropZoneWidget))
    {
        WorldDropZoneWidget->AddToViewport(/*ZOrder=*/ 3);
        WorldDropZoneWidget->SetVisibility(ESlateVisibility::Collapsed);
    }

    // Shares the bottom-left corner with the chat feed, at the depth of the
    // other always-up readouts
    if (IsValid(RuneAmmoWidgetClass))
    {
        RuneAmmoWidget = CreateWidget<URuneAmmoWidget>(this, RuneAmmoWidgetClass);
        if (IsValid(RuneAmmoWidget))
        {
            RuneAmmoWidget->AddToViewport(/*ZOrder=*/ 6);
        }
    }

    // Shares the bottom-right corner with the cold warning, at the same depth
    if (IsValid(BuildPrivilegeWidgetClass))
    {
        BuildPrivilegeWidget = CreateWidget<UBuildPrivilegeWidget>(this, BuildPrivilegeWidgetClass);
        if (IsValid(BuildPrivilegeWidget))
        {
            BuildPrivilegeWidget->AddToViewport(/*ZOrder=*/ 6);
        }
    }

    // Directly under the privilege panel, at the same depth
    if (IsValid(CraftingLevelWidgetClass))
    {
        CraftingLevelWidget = CreateWidget<UCraftingLevelWidget>(this, CraftingLevelWidgetClass);
        if (IsValid(CraftingLevelWidget))
        {
            CraftingLevelWidget->AddToViewport(/*ZOrder=*/ 6);
        }
    }

    // Top middle of the screen, at the fixed size the widget names
    if (IsValid(BuildingHealthWidgetClass))
    {
        BuildingHealthWidget = CreateWidget<UBuildingHealthWidget>(this, BuildingHealthWidgetClass);
        if (IsValid(BuildingHealthWidget))
        {
            BuildingHealthWidget->AddToViewport(/*ZOrder=*/ 6);
            BuildingHealthWidget->ApplyViewportLayout();
        }
    }

    // Alongside the hotbar and below the inventory, so an open backpack covers
    // the quest panel rather than the panel sitting over the slots
    if (IsValid(QuestPanelWidgetClass))
    {
        QuestPanelWidget = CreateWidget<UQuestPanelWidget>(this, QuestPanelWidgetClass);
        if (IsValid(QuestPanelWidget))
        {
            QuestPanelWidget->AddToViewport(/*ZOrder=*/ 5);
        }
    }

    // Above the hotbar and the corner widgets, below the inventory so an open
    // panel covers the feed rather than the feed drawing over the panel
    if (IsValid(ChatWidgetClass))
    {
        ChatWidget = CreateWidget<UChatWidget>(this, ChatWidgetClass);
        if (IsValid(ChatWidget))
        {
            ChatWidget->AddToViewport(/*ZOrder=*/ 7);
        }
    }

    // Under the hotbar and everything above it — the prompt sits in the middle
    // of the screen, and a panel that opens over it should cover it. Built here
    // rather than on the frame the player first looks at a chest, so the first
    // prompt of the session doesn't cost a widget construction.
    if (IsValid(InteractablePromptWidgetClass))
    {
        InteractablePromptWidget = CreateWidget<UCrosshairWidget>(this, InteractablePromptWidgetClass);
        if (IsValid(InteractablePromptWidget))
        {
            InteractablePromptWidget->AddToViewport(/*ZOrder=*/ 4);
        }
    }

    // The pawn may not be possessed/replicated yet, in which case this does
    // nothing and we retry on possession and when the inventory is first opened
    BindWidgetSources();

    HandleSettingsApplied();

#if WITH_EDITOR && UE_WITH_CHEAT_MANAGER
    // Dev mode starts on in Play In Editor. This is only the client's switch
    // for the dev keys; whether a request does anything is still the server's
    // AllowCheats call. Packaged builds have no editor, so there it stays off
    // until "DevMode on". Next tick, so the input component the dev binding
    // goes on is certain to exist.
    if (GetWorld()->IsPlayInEditor())
    {
        GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
        {
            if (!bDevMode)
            {
                SetDevMode(true);
            }
        }));
    }
#endif
}

void APlayerCharacterController::EndPlay(const EEndPlayReason::Type _EndPlayReason)
{
    if (UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get())
    {
        Settings->OnSettingsApplied.Remove(SettingsAppliedHandle);
    }
    SettingsAppliedHandle.Reset();

    Super::EndPlay(_EndPlayReason);
}

void APlayerCharacterController::RebuildMappingContext()
{
    UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
    if (Subsystem == nullptr || !IsValid(MappingContext)) { return; }

    if (IsValid(RuntimeMappingContext))
    {
        Subsystem->RemoveMappingContext(RuntimeMappingContext);
    }

    RuntimeMappingContext = FKeyBindings::BuildRuntimeContext(MappingContext, UCoopGameUserSettings::Get(), this);
    Subsystem->AddMappingContext(RuntimeMappingContext, 0);
}

void APlayerCharacterController::HandleSettingsApplied()
{
    if (!IsLocalController()) { return; }

    RebuildMappingContext();
    ApplyVoiceMode();

    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    if (Settings == nullptr) { return; }

    if (IsValid(InteractablePromptWidget))
    {
        InteractablePromptWidget->ApplyOptions(Settings->Gameplay.bShowCrosshair, Settings->GetCrosshairColor(), Settings->Accessibility.CrosshairScale);
    }

    if (IsValid(ChatWidget))
    {
        // Leaving chat open while it is being turned off would strand the
        // keyboard in a text box nobody can see
        if (Settings->Gameplay.ChatMode == EChatDisplayMode::Off)
        {
            CloseChat();
        }

        ChatWidget->SetDisplayMode(Settings->Gameplay.ChatMode);
    }

    if (APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn()))
    {
        PlayerCharacter->ApplyCameraOptions();
    }
}

void APlayerCharacterController::ApplyVoiceMode()
{
    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    const bool bPushToTalk = Settings != nullptr && Settings->Sound.bPushToTalk;

    // Push to talk with no key to push would be no voice at all, so it falls
    // back to open mic until the action is assigned
    if (bPushToTalk && IsValid(PushToTalkAction))
    {
        StopTalking();
    }
    else
    {
        StartTalking();
    }
}

void APlayerCharacterController::PushToTalkStarted(const FInputActionValue& _Value)
{
    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    if (Settings != nullptr && Settings->Sound.bPushToTalk)
    {
        StartTalking();
    }
}

void APlayerCharacterController::PushToTalkCompleted(const FInputActionValue& _Value)
{
    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    if (Settings != nullptr && Settings->Sound.bPushToTalk)
    {
        StopTalking();
    }
}

void APlayerCharacterController::SetupInputComponent()
{
    Super::SetupInputComponent();

    TObjectPtr<UEnhancedInputComponent> EnhancedInputComponent;

    //
    // Binds inputs
    //

    if (EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
    {
        // Move
        EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &APlayerCharacterController::Move);

		// Look
        EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &APlayerCharacterController::Look);

        // Click/interact
        EnhancedInputComponent->BindAction(ClickAction, ETriggerEvent::Started, this, &APlayerCharacterController::Click);

        // Click held, every frame the button is down
        EnhancedInputComponent->BindAction(ClickAction, ETriggerEvent::Triggered, this, &APlayerCharacterController::ClickHeld);

        // Click released
        EnhancedInputComponent->BindAction(ClickAction, ETriggerEvent::Completed, this, &APlayerCharacterController::ClickReleased);

        // Start aim
        EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Started, this, &APlayerCharacterController::AimStarted);

        // End aim
        EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Completed, this, &APlayerCharacterController::AimCompleted);

        // Start sprint
        EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Started, this, &APlayerCharacterController::SprintStarted);

        // End sprint
        EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Completed, this, &APlayerCharacterController::SprintEnded);

        // Auto-run
        if (IsValid(AutoRunAction))
        {
            EnhancedInputComponent->BindAction(AutoRunAction, ETriggerEvent::Started, this, &APlayerCharacterController::ToggleAutoRun);
        }

        // Start crouch
        EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Started, this, &APlayerCharacterController::CrouchStarted);

        // End crouch
        EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Completed, this, &APlayerCharacterController::CrouchEnded);

        // Start jump
        EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &APlayerCharacterController::Jump);

        // Escape
        EnhancedInputComponent->BindAction(EscapeAction, ETriggerEvent::Started, this, &APlayerCharacterController::Escape);

        // Toggles inventory
        EnhancedInputComponent->BindAction(ToggleInventoryAction, ETriggerEvent::Started, this, &APlayerCharacterController::ToggleInventory);

        // Toggles crafting
        if (IsValid(ToggleCraftingAction))
        {
            EnhancedInputComponent->BindAction(ToggleCraftingAction, ETriggerEvent::Started, this, &APlayerCharacterController::ToggleCrafting);
        }

        // Interact
        EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Started, this, &APlayerCharacterController::Interact);

        // Toggles build mode
        EnhancedInputComponent->BindAction(CycleBuildPieceAction, ETriggerEvent::Started, this, &APlayerCharacterController::CycleBuildPiece);

        // Rotate building
        EnhancedInputComponent->BindAction(RotateBuildingAction, ETriggerEvent::Triggered, this, &APlayerCharacterController::RotateBuilding);

        // The building plan's ring rides on AimAction. This one is spare, for a
        // menu that is not the plan's, and stays unbound unless it is assigned.
        if (IsValid(RadialMenuAction))
        {
            EnhancedInputComponent->BindAction(RadialMenuAction, ETriggerEvent::Started, this, &APlayerCharacterController::RadialMenuStarted);
            EnhancedInputComponent->BindAction(RadialMenuAction, ETriggerEvent::Completed, this, &APlayerCharacterController::RadialMenuCompleted);
        }

        // Push to talk. Bound either way; the handlers check the setting.
        if (IsValid(PushToTalkAction))
        {
            EnhancedInputComponent->BindAction(PushToTalkAction, ETriggerEvent::Started, this, &APlayerCharacterController::PushToTalkStarted);
            EnhancedInputComponent->BindAction(PushToTalkAction, ETriggerEvent::Completed, this, &APlayerCharacterController::PushToTalkCompleted);
        }

        // Focuses chat
        if (IsValid(ChatAction))
        {
            EnhancedInputComponent->BindAction(ChatAction, ETriggerEvent::Started, this, &APlayerCharacterController::OpenChat);
        }

        // Hotbar number keys. The slot index rides along as a payload argument,
        // so the six actions can all land on the same handler.
        for (int32 SlotIndex = 0; SlotIndex < HotbarSlotActions.Num(); ++SlotIndex)
        {
            if (!IsValid(HotbarSlotActions[SlotIndex])) { continue; }

            EnhancedInputComponent->BindAction(HotbarSlotActions[SlotIndex], ETriggerEvent::Started, this,
                &APlayerCharacterController::HotbarSlot, SlotIndex);
        }
    }
}

// Player movement input
void APlayerCharacterController::Move(const FInputActionValue& _Value)
{
    // There is a window either side of a respawn where the controller is here
    // and the pawn is not. A movement key held across it arrives with nothing
    // to move.
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    if (IsTypingInPanel()) { return; }

    // The world keeps running behind the pause menu, but the player has let go
    if (OpenPanel == EUIPanel::PauseMenu) { return; }

    FVector2D AxisValue = _Value.Get<FVector2D>();

    // Forward or back takes over from auto-run. Strafing steers alongside it.
    if (bAutoRunning && !FMath::IsNearlyZero(AxisValue.X))
    {
        StopAutoRun();
    }

    FVector X = PlayerCharacter->GetRootComponent()->GetForwardVector();
    FVector Y = PlayerCharacter->GetRootComponent()->GetRightVector();

    // Adds input to character
    PlayerCharacter->AddMovementInput(Y, AxisValue.Y);
    PlayerCharacter->AddMovementInput(X, AxisValue.X);
}

// Player look input for first person
void APlayerCharacterController::Look(const FInputActionValue& _Value)
{
    const FVector2D AxisValue = _Value.Get<FVector2D>();

    // While the ring is up this movement steers the pointer round it and the
    // camera stays where the player left it
    if (IsValid(RadialMenu) && RadialMenu->ConsumeLookInput(AxisValue)) { return; }

    // No frame time in here. Mouse input arrives as a distance already — how far
    // the mouse moved since the last frame — so scaling it by delta time would
    // make sensitivity rise and fall with the framerate. A stick reads as a rate
    // and would need the multiply; a mouse does not.
    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    float Scale = MouseSensitivity;
    bool bInvertY = false;

    if (Settings != nullptr)
    {
        Scale *= Settings->Input.MouseSensitivity;
        bInvertY = Settings->Input.bInvertY;

        const APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
        if (IsValid(PlayerCharacter) && PlayerCharacter->GetIsAiming())
        {
            Scale *= Settings->Input.AimSensitivity;
        }
    }

    // Both axes go into the control rotation, which is the one view direction
    // every machine agrees on: ServerMove carries it to the server, and
    // PreReplication compresses its pitch into RemoteViewPitch for the other
    // clients. The camera follows it because bUsePawnControlRotation is set, and
    // ACoopPlayerCameraManager clamps the pitch on the way through
    // UpdateRotation. The pawn itself doesn't tilt —
    // bUseControllerRotationPitch is off.
    AddYawInput(AxisValue.X * Scale);

    // Negated so that pushing the mouse forward raises the view: the mapping
    // context's Negate modifier already flips the raw mouse Y, and positive
    // pitch is up.
    AddPitchInput((bInvertY ? AxisValue.Y : -AxisValue.Y) * Scale);
}

// For interaction and combat
void APlayerCharacterController::Click(const FInputActionValue& _Value)
{
    // With a ring up, left click is its confirm and nothing else. The whole
    // press belongs to the ring, including its hold and release, even when it
    // lands in the dead zone and chooses nothing.
    if (IsValid(RadialMenu) && RadialMenu->IsOpen())
    {
        bClickOwnedByRadialMenu = true;
        RadialMenu->ConfirmSelection();
        return;
    }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    // A menu owning the mouse means this click was aimed at a widget
    if (IsAnyPanelOpen()) { return; }

    PlayerCharacter->UsePrimary();
}

void APlayerCharacterController::ClickHeld(const FInputActionValue& _Value)
{
    if (bClickOwnedByRadialMenu) { return; }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    if (IsAnyPanelOpen()) { return; }

    PlayerCharacter->HoldPrimary();
}

void APlayerCharacterController::ClickReleased(const FInputActionValue& _Value)
{
    // The item never saw this press start, so it does not see it end either
    if (bClickOwnedByRadialMenu)
    {
        bClickOwnedByRadialMenu = false;
        return;
    }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    // Not gated on the panels. A menu opened mid-hold would otherwise swallow
    // the release, and a charge that is never released is a charge held
    // forever.
    PlayerCharacter->ReleasePrimary();
}

void APlayerCharacterController::AimStarted(const FInputActionValue & _Value)
{
    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    const bool bToggleAim = Settings != nullptr && Settings->Accessibility.bToggleAim;

    // The second press of a toggle puts the sights down. Checked against the
    // character too, since swapping items drops the sights on their own.
    if (bToggleAim && bSightsToggledOn)
    {
        bSightsToggledOn = false;

        APlayerCharacter* AimingCharacter = Cast<APlayerCharacter>(GetPawn());
        if (IsValid(AimingCharacter) && AimingCharacter->GetIsAiming())
        {
            AimingCharacter->StopAiming();
            return;
        }
    }

    // Right click is the piece ring while a building plan is in hand, the
    // upgrade ring while the hammer is, and the sights the rest of the time.
    // What is held decides, and the two can never both want the press:
    // StartAiming refuses anything that is not a weapon, and the ring gathers
    // nothing unless a plan or the hammer is out.
    bAimOpenedRadialMenu = OpenRadialMenu();
    if (bAimOpenedRadialMenu) { return; }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    // A wand's utility ability is the third thing that can want this press,
    // and no item is ever two of the three: HasSecondaryUse is false for
    // anything with sights, StartAiming refuses anything that is not a weapon.
    if (PlayerCharacter->HasSecondaryUse())
    {
        bAimUsedSecondary = true;
        PlayerCharacter->UseSecondary();
        return;
    }

    PlayerCharacter->StartAiming();
    bSightsToggledOn = bToggleAim;
}

void APlayerCharacterController::AimCompleted(const FInputActionValue & _Value)
{
    // This press never reached StartAiming, so the release must not reach
    // StopAiming either — it belongs to the ring that the press opened.
    // Releasing is a cancel; a choice is only made by left click.
    if (bAimOpenedRadialMenu)
    {
        bAimOpenedRadialMenu = false;

        if (IsValid(RadialMenu))
        {
            RadialMenu->CloseMenu(false);
        }

        return;
    }

    // Cleared before anything can return, so a pawn that went away under a
    // held button does not leave the next press routed to the item it was
    // holding rather than to the sights.
    const bool UsedSecondary = bAimUsedSecondary;
    bAimUsedSecondary = false;

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    if (UsedSecondary)
    {
        PlayerCharacter->ReleaseSecondary();
        return;
    }

    // A toggle keeps the sights up past the release
    if (bSightsToggledOn) { return; }

    PlayerCharacter->StopAiming();
}

void APlayerCharacterController::SprintStarted(const FInputActionValue& _Value)
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    if (Settings != nullptr && Settings->Accessibility.bToggleSprint && PlayerCharacter->GetWantsToSprint())
    {
        PlayerCharacter->StopSprinting();
        return;
    }

    PlayerCharacter->StartSprinting();
}

void APlayerCharacterController::SprintEnded(const FInputActionValue & _Value)
{
    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    if (Settings != nullptr && Settings->Accessibility.bToggleSprint) { return; }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (IsValid(PlayerCharacter))
    {
        PlayerCharacter->StopSprinting();
    }
}

void APlayerCharacterController::ToggleAutoRun(const FInputActionValue& _Value)
{
    if (bAutoRunning)
    {
        StopAutoRun();
        return;
    }

    if (IsTypingInPanel() || OpenPanel == EUIPanel::PauseMenu) { return; }

    StartAutoRun();
}

void APlayerCharacterController::StartAutoRun()
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    bAutoRunning = true;
    bSprintWantedBeforeAutoRun = PlayerCharacter->GetWantsToSprint();
}

void APlayerCharacterController::StopAutoRun()
{
    if (!bAutoRunning) { return; }
    bAutoRunning = false;

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    // Sprint drops back to whatever the sprint key itself says: held, in hold
    // mode, or toggled on before auto-run began, in toggle mode
    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    bool bKeepSprint = false;

    if (Settings != nullptr && Settings->Accessibility.bToggleSprint)
    {
        bKeepSprint = bSprintWantedBeforeAutoRun;
    }
    else if (const UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
    {
        bKeepSprint = IsValid(SprintAction) && EnhancedInputComponent->GetBoundActionValue(SprintAction).Get<bool>();
    }

    if (!bKeepSprint)
    {
        PlayerCharacter->StopSprinting();
    }
}

void APlayerCharacterController::UpdateAutoRun()
{
    if (!bAutoRunning) { return; }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter))
    {
        bAutoRunning = false;
        return;
    }

    // Held still while the pause menu or a text box has the keys, the same as
    // a held W would be, and picked up again once they let go
    if (IsTypingInPanel() || OpenPanel == EUIPanel::PauseMenu) { return; }

    // Reasserted every frame because the sprint key's own release, or a toggle
    // press, would otherwise clear it under the run
    if (!PlayerCharacter->GetWantsToSprint())
    {
        PlayerCharacter->StartSprinting();
    }

    PlayerCharacter->AddMovementInput(PlayerCharacter->GetRootComponent()->GetForwardVector(), 1.0f);
}

void APlayerCharacterController::CrouchStarted(const FInputActionValue& _Value)
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (IsValid(PlayerCharacter))
    {
        PlayerCharacter->StartCrouching();
    }
}

void APlayerCharacterController::CrouchEnded(const FInputActionValue& _Value)
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (IsValid(PlayerCharacter))
    {
        PlayerCharacter->StopCrouching();
    }
}

void APlayerCharacterController::Jump(const FInputActionValue& _Value)
{
    if (IsTypingInPanel() || OpenPanel == EUIPanel::PauseMenu) { return; }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (IsValid(PlayerCharacter))
    {
        PlayerCharacter->TriggerJump();
    }
}

void APlayerCharacterController::Escape(const FInputActionValue& _Value)
{
    // Escape backs out of whatever is on screen before it opens the pause menu.
    // The container panel is checked first — it brings the player's own
    // inventory up with it, so closing that alone would leave the chest behind.
    if (OpenPanel == EUIPanel::Container)
    {
        CloseContainer();
        return;
    }

    if (OpenPanel == EUIPanel::Inventory)
    {
        CloseInventory();
        return;
    }

    if (OpenPanel == EUIPanel::Crafting)
    {
        CloseCrafting();
        return;
    }

    if (!IsValid(PauseMenuWidget)) { return; }

    UPauseMenuWidget* PauseMenu = Cast<UPauseMenuWidget>(PauseMenuWidget);

    if (OpenPanel == EUIPanel::PauseMenu)
    {
        // The menu backs out of options and dialogs itself, and only closes
        // once it has nothing left to back out of. This path is for when the
        // keyboard focus is in the world rather than on the menu.
        if (!IsValid(PauseMenu) || !PauseMenu->HandleBack())
        {
            ClosePauseMenu();
        }
    }
    else
    {
        PauseMenuWidget->SetVisibility(ESlateVisibility::Visible);
        OpenPanel = EUIPanel::PauseMenu;

        SetUIInputEnabled(true);

        // After the input mode, which moves focus to the viewport
        if (IsValid(PauseMenu))
        {
            PauseMenu->Open();
        }
    }
}

void APlayerCharacterController::ToggleInventory(const FInputActionValue& _Value)
{
    if (!IsValid(PlayerInventoryWidget)) { return; }

    // Pause menu owns the mouse while it's up
    if (OpenPanel == EUIPanel::PauseMenu) { return; }

    if (IsTypingInPanel()) { return; }

    // The inventory key also backs out of a chest, since the chest brought this
    // same panel up in the first place
    if (OpenPanel == EUIPanel::Container)
    {
        CloseContainer();
        return;
    }

    if (OpenPanel == EUIPanel::Inventory)
    {
        CloseInventory();
        return;
    }

    // Tab from the crafting menu switches straight to the inventory
    if (OpenPanel == EUIPanel::Crafting)
    {
        CloseCrafting();
    }

    OpenInventory();
}

void APlayerCharacterController::OpenInventory()
{
    if (!IsValid(PlayerInventoryWidget)) { return; }

    // The pawn exists by now even if it didn't at BeginPlay
    BindWidgetSources();

    // SelfHitTestInvisible, not Visible. AddToViewport gives this widget the
    // whole screen, so a hit-testable root would swallow every mouse event over
    // the hotbar sitting underneath it. The slots inside still hit-test.
    PlayerInventoryWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    PlayerInventoryWidget->RefreshInventoryUI();

    SetUIInputEnabled(true);
    SetSlotPanelsActive(true);

    OpenPanel = EUIPanel::Inventory;
}

void APlayerCharacterController::SetSlotPanelsActive(bool _bActive)
{
    if (IsValid(WorldDropZoneWidget))
    {
        WorldDropZoneWidget->SetVisibility(_bActive ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }

    // A quick-move is only ever finished with the panel still up
    if (!_bActive && IsValid(QuickMove))
    {
        QuickMove->CancelAll();
    }
}

void APlayerCharacterController::ToggleCrafting(const FInputActionValue& _Value)
{
    if (!IsValid(PlayerCraftingWidget)) { return; }

    if (OpenPanel == EUIPanel::PauseMenu || OpenPanel == EUIPanel::Container) { return; }

    if (IsTypingInPanel()) { return; }

    if (OpenPanel == EUIPanel::Crafting)
    {
        CloseCrafting();
        return;
    }

    // Q from the inventory switches straight to crafting
    if (OpenPanel == EUIPanel::Inventory)
    {
        CloseInventory();
    }

    OpenCrafting();
}

void APlayerCharacterController::OpenCrafting()
{
    if (!IsValid(PlayerCraftingWidget)) { return; }

    BindWidgetSources();

    // SelfHitTestInvisible for the same reason as the inventory: the root
    // covers the whole screen, including the hotbar underneath
    PlayerCraftingWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    PlayerCraftingWidget->Refresh();

    SetUIInputEnabled(true);

    OpenPanel = EUIPanel::Crafting;
}

void APlayerCharacterController::CloseCrafting()
{
    if (!IsValid(PlayerCraftingWidget)) { return; }

    PlayerCraftingWidget->SetVisibility(ESlateVisibility::Collapsed);

    SetUIInputEnabled(false);

    OpenPanel = EUIPanel::None;
}

bool APlayerCharacterController::IsTypingInPanel() const
{
    return OpenPanel == EUIPanel::Crafting
        && IsValid(PlayerCraftingWidget)
        && PlayerCraftingWidget->IsTypingInSearch();
}

void APlayerCharacterController::Interact(const FInputActionValue& _Value)
{
    // The interact key takes itself back while a chest is open, so the same
    // key that opened it closes it
    if (OpenPanel == EUIPanel::Container)
    {
        CloseContainer();
        return;
    }

    // Reaching for something while a menu owns the mouse isn't an interaction
    if (OpenPanel == EUIPanel::PauseMenu || OpenPanel == EUIPanel::Inventory || OpenPanel == EUIPanel::Crafting) { return; }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (IsValid(PlayerCharacter))
    {
        PlayerCharacter->TryInteract();
    }
}

UInventoryWidget* APlayerCharacterController::GetOrCreateContainerWidget(TSubclassOf<UInventoryWidget> _WidgetClass)
{
    if (!IsValid(_WidgetClass)) { return nullptr; }

    if (TObjectPtr<UInventoryWidget>* Existing = ContainerWidgets.Find(_WidgetClass))
    {
        if (IsValid(*Existing)) { return *Existing; }
    }

    UInventoryWidget* NewPanel = CreateWidget<UInventoryWidget>(this, _WidgetClass);
    if (!IsValid(NewPanel)) { return nullptr; }

    NewPanel->AddToViewport(/*ZOrder=*/ 10);
    NewPanel->SetVisibility(ESlateVisibility::Collapsed);

    ContainerWidgets.Add(_WidgetClass, NewPanel);
    return NewPanel;
}

void APlayerCharacterController::Client_OpenContainer_Implementation(AInteractableContainer* _Container)
{
    if (!IsValid(_Container)) { return; }

    UContainerInventoryComponent* ContainerInventory = _Container->GetInventory();
    if (!IsValid(ContainerInventory)) { return; }

    // The container names its own panel; a plain chest names none and gets the
    // generic one
    TSubclassOf<UInventoryWidget> PanelClass = _Container->GetContainerWidgetClass();
    if (!IsValid(PanelClass)) { PanelClass = ContainerWidgetClass; }

    UInventoryWidget* Panel = GetOrCreateContainerWidget(PanelClass);
    if (!IsValid(Panel)) { return; }

    // Something else's panel may still be up if a previous close was missed
    if (ActiveContainerWidget != Panel && IsValid(ActiveContainerWidget))
    {
        ActiveContainerWidget->SetVisibility(ESlateVisibility::Collapsed);
        ActiveContainerWidget->SetInventorySource(nullptr);
    }

    ActiveContainerWidget = Panel;

    // Before the source, so a panel with controls on it as well as slots has
    // the actor behind them by the time the first slot is painted
    Panel->SetContainerActor(_Container);

    // The container's slots may not have reached this client yet. The panel
    // paints whatever has arrived and repaints itself as the rest lands —
    // SetInventorySource subscribes to OnSlotChanged for exactly this.
    Panel->SetInventorySource(ContainerInventory);
    Panel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

    // The player's own panel comes up alongside it, so the loot has somewhere
    // to be dragged to
    BindWidgetSources();

    if (IsValid(PlayerInventoryWidget))
    {
        PlayerInventoryWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        PlayerInventoryWidget->RefreshInventoryUI();
    }

    OpenContainer = _Container;
    OpenPanel = EUIPanel::Container;

    SetUIInputEnabled(true);
    SetSlotPanelsActive(true);
}

void APlayerCharacterController::CloseContainer()
{
    if (IsValid(ActiveContainerWidget))
    {
        ActiveContainerWidget->SetVisibility(ESlateVisibility::Collapsed);

        // Dropped rather than left pointing at the container — one that gets
        // looted, restocked or burns through its fuel later shouldn't be
        // repainting a hidden panel
        ActiveContainerWidget->SetInventorySource(nullptr);
        ActiveContainerWidget->SetContainerActor(nullptr);
    }

    ActiveContainerWidget = nullptr;

    // Hidden together with the chest, since opening the chest is what put it up
    if (IsValid(PlayerInventoryWidget))
    {
        PlayerInventoryWidget->SetVisibility(ESlateVisibility::Collapsed);
    }

    if (OpenContainer.IsValid())
    {
        Server_CloseContainer(OpenContainer.Get());
    }

    OpenContainer = nullptr;
    OpenPanel = EUIPanel::None;

    SetUIInputEnabled(false);
    SetSlotPanelsActive(false);
}

void APlayerCharacterController::Client_CloseContainer_Implementation(AInteractableContainer* _Container)
{
    if (OpenPanel != EUIPanel::Container || OpenContainer.Get() != _Container) { return; }

    CloseContainer();
}

void APlayerCharacterController::Server_CloseContainer_Implementation(AInteractableContainer* _Container)
{
    if (!IsValid(_Container)) { return; }

    // The pawn is ours, so this can only ever close the sender out of a
    // container rather than kick somebody else out of one
    _Container->CloseFor(GetPawn());
}

void APlayerCharacterController::Server_SetCampfireLit_Implementation(ACampfire* _Campfire, bool _bNewLit)
{
    if (!IsValid(_Campfire)) { return; }

    UContainerInventoryComponent* FireInventory = _Campfire->GetInventory();
    if (!IsValid(FireInventory)) { return; }

    // The same question that decides whether we may drag items in or out of it:
    // registered as a viewer, and still standing close enough. A client naming
    // a campfire on the far side of the map gets nothing.
    if (!FireInventory->CanBeAccessedBy(GetPawn())) { return; }

    _Campfire->SetLit(_bNewLit);
}

void APlayerCharacterController::Server_ClearWardAuthorization_Implementation(AWardStone* _Stone)
{
    if (!IsValid(_Stone)) { return; }

    // Open and in reach, and on the list — being on it is what opened the panel,
    // but the list may have been cleared by someone else since
    const UContainerInventoryComponent* StoneInventory = _Stone->GetInventory();
    if (!IsValid(StoneInventory) || !StoneInventory->CanBeAccessedBy(GetPawn())) { return; }
    if (!_Stone->IsAuthorized(PlayerState)) { return; }

    _Stone->ClearAuthorization();
}

void APlayerCharacterController::Server_DeauthorizeWard_Implementation(AWardStone* _Stone)
{
    if (!IsValid(_Stone)) { return; }

    const UContainerInventoryComponent* StoneInventory = _Stone->GetInventory();
    if (!IsValid(StoneInventory) || !StoneInventory->CanBeAccessedBy(GetPawn())) { return; }

    _Stone->Deauthorize(PlayerState);
}

void APlayerCharacterController::Server_SetRuneAltarInfusing_Implementation(ARuneAltar* _Altar, bool _bNewInfusing)
{
    if (!IsValid(_Altar)) { return; }

    UContainerInventoryComponent* AltarInventory = _Altar->GetInventory();
    if (!IsValid(AltarInventory)) { return; }

    // The same question that decides whether we may drag items in or out of it:
    // registered as a viewer, and still standing close enough. A client naming
    // an altar on the far side of the map gets nothing.
    if (!AltarInventory->CanBeAccessedBy(GetPawn())) { return; }

    _Altar->SetInfusing(_bNewInfusing);
}

void APlayerCharacterController::Server_SetRuneAltarRecipe_Implementation(ARuneAltar* _Altar, int32 _RecipeIndex)
{
    if (!IsValid(_Altar)) { return; }

    UContainerInventoryComponent* AltarInventory = _Altar->GetInventory();
    if (!IsValid(AltarInventory)) { return; }

    // The same reach check as starting it
    if (!AltarInventory->CanBeAccessedBy(GetPawn())) { return; }

    _Altar->SetSelectedRecipe(_RecipeIndex);
}

void APlayerCharacterController::Client_ShowPickupNotification_Implementation(UItemDefinition* _ItemDef, int32 _Quantity, int32 _NewTotal)
{
    // On a listen server this arrives on the host's own controller and runs
    // locally, which needs no special case — the widget is built there too
    if (!IsValid(PickupNotificationWidget)) { return; }

    PickupNotificationWidget->AddNotification(_ItemDef, _Quantity, _NewTotal);
}

void APlayerCharacterController::Client_ShowDeathScreen_Implementation()
{
    // On a listen server this arrives on the host's own controller and runs
    // locally, which needs no special case — the widget is built there too
    if (!IsValid(DeathScreenWidget)) { return; }

    // Out of UI-only mode first, or the death screen's buttons would be left
    // behind a text box holding the keyboard
    CloseChat();

    DeathScreenWidget->SetVisibility(ESlateVisibility::Visible);
    SetUIInputEnabled(true);
}

void APlayerCharacterController::Client_HideDeathScreen_Implementation()
{
    if (IsValid(DeathScreenWidget))
    {
        DeathScreenWidget->SetVisibility(ESlateVisibility::Hidden);
    }

    // The cursor goes away unless something else still wants it — walking away
    // from a respawn with a chest open would otherwise trap the mouse in the
    // world with a panel on screen.
    SetUIInputEnabled(IsValid(ActiveContainerWidget) || OpenPanel == EUIPanel::PauseMenu);
}

void APlayerCharacterController::OpenChat(const FInputActionValue& _Value)
{
    if (!IsValid(ChatWidget) || ChatWidget->IsFocused()) { return; }

    const UCoopGameUserSettings* Settings = UCoopGameUserSettings::Get();
    if (Settings != nullptr && Settings->Gameplay.ChatMode == EChatDisplayMode::Off) { return; }

    // A panel holding the mouse keeps it. Chat opens over the death screen,
    // which is where a player most wants to say something.
    if (IsAnyPanelOpen()) { return; }

    if (IsValid(RadialMenu))
    {
        RadialMenu->CloseMenu(false);
    }

    ChatWidget->SetFocused(true);

    // Otherwise a movement key held as Enter went down keeps walking, since
    // its release goes to the text box
    FlushPressedKeys();

    // UI only, so every key goes to the text box and none reaches Enhanced
    // Input. The cursor is up so the wheel can scroll the feed.
    FInputModeUIOnly InputMode;
    if (UWidget* InputWidget = ChatWidget->GetInputWidget())
    {
        InputMode.SetWidgetToFocus(InputWidget->TakeWidget());
    }
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);

    bShowMouseCursor = true;
    SetInputMode(InputMode);
}

void APlayerCharacterController::CloseChat()
{
    if (!IsValid(ChatWidget) || !ChatWidget->IsFocused()) { return; }

    // Unfocused before the input mode moves keyboard focus off the text box,
    // so the widget doesn't read that as a stray click and take it back
    ChatWidget->SetFocused(false);

    const bool bDeathScreenUp = IsValid(DeathScreenWidget) && DeathScreenWidget->IsVisible();
    SetUIInputEnabled(IsAnyPanelOpen() || bDeathScreenUp);
}

void APlayerCharacterController::SendChatMessage(const FString& _Message)
{
    if (_Message.TrimStartAndEnd().IsEmpty()) { return; }

    Server_SendChatMessage(_Message);
}

bool APlayerCharacterController::Server_SendChatMessage_Validate(const FString& _Message)
{
    return _Message.Len() <= UChatSettings::Get().MaxMessageLength * 4;
}

void APlayerCharacterController::Server_SendChatMessage_Implementation(const FString& _Message)
{
    const UChatSettings& Settings = UChatSettings::Get();

    // Newlines, tabs and the like would break the feed's one-line-per-message
    // layout, so every control character becomes a space
    FString Clean = _Message;
    for (TCHAR& Char : Clean)
    {
        if (Char < 32 || Char == 127)
        {
            Char = TEXT(' ');
        }
    }

    Clean.TrimStartAndEndInline();
    Clean.LeftInline(Settings.MaxMessageLength);
    Clean.TrimEndInline();

    if (Clean.IsEmpty()) { return; }

    // The oldest accepted message still inside the window is the one that
    // decides. Only accepted messages count, so a refused one doesn't push the
    // spammer's wait out any further.
    UWorld* World = GetWorld();
    if (World == nullptr) { return; }

    const double Now = World->GetRealTimeSeconds();

    RecentChatTimes.RemoveAll([Now, &Settings](double _Time)
    {
        return Now - _Time >= Settings.RateLimitWindowSeconds;
    });

    if (RecentChatTimes.Num() >= Settings.RateLimitCount)
    {
        Client_ChatRateLimited();
        return;
    }

    RecentChatTimes.Add(Now);

    // Stamped from the connection the message arrived on, never from anything
    // the client sent
    if (!IsValid(PlayerState)) { return; }
    const FUniqueNetIdRepl& SenderId = PlayerState->GetUniqueId();

    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
    {
        if (APlayerCharacterController* Recipient = Cast<APlayerCharacterController>(It->Get()))
        {
            Recipient->Client_ReceiveChatMessage(SenderId, Clean);
        }
    }
}

void APlayerCharacterController::Client_ReceiveChatMessage_Implementation(const FUniqueNetIdRepl& _Sender, const FString& _Message)
{
    // On a listen server the host's copy arrives here locally, and the
    // controllers it owns for remote players have no widget to show it on
    if (!IsValid(ChatWidget)) { return; }

    ChatWidget->AddPlayerMessage(_Sender, _Message);
}

void APlayerCharacterController::Client_ChatRateLimited_Implementation()
{
    if (!IsValid(ChatWidget)) { return; }

    ChatWidget->AddSystemMessage(TEXT("You're sending messages too fast."));
}

void APlayerCharacterController::RequestRespawn()
{
    if (APlayerCharacter* PlayerCharacter = GetPawn<APlayerCharacter>())
    {
        PlayerCharacter->Server_RequestRespawn();
    }
}

void APlayerCharacterController::ShowWinScreen()
{
    if (!IsValid(WinScreenWidget)) { return; }

    WinScreenWidget->SetVisibility(ESlateVisibility::Visible);
    SetUIInputEnabled(true);
}

void APlayerCharacterController::HideWinScreen()
{
    if (!IsValid(WinScreenWidget)) { return; }

    WinScreenWidget->SetVisibility(ESlateVisibility::Hidden);
    SetUIInputEnabled(false);
}

void APlayerCharacterController::ReturnToMainMenu()
{
    // Asks the session to tear down first. It answers false when there is no
    // online session to destroy — in the editor, or with the subsystem
    // unavailable — and travelling is then the only way back.
    //
    // When it does answer true the travel is left to
    // UNetworkedGameInstance::OnDestroySessionComplete, because travelling out
    // from under a session that is still closing is what leaves the next host
    // advertising a game nobody is in.
    if (UNetworkedGameInstance* GameInstance = GetGameInstance<UNetworkedGameInstance>())
    {
        if (GameInstance->DestroySession()) { return; }
    }

    ClientTravel(TEXT("/Game/Levels/L_MainMenu"), ETravelType::TRAVEL_Absolute);
}

void APlayerCharacterController::SetUIInputEnabled(bool _Enabled)
{
    // A panel taking the mouse puts the ring away rather than leaving it up
    // behind the cursor still eating the look axis. Cancelled and not
    // committed — the player reached for a menu, not for a piece.
    if (_Enabled && IsValid(RadialMenu))
    {
        RadialMenu->CloseMenu(false);
    }

    bShowMouseCursor = _Enabled;

    if (_Enabled)
    {
        SetInputMode(FInputModeGameAndUI());
    }
    else
    {
        SetInputMode(FInputModeGameOnly());
    }

    // Re-applied either way, since changing input mode resets it
    if (GEngine && GEngine->GameViewport)
    {
        GEngine->GameViewport->SetMouseLockMode(EMouseLockMode::LockAlways);
    }
}

void APlayerCharacterController::HotbarSlot(const FInputActionValue& _Value, int32 _SlotIndex)
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    // Typing into the inventory shouldn't swing your axe around
    if (OpenPanel == EUIPanel::Inventory || OpenPanel == EUIPanel::Crafting || OpenPanel == EUIPanel::PauseMenu) { return; }

    UHotbarComponent* Hotbar = PlayerCharacter->GetHotbarComponent();
    if (!IsValid(Hotbar)) { return; }

    // Server-authoritative, the client only asks
    Hotbar->Server_UseSlot(_SlotIndex);
}

void APlayerCharacterController::AcknowledgePossession(APawn* _Pawn)
{
    Super::AcknowledgePossession(_Pawn);

    // A respawn starts standing still
    bAutoRunning = false;

    // New pawn means new inventory and hotbar components, so the widgets have
    // to be pointed at them again. Harmless if the widgets don't exist yet —
    // BeginPlay binds them once they do.
    IsInventorySourceBound = false;
    IsHotbarSourceBound = false;
    IsCraftingSourceBound = false;
    BindWidgetSources();
}

void APlayerCharacterController::BindWidgetSources()
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    if (!IsInventorySourceBound && IsValid(PlayerInventoryWidget))
    {
        UInventoryComponent* Inventory = PlayerCharacter->GetInventoryComponent();
        if (IsValid(Inventory))
        {
            PlayerInventoryWidget->SetInventorySource(Inventory);
            IsInventorySourceBound = true;
        }
    }

    if (!IsHotbarSourceBound && IsValid(PlayerHotbarWidget))
    {
        UHotbarComponent* Hotbar = PlayerCharacter->GetHotbarComponent();
        if (IsValid(Hotbar))
        {
            PlayerHotbarWidget->SetInventorySource(Hotbar);
            IsHotbarSourceBound = true;
        }
    }

    if (!IsCraftingSourceBound && IsValid(PlayerCraftingWidget) && IsValid(PlayerCharacter->GetCraftingComponent()))
    {
        PlayerCraftingWidget->SetCraftingSource(PlayerCharacter);
        IsCraftingSourceBound = true;
    }
}

void APlayerCharacterController::CycleBuildPiece(const FInputActionValue& _Value)
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    // Does nothing unless a building plan is in hand — holding the plan is
    // what placement mode is, so there is no mode for this key to toggle
    if (UPlacementComponent* Placement = PlayerCharacter->GetPlacementComponent())
    {
        Placement->CyclePiece(1);
    }
}

void APlayerCharacterController::RotateBuilding(const FInputActionValue& _Value)
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (IsValid(PlayerCharacter))
    {
        float Value = _Value.Get<float>();

        // Value converts to bool
        PlayerCharacter->GetPlacementComponent()->RotateGhost(Value > 0);
    }
}

bool APlayerCharacterController::OpenRadialMenu()
{
    if (!IsValid(RadialMenu)) { return false; }

    // A panel owning the mouse means the player is not looking at the world,
    // and the ring is steered by the look axis
    if (IsAnyPanelOpen()) { return false; }

    TArray<FRadialMenuOption> MenuOptions;
    GatherRadialMenuOptions(MenuOptions);

    RadialMenu->OpenMenu(MenuOptions);

    // Asked of the menu rather than taken from OpenMenu, so that a ring already
    // up counts as open and the press that found it that way is still swallowed
    return RadialMenu->IsOpen();
}

void APlayerCharacterController::RadialMenuStarted(const FInputActionValue& _Value)
{
    if (OpenSpellMenu()) { return; }

    OpenRadialMenu();
}

bool APlayerCharacterController::OpenSpellMenu()
{
    if (!IsValid(RadialMenu) || IsAnyPanelOpen()) { return false; }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter) || PlayerCharacter->IsCastSustained()) { return false; }

    const UWandItemData* Wand = PlayerCharacter->GetEquippedWand();
    if (!Wand) { return false; }

    TArray<FRadialMenuOption> MenuOptions;
    MenuOptions.Reserve(Wand->CastableAttacks.Num());

    for (UAttackTypeData* Attack : Wand->CastableAttacks)
    {
        if (!IsValid(Attack)) { continue; }

        FRadialMenuOption& Option = MenuOptions.AddDefaulted_GetRef();

        Option.Id = Attack->GetFName();

        // The asset's own name stands in for a spell nobody has named yet, so
        // an unfinished data asset still reads as something
        Option.Label = Attack->DisplayName.IsEmpty()
            ? FText::FromName(Attack->GetFName())
            : Attack->DisplayName;

        Option.Icon = Attack->Icon.LoadSynchronous();

        // What it costs against what is carried, so a spell the player cannot
        // pay for says why it is greyed out
        if (IsValid(Attack->CostRune))
        {
            Option.Cost = DescribeCostLine(
                Attack->RuneCost,
                Attack->CostRune->DisplayName,
                PlayerCharacter->CountCarriedRunes(Attack->CostRune));
        }

        Option.bSelectable = IsValid(Attack->CostRune)
            && PlayerCharacter->CountCarriedRunes(Attack->CostRune) >= Attack->RuneCost;

        Option.Payload = Attack;
    }

    RadialMenu->OpenMenu(MenuOptions);

    return RadialMenu->IsOpen();
}

void APlayerCharacterController::RadialMenuCompleted(const FInputActionValue& _Value)
{
    if (!IsValid(RadialMenu)) { return; }

    // Releasing is a cancel. A choice is only made by left click while the
    // key is held, and that has already closed the ring.
    RadialMenu->CloseMenu(false);
}

void APlayerCharacterController::GatherRadialMenuOptions_Implementation(TArray<FRadialMenuOption>& _OutOptions)
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    UPlacementComponent* Placement = PlayerCharacter->GetPlacementComponent();
    if (!IsValid(Placement)) { return; }

    if (UHammerItemData* Hammer = Cast<UHammerItemData>(PlayerCharacter->GetEquippedItem()))
    {
        GatherHammerUpgradeOptions(Hammer, _OutOptions);
        return;
    }

    // Holding a plan is what placement mode is, so a player holding anything
    // else gathers nothing and the ring never comes up
    UBuildingPlanItemData* Plan = Placement->GetActivePlan();
    if (Plan == nullptr) { return; }

    _OutOptions.Reserve(Plan->Pieces.Num());

    // Gathered a ring at a time. Walking the grouped view rather than the flat
    // piece list is what puts foundations next to foundations however the plan's
    // Pieces array happens to be ordered, and it stamps each option with the
    // band it belongs to for a menu drawn as more than one ring.
    TArray<FBuildMenuCategory> Menu;
    Placement->GetBuildMenu(Menu);

    for (const FBuildMenuCategory& Ring : Menu)
    {
        for (UBuildingPieceAsset* Piece : Ring.Pieces)
        {
            if (!IsValid(Piece)) { continue; }

            FRadialMenuOption& Option = _OutOptions.AddDefaulted_GetRef();

            Option.Id = Piece->GetFName();

            // The asset's own name stands in for a piece nobody has authored a
            // display name for, so an unfinished data asset still reads as
            // something
            Option.Label = Piece->DisplayName.IsEmpty()
                ? FText::FromName(Piece->GetFName())
                : Piece->DisplayName;

            // Pulled in rather than left soft — the ring is about to draw it,
            // and a plan's piece list is a handful of icons
            Option.Icon = Piece->Icon.LoadSynchronous();

            Option.Group = Ring.Category;
            Option.GroupLabel = Ring.DisplayName;

            // What the player cannot pay for is shown greyed rather than hidden,
            // so the menu stays the same shape as their materials come and go
            Option.bSelectable = Placement->CanAfford(Piece);

            if (const FBuildingTier* FirstTier = Piece->GetTier(0))
            {
                Option.Cost = DescribeBuildingCost(FirstTier->Cost, PlayerCharacter->GetInventoryComponent());
            }

            Option.Payload = Piece;
        }
    }
}

void APlayerCharacterController::GatherHammerUpgradeOptions(UHammerItemData* _Hammer, TArray<FRadialMenuOption>& _OutOptions)
{
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter) || !IsValid(_Hammer)) { return; }

    UPlacementComponent* Placement = PlayerCharacter->GetPlacementComponent();
    if (!IsValid(Placement)) { return; }

    ABuildingPiece* Target = Placement->TraceForBuildingPiece(_Hammer->Reach);
    if (!IsValid(Target)) { return; }

    UBuildingPieceAsset* Asset = Target->GetAsset();
    if (!IsValid(Asset)) { return; }

    // A piece already at the top of its chain lists nothing, so the ring stays
    // down
    for (int32 TierIndex = Target->GetTier() + 1; TierIndex < Asset->GetNumTiers(); ++TierIndex)
    {
        const FBuildingTier* Tier = Asset->GetTier(TierIndex);
        if (Tier == nullptr) { continue; }

        FRadialMenuOption& Option = _OutOptions.AddDefaulted_GetRef();

        Option.Id = FName(*LexToString(TierIndex));

        Option.Label = Tier->DisplayName.IsEmpty()
            ? FText::Format(NSLOCTEXT("Hammer", "TierFallback", "Tier {0}"), TierIndex)
            : Tier->DisplayName;

        Option.bSelectable = Placement->CanAffordTier(Asset, TierIndex);
        Option.Cost = DescribeBuildingCost(Tier->Cost, PlayerCharacter->GetInventoryComponent());

        Option.Payload = Target;
    }
}

void APlayerCharacterController::HandleRadialOptionChosen(int32 _OptionIndex, const FRadialMenuOption& _Option)
{
    // A spell is a left-button choice, a piece asset is a plan pick, and a
    // placed piece is a hammer upgrade. The index is not used to find any of
    // them — a Blueprint that overrides the gather puts its own things in the
    // ring, and those are for the event below to deal with.
    if (APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn()))
    {
        if (UAttackTypeData* Attack = Cast<UAttackTypeData>(_Option.Payload.Get()))
        {
            PlayerCharacter->SelectPrimaryAttack(Attack);
        }
        else if (UPlacementComponent* Placement = PlayerCharacter->GetPlacementComponent())
        {
            if (UBuildingPieceAsset* Piece = Cast<UBuildingPieceAsset>(_Option.Payload.Get()))
            {
                Placement->SelectPiece(Piece);
            }
            else if (ABuildingPiece* Target = Cast<ABuildingPiece>(_Option.Payload.Get()))
            {
                int32 TargetTier = INDEX_NONE;
                LexFromString(TargetTier, *_Option.Id.ToString());

                Placement->UpgradeTargetTo(Target, TargetTier);
            }
        }
    }

    OnRadialOptionChosen(_OptionIndex, _Option);
}

void APlayerCharacterController::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    UpdateAutoRun();
    UpdateInteractablePrompt();
}

void APlayerCharacterController::UpdateInteractablePrompt()
{
    if (!IsValid(InteractablePromptWidget)) { return; }

    // Whether anything is in reach is decided by the pawn's own trace, the same
    // one the interact key runs — so the prompt is never up for something the
    // key would miss, or down for something it would hit.
    //
    // A menu holding the mouse means neither the key nor a cast reaches into
    // the world, and both would be sitting behind the panel that took it.
    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    const bool CanAct = !IsAnyPanelOpen() && IsValid(PlayerCharacter);

    AActor* Target = CanAct ? PlayerCharacter->FindInteractableInView() : nullptr;

    const bool ShowPrompt = IsValid(Target);
    const bool ShowCrosshair = ShowPrompt || (CanAct && IsValid(PlayerCharacter->GetEquippedWand()));

    // The interactable chooses its own words; empty keeps the widget's default
    const FText PromptText = ShowPrompt
        ? IInteractionInterface::Execute_GetInteractPrompt(Target)
        : FText::GetEmpty();

    InteractablePromptWidget->SetState(ShowCrosshair, ShowPrompt, PromptText);
}

void APlayerCharacterController::ClosePauseMenu()
{
    PauseMenuWidget->SetVisibility(ESlateVisibility::Hidden);

    SetUIInputEnabled(false);

    OpenPanel = EUIPanel::None;
}

void APlayerCharacterController::CloseInventory()
{
    if (!IsValid(PlayerInventoryWidget)) { return; }

    PlayerInventoryWidget->SetVisibility(ESlateVisibility::Collapsed);

    SetUIInputEnabled(false);
    SetSlotPanelsActive(false);

    OpenPanel = EUIPanel::None;
}

//
// Dev mode (Docs/DevModePlan.md)
//

void APlayerCharacterController::DevMode(const FString& _State)
{
#if UE_WITH_CHEAT_MANAGER
    const FString State = _State.TrimStartAndEnd();

    if (State.IsEmpty())
    {
        SetDevMode(!bDevMode);
    }
    else if (State.Equals(TEXT("on"), ESearchCase::IgnoreCase) || State == TEXT("1"))
    {
        SetDevMode(true);
    }
    else if (State.Equals(TEXT("off"), ESearchCase::IgnoreCase) || State == TEXT("0"))
    {
        SetDevMode(false);
    }
    else
    {
        ClientMessage(TEXT("Usage: DevMode [on|off]"));
    }
#endif
}

void APlayerCharacterController::SetDevMode(bool _bEnabled)
{
#if UE_WITH_CHEAT_MANAGER
    if (!IsLocalController()) { return; }

    UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
    if (Subsystem == nullptr) { return; }

    // The action, its one mapping and the binding are made once and kept;
    // turning dev mode off only takes the context off the input stack
    if (!IsValid(DevLoadoutAction))
    {
        DevLoadoutAction = NewObject<UInputAction>(this, TEXT("IA_DevLoadout"));
        DevLoadoutAction->ValueType = EInputActionValueType::Boolean;

        DevDragonAggroAction = NewObject<UInputAction>(this, TEXT("IA_DevDragonAggro"));
        DevDragonAggroAction->ValueType = EInputActionValueType::Boolean;

        DevInvincibleAction = NewObject<UInputAction>(this, TEXT("IA_DevInvincible"));
        DevInvincibleAction->ValueType = EInputActionValueType::Boolean;

        DevKillDragonAction = NewObject<UInputAction>(this, TEXT("IA_DevKillDragon"));
        DevKillDragonAction->ValueType = EInputActionValueType::Boolean;

        DevMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_DevMode"));
        DevMappingContext->MapKey(DevLoadoutAction, EKeys::NumPadOne);
        DevMappingContext->MapKey(DevKillDragonAction, EKeys::NumPadEight);
        DevMappingContext->MapKey(DevDragonAggroAction, EKeys::NumPadNine);
        DevMappingContext->MapKey(DevInvincibleAction, EKeys::NumPadZero);

        if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
        {
            EnhancedInputComponent->BindAction(DevLoadoutAction, ETriggerEvent::Started, this, &APlayerCharacterController::DevLoadoutPressed);
            EnhancedInputComponent->BindAction(DevDragonAggroAction, ETriggerEvent::Started, this, &APlayerCharacterController::DevDragonAggroPressed);
            EnhancedInputComponent->BindAction(DevInvincibleAction, ETriggerEvent::Started, this, &APlayerCharacterController::DevInvinciblePressed);
            EnhancedInputComponent->BindAction(DevKillDragonAction, ETriggerEvent::Started, this, &APlayerCharacterController::DevKillDragonPressed);
        }
    }

    bDevMode = _bEnabled;

    if (bDevMode)
    {
        // Above the main context so a key the player has rebound onto the
        // numpad doesn't swallow it
        Subsystem->AddMappingContext(DevMappingContext, 100);
    }
    else
    {
        Subsystem->RemoveMappingContext(DevMappingContext);
    }

    ClientMessage(bDevMode
        ? TEXT("Dev mode ON. Numpad 1: replace inventory with the debug loadout. Numpad 8: kill the nearest dragon. Numpad 9: the nearest dragon hunts you. Numpad 0: toggle invincibility.")
        : TEXT("Dev mode OFF."));
#endif
}

void APlayerCharacterController::DevLoadoutPressed()
{
#if UE_WITH_CHEAT_MANAGER
    if (!bDevMode || IsTypingInPanel()) { return; }

    Server_DevGiveLoadout();
#endif
}

bool APlayerCharacterController::Server_DevGiveLoadout_Validate()
{
    return true;
}

void APlayerCharacterController::Server_DevGiveLoadout_Implementation()
{
#if UE_WITH_CHEAT_MANAGER
    // The only permission check. Nothing the client sent takes part in it.
    AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
    if (GameMode == nullptr || !GameMode->AllowCheats(this))
    {
        UE_LOG(LogTemp, Warning, TEXT("DevMode: refused loadout request from %s (cheats not allowed on this server)"),
            IsValid(PlayerState) ? *PlayerState->GetUniqueId().ToString() : TEXT("unknown"));
        return;
    }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    PlayerCharacter->ReplaceWithDebugLoadout();
#endif
}

void APlayerCharacterController::DevDragonAggroPressed()
{
#if UE_WITH_CHEAT_MANAGER
    if (!bDevMode || IsTypingInPanel()) { return; }

    Server_DevDragonAggro();
#endif
}

bool APlayerCharacterController::Server_DevDragonAggro_Validate()
{
    return true;
}

void APlayerCharacterController::Server_DevDragonAggro_Implementation()
{
#if UE_WITH_CHEAT_MANAGER
    AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
    if (GameMode == nullptr || !GameMode->AllowCheats(this))
    {
        UE_LOG(LogTemp, Warning, TEXT("DevMode: refused dragon aggro request from %s (cheats not allowed on this server)"),
            IsValid(PlayerState) ? *PlayerState->GetUniqueId().ToString() : TEXT("unknown"));
        return;
    }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter) || PlayerCharacter->IsDead()) { return; }

    // A walk over every dragon is fine for a key a tester presses by hand
    const FVector Here = PlayerCharacter->GetActorLocation();
    ADragon* Nearest = nullptr;
    double NearestDistanceSquared = TNumericLimits<double>::Max();
    for (TActorIterator<ADragon> It(GetWorld()); It; ++It)
    {
        ADragon* Dragon = *It;
        if (!IsValid(Dragon) || Dragon->IsDead()) { continue; }

        const double DistanceSquared = FVector::DistSquared(Here, Dragon->GetActorLocation());
        if (DistanceSquared < NearestDistanceSquared)
        {
            Nearest = Dragon;
            NearestDistanceSquared = DistanceSquared;
        }
    }

    if (Nearest == nullptr)
    {
        ClientMessage(TEXT("Dev mode: no living dragon in the level."));
        return;
    }

    Nearest->DevForceTarget(PlayerCharacter);
    ClientMessage(FString::Printf(TEXT("Dev mode: %s is hunting you (%.0f m away)."),
        *Nearest->GetName(), FMath::Sqrt(NearestDistanceSquared) / 100.0));
#endif
}

void APlayerCharacterController::DevInvinciblePressed()
{
#if UE_WITH_CHEAT_MANAGER
    if (!bDevMode || IsTypingInPanel()) { return; }

    Server_DevToggleInvincible();
#endif
}

bool APlayerCharacterController::Server_DevToggleInvincible_Validate()
{
    return true;
}

void APlayerCharacterController::Server_DevToggleInvincible_Implementation()
{
#if UE_WITH_CHEAT_MANAGER
    AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
    if (GameMode == nullptr || !GameMode->AllowCheats(this))
    {
        UE_LOG(LogTemp, Warning, TEXT("DevMode: refused invincibility request from %s (cheats not allowed on this server)"),
            IsValid(PlayerState) ? *PlayerState->GetUniqueId().ToString() : TEXT("unknown"));
        return;
    }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    UVitalsComponent* Vitals = PlayerCharacter->GetVitalsComponent();
    if (!IsValid(Vitals)) { return; }

    Vitals->SetInvincible(!Vitals->IsInvincible());
    ClientMessage(Vitals->IsInvincible()
        ? TEXT("Dev mode: invincible ON.")
        : TEXT("Dev mode: invincible OFF."));
#endif
}

void APlayerCharacterController::DevKillDragonPressed()
{
#if UE_WITH_CHEAT_MANAGER
    if (!bDevMode || IsTypingInPanel()) { return; }

    Server_DevKillDragon();
#endif
}

bool APlayerCharacterController::Server_DevKillDragon_Validate()
{
    return true;
}

void APlayerCharacterController::Server_DevKillDragon_Implementation()
{
#if UE_WITH_CHEAT_MANAGER
    AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
    if (GameMode == nullptr || !GameMode->AllowCheats(this))
    {
        UE_LOG(LogTemp, Warning, TEXT("DevMode: refused dragon kill request from %s (cheats not allowed on this server)"),
            IsValid(PlayerState) ? *PlayerState->GetUniqueId().ToString() : TEXT("unknown"));
        return;
    }

    APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(GetPawn());
    if (!IsValid(PlayerCharacter)) { return; }

    // A walk over every dragon is fine for a key a tester presses by hand
    const FVector Here = PlayerCharacter->GetActorLocation();
    ADragon* Nearest = nullptr;
    double NearestDistanceSquared = TNumericLimits<double>::Max();
    for (TActorIterator<ADragon> It(GetWorld()); It; ++It)
    {
        ADragon* Dragon = *It;
        if (!IsValid(Dragon) || Dragon->IsDead()) { continue; }

        const double DistanceSquared = FVector::DistSquared(Here, Dragon->GetActorLocation());
        if (DistanceSquared < NearestDistanceSquared)
        {
            Nearest = Dragon;
            NearestDistanceSquared = DistanceSquared;
        }
    }

    if (Nearest == nullptr)
    {
        ClientMessage(TEXT("Dev mode: no living dragon in the level."));
        return;
    }

    Nearest->DevKill(PlayerCharacter);
    ClientMessage(FString::Printf(TEXT("Dev mode: killed %s (%.0f m away)."),
        *Nearest->GetName(), FMath::Sqrt(NearestDistanceSquared) / 100.0));
#endif
}
