#include "UI/NMDebugMenu.h"

#include "AI/NMAIController.h"
#include "Camera/NMMatchCamera.h"
#include "Match/NMMatchGameMode.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMDebugMenu, Log, All);

namespace NMDebugStyle
{
	const FLinearColor PanelColour = FLinearColor(FColor(18, 21, 26, 240));
	const FLinearColor Accent = FLinearColor(FColor(46, 125, 246));
	const FLinearColor Text = FLinearColor(FColor(232, 234, 238));
	const FLinearColor Dim = FLinearColor(FColor(140, 146, 156));
	constexpr float PanelWidth = 500.f;
	constexpr int32 TitleSize = 16, RowSize = 20, FootSize = 13;
}

bool UNMDebugMenu::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	using namespace NMDebugStyle;
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMDebug"));
	WidgetTree->RootWidget = Root;

	Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Panel->SetBrushColor(PanelColour);
	Panel->SetPadding(FMargin(0.f, 14.f, 0.f, 14.f));
	UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel);
	PanelSlot->SetAutoSize(true);
	PanelSlot->SetPosition(FVector2D(40.f, 40.f));

	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Width->SetWidthOverride(PanelWidth);
	Panel->SetContent(Width);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Width->AddChild(Column);

	UTextBlock* Title = MakeText(TEXT("DEBUG"), TitleSize, Accent, true);
	UVerticalBoxSlot* TitleSlot = Column->AddChildToVerticalBox(Title);
	TitleSlot->SetPadding(FMargin(18.f, 0.f, 18.f, 10.f));

	RowBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Column->AddChildToVerticalBox(RowBox);

	UTextBlock* Foot = MakeText(TEXT("Up / Down  select     Enter  change     Tab  close"), FootSize, Dim);
	UVerticalBoxSlot* FootSlot = Column->AddChildToVerticalBox(Foot);
	FootSlot->SetPadding(FMargin(18.f, 12.f, 18.f, 0.f));

	FrozenTag = MakeText(TEXT("MATCH FROZEN  (Tab)"), FootSize, Accent, true);
	UCanvasPanelSlot* TagSlot = Root->AddChildToCanvas(FrozenTag);
	TagSlot->SetAutoSize(true);
	TagSlot->SetPosition(FVector2D(40.f, 16.f));
	FrozenTag->SetVisibility(ESlateVisibility::Collapsed);

	PathPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	PathPanel->SetBrushColor(PanelColour);
	PathPanel->SetPadding(FMargin(16.f, 12.f, 16.f, 12.f));
	UCanvasPanelSlot* PathSlotC = Root->AddChildToCanvas(PathPanel);
	PathSlotC->SetAutoSize(true);
	PathSlotC->SetAnchors(FAnchors(1.f, 0.f));
	PathSlotC->SetAlignment(FVector2D(1.f, 0.f));
	PathSlotC->SetPosition(FVector2D(-40.f, 40.f));
	PathText = MakeText(FString(), FootSize, Text);
	PathPanel->SetContent(PathText);
	PathPanel->SetVisibility(ESlateVisibility::Collapsed);

	Panel->SetVisibility(ESlateVisibility::Collapsed);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	return true;
}

UTextBlock* UNMDebugMenu::MakeText(const FString& Text, int32 Size, const FLinearColor& Colour, bool bBold)
{
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	T->SetText(FText::FromString(Text));
	T->SetColorAndOpacity(FSlateColor(Colour));
	// the engine's Roboto: cooked with every game, no project asset
	FSlateFontInfo Font = T->GetFont();
	Font.Size = Size;
	Font.TypefaceFontName = bBold ? FName(TEXT("Bold")) : FName(TEXT("Regular"));
	Font.OutlineSettings = FFontOutlineSettings::NoOutline;
	T->SetFont(Font);
	T->SetShadowOffset(FVector2D::ZeroVector);
	return T;
}

void UNMDebugMenu::BuildRows()
{
	ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	if (!GM)
	{
		return;
	}
	TArray<FString> CameraNames;
	if (const ANMMatchCamera* Cam = GM->GetMatchCamera())
	{
		for (int32 I = 0; I < Cam->GetCameraTypeCount(); ++I)
		{
			CameraNames.Add(Cam->GetCameraTypeName(I));
		}
	}
	AddToggle(TEXT("CPU AI"), [GM] { return GM->IsCpuAIOn(); }, [GM](bool bOn) { GM->SetCpuAIOn(bOn); }, [GM] { return GM->HasCpu() ? FString() : FString(TEXT("no CPU here")); });
	AddChoice(TEXT("Camera type"), CameraNames, [GM] { return GM->GetCameraType(); }, [GM](int32 I) { GM->SetCameraType(I); });
	AddToggle(TEXT("Def Jam cuts"), [GM] { return GM->IsDefJamCutsOn(); }, [GM](bool bOn) { GM->SetDefJamCutsOn(bOn); });
	AddChoice(TEXT("Instant finisher"), { TEXT("Off"), TEXT("P1"), TEXT("P2"), TEXT("Both") }, [GM] { return GM->GetInstantFinisher(); }, [GM](int32 I) { GM->SetInstantFinisher(I); });
	const TArray<FString> DamageNames = { TEXT("None"), TEXT("Head"), TEXT("Body"), TEXT("Arms"), TEXT("Legs"), TEXT("Legs, worst") };
	AddChoice(TEXT("Damage state P1"), DamageNames, [GM] { return GM->GetDamageState(0); }, [GM](int32 I) { GM->SetDamageState(0, I); });
	AddChoice(TEXT("Damage state P2"), DamageNames, [GM] { return GM->GetDamageState(1); }, [GM](int32 I) { GM->SetDamageState(1, I); });
	AddToggle(TEXT("Freeze match"), [GM] { return GM->IsDebugFrozen(); }, [GM](bool bOn) { GM->SetDebugFrozen(bOn); });
	AddToggle(TEXT("Match music"), [GM] { return GM->IsMatchMusicOn(); }, [GM](bool bOn) { GM->SetMatchMusicOn(bOn); });
	AddChoice(TEXT("BGM volume"), { TEXT("Min."), TEXT("Normal"), TEXT("Max.") }, [GM] { return GM->GetBgmVolume(); }, [GM](int32 I) { GM->SetBgmVolume(I); });
	// new rows go after the older ones: dev scripts pick rows by number
	AddToggle(TEXT("Bust open P1"), [GM] { return GM->IsBustOpen(0); }, [GM](bool bOn) { GM->SetBustOpen(0, bOn); });
	AddToggle(TEXT("Bust open P2"), [GM] { return GM->IsBustOpen(1); }, [GM](bool bOn) { GM->SetBustOpen(1, bOn); });
	const TArray<FString> TierNames = { TEXT("Own health"), TEXT("Fresh"), TEXT("Hurt"), TEXT("Worn") };
	AddChoice(TEXT("Def Jam tier P1"), TierNames, [GM] { return GM->GetDefJamBloodState(0); }, [GM](int32 I) { GM->SetDefJamBloodState(0, I); });
	AddChoice(TEXT("Def Jam tier P2"), TierNames, [GM] { return GM->GetDefJamBloodState(1); }, [GM](int32 I) { GM->SetDefJamBloodState(1, I); });
	TArray<FString> SweatSizeNames;
	for (const float Size : ANMMatchGameMode::DefJamSweatSizes())
	{
		SweatSizeNames.Add(Size == 1.f ? FString(TEXT("x1 (game)")) : FString::Printf(TEXT("x%s"), *FString::SanitizeFloat(Size, 0)));
	}
	AddChoice(TEXT("Def Jam sweat size"), SweatSizeNames, [GM] { return GM->GetDefJamSweatSize(); }, [GM](int32 I) { GM->SetDefJamSweatSize(I); });
	const auto Cam = [GM]() { return GM->GetMatchCamera(); };
	AddToggle(TEXT("Ambient occlusion"), [Cam] { return Cam() && Cam()->IsAmbientOcclusionOn(); }, [Cam](bool bOn) { if (Cam()) { Cam()->SetAmbientOcclusionOn(bOn); } });
	TArray<FString> BoostNames;
	for (const float B : ANMMatchCamera::AmbientOcclusionBoosts())
	{
		BoostNames.Add(B == 1.f ? FString(TEXT("x1 (as set)")) : FString::Printf(TEXT("x%s"), *FString::SanitizeFloat(B, 0)));
	}
	AddChoice(TEXT("AO strength"), BoostNames, [Cam] { return Cam() ? Cam()->GetAmbientOcclusionBoost() : 1; }, [Cam](int32 I) { if (Cam()) { Cam()->SetAmbientOcclusionBoost(I); } });
	AddToggle(TEXT("AO shown alone"), [Cam] { return Cam() && Cam()->IsAmbientOcclusionShownAlone(); }, [Cam](bool bOn) { if (Cam()) { Cam()->SetAmbientOcclusionShownAlone(bOn); } });
	{
		TArray<FString> PathNames = { TEXT("Off") };
		for (int32 I = 0; I < NM::MaxBodies; ++I)
		{
			PathNames.Add(FString::Printf(TEXT("Slot %d"), I + 1));
		}
		AddChoice(TEXT("CPU AI path"), PathNames, [this] { return PathSlot; }, [this, GM](int32 I)
			{
				PathSlot = I;
				for (int32 S = 0; S < NM::MaxBodies; ++S)
				{
					if (ANMAIController* C = GM->GetCpuController(S))
					{
						C->SetPathWanted(I == S + 1);
					}
				}
			}, [this, GM] { return PathSlot > 0 && !GM->GetCpuController(PathSlot - 1) ? FString(TEXT("no CPU there")) : FString(); });
	}
	AddToggle(TEXT("Rumble entrant camera"), [GM] { return GM->IsEntrantCameraOn(); }, [GM](bool bOn) { GM->SetEntrantCameraOn(bOn); },
		[GM] { return GM->IsEntrantCameraAllowedByArena() ? FString() : FString(TEXT("off in this arena")); });
}

void UNMDebugMenu::AddToggle(const TCHAR* Label, TFunction<bool()> Get, TFunction<void(bool)> Set, TFunction<FString()> Note)
{
	AddChoice(Label, { TEXT("Off"), TEXT("On") }, [Get] { return Get() ? 1 : 0; }, [Set](int32 I) { Set(I != 0); }, MoveTemp(Note));
}

void UNMDebugMenu::AddChoice(const TCHAR* Label, const TArray<FString>& Options, TFunction<int32()> Get, TFunction<void(int32)> Set, TFunction<FString()> Note)
{
	using namespace NMDebugStyle;
	FRow& R = Rows.AddDefaulted_GetRef();
	R.Label = Label;
	R.Options = Options;
	R.Get = MoveTemp(Get);
	R.Set = MoveTemp(Set);
	R.Note = MoveTemp(Note);
	R.Back = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	R.Back->SetPadding(FMargin(18.f, 8.f, 18.f, 8.f));
	RowBox->AddChildToVerticalBox(R.Back);
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	R.Back->SetContent(Line);
	R.LabelText = MakeText(R.Label, RowSize, Text);
	UHorizontalBoxSlot* LabelSlot = Line->AddChildToHorizontalBox(R.LabelText);
	LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	R.ValueText = MakeText(FString(), RowSize, Text, true);
	Line->AddChildToHorizontalBox(R.ValueText);
}

void UNMDebugMenu::Refresh()
{
	using namespace NMDebugStyle;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const FRow& R = Rows[I];
		const bool bSelected = I == Cursor;
		R.Back->SetBrushColor(bSelected ? Accent : FLinearColor::Transparent);
		R.LabelText->SetColorAndOpacity(FSlateColor(bSelected ? FLinearColor::White : Text));
		R.ValueText->SetColorAndOpacity(FSlateColor(bSelected ? FLinearColor::White : Text));
		const int32 V = R.Get();
		FString Value = R.Options.IsValidIndex(V) ? R.Options[V] : FString();
		const FString Note = R.Note ? R.Note() : FString();
		if (!Note.IsEmpty())
		{
			Value = FString::Printf(TEXT("%s  (%s)"), *Value, *Note);
		}
		R.ValueText->SetText(FText::FromString(Value));
	}
}

void UNMDebugMenu::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	if (bIsOpen)
	{
		Refresh();
	}
	ShowPath();
	if (FrozenTag)
	{
		FrozenTag->SetVisibility(!bIsOpen && GM && GM->IsDebugFrozen() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UNMDebugMenu::SetOpen(bool bOpen)
{
	if (Rows.Num() == 0)
	{
		BuildRows();
	}
	bIsOpen = bOpen;
	Panel->SetVisibility(bOpen ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bOpen)
	{
		Refresh();
	}
}

void UNMDebugMenu::SelectRow(int32 Index)
{
	if (Rows.Num() == 0)
	{
		BuildRows();
	}
	if (Rows.IsValidIndex(Index))
	{
		Cursor = Index;
		UE_LOG(LogNMDebugMenu, Log, TEXT("NMDEBUG row %d %s"), Cursor, *Rows[Cursor].Label);
		if (bIsOpen)
		{
			Refresh();
		}
	}
}

void UNMDebugMenu::MoveCursor(int32 Delta)
{
	if (Rows.Num() > 0)
	{
		SelectRow((Cursor + Delta + Rows.Num()) % Rows.Num());
	}
}

void UNMDebugMenu::ChangeValue(int32 Delta)
{
	if (!Rows.IsValidIndex(Cursor) || Rows[Cursor].Options.Num() == 0)
	{
		return;
	}
	const FRow& R = Rows[Cursor];
	const int32 N = R.Options.Num();
	const int32 V = (R.Get() + Delta + N * 2) % N;
	R.Set(V);
	UE_LOG(LogNMDebugMenu, Log, TEXT("NMDEBUG %s = %s"), *R.Label, *R.Options[V]);
	if (bIsOpen)
	{
		Refresh();
	}
}

void UNMDebugMenu::SetRowValue(const FString& RowNameOrIndex, const FString& ValueTextOrIndex)
{
	if (Rows.Num() == 0)
	{
		BuildRows();
	}
	int32 Row = RowNameOrIndex.IsNumeric() ? FCString::Atoi(*RowNameOrIndex) : INDEX_NONE;
	for (int32 I = 0; I < Rows.Num() && Row == INDEX_NONE; ++I)
	{
		if (Rows[I].Label.Equals(RowNameOrIndex, ESearchCase::IgnoreCase))
		{
			Row = I;
		}
	}
	if (!Rows.IsValidIndex(Row))
	{
		UE_LOG(LogNMDebugMenu, Warning, TEXT("NMDEBUG no row %s"), *RowNameOrIndex);
		return;
	}
	int32 Value = ValueTextOrIndex.IsNumeric() ? FCString::Atoi(*ValueTextOrIndex) : INDEX_NONE;
	for (int32 I = 0; I < Rows[Row].Options.Num() && Value == INDEX_NONE; ++I)
	{
		if (Rows[Row].Options[I].Equals(ValueTextOrIndex, ESearchCase::IgnoreCase))
		{
			Value = I;
		}
	}
	if (!Rows[Row].Options.IsValidIndex(Value))
	{
		UE_LOG(LogNMDebugMenu, Warning, TEXT("NMDEBUG row %s has no value %s"), *RowNameOrIndex, *ValueTextOrIndex);
		return;
	}
	Rows[Row].Set(Value);
	UE_LOG(LogNMDebugMenu, Log, TEXT("NMDEBUG %s = %s"), *Rows[Row].Label, *Rows[Row].Options[Value]);
}

void UNMDebugMenu::LogRows() const
{
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const int32 V = Rows[I].Get();
		UE_LOG(LogNMDebugMenu, Log, TEXT("NMDEBUG %s%d %s = %s"), I == Cursor ? TEXT("> ") : TEXT("  "), I, *Rows[I].Label, Rows[I].Options.IsValidIndex(V) ? *Rows[I].Options[V] : TEXT("?"));
	}
}

void UNMDebugMenu::ShowPath()
{
	const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	ANMAIController* C = GM && PathSlot > 0 ? GM->GetCpuController(PathSlot - 1) : nullptr;
	if (!PathPanel || !C)
	{
		if (PathPanel)
		{
			PathPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}
	C->SetPathWanted(true);
	const TArray<FString>& Path = C->GetLastPath();
	const FNMAIBrain& B = C->GetBrain();
	FString Text = FString::Printf(TEXT("CPU slot %d   %s   self %02X  opp %02X  loc %X\n"), PathSlot, *B.PlanName(), B.SelfSit, B.OppSit, B.Cat82);
	const int32 First = FMath::Max(0, Path.Num() - 44);
	for (int32 I = First; I < Path.Num(); ++I)
	{
		Text += TEXT("\n") + Path[I];
	}
	PathText->SetText(FText::FromString(Text));
	PathPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
}
