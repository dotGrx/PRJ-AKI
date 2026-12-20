// The Story Graph editor: a story's graph with the picked node's Details. Toolbar: Validate.

#pragma once

#include "CoreMinimal.h"
#include "AIGraphEditor.h"
#include "AssetDefinitionDefault.h"
#include "Factories/Factory.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "NMStoryGraphEditor.generated.h"

class UNMStoryGraph;
class IDetailsView;

class FNMStoryGraphEditor : public FAssetEditorToolkit, public FAIGraphEditor
{
public:
	void Init(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& Host, UNMStoryGraph* InStory);

	virtual void RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager) override;
	virtual void UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager) override;
	virtual FName GetToolkitFName() const override { return FName("NMStoryGraphEditor"); }
	virtual FText GetBaseToolkitName() const override;
	virtual FString GetWorldCentricTabPrefix() const override { return TEXT("Story "); }
	virtual FLinearColor GetWorldCentricTabColorScale() const override { return FLinearColor(0.1f, 0.2f, 0.5f, 0.5f); }
	virtual void OnSelectedNodesChanged(const TSet<UObject*>& NewSelection) override;

	static UEdGraph* EnsureGraph(UNMStoryGraph* Story);

protected:
	virtual void SaveAsset_Execute() override;

private:
	TSharedRef<SDockTab> SpawnGraph(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnDetails(const FSpawnTabArgs& Args);
	TSharedRef<class SGraphEditor> MakeGraphEditor(UEdGraph* Graph);
	void OnPropertiesChanged(const FPropertyChangedEvent& Event);
	void Validate();
	void ExtendToolbar();

	TObjectPtr<UNMStoryGraph> Story = nullptr;
	TSharedPtr<IDetailsView> Details;
	static const FName GraphTab;
	static const FName DetailsTab;
};

UCLASS()
class UAssetDefinition_NMStoryGraph : public UAssetDefinitionDefault
{
	GENERATED_BODY()

protected:
	virtual FText GetAssetDisplayName() const override;
	virtual FLinearColor GetAssetColor() const override { return FLinearColor(0.15f, 0.35f, 0.85f); }
	virtual TSoftClassPtr<UObject> GetAssetClass() const override;
	virtual TConstArrayView<FAssetCategoryPath> GetAssetCategories() const override;
	virtual EAssetCommandResult OpenAssets(const FAssetOpenArgs& OpenArgs) const override;
};

/** A new story with its Challenger start. */
UCLASS()
class UNMStoryGraphFactory : public UFactory
{
	GENERATED_BODY()

public:
	UNMStoryGraphFactory();
	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	virtual FText GetDisplayName() const override;
};
