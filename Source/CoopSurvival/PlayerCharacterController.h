// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"

#include "InputActionValue.h"
#include "GameFramework/OnlineReplStructs.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Blueprint/UserWidget.h"

#include "RadialMenuTypes.h"

#include "PlayerCharacterController.generated.h"

class UInventoryWidget;
class UCraftingWidget;
class UHotbarWidget;
class UColdIndicatorWidget;
class URuneAmmoWidget;
class UWorldDropZoneWidget;
class UQuickMoveComponent;
class UBuildPrivilegeWidget;
class UCraftingLevelWidget;
class UBuildingHealthWidget;
class UCrosshairWidget;
class UPickupNotificationListWidget;
class UQuestPanelWidget;
class UChatWidget;
class UItemDefinition;
class AInteractableContainer;
class ACampfire;
class ARuneAltar;
class AWardStone;
class URadialMenuComponent;
class UHammerItemData;

/**
 * Which full-screen panel currently owns the mouse.
 *
 * One value rather than a flag per panel because they are mutually exclusive by
 * construction: opening a chest puts the player's own inventory up alongside it,
 * but that is one state, not two. The back-out order the Escape and inventory
 * keys follow is the order of this enum read downwards.
 *
 * The death screen is not here. It is raised by the pawn dying rather than by a
 * key press, and it can legitimately sit on top of any of these.
 */
UENUM()
enum class EUIPanel : uint8
{
	None,
	Inventory,
	Crafting,
	Container,
	PauseMenu
};

/**
 *
 */
UCLASS()
class COOPSURVIVAL_API APlayerCharacterController : public APlayerController
{
	GENERATED_BODY()
	
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type _EndPlayReason) override;
	virtual void SetupInputComponent() override;

	// Runs on the owning client (and the listen server host) once a pawn has
	// been possessed. This is where we re-point the inventory widget after a
	// respawn, since the new pawn has a different inventory component.
	virtual void AcknowledgePossession(APawn* _Pawn) override;

	//
	// Input actions and mapping
	//

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ClickAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> AimAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SprintAction;

	// Toggles auto-run. Left unset, nothing is bound.
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> AutoRunAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> CrouchAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> EscapeAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ToggleInventoryAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ToggleCraftingAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	// One action per hotbar key, in order — element 0 is slot 1. Six entries,
	// bound to the 1-6 keys in the mapping context.
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TArray<TObjectPtr<UInputAction>> HotbarSlotActions;


	//
	// Building actions
	//

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> CycleBuildPieceAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> RotateBuildingAction;

	// The held key for the spell ring with a wand or staff out, and a second
	// key for the building rings otherwise. Those also ride on AimAction — see
	// AimStarted. Left unset, nothing is bound.
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> RadialMenuAction;

	// Enter. Focuses global chat. Once focused the viewport ignores game input,
	// so the Enter that sends and the Escape that closes are caught by the chat
	// widget itself.
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ChatAction;

	// Held to talk when the player picks push to talk on the Sound tab. Open
	// mic ignores it.
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> PushToTalkAction;

	// MappingContext with the player's rebound keys in it. This is the one
	// added to the input subsystem; the asset itself is never changed. See
	// FKeyBindings.
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> RuntimeMappingContext;

	void RebuildMappingContext();

	// Re-reads every option this controller and its widgets use
	void HandleSettingsApplied();

	//
	// Dev mode (Docs/DevModePlan.md)
	//
	// The client side is a convenience only: the flag and the Numpad 1 binding
	// decide whether a request is sent. Whether anything is granted is decided
	// by the server in Server_DevGiveLoadout. In Shipping the bodies compile to
	// nothing.
	//

	bool bDevMode = false;

	// Built in code on first use rather than authored, so the key is not part
	// of the main mapping context and never shows in the rebinding menu. The
	// context is only on the input stack while dev mode is on.
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DevLoadoutAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DevDragonAggroAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DevInvincibleAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DevKillDragonAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> DevMappingContext;

	void SetDevMode(bool _bEnabled);
	void DevLoadoutPressed();
	void DevDragonAggroPressed();
	void DevInvinciblePressed();
	void DevKillDragonPressed();

	// Replaces this player's hotbar and backpack with the pawn's debug loadout,
	// if the game mode allows cheats for this player
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_DevGiveLoadout();

	// Makes the nearest living dragon drop whatever it is doing and attack this
	// player, armed or not and at any distance, if the game mode allows cheats
	// for this player
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_DevDragonAggro();

	// Toggles this player's invincibility, if the game mode allows cheats for
	// this player. The state lives on the pawn's health component, so it lasts
	// through a respawn but not a new pawn.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_DevToggleInvincible();

	// Kills the nearest living dragon outright, credited to this player, if the
	// game mode allows cheats for this player
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_DevKillDragon();

public:
	// Console: "DevMode on", "DevMode off", or "DevMode" to toggle
	UFUNCTION(Exec)
	void DevMode(const FString& _State);

protected:
	FDelegateHandle SettingsAppliedHandle;

	// Open mic talks from the start, push to talk only while the key is held
	void ApplyVoiceMode();
	void PushToTalkStarted(const FInputActionValue& _Value);
	void PushToTalkCompleted(const FInputActionValue& _Value);

	//
	// Input event functions
	//

	// Player movement input
	void Move(const FInputActionValue& _Value);

	// Player look input for first person
	void Look(const FInputActionValue& _Value);

	// For interaction and combat
	void Click(const FInputActionValue& _Value);

	// The rest of the left button. Held runs every frame the button is down,
	// which is what a wand firing on automatic and a staff winding up are
	// driven off; released is the end of both.
	void ClickHeld(const FInputActionValue& _Value);
	void ClickReleased(const FInputActionValue& _Value);

	// The left button press currently down went to a radial menu as its
	// confirm, so its hold and release are kept from the equipped item
	bool bClickOwnedByRadialMenu = false;

	// Aim down sights. Held, not toggled, so it needs both ends of the press.
	void AimStarted(const FInputActionValue& _Value);
	void AimCompleted(const FInputActionValue& _Value);

	// Which of the three things right click can mean took the press currently
	// down. The release has to go back to whichever one did.
	bool bAimOpenedRadialMenu = false;
	bool bAimUsedSecondary = false;

	// With toggle aim on, the sights went up on a press and stay up until the
	// next one
	bool bSightsToggledOn = false;

	// Sprint started
	void SprintStarted(const FInputActionValue& _Value);

	// Sprint ended
	void SprintEnded(const FInputActionValue& _Value);

	// Z. Toggles auto-run, which drives the pawn as if forward and sprint were
	// both held. Forward or back input cancels it, as does a new pawn.
	void ToggleAutoRun(const FInputActionValue& _Value);
	void StartAutoRun();
	void StopAutoRun();

	// Feeds the forward input and sprint intent each frame while auto-running.
	// Both go through the same path a held key does, so the moves the client
	// sends carry them and nothing extra crosses the network.
	void UpdateAutoRun();

	bool bAutoRunning = false;

	// Whether toggle sprint was already on when auto-run began, so stopping
	// auto-run can leave it on
	bool bSprintWantedBeforeAutoRun = false;

	// Crouch started
	void CrouchStarted(const FInputActionValue& _Value);

	// Crouch ended
	void CrouchEnded(const FInputActionValue& _Value);

	// Jump
	void Jump(const FInputActionValue& _Value);

	// For pause menu
	void Escape(const FInputActionValue& _Value);

	// Shows/hides the inventory
	void ToggleInventory(const FInputActionValue& _Value);

	// Shows/hides the crafting menu
	void ToggleCrafting(const FInputActionValue& _Value);

	void OpenInventory();
	void OpenCrafting();

	// Whether a text box in an open panel has the keyboard, so key bindings
	// should leave the keys to it
	bool IsTypingInPanel() const;

	// Reaches for whatever the player is looking at, or closes the container
	// panel if one is already open
	void Interact(const FInputActionValue& _Value);

	// Focuses chat, unless a panel already owns the mouse
	void OpenChat(const FInputActionValue& _Value);

	// A hotbar number key was pressed. The slot comes from the binding rather
	// than the input value, so all six keys share this one handler.
	void HotbarSlot(const FInputActionValue& _Value, int32 _SlotIndex);



	//
	// Building action input events
	//

	// For pause menu
	void CycleBuildPiece(const FInputActionValue& _Value);

	// For pause menu
	void RotateBuilding(const FInputActionValue& _Value);

	// Raises the spell ring with a casting weapon in hand, and the ring
	// GatherRadialMenuOptions fills with anything else
	void RadialMenuStarted(const FInputActionValue& _Value);

	// Puts the ring away without choosing. Choosing is a left click while the
	// key is held.
	void RadialMenuCompleted(const FInputActionValue& _Value);

	// Bound to the component's delegate, so that the Blueprint event fires
	// without every controller Blueprint having to bind for itself
	UFUNCTION()
	void HandleRadialOptionChosen(int32 _OptionIndex, const FRadialMenuOption& _Option);

	// Gathers the options and raises the ring. False when there was nothing to
	// list, or a panel already owns the mouse — in which case the press that
	// asked for it is still free to mean something else.
	bool OpenRadialMenu();

	// Raises the ring of spells the weapon in hand can set its left button to.
	// False with no casting weapon held, a panel open, or a cast standing —
	// a spell cannot be swapped out from under a wind-up or a shield.
	//
	// Only the radial key opens this one. Right click on a wand is its utility
	// spell, so it never reaches here.
	bool OpenSpellMenu();


	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UUserWidget> PauseMenuWidgetClass;

	UPROPERTY()
	TObjectPtr<UUserWidget> PauseMenuWidget;

	// Assign WBP_DeathScreen. Built hidden at start like the pause menu and
	// shown when the player dies, so there is no widget to create at the moment
	// something has just killed them.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UUserWidget> DeathScreenWidgetClass;

	UPROPERTY()
	TObjectPtr<UUserWidget> DeathScreenWidget;

	// Assign WBP_GameWinScreen. Shown by ShowWinScreen, which WBP_QuestPanel
	// calls from its OnQuestLineComplete event.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UUserWidget> WinScreenWidgetClass;

	UPROPERTY()
	TObjectPtr<UUserWidget> WinScreenWidget;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UInventoryWidget> InventoryWidgetClass;

	UPROPERTY()
	UInventoryWidget* PlayerInventoryWidget;

	// Assign WBP_Crafting here
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UCraftingWidget> CraftingWidgetClass;

	UPROPERTY()
	TObjectPtr<UCraftingWidget> PlayerCraftingWidget;

	// Assign WBP_Hotbar here. Unlike the inventory this one is on screen the
	// whole time, so it never gets shown or hidden.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UHotbarWidget> HotbarWidgetClass;

	UPROPERTY()
	UHotbarWidget* PlayerHotbarWidget;

	// Assign WBP_PickupNotificationList. Like the hotbar it is on screen the
	// whole time — it just has nothing in it until something is picked up.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UPickupNotificationListWidget> PickupNotificationWidgetClass;

	UPROPERTY()
	TObjectPtr<UPickupNotificationListWidget> PickupNotificationWidget;

	// Assign WBP_ColdIndicator. Up for the whole session like the hotbar, and
	// collapsed by the widget itself whenever the player is warm enough not to
	// need telling.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UColdIndicatorWidget> ColdIndicatorWidgetClass;

	UPROPERTY()
	TObjectPtr<UColdIndicatorWidget> ColdIndicatorWidget;

	// Assign WBP_RuneAmmo. Up for the whole session, and collapsed by the
	// widget itself while nothing in hand casts.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<URuneAmmoWidget> RuneAmmoWidgetClass;

	UPROPERTY()
	TObjectPtr<URuneAmmoWidget> RuneAmmoWidget;

	// Assign WBP_BuildPrivilege. Up for the whole session, and collapsed by the
	// widget itself while no ward stone covers the player.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBuildPrivilegeWidget> BuildPrivilegeWidgetClass;

	UPROPERTY()
	TObjectPtr<UBuildPrivilegeWidget> BuildPrivilegeWidget;

	// Assign WBP_CraftingLevel. Up for the whole session, and collapsed by the
	// widget itself while no workbench is in range.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UCraftingLevelWidget> CraftingLevelWidgetClass;

	UPROPERTY()
	TObjectPtr<UCraftingLevelWidget> CraftingLevelWidget;

	// Assign WBP_BuildingHealth. Up for the whole session, and collapsed by the
	// widget itself while the player is not looking at a building piece.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UBuildingHealthWidget> BuildingHealthWidgetClass;

	UPROPERTY()
	TObjectPtr<UBuildingHealthWidget> BuildingHealthWidget;

	// Assign WBP_QuestPanel. Up for the whole session like the hotbar — it finds
	// the quest component on the game state itself, so nothing here has to feed
	// it and there is no RPC behind it.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UQuestPanelWidget> QuestPanelWidgetClass;

	UPROPERTY()
	TObjectPtr<UQuestPanelWidget> QuestPanelWidget;

	// Assign WBP_Chat. Up for the whole session: the feed is always on screen,
	// and the input bar inside it shows only while chat is focused.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UChatWidget> ChatWidgetClass;

	UPROPERTY()
	TObjectPtr<UChatWidget> ChatWidget;

	// Server only. When this player's recent chat messages were accepted, in
	// real time, oldest first and never more than RateLimitCount of them.
	TArray<double> RecentChatTimes;

	// Assign WBP_InteractableUI (parented to UCrosshairWidget). The crosshair
	// and the "'E' To Interact" prompt, built once at start and collapsed until
	// there is a wand in hand or something in reach.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UCrosshairWidget> InteractablePromptWidgetClass;

	UPROPERTY()
	TObjectPtr<UCrosshairWidget> InteractablePromptWidget;

	// Shows the crosshair while a wand is equipped or an interactable is in
	// view, and the prompt only for the latter. Driven from Tick — the player
	// can look away from a chest without pressing anything, so there is no
	// event to hang this on.
	void UpdateInteractablePrompt();

	// Assign WBP_ContainerInventory. The same widget class as the player's own
	// panel — it just gets pointed at a chest instead, and laid out somewhere
	// that doesn't overlap. Used for any container that names no panel of its
	// own; a campfire does, and gets that one instead.
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UInventoryWidget> ContainerWidgetClass;

	// One widget per panel class, built the first time a container asks for it
	// and kept for the rest of the session. Two chests share one widget; a
	// chest and a campfire don't.
	UPROPERTY()
	TMap<TSubclassOf<UInventoryWidget>, TObjectPtr<UInventoryWidget>> ContainerWidgets;

	// The panel currently up, or null
	UPROPERTY()
	TObjectPtr<UInventoryWidget> ActiveContainerWidget;

	// Builds the panel for this class, or hands back the one already built.
	// Null if the class is unset or the widget can't be created.
	UInventoryWidget* GetOrCreateContainerWidget(TSubclassOf<UInventoryWidget> _WidgetClass);

	// The container whose panel is up, or null. Weak — a container can be
	// destroyed while its panel is still on screen.
	TWeakObjectPtr<AInteractableContainer> OpenContainer;

	// Catches items dragged out of the inventory onto the world. Built here
	// rather than from a WBP class — it has nothing in it to lay out.
	UPROPERTY()
	TObjectPtr<UWorldDropZoneWidget> WorldDropZoneWidget;

	// Called as a panel with slots in it comes up or goes away. Makes the drop
	// zone hit-testable while one is up, and cancels every quick-move
	// countdown when it goes.
	void SetSlotPanelsActive(bool _bActive);

	// Points the inventory and hotbar widgets at the possessed pawn's
	// components. Safe to call more than once — each widget is bound the first
	// time both it and its component exist, and skipped after that.
	void BindWidgetSources();

	EUIPanel OpenPanel = EUIPanel::None;

public:
	// Whether a panel is holding the mouse, which is what every input handler
	// that must not fire through a menu actually wants to know
	bool IsAnyPanelOpen() const { return OpenPanel != EUIPanel::None; }

protected:

	// Cursor and input mode, which every panel that takes the mouse needs to
	// set the same way
	void SetUIInputEnabled(bool _Enabled);

	// Tells the server we're done with the container, so it stops counting us
	// as someone allowed to reach into it
	UFUNCTION(Server, Reliable)
	void Server_CloseContainer(AInteractableContainer* _Container);

	// True once the widget has been given its component
	bool IsInventorySourceBound = false;
	bool IsHotbarSourceBound = false;
	bool IsCraftingSourceBound = false;

	//
	// Look properties
	//

	// Applies to both axes. The engine's own input scales are left at 1, so this
	// is the whole of the look speed.
	//
	// Multiplied straight into the mouse delta with no frame time — see Look().
	// The default is the old frame-scaled value of 20 evaluated at 60fps, so the
	// feel there is unchanged and no longer moves with the framerate.
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	float MouseSensitivity = 0.33f;

	// The pitch clamp lives on ACoopPlayerCameraManager

public:
	APlayerCharacterController();

	// Called every frame
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable)
	void ClosePauseMenu();

	UFUNCTION(BlueprintCallable)
	void CloseInventory();

	UFUNCTION(BlueprintCallable)
	void CloseCrafting();

	// Called by the server once an interact has landed on a container and the
	// player has been granted access to it. Puts up the container's panel and
	// the player's own alongside it.
	UFUNCTION(Client, Reliable)
	void Client_OpenContainer(AInteractableContainer* _Container);

	UFUNCTION(BlueprintCallable)
	void CloseContainer();

	// Called by the server when this player loses access to a container they
	// have open — taken off a ward stone's list while looking at its panel.
	// Closes the panel only if it is still that container's.
	UFUNCTION(Client, Reliable)
	void Client_CloseContainer(AInteractableContainer* _Container);

	// Puts a pickup on the stack in the corner. Sent by
	// APlayerCharacter::StowItem, which is the only thing that decides an item
	// arriving is worth announcing — nothing here can tell a harvest from a drag
	// out of a chest, so nothing here tries.
	//
	// Quantity is what actually fitted, and NewTotal is the player's whole
	// holding of that item counted on the server at the moment of the grant.
	UFUNCTION(Client, Reliable)
	void Client_ShowPickupNotification(UItemDefinition* _ItemDef, int32 _Quantity, int32 _NewTotal);

	// Asks the server to light or douse a campfire. Routed through here rather
	// than the fire itself: the client doesn't own the campfire, so an RPC sent
	// on it would never reach the server.
	UFUNCTION(Server, Reliable)
	void Server_SetCampfireLit(ACampfire* _Campfire, bool _bNewLit);

	// Asks the server to start or stop a rune altar. Routed through here for the
	// same reason as the campfire: the client doesn't own the altar, so an RPC
	// sent on it would never reach the server.
	UFUNCTION(Server, Reliable)
	void Server_SetRuneAltarInfusing(ARuneAltar* _Altar, bool _bNewInfusing);

	// Asks the server to set which rune an altar makes. Routed through here for
	// the same reason.
	UFUNCTION(Server, Reliable)
	void Server_SetRuneAltarRecipe(ARuneAltar* _Altar, int32 _RecipeIndex);

	// Asks the server to empty a ward stone's list. Routed through here for the
	// same reason as the campfire, and refused unless the sender is on the list
	// and has the stone open.
	UFUNCTION(Server, Reliable)
	void Server_ClearWardAuthorization(AWardStone* _Stone);

	// Asks the server to take the sender, and only the sender, off a ward
	// stone's list
	UFUNCTION(Server, Reliable)
	void Server_DeauthorizeWard(AWardStone* _Stone);

	// Sent to the dying player only. Everyone else keeps playing — one player
	// going down is not the end of anybody else's session.
	UFUNCTION(Client, Reliable)
	void Client_ShowDeathScreen();

	UFUNCTION(Client, Reliable)
	void Client_HideDeathScreen();

	//
	// Global chat. See Docs/GlobalChatPlan.md.
	//

	// Sends a line typed into the chat widget. Text only — the server works out
	// who it is from.
	void SendChatMessage(const FString& _Message);

	// Unfocuses chat and hands input back to the game, or to whatever panel or
	// screen still wants the cursor
	void CloseChat();

	// Rate-limits, cleans and truncates the message, stamps it with the
	// sender's Steam id and passes it to every player, the sender included.
	// Nothing is kept. Fails validation only for a message far longer than the
	// text box allows, which only a modified client can send.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SendChatMessage(const FString& _Message);

	// A chat line for the feed, from any player including this one
	UFUNCTION(Client, Reliable)
	void Client_ReceiveChatMessage(const FUniqueNetIdRepl& _Sender, const FString& _Message);

	// The server dropped this player's message for sending too fast.
	// Unreliable, since it is only a notice and a spammer shouldn't be able to
	// fill their own reliable buffer with it.
	UFUNCTION(Client, Unreliable)
	void Client_ChatRateLimited();

	// The RESPAWN button. Asks the pawn, which asks the server.
	UFUNCTION(BlueprintCallable, Category = "UI")
	void RequestRespawn();

	// The QUIT and EXIT buttons. Tears the session down if there is one and
	// travels back to the menu either way.
	UFUNCTION(BlueprintCallable, Category = "UI")
	void ReturnToMainMenu();

	// Called from WBP_QuestPanel's OnQuestLineComplete. The quest component
	// already broadcasts that on every machine, so each player raises their own
	// win screen and nothing has to be sent for it.
	UFUNCTION(BlueprintCallable, Category = "UI")
	void ShowWinScreen();

	// The win screen's Keep Playing button. Puts the screen away and hands input
	// back to the game; the session carries on with the quest line finished.
	UFUNCTION(BlueprintCallable, Category = "UI")
	void HideWinScreen();

	//
	// Radial menu
	//

	// Fills the ring when the radial key goes down. Lists the held building
	// plan's pieces, or with the hammer out the tiers above the piece under the
	// crosshair, and nothing at all for a player holding anything else — an
	// empty array is what keeps the ring down. Override in the controller
	// Blueprint to list something else.
	UFUNCTION(BlueprintNativeEvent, Category = "Radial Menu")
	void GatherRadialMenuOptions(TArray<FRadialMenuOption>& _OutOptions);

	// The radial key was released over a live option. Nothing fires for a
	// release inside the dead zone.
	UFUNCTION(BlueprintImplementableEvent, Category = "Radial Menu")
	void OnRadialOptionChosen(int32 _OptionIndex, const FRadialMenuOption& _Option);

	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	URadialMenuComponent* GetRadialMenu() const { return RadialMenu; }

protected:
	// Owns the ring widget and the virtual pointer
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Radial Menu")
	TObjectPtr<URadialMenuComponent> RadialMenu;

	// One option per tier above the target's current one. Each option's Id is
	// the tier index and its Payload the piece itself.
	void GatherHammerUpgradeOptions(UHammerItemData* _Hammer, TArray<FRadialMenuOption>& _OutOptions);

	// Right-click countdowns, shared by every panel's slots
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UQuickMoveComponent> QuickMove;

public:
	UQuickMoveComponent* GetQuickMove() const { return QuickMove; }

	// The container whose panel is up, or null
	AInteractableContainer* GetOpenContainer() const { return OpenContainer.Get(); }
};
