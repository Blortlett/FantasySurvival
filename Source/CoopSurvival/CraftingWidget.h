// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "Types/SlateEnums.h"
#include "CraftingWidget.generated.h"

class APlayerCharacter;
class UButton;
class UEditableTextBox;
class UImage;
class UPanelWidget;
class UTextBlock;
class UUniformGridPanel;
class UInventoryComponent;
class UCraftingComponent;
class UCraftingCatalog;
class UCraftingRecipe;
class UCraftingCategoryWidget;
class UCraftingRecipeTileWidget;
class UCraftingIngredientRowWidget;
class UCraftingQueueEntryWidget;

/**
 * The crafting menu.
 *
 * Categories down the left, the selected category's recipes in the grid, the
 * selected recipe's detail and cost on the right, and the queue at the bottom.
 * A non-empty search replaces the category with every recipe whose output name
 * contains the text.
 *
 * Reads the player's UCraftingComponent and both inventories, and repaints on
 * the next tick after any of them changes.
 *
 * Reparent WBP_Crafting to this.
 */
UCLASS()
class COOPSURVIVAL_API UCraftingWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // Points the menu at a player's crafting component and inventories
    void SetCraftingSource(APlayerCharacter* _Player);

    // Repaints everything. Called when the menu opens.
    void Refresh();

    // Whether the search box has the keyboard, in which case key bindings
    // should leave the keys to it
    bool IsTypingInSearch() const;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    //
    // Layout. Names must match the WBP designer tree.
    //

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UPanelWidget> CategoryList;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UUniformGridPanel> RecipeGrid;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UEditableTextBox> SearchBox;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UPanelWidget> IngredientList;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UPanelWidget> QueueList;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UEditableTextBox> AmountBox;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> DecreaseButton;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> IncreaseButton;

    // Sets the amount to the most the player can afford
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> MaxButton;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> CraftButton;

    // Hidden while no recipe is selected
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> DetailPanel;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UImage> SelectedIcon;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> SelectedName;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> SelectedDescription;

    // Seconds per craft
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> CraftTimeText;

    // Items per craft
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> OutputAmountText;

    // "Workbench Level N Required". Collapsed for recipes that need none, and
    // drawn in WorkbenchMissingColor while no such workbench is in range.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> WorkbenchText;

    //
    // Class defaults
    //

    UPROPERTY(EditDefaultsOnly, Category = "Crafting")
    TSubclassOf<UCraftingCategoryWidget> CategoryWidgetClass;

    UPROPERTY(EditDefaultsOnly, Category = "Crafting")
    TSubclassOf<UCraftingRecipeTileWidget> RecipeTileClass;

    UPROPERTY(EditDefaultsOnly, Category = "Crafting")
    TSubclassOf<UCraftingIngredientRowWidget> IngredientRowClass;

    UPROPERTY(EditDefaultsOnly, Category = "Crafting")
    TSubclassOf<UCraftingQueueEntryWidget> QueueEntryClass;

    UPROPERTY(EditDefaultsOnly, Category = "Crafting", meta = (ClampMin = "1"))
    int32 RecipeColumns = 5;

    UPROPERTY(EditDefaultsOnly, Category = "Crafting")
    FText CommonCategoryName = NSLOCTEXT("Crafting", "CommonCategory", "Common");

    // WorkbenchText's colour while the requirement is not met. When it is met,
    // the text keeps the colour it was given in the designer.
    UPROPERTY(EditDefaultsOnly, Category = "Crafting")
    FSlateColor WorkbenchMissingColor = FSlateColor(FLinearColor(0.9f, 0.15f, 0.1f));

    // How often the open menu checks whether the player has walked into or out
    // of a workbench's range. Nothing else announces that, unlike inventory and
    // queue changes.
    UPROPERTY(EditDefaultsOnly, Category = "Crafting", meta = (ClampMin = "0.05", Units = "s"))
    float WorkbenchCheckInterval = 0.25f;

private:
    //
    // Building
    //

    // One category row for Common and one per catalog category
    void BuildCategories();

    // One tile per catalog recipe, created once and reused by every filter
    void BuildRecipeTiles();

    // Re-adds the tiles that pass the current category or search to the grid
    void RebuildRecipeGrid();

    void RebuildQueue();

    //
    // Repainting
    //

    void RefreshAffordability();
    void RefreshDetail();
    void RefreshCraftButton();

    void SetCraftAmount(int32 _Amount);

    void SelectCategory(const FGameplayTag& _Tag);
    void SelectRecipe(UCraftingRecipeTileWidget* _Tile);

    bool PassesFilter(const UCraftingRecipe* _Recipe) const;

    void UnbindFromSource();

    //
    // Handlers
    //

    UFUNCTION()
    void HandleCategoryClicked(UCraftingCategoryWidget* _Category);

    UFUNCTION()
    void HandleRecipeClicked(UCraftingRecipeTileWidget* _Tile);

    UFUNCTION()
    void HandleQueueEntryClicked(int32 _EntryId);

    UFUNCTION()
    void HandleSearchChanged(const FText& _Text);

    UFUNCTION()
    void HandleAmountCommitted(const FText& _Text, ETextCommit::Type _CommitMethod);

    UFUNCTION()
    void HandleDecreaseClicked();

    UFUNCTION()
    void HandleIncreaseClicked();

    UFUNCTION()
    void HandleMaxClicked();

    UFUNCTION()
    void HandleCraftClicked();

    UFUNCTION()
    void HandleInventoryChanged(int32 _SlotIndex);

    UFUNCTION()
    void HandleQueueChanged();

    //
    // State
    //

    TWeakObjectPtr<UCraftingComponent> Crafting;
    TWeakObjectPtr<UInventoryComponent> Backpack;
    TWeakObjectPtr<UInventoryComponent> Hotbar;

    // The catalog the categories and tiles were built from
    UPROPERTY()
    TObjectPtr<UCraftingCatalog> BuiltCatalog;

    UPROPERTY()
    TArray<TObjectPtr<UCraftingCategoryWidget>> CategoryWidgets;

    // Catalog order. Null where the catalog has a hole.
    UPROPERTY()
    TArray<TObjectPtr<UCraftingRecipeTileWidget>> RecipeTiles;

    UPROPERTY()
    TArray<TObjectPtr<UCraftingIngredientRowWidget>> IngredientRows;

    UPROPERTY()
    TArray<TObjectPtr<UCraftingQueueEntryWidget>> QueueEntries;

    UPROPERTY()
    TObjectPtr<UCraftingRecipeTileWidget> SelectedTile;

    // Empty is Common
    FGameplayTag SelectedCategory;

    FString SearchText;

    int32 CraftAmount = 1;

    bool bInventoryDirty = false;
    bool bQueueDirty = false;

    // The workbench level in range at the last check, so a repaint happens only
    // when it changes
    int32 LastWorkbenchLevel = 0;

    float WorkbenchCheckElapsed = 0.0f;

    // WorkbenchText's designer colour, restored when the requirement is met
    FSlateColor WorkbenchMetColor;
};
