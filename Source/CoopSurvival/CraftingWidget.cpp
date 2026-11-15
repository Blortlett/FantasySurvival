// Fill out your copyright notice in the Description page of Project Settings.

#include "CraftingWidget.h"
#include "CraftingCatalog.h"
#include "CraftingCategoryWidget.h"
#include "CraftingComponent.h"
#include "CraftingIngredientRowWidget.h"
#include "CraftingQueueEntryWidget.h"
#include "CraftingRecipe.h"
#include "CraftingRecipeTileWidget.h"
#include "HotbarComponent.h"
#include "InventoryComponent.h"
#include "ItemDefinition.h"
#include "PlayerCharacter.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"

void UCraftingWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    if (SearchBox)
    {
        SearchBox->OnTextChanged.AddUniqueDynamic(this, &UCraftingWidget::HandleSearchChanged);
    }

    if (AmountBox)
    {
        AmountBox->OnTextCommitted.AddUniqueDynamic(this, &UCraftingWidget::HandleAmountCommitted);
    }

    if (DecreaseButton) { DecreaseButton->OnClicked.AddUniqueDynamic(this, &UCraftingWidget::HandleDecreaseClicked); }
    if (IncreaseButton) { IncreaseButton->OnClicked.AddUniqueDynamic(this, &UCraftingWidget::HandleIncreaseClicked); }
    if (MaxButton) { MaxButton->OnClicked.AddUniqueDynamic(this, &UCraftingWidget::HandleMaxClicked); }
    if (CraftButton) { CraftButton->OnClicked.AddUniqueDynamic(this, &UCraftingWidget::HandleCraftClicked); }

    if (WorkbenchText)
    {
        WorkbenchMetColor = WorkbenchText->GetColorAndOpacity();
    }

    SetCraftAmount(1);
    RefreshDetail();
}

void UCraftingWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    if (bQueueDirty)
    {
        bQueueDirty = false;
        RebuildQueue();
        RefreshCraftButton();
    }

    // Walking into or out of a workbench's range raises no event, so the open
    // menu checks for it and repaints the same way an inventory change does
    WorkbenchCheckElapsed += InDeltaTime;

    if (WorkbenchCheckElapsed >= WorkbenchCheckInterval)
    {
        WorkbenchCheckElapsed = 0.0f;

        const UCraftingComponent* CraftingComponent = Crafting.Get();
        const int32 WorkbenchLevel = CraftingComponent ? CraftingComponent->GetAvailableWorkbenchLevel() : 0;

        if (WorkbenchLevel != LastWorkbenchLevel)
        {
            LastWorkbenchLevel = WorkbenchLevel;
            bInventoryDirty = true;
        }
    }

    if (bInventoryDirty)
    {
        bInventoryDirty = false;
        RefreshAffordability();
        RefreshDetail();
    }
}

//
// Source
//

void UCraftingWidget::SetCraftingSource(APlayerCharacter* _Player)
{
    UnbindFromSource();

    if (!IsValid(_Player)) { return; }

    Crafting = _Player->GetCraftingComponent();
    Backpack = _Player->GetInventoryComponent();
    Hotbar = _Player->GetHotbarComponent();

    if (UCraftingComponent* CraftingComponent = Crafting.Get())
    {
        CraftingComponent->OnQueueChanged.AddUniqueDynamic(this, &UCraftingWidget::HandleQueueChanged);
    }

    if (UInventoryComponent* BackpackComponent = Backpack.Get())
    {
        BackpackComponent->OnSlotChanged.AddUniqueDynamic(this, &UCraftingWidget::HandleInventoryChanged);
    }

    if (UInventoryComponent* HotbarComponent = Hotbar.Get())
    {
        HotbarComponent->OnSlotChanged.AddUniqueDynamic(this, &UCraftingWidget::HandleInventoryChanged);
    }

    UCraftingCatalog* Catalog = Crafting.IsValid() ? Crafting->GetCatalog() : nullptr;

    if (Catalog != BuiltCatalog)
    {
        BuiltCatalog = Catalog;
        SelectedTile = nullptr;
        BuildCategories();
        BuildRecipeTiles();
        SelectCategory(FGameplayTag());
    }

    Refresh();
}

void UCraftingWidget::UnbindFromSource()
{
    if (UCraftingComponent* CraftingComponent = Crafting.Get())
    {
        CraftingComponent->OnQueueChanged.RemoveDynamic(this, &UCraftingWidget::HandleQueueChanged);
    }

    if (UInventoryComponent* BackpackComponent = Backpack.Get())
    {
        BackpackComponent->OnSlotChanged.RemoveDynamic(this, &UCraftingWidget::HandleInventoryChanged);
    }

    if (UInventoryComponent* HotbarComponent = Hotbar.Get())
    {
        HotbarComponent->OnSlotChanged.RemoveDynamic(this, &UCraftingWidget::HandleInventoryChanged);
    }

    Crafting.Reset();
    Backpack.Reset();
    Hotbar.Reset();
}

void UCraftingWidget::Refresh()
{
    bQueueDirty = false;
    bInventoryDirty = false;

    RebuildQueue();
    RefreshAffordability();
    RefreshDetail();
}

bool UCraftingWidget::IsTypingInSearch() const
{
    return SearchBox && SearchBox->HasKeyboardFocus();
}

//
// Building
//

void UCraftingWidget::BuildCategories()
{
    for (UCraftingCategoryWidget* Category : CategoryWidgets)
    {
        if (Category) { Category->RemoveFromParent(); }
    }

    CategoryWidgets.Reset();

    if (!CategoryList || !CategoryWidgetClass || !BuiltCatalog) { return; }

    int32 CommonCount = 0;
    TMap<FGameplayTag, int32> CountByTag;

    for (const UCraftingRecipe* Recipe : BuiltCatalog->Recipes)
    {
        if (!Recipe || !Recipe->IsValidRecipe()) { continue; }

        if (Recipe->bCommon) { ++CommonCount; }

        CountByTag.FindOrAdd(Recipe->Category)++;
    }

    auto AddCategory = [this](const FGameplayTag& _Tag, const FText& _Name, int32 _Count)
    {
        UCraftingCategoryWidget* Category = CreateWidget<UCraftingCategoryWidget>(this, CategoryWidgetClass);
        if (!Category) { return; }

        Category->SetCategory(_Tag, _Name, _Count);
        Category->OnClicked.AddUniqueDynamic(this, &UCraftingWidget::HandleCategoryClicked);

        CategoryList->AddChild(Category);
        CategoryWidgets.Add(Category);
    };

    AddCategory(FGameplayTag(), CommonCategoryName, CommonCount);

    for (const FCraftingCategory& Category : BuiltCatalog->Categories)
    {
        if (!Category.Tag.IsValid()) { continue; }

        // An unset DisplayName falls back to the tag's last segment, so Craft.Category.Tools reads "Tools"
        FText Name = Category.DisplayName;
        if (Name.IsEmptyOrWhitespace())
        {
            FString Leaf = Category.Tag.ToString();
            int32 DotIndex = INDEX_NONE;
            if (Leaf.FindLastChar(TEXT('.'), DotIndex))
            {
                Leaf.RightChopInline(DotIndex + 1);
            }

            Name = FText::FromString(FName::NameToDisplayString(Leaf, false));
        }

        AddCategory(Category.Tag, Name, CountByTag.FindRef(Category.Tag));
    }
}

void UCraftingWidget::BuildRecipeTiles()
{
    for (UCraftingRecipeTileWidget* Tile : RecipeTiles)
    {
        if (Tile) { Tile->RemoveFromParent(); }
    }

    RecipeTiles.Reset();

    if (!RecipeTileClass || !BuiltCatalog) { return; }

    RecipeTiles.SetNum(BuiltCatalog->Num());

    for (int32 Index = 0; Index < BuiltCatalog->Num(); ++Index)
    {
        UCraftingRecipe* Recipe = BuiltCatalog->Get(Index);
        if (!Recipe || !Recipe->IsValidRecipe()) { continue; }

        UCraftingRecipeTileWidget* Tile = CreateWidget<UCraftingRecipeTileWidget>(this, RecipeTileClass);
        if (!Tile) { continue; }

        Tile->SetRecipe(Recipe, Index);
        Tile->OnClicked.AddUniqueDynamic(this, &UCraftingWidget::HandleRecipeClicked);

        RecipeTiles[Index] = Tile;
    }
}

bool UCraftingWidget::PassesFilter(const UCraftingRecipe* _Recipe) const
{
    if (!_Recipe || !_Recipe->Output) { return false; }

    if (!SearchText.IsEmpty())
    {
        return _Recipe->Output->DisplayName.ToString().Contains(SearchText, ESearchCase::IgnoreCase);
    }

    if (!SelectedCategory.IsValid())
    {
        return _Recipe->bCommon;
    }

    return _Recipe->Category == SelectedCategory;
}

void UCraftingWidget::RebuildRecipeGrid()
{
    if (!RecipeGrid) { return; }

    RecipeGrid->ClearChildren();

    const int32 Columns = FMath::Max(1, RecipeColumns);
    int32 Placed = 0;

    for (UCraftingRecipeTileWidget* Tile : RecipeTiles)
    {
        if (!Tile || !PassesFilter(Tile->GetRecipe())) { continue; }

        RecipeGrid->AddChildToUniformGrid(Tile, Placed / Columns, Placed % Columns);
        ++Placed;
    }
}

void UCraftingWidget::RebuildQueue()
{
    if (!QueueList) { return; }

    QueueList->ClearChildren();

    UCraftingComponent* CraftingComponent = Crafting.Get();
    if (!CraftingComponent || !QueueEntryClass) { return; }

    const TArray<FCraftingQueueEntry>& Queue = CraftingComponent->GetQueue();

    // Pooled, one widget per entry position
    while (QueueEntries.Num() < Queue.Num())
    {
        UCraftingQueueEntryWidget* Entry = CreateWidget<UCraftingQueueEntryWidget>(this, QueueEntryClass);
        if (!Entry) { return; }

        Entry->OnClicked.AddUniqueDynamic(this, &UCraftingWidget::HandleQueueEntryClicked);
        QueueEntries.Add(Entry);
    }

    for (int32 Index = 0; Index < Queue.Num(); ++Index)
    {
        QueueEntries[Index]->SetEntry(Queue[Index], CraftingComponent);
        QueueList->AddChild(QueueEntries[Index]);
    }
}

//
// Repainting
//

void UCraftingWidget::RefreshAffordability()
{
    const UCraftingComponent* CraftingComponent = Crafting.Get();

    for (UCraftingRecipeTileWidget* Tile : RecipeTiles)
    {
        if (!Tile) { continue; }

        // Dimmed for either reason: short of ingredients, or no workbench of
        // the recipe's level in range
        Tile->SetAffordable(CraftingComponent
            && CraftingComponent->MeetsWorkbenchRequirement(Tile->GetRecipe())
            && CraftingComponent->GetMaxAffordable(Tile->GetRecipe()) > 0);
    }
}

void UCraftingWidget::RefreshDetail()
{
    const UCraftingRecipe* Recipe = SelectedTile ? SelectedTile->GetRecipe() : nullptr;
    const UItemDefinition* Output = Recipe ? Recipe->Output.Get() : nullptr;

    if (DetailPanel)
    {
        DetailPanel->SetVisibility(Output ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    }

    if (IngredientList)
    {
        IngredientList->ClearChildren();
    }

    if (!Output)
    {
        RefreshCraftButton();
        return;
    }

    if (SelectedIcon)
    {
        SelectedIcon->SetBrushFromSoftTexture(Output->Icon);
    }

    if (SelectedName)
    {
        SelectedName->SetText(Output->DisplayName);
    }

    if (SelectedDescription)
    {
        SelectedDescription->SetText(Output->Description);
    }

    if (CraftTimeText)
    {
        FNumberFormattingOptions Format;
        Format.MinimumFractionalDigits = 1;
        Format.MaximumFractionalDigits = 1;
        CraftTimeText->SetText(FText::AsNumber(Recipe->CraftTime, &Format));
    }

    if (OutputAmountText)
    {
        OutputAmountText->SetText(FText::AsNumber(Recipe->OutputQuantity));
    }

    if (WorkbenchText)
    {
        if (Recipe->WorkbenchLevel > 0)
        {
            WorkbenchText->SetText(FText::Format(
                NSLOCTEXT("Crafting", "WorkbenchRequired", "Workbench Level {0} Required"), Recipe->WorkbenchLevel));
            WorkbenchText->SetVisibility(ESlateVisibility::HitTestInvisible);

            const UCraftingComponent* CraftingComponent = Crafting.Get();
            const bool bMet = CraftingComponent && CraftingComponent->MeetsWorkbenchRequirement(Recipe);
            WorkbenchText->SetColorAndOpacity(bMet ? WorkbenchMetColor : WorkbenchMissingColor);
        }
        else
        {
            WorkbenchText->SetVisibility(ESlateVisibility::Collapsed);
        }
    }

    if (IngredientList && IngredientRowClass)
    {
        const UCraftingComponent* CraftingComponent = Crafting.Get();

        for (int32 Index = 0; Index < Recipe->Ingredients.Num(); ++Index)
        {
            const FCraftingIngredient& Ingredient = Recipe->Ingredients[Index];

            if (!IngredientRows.IsValidIndex(Index))
            {
                IngredientRows.Add(CreateWidget<UCraftingIngredientRowWidget>(this, IngredientRowClass));
            }

            UCraftingIngredientRowWidget* Row = IngredientRows[Index];
            if (!Row) { continue; }

            const int32 Have = CraftingComponent ? CraftingComponent->CountCarried(Ingredient.Item) : 0;

            Row->SetIngredient(Ingredient.Item, Ingredient.Quantity, CraftAmount, Have);
            IngredientList->AddChild(Row);
        }
    }

    RefreshCraftButton();
}

void UCraftingWidget::RefreshCraftButton()
{
    if (!CraftButton) { return; }

    const UCraftingComponent* CraftingComponent = Crafting.Get();
    const UCraftingRecipe* Recipe = SelectedTile ? SelectedTile->GetRecipe() : nullptr;

    const bool bCanCraft = CraftingComponent && Recipe
        && !CraftingComponent->IsQueueFull()
        && CraftingComponent->MeetsWorkbenchRequirement(Recipe)
        && CraftingComponent->GetMaxAffordable(Recipe) >= CraftAmount;

    CraftButton->SetIsEnabled(bCanCraft);
}

void UCraftingWidget::SetCraftAmount(int32 _Amount)
{
    const UCraftingComponent* CraftingComponent = Crafting.Get();
    const int32 MaxAmount = CraftingComponent ? CraftingComponent->GetMaxCraftAmount() : 999;

    CraftAmount = FMath::Clamp(_Amount, 1, MaxAmount);

    if (AmountBox)
    {
        AmountBox->SetText(FText::AsNumber(CraftAmount, &FNumberFormattingOptions::DefaultNoGrouping()));
    }
}

void UCraftingWidget::SelectCategory(const FGameplayTag& _Tag)
{
    SelectedCategory = _Tag;

    for (UCraftingCategoryWidget* Category : CategoryWidgets)
    {
        if (Category) { Category->SetSelected(Category->GetCategoryTag() == _Tag); }
    }

    RebuildRecipeGrid();
}

void UCraftingWidget::SelectRecipe(UCraftingRecipeTileWidget* _Tile)
{
    if (SelectedTile) { SelectedTile->SetSelected(false); }

    SelectedTile = _Tile;

    if (SelectedTile) { SelectedTile->SetSelected(true); }

    SetCraftAmount(1);
    RefreshDetail();
}

//
// Handlers
//

void UCraftingWidget::HandleCategoryClicked(UCraftingCategoryWidget* _Category)
{
    if (!_Category) { return; }

    SelectCategory(_Category->GetCategoryTag());
}

void UCraftingWidget::HandleRecipeClicked(UCraftingRecipeTileWidget* _Tile)
{
    SelectRecipe(_Tile);
}

void UCraftingWidget::HandleQueueEntryClicked(int32 _EntryId)
{
    if (UCraftingComponent* CraftingComponent = Crafting.Get())
    {
        CraftingComponent->Server_CancelCraft(_EntryId);
    }
}

void UCraftingWidget::HandleSearchChanged(const FText& _Text)
{
    SearchText = _Text.ToString().TrimStartAndEnd();
    RebuildRecipeGrid();
}

void UCraftingWidget::HandleAmountCommitted(const FText& _Text, ETextCommit::Type _CommitMethod)
{
    int32 Parsed = CraftAmount;

    if (_Text.ToString().IsNumeric())
    {
        LexFromString(Parsed, *_Text.ToString());
    }

    SetCraftAmount(Parsed);
    RefreshDetail();
}

void UCraftingWidget::HandleDecreaseClicked()
{
    SetCraftAmount(CraftAmount - 1);
    RefreshDetail();
}

void UCraftingWidget::HandleIncreaseClicked()
{
    SetCraftAmount(CraftAmount + 1);
    RefreshDetail();
}

void UCraftingWidget::HandleMaxClicked()
{
    const UCraftingComponent* CraftingComponent = Crafting.Get();
    const UCraftingRecipe* Recipe = SelectedTile ? SelectedTile->GetRecipe() : nullptr;

    if (!CraftingComponent || !Recipe) { return; }

    SetCraftAmount(CraftingComponent->GetMaxAffordable(Recipe));
    RefreshDetail();
}

void UCraftingWidget::HandleCraftClicked()
{
    UCraftingComponent* CraftingComponent = Crafting.Get();
    if (!CraftingComponent || !SelectedTile) { return; }

    CraftingComponent->Server_QueueCraft(SelectedTile->GetRecipeIndex(), CraftAmount);
}

void UCraftingWidget::HandleInventoryChanged(int32 _SlotIndex)
{
    bInventoryDirty = true;
}

void UCraftingWidget::HandleQueueChanged()
{
    bQueueDirty = true;
}
