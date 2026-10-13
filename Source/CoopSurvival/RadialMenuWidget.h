// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "RadialMenuRing.h"
#include "RadialMenuTypes.h"

#include "RadialMenuWidget.generated.h"

class UCanvasPanel;
class UImage;
class UTextBlock;
class UVerticalBox;
class URadialMenuEntryWidget;

/**
 * How the centre of the ring is drawn when the Blueprint supplies none of its
 * own centre widgets.
 */
USTRUCT(BlueprintType)
struct COOPSURVIVAL_API FRadialMenuCentreStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Centre", meta = (ClampMin = "0.0"))
	float IconSize = 72.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Centre", meta = (ClampMin = "1"))
	int32 LabelFontSize = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Centre", meta = (ClampMin = "1"))
	int32 CostFontSize = 11;

	// Lines longer than this wrap, so a long name stays inside the centre disc
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Centre", meta = (ClampMin = "1.0"))
	float WrapWidth = 170.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Centre")
	FLinearColor LabelColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Centre")
	FLinearColor CostColor = FLinearColor(0.85f, 0.85f, 0.85f, 1.f);

	// Cost text of an option that refuses selection
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Centre")
	FLinearColor UnaffordableCostColor = FLinearColor(0.9f, 0.25f, 0.2f, 1.f);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRadialOptionChosen, int32, OptionIndex, const FRadialMenuOption&, Option);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRadialHighlightChanged, int32, NewIndex, int32, OldIndex);

/**
 * A ring of options, chosen by pushing a virtual pointer out of the centre.
 *
 * The widget knows nothing about input. It is fed pointer movement through
 * AddPointerDelta or SetPointerOffset and asked to commit; what feeds it — a
 * mouse, a stick, a test — is the caller's problem. URadialMenuComponent is the
 * usual driver.
 *
 * The pointer starts in the centre and is clamped to the ring radius, so
 * pushing further out costs nothing and coming back always takes the same
 * travel. While it is inside the dead zone nothing is highlighted and a commit
 * chooses nothing, which is what makes tapping the key a cancel.
 *
 * Blueprint side: mark a canvas panel EntryCanvas and name an entry widget
 * class, and the ring lays itself out. The panels behind the options are drawn
 * into the same canvas, styled by RingStyle. An optional widget named
 * PointerWidget is moved to the pointer each frame if one is present.
 *
 * The centre shows the hovered option: an image named CentreIconImage and text
 * blocks named CentreLabelText, CentreCostText and CentreDescriptionText are
 * filled in if present. With none of them bound, an icon, label and cost stack
 * is built into the canvas instead, styled by CentreStyle.
 */
UCLASS(Abstract)
class COOPSURVIVAL_API URadialMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Replaces the ring and re-centres the pointer, so a menu rebuilt while it
	// is up comes back with nothing highlighted
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void SetOptions(const TArray<FRadialMenuOption>& _Options);

	// Puts the pointer back in the centre. Call whenever the menu opens.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void ResetPointer();

	// Moves the pointer by a mouse delta in pixels
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void AddPointerDelta(const FVector2D& _Delta);

	// Places the pointer outright. For a stick, which reads as a position
	// rather than a movement — pass the axes scaled by the layout radius.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void SetPointerOffset(const FVector2D& _Offset);

	// The option under the pointer, or INDEX_NONE inside the dead zone
	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	int32 GetHighlightedIndex() const { return HighlightedIndex; }

	// What a commit would choose: the highlighted option, unless it refuses
	// selection. INDEX_NONE for "nothing".
	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	int32 GetSelectedIndex() const;

	// Broadcasts the current selection and returns what was chosen. Nothing is
	// broadcast when there is no selection.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	int32 CommitSelection();

	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	const TArray<FRadialMenuOption>& GetOptions() const { return Options; }

	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	FVector2D GetPointerOffset() const { return PointerOffset; }

	const FRadialMenuLayout& GetLayout() const { return Layout; }

	// Re-lays the ring out, so changing the radius or the start angle while the
	// menu is up moves the options rather than waiting for the next open
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void SetLayout(const FRadialMenuLayout& _Layout);

	// Fired by CommitSelection. Never fired with INDEX_NONE.
	UPROPERTY(BlueprintAssignable, Category = "Radial Menu")
	FOnRadialOptionChosen OnOptionChosen;

	// Fired whenever the pointer crosses into another option, including into
	// and out of the dead zone — either index can be INDEX_NONE
	UPROPERTY(BlueprintAssignable, Category = "Radial Menu")
	FOnRadialHighlightChanged OnHighlightChanged;

protected:
	virtual void NativeConstruct() override;

	// Runs after the ring has been rebuilt, for anything the layout can't do —
	// a centre label, a count, the description of the hovered option
	UFUNCTION(BlueprintImplementableEvent, Category = "Radial Menu")
	void OnOptionsChanged();

	// Runs after the entry widgets have been told about the new highlight
	UFUNCTION(BlueprintImplementableEvent, Category = "Radial Menu", meta = (DisplayName = "On Highlight Changed"))
	void BP_OnHighlightChanged(int32 _NewIndex, int32 _OldIndex);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radial Menu")
	FRadialMenuLayout Layout;

	// One of these is built per option. Without it the ring stays empty and
	// only the Blueprint events fire.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radial Menu")
	TSubclassOf<URadialMenuEntryWidget> EntryWidgetClass;

	// Anchor this at the centre of the screen in the designer — options are
	// placed relative to its middle
	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu", meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> EntryCanvas;

	// Optional cursor. Moved to the pointer offset, and hidden while the
	// pointer is in the dead zone.
	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> PointerWidget;

	// Optional — the hovered option's Label, empty in the dead zone
	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CentreLabelText;

	// Optional — the hovered option's Description, empty in the dead zone
	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CentreDescriptionText;

	// Optional — the hovered option's Icon, collapsed in the dead zone and for
	// an option with no icon
	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu", meta = (BindWidgetOptional))
	TObjectPtr<UImage> CentreIconImage;

	// Optional — the hovered option's Cost, empty in the dead zone
	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CentreCostText;

	// How the built centre stack is drawn. Unused when the Blueprint binds any
	// centre widget of its own.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radial Menu")
	FRadialMenuCentreStyle CentreStyle;

	// The stack built into EntryCanvas when no centre widgets are bound
	UPROPERTY()
	TObjectPtr<UVerticalBox> CentrePanel;

	// How the panels behind the options are drawn
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Radial Menu")
	FRadialMenuRingStyle RingStyle;

	// Built into EntryCanvas behind the entries on the first rebuild
	UPROPERTY()
	TObjectPtr<URadialMenuRing> Ring;

	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu")
	TArray<FRadialMenuOption> Options;

	UPROPERTY()
	TArray<TObjectPtr<URadialMenuEntryWidget>> EntryWidgets;

	FVector2D PointerOffset = FVector2D::ZeroVector;

	int32 HighlightedIndex = INDEX_NONE;

	// Throws the entry widgets away and builds one per option
	void RebuildEntries();

	// Puts every entry widget where its bearing says it goes
	void PositionEntries();

	// Re-runs the hit test and tells the entries about it. Broadcasts only when
	// the answer has changed.
	void RefreshHighlight();

	// Moves the cursor widget, if there is one
	void UpdatePointerWidget();

	// Builds the ring into the canvas if it is not there yet, and hands it the
	// current options and highlight
	void RefreshRing();

	// Builds the icon, label and cost stack into the canvas when the Blueprint
	// binds no centre widgets and the stack is not there yet
	void BuildCentrePanel();

	// Fills the centre widgets from the highlighted option
	void RefreshCentreText();

	// Centres a canvas slot's anchors on the panel and its alignment on itself,
	// so its position reads as an offset from the middle
	static void CentreSlot(UWidget* _Widget);
};
