#include "Core/NMControls.h"
#include "Core/NMPaths.h"

const UNMControlsData* UNMControlsData::Get()
{
	return Cast<UNMControlsData>(LoadResident(NMPaths::ControlsData, StaticClass()));
}

namespace NMControls
{
	ENMButton ButtonBit(ENMControlButton B)
	{
		switch (B)
		{
		case ENMControlButton::A: return ENMButton::A;
		case ENMControlButton::B: return ENMButton::B;
		case ENMControlButton::Z: return ENMButton::Z;
		case ENMControlButton::L: return ENMButton::L;
		case ENMControlButton::R: return ENMButton::R;
		case ENMControlButton::Start: return ENMButton::Start;
		case ENMControlButton::CUp: return ENMButton::CUp;
		case ENMControlButton::CDown: return ENMButton::CDown;
		case ENMControlButton::CLeft: return ENMButton::CLeft;
		case ENMControlButton::CRight: return ENMButton::CRight;
		}
		return ENMButton::None;
	}

	bool CanChange(const FNMControlRow& Row, int32 Layout)
	{
		return IsGamepadLayout(Layout) ? Row.GamepadKey.IsValid() : Row.KeyboardKey.IsValid();
	}

	static const FNMControlBind* FindBind(const TArray<FNMControlLayout>& Layouts, int32 Layout, FName Action)
	{
		return Layouts.IsValidIndex(Layout) ? Layouts[Layout].Binds.FindByPredicate([Action](const FNMControlBind& B) { return B.Action == Action; }) : nullptr;
	}

	FKey KeyOf(const TArray<FNMControlLayout>& Layouts, int32 Layout, const FNMControlRow& Row)
	{
		if (!CanChange(Row, Layout))
		{
			return EKeys::Invalid;
		}
		if (const FNMControlBind* B = FindBind(Layouts, Layout, Row.Action))
		{
			if (Accepts(Layout, B->Key))
			{
				return B->Key;
			}
		}
		return IsGamepadLayout(Layout) ? Row.GamepadKey : Row.KeyboardKey;
	}

	static void Put(TArray<FNMControlLayout>& Layouts, int32 Layout, const FNMControlRow& Row, const FKey& Key)
	{
		if (Layouts.Num() < NumLayouts)
		{
			Layouts.SetNum(NumLayouts);
		}
		TArray<FNMControlBind>& Binds = Layouts[Layout].Binds;
		Binds.RemoveAll([&Row](const FNMControlBind& B) { return B.Action == Row.Action; });
		if (Key != (IsGamepadLayout(Layout) ? Row.GamepadKey : Row.KeyboardKey))
		{
			Binds.Add({ Row.Action, Key });
		}
	}

	void SetKey(TArray<FNMControlLayout>& Layouts, int32 Layout, const FNMControlRow& Row, const FKey& Key)
	{
		const UNMControlsData* Data = UNMControlsData::Get();
		if (!Data || !CanChange(Row, Layout))
		{
			return;
		}
		const FKey Old = KeyOf(Layouts, Layout, Row);
		for (const FNMControlRow& Other : Data->Rows)
		{
			if (Other.Action != Row.Action && CanChange(Other, Layout) && KeyOf(Layouts, Layout, Other) == Key)
			{
				Put(Layouts, Layout, Other, Old);
			}
		}
		Put(Layouts, Layout, Row, Key);
	}

	void ResetLayout(TArray<FNMControlLayout>& Layouts, int32 Layout)
	{
		if (Layouts.IsValidIndex(Layout))
		{
			Layouts[Layout].Binds.Reset();
		}
	}

	bool Accepts(int32 Layout, const FKey& Key)
	{
		if (!Key.IsValid() || Key.IsAxis1D() || Key.IsAxis2D() || Key.IsAxis3D() || Key.IsTouch() || Key.IsGesture() || Key.IsMouseButton() || Key.IsAnalog())
		{
			return false;
		}
		if (const UNMControlsData* Data = UNMControlsData::Get())
		{
			if (Data->ReservedKeys.Contains(Key))
			{
				return false;
			}
		}
		// a stick pushed one way is the stick's job, not a button's
		if (Key.GetFName().ToString().Contains(TEXT("Stick_")))
		{
			return false;
		}
		return IsGamepadLayout(Layout) == Key.IsGamepadKey();
	}

	FString NameOf(const FKey& Key)
	{
		if (const UNMControlsData* Data = UNMControlsData::Get())
		{
			for (const FNMKeyName& N : Data->KeyNames)
			{
				if (N.Key == Key)
				{
					return N.Name;
				}
			}
		}
		FString S = Key.GetDisplayName(false).ToString();
		S.RemoveFromStart(TEXT("Gamepad "));
		return S;
	}
}
