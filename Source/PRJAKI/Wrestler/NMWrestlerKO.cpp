// ANMWrestler: knock-outs (0x2E), bleeding (0x2F) and the post-match victory taunt (Docs/NM_KOBlood.md).
// func_801227A4 rolls bleed and knock-out after a damaging blow.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Match/NMReferee.h"
#include "Match/NMMatchRules.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Match/NMReplay.h"
#include "FX/NMMistFX.h"
#include "FX/NMBloodSweat.h"
#include "Match/NMMatchGameMode.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMKO, Log, All);

namespace
{
	struct FKOTTables
	{
		float KOChanceByLevel[6] = {};
		int32 KORecoveryBase[4] = {}, HitTypeCollapse[16] = {};
	};
	const FKOTTables& KOT()
	{
		static TNMTableCache<FKOTTables> Cache;
		return Cache.Get([](FKOTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Floats(D.KOChanceByLevel, T.KOChanceByLevel, 6);
			Ints(D.KORecoveryBase, T.KORecoveryBase, 4);
			Ints(D.HitTypeCollapse, T.HitTypeCollapse, 16);
		});
	}
}

namespace
{
	/** The blood layer the wrestler masters share. */
	bool CarriesBlood(const UMaterialInterface* Material)
	{
		for (const UMaterialInstance* MI = Cast<UMaterialInstance>(Material); MI; MI = Cast<UMaterialInstance>(MI->Parent))
		{
			for (const FTextureParameterValue& Value : MI->TextureParameterValues)
			{
				if (Value.ParameterInfo.Name == TEXT("BloodTexture") && Value.ParameterValue)
				{
					return true;
				}
			}
		}
		return false;
	}

	/** func_8012E040: false at 0, else rand(1000) <= P. */
	bool KOChance(int32 P)
	{
		if (P <= 0)
		{
			return false;
		}
		return FMath::RandRange(0, 999) <= FMath::Min(P, 1000);
	}

	/** -NMKOChance=<per mille> / -NMBleedChance=<per mille> */
	int32 KODevChance(const TCHAR* Key)
	{
		int32 V = -1;
		FParse::Value(FCommandLine::Get(), Key, V);
		return V;
	}

	constexpr uint32 KOMaskWhole = 0xFFFFE;
	/** -NMKOLevel<n>=<1..5> */
	int32 KOLevelOf(const ANMWrestler* Att, const FNMMoveRow& R)
	{
		if (R.KnockOut != 0 || !Att)
		{
			return R.KnockOut;
		}
		const ENMGrapple G = R.Grapple;
		const bool bStrike = G == ENMGrapple::StrikeWeak || G == ENMGrapple::StrikeStrong || G == ENMGrapple::StrikeCombo
			|| G == ENMGrapple::CornerStrike || G == ENMGrapple::CrouchStrike || G == ENMGrapple::ApronStrike
			|| G == ENMGrapple::Ground;
		int32 L = 0;
		return bStrike && FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMKOLevel%d="), Att->GetSlot() + 1), L) ? FMath::Clamp(L, 0, 5) : 0;
	}

	/** -NMBleedMod<n>=<1..5> */
	int32 BleedModOf(const ANMWrestler* Att, const FNMMoveRow& R)
	{
		if (R.BleedMod != 0 || !Att)
		{
			return R.BleedMod;
		}
		int32 B = 0;
		return FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMBleedMod%d="), Att->GetSlot() + 1), B) ? FMath::Clamp(B, 0, 15) : 0;
	}

}

int32 ANMWrestler::LyingAnimOf(int32 Posture) const
{
	// D_8014DA98
	if (Posture >= 20 && Posture <= 45)
	{
		// a gameplay style has its own loop for each landing, sitting and all fours too
		const FString Name = Row.StyledLying(Posture).ToString();
		if (Name.StartsWith(TEXT("A_")))
		{
			return FParse::HexNumber(*Name.Mid(2));
		}
		if (Posture <= 43)
		{
			return 0x324D + (Posture - 20);
		}
	}
	if (Posture == 44) return 0x2FAA;
	if (Posture == 45) return 0x2FC3;
	if (Posture == 47) return 0x30E9;
	return 0x30E8;
}

bool ANMWrestler::TryKnockOut(ANMWrestler* Att, const FNMMoveRow& Rec, int32 Kind, int32 Posture)
{
	if (!Att || Att == this)
	{
		return false;
	}
	const uint32 Rule = MatchRuleWord();
	LastMoveTaken = Rec.MoveId;
	// the chance kinds read the ATTACKER's current record
	const FNMMoveRow& AttRec = (&Rec == &Att->CurMove || Rec.MoveId == Att->CurMove.MoveId) ? Rec : Att->CurMove;
	int32 F = 0;
	if ((Rule & NMRule::Blood) && BleedModOf(Att, Rec) != 0 && Row.Bleed != 0)
	{
		const int32 D = 15 - Row.Bleed - BleedModOf(Att, AttRec) - FMath::TruncToInt(Att->Spirit) / 30;
		int32 P = D == 0 ? 1000 : (D < 0 ? 0 : FMath::TruncToInt(1000.0 / double(D)));
		static const int32 Forced = KODevChance(TEXT("NMBleedChance="));
		if (Forced >= 0)
		{
			P = Forced;
		}
		if (KOChance(P))
		{
			if (!(Rule & NMRule::FirstBlood))
			{
				if (!bBleedingFlag)
				{
					F = 2;
				}
			}
			else if ((Att->bLegal || Att->bGuestRef) && bLegal)
			{
				// first blood decides (not under Iron Man); with a guest referee it only bleeds
				F = GuestRefMatch() ? 2 : 0x82;
			}
			else if (!bLegal && !bBleedingFlag)
			{
				F = 2;
			}
		}
	}
	if (KOLevelOf(Att, Rec) != 0 && Location != ENMLocation::Apron && !IsSpecial())
	{
		int32 P = HealthForRolls() < 25.f ? FMath::TruncToInt(KOT().KOChanceByLevel[FMath::Clamp(KOLevelOf(Att, AttRec), 0, 5)]) : 0;
		static const int32 Forced = KODevChance(TEXT("NMKOChance="));
		if (Forced >= 0)
		{
			P = Forced;
		}
		if (KOChance(P))
		{
			F |= 1;
			if (Att->IsSpecial())
			{
				F |= 0x20;
			}
			bool bDecides = false;
			if (Rule & NMRule::TKO)
			{
				const bool bInside = Location == ENMLocation::Ring || Location == ENMLocation::Apron;
				bDecides = (bInside || (Rule & NMRule::FallsAnywhere)) && Att->bLegal && bLegal && !GuestRefMatch()
				&& Att != PartnerBody();
			}
			if (!bDecides)
			{
				F |= 0x40;
			}
		}
	}
	if ((F & 3) == 0)
	{
		return false;
	}
	switch (Kind)
	{
	case 0:
		if (State == ENMState::CornerDazed)
		{
			F |= 4;
		}
		break;
	case 1:
		F |= 8;
		KOPosture = DownPosture;
		bKOFaceDown = !bDownFaceUp;
		break;
	case 2:
		KOPosture = Posture;
		if (Posture > 19)
		{
			F |= 8;
			bKOFaceDown = (Posture & 1) != 0;
			DownPosture = Posture;
			bDownFaceUp = (Posture & 1) == 0;
		}
		break;
	default:
		break;
	}
	KOFlags = F;
	KOHitType = AttRec.HitHeight;
	UE_LOG(LogNMKO, Log, TEXT("NMKO %s: %s by %s (%s, kind %d, flags 0x%X, health %.0f)"), *Row.DisplayName,
		(F & 2) ? TEXT("BLEEDING") : TEXT("KNOCKED OUT"), *Att->GetDisplayName(), *Rec.MoveName, Kind, F, Condition);
	// this blow's damage is never applied, so Def Jam's spray is asked for here
	LastBlowDamage = Rec.Damage;
	if (Kind == 0 && Rec.Damage > 0.f)
	{
		const ANMMatchGameMode* SprayGM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		if (UNMBloodSweat* BloodSweat = SprayGM ? SprayGM->GetBloodSweat() : nullptr)
		{
			BloodSweat->OnBlow(this, Att, Rec.Damage, true);
		}
	}
	WalkDir = -1;
	if (F & 2)
	{
		SetState(ENMState::Bleeding);
		KOStep = 0;
		F80 |= 1;
		bBleedingFlag = true;
		ApplyBloodLook();
		if (F & 4)
		{
			PlayNM(0x314E, 3);
			KOStep = 2;
		}
		else if (F & 8)
		{
			PlayNM(LyingAnimOf(KOPosture), 1);
			KOStep = 1;
		}
		else
		{
			PlayNM(bHitFromBehind ? 0x314E : 0x314D, 3);
			KOStep = 2;
		}
		LastAction = TEXT("bleeding");
		return true;
	}
	SetState(ENMState::KnockedOut);
	if (F & 8)
	{
		F80 |= 1;
		PlayNM(LyingAnimOf(KOPosture), 1);
		KOStep = 3;
	}
	else
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("NMKOFromBehind")))
		{
			bHitFromBehind = true;   // -NMKOFromBehind
		}
		int32 Id = 0x313A;
		if (!(F & 4))
		{
			Id = 0x313B + ((HitFlags70 & 0xA) ? 2 * KOT().HitTypeCollapse[FMath::Clamp(KOHitType, 0, 15)] : 0) + (bHitFromBehind ? 1 : 0);
		}
		PlayNM(Id, 3);
		KOStep = 1;
	}
	LastAction = TEXT("KNOCKED OUT");
	return true;
}

void ANMWrestler::DevForceKnockOut()
{
	KOFlags = GuestRefMatch() ? 0x41 : 1;   // with a guest referee a knock-out never decides by itself
	WalkDir = -1;
	SetState(ENMState::KnockedOut);
	PlayNM(FParse::Param(FCommandLine::Get(), TEXT("NMKOFromBehind")) ? 0x313C : 0x313B, 3);
	KOStep = 1;
	LastAction = TEXT("KNOCKED OUT");
	UE_LOG(LogNMKO, Log, TEXT("NMKO %s: forced"), *Row.DisplayName);
}

void ANMWrestler::DevClimb(int32 InCorner)
{
	const FVector2D* Posts = NM::Ring().Posts;
	const int32 V = FMath::Clamp(InCorner, 0, 3);
	Ground = PrevGround = Posts[V] * (1.f - 50.f / Posts[V].Size());
	StartClimb(V);
}

void ANMWrestler::StepKnockedOut(const FNMPadFrame& Pad)
{
	WorldCollide(2.f, KOMaskWhole, 0, nullptr, false);
	switch (KOStep)
	{
	case 1:
		if (AnimA2() > 0)
		{
			return;
		}
		KOPosture = CommitAnimEnd();
		if (KOPosture < 0)
		{
			KOPosture = 46;
		}
		bKOFaceDown = KOPosture >= 20 && KOPosture <= 47 && (KOPosture & 1) != 0;
		PostureF80(KOPosture);
		// what a pin or a ground move reads of a body lying here
		if (KOPosture >= 20 && KOPosture <= 47)
		{
			DownPosture = KOPosture;
			bDownFaceUp = (KOPosture & 1) == 0;
		}
		KOStep = 2;
		RerunHandler();
		return;
	case 2:
		F80 |= 1;
		PlayNM(LyingAnimOf(KOPosture), 1);
		KOStep = 3;
		return;
	case 3:
		Spirit = 0.f;
		SpiritTimer = 300;
		SpiritFlags = 1;
		PlayNM(bKOFaceDown ? 0x3144 : 0x3143, 6);
		KOStep = 4;
		return;
	case 4:
		if (AnimA2() > 0)
		{
			return;
		}
		PlayNM(bKOFaceDown ? 0x3146 : 0x3145, 6);
		KOTimer = 60;
		++KOCount;
		bKORecoverable = !(KOFlags & 0x20) || KOChance(500);
		KOStep = 5;
		return;
	case 5:
	{
		const int32 Mask = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::R);
		if (bKORecoverable && (Pad.Pressed & Mask))
		{
			const int32 Den = KOT().KORecoveryBase[FMath::Clamp(Row.KORecovery, 0, 3)] + (KOCount - 1) * 6;
			if (KOChance(Den > 0 ? FMath::TruncToInt(1000.0 / double(Den)) : 1000))
			{
				KOFlags |= 0x10;
			}
		}
		if (--KOTimer >= 0)
		{
			return;
		}
		if (MatchNoCount())
		{
			KOFlags |= 0x40;
		}
		if (!(KOFlags & 0x10))
		{
			PlayNM(bKOFaceDown ? 0x3148 : 0x3147, 6);
			KOStep = 6;
		}
		else
		{
			PlayNM(bKOFaceDown ? 0x314A : 0x3149, 6);
			KOStep = 7;
		}
		LastAction = (KOFlags & 0x10) ? TEXT("KO: recovers") : TEXT("KO: stays out");
		return;
	}
	case 6:
		if (KOFlags & 0x40)
		{
			bHeavyDown = true;
		}
		else if (MatchRuleWord() & NMRule::IronMan)
		{
			if (AnimA2() == 2)
			{
				if (ANMReferee* R = Referee())
				{
					R->RingBell();
					R->CreditFall(this, Opponent ? Opponent->GetSlot() : 1 - Slot);
				}
				UE_LOG(LogNMKO, Log, TEXT("NMKO %s: TKO, an Iron Man fall"), *Row.DisplayName);
			}
		}
		else
		{
			if (AnimA2() == 2)
			{
				if (ANMReferee* R = Referee())
				{
					R->RingBell(0x40);
				}
			}
			if (AnimA2() == 1)
			{
				LossFlags |= 0x40;
				UE_LOG(LogNMKO, Log, TEXT("NMKO %s: TKO"), *Row.DisplayName);
			}
		}
		KOStateEnd();
		return;
	case 7:
		KOStateEnd();
		return;
	default:
		return;
	}
}

void ANMWrestler::StepBleeding()
{
	// func_800E7AD4
	WorldCollide(2.f, KOMaskWhole, 0, nullptr, false);
	switch (KOStep)
	{
	case 1:
		PlayNM(bKOFaceDown ? 0x3150 : 0x314F, 6);
		KOStep = 2;
		return;
	case 2:
		if (KOFlags & 0x80)
		{
			if (AnimFrame == AnimLengthFrames(CurAnim) - 2)
			{
				if (ANMReferee* R = Referee())
				{
					R->RingBell();
				}
			}
			if (AnimA2() == 1)
			{
				LossFlags |= 0xC0;
				UE_LOG(LogNMKO, Log, TEXT("NMKO %s: first blood"), *Row.DisplayName);
			}
		}
		if (KOStateEnd() && GuestRefMatch() && (MatchRuleWord() & NMRule::FirstBlood))
		{
			bHeavyDown = true;
		}
		return;
	default:
		return;
	}
}

bool ANMWrestler::KOStateEnd()
{
	if (AnimA2() > 1)
	{
		return false;
	}
	const int32 P = CommitAnimEnd();
	bPairLeader = false;
	bLeaderClear = true;
	if (bLegal && GuestRefMatch() && ((KOFlags & 1) || ((KOFlags & 2) && (MatchRuleWord() & NMRule::FirstBlood))))
	{
		bHeavyDown = true;
	}
	if (bHeavyDown)
	{
		LastDamage = 180.f;
	}
	ApplyPosture(P >= 0 ? P : 1, true);
	return true;
}

void ANMWrestler::ApplyBloodLook()
{
	// func_8001A6AC: the blood decals on the face and chest, only under the Blood rule
	if (!(MatchRuleWord() & NMRule::Blood))
	{
		return;
	}
	ApplyFaceState(7);
}

void ANMWrestler::SetDebugBleeding(bool bOn)
{
	if (bOn == bBleedingFlag)
	{
		return;
	}
	bBleedingFlag = bOn;
	if (bOn)
	{
		ApplyFaceState(7);   // a cheat does not ask the Blood rule
	}
	else if (FaceState == 7 && Mesh)
	{
		FaceState = -1;
		Mesh->SetCustomPrimitiveDataFloat(0, 0.f);
	}
	UE_LOG(LogNMKO, Log, TEXT("NMKO %s: %s (debug menu)"), *Row.DisplayName, bOn ? TEXT("busted open") : TEXT("bleeding cleared"));
}

void ANMWrestler::ApplyFaceState(int32 InState)
{
	// func_8001A7B0 / func_8001A6AC: the LAST face state's colours show
	if (!Mesh || InState < 0 || InState > 7)
	{
		return;
	}
	FaceState = InState;
	Mesh->SetCustomPrimitiveDataFloat(0, 1.f);
	if (Row.IsModular(Costume))
	{
		// the state is this body's custom primitive data, so shared materials never change
		Mesh->SetCustomPrimitiveDataFloat(1, float(InState));
		return;
	}
	const FString Key = Row.Mesh.IsNull() ? FString() : FPaths::GetBaseFilename(Row.Mesh.GetLongPackageName());
	const FString Folder = Costume == 0 ? NMPaths::Character(Key) + TEXT("/Blood") : FString::Printf(TEXT("%s/Blood/Attire%d"), *NMPaths::Character(Key), Costume + 1);
	const TArray<FName> Slots = Mesh->GetMaterialSlotNames();
	int32 Done = 0;
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		const FString S = Slots[I].ToString();
		if (!S.StartsWith(TEXT("part20_face")) && !S.StartsWith(TEXT("part03_chest")))
		{
			continue;
		}
		UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(I));
		if (InState == 7)
		{
			if (MID)
			{
				UTexture* Blood = nullptr;
				if (MID->Parent && MID->Parent->GetTextureParameterValue(TEXT("BloodTexture"), Blood))
				{
					MID->SetTextureParameterValue(TEXT("BloodTexture"), Blood);
				}
			}
			++Done;
			continue;
		}
		const FString TexName = S + FString::Printf(TEXT("_fs%d"), InState);
		UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *NMPaths::Object(Folder, TexName),
			nullptr, LOAD_NoWarn);
		if (!Tex)
		{
			UE_LOG(LogNMKO, Warning, TEXT("NMKO %s: face texture %s not imported (Assets/Blood/%s, import step 'blood')"), *Row.DisplayName,
				*TexName, *Folder);
			continue;
		}
		if (!MID)
		{
			MID = Mesh->CreateDynamicMaterialInstance(I);
			BloodMIDs.Add(MID);
		}
		if (MID)
		{
			MID->SetTextureParameterValue(TEXT("BloodTexture"), Tex);
			++Done;
		}
	}
	if (InState == 7)
	{
		Done = 0;
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			Done += CarriesBlood(Mesh->GetMaterial(I)) ? 1 : 0;
		}
		if (Done == 0)
		{
			UE_LOG(LogNMKO, Warning, TEXT("NMKO %s: no material of his holds a blood texture (BloodTexture, HasBlood): he bleeds without the look"), *Row.DisplayName);
		}
	}
	UE_LOG(LogNMKO, Log, TEXT("NMKO %s: face state %d (%s) on %d part textures"), *Row.DisplayName, InState,
		InState == 7 ? TEXT("blood") : TEXT("mist"), Done);
}

void ANMWrestler::StepMoveFX()
{
	// func_8014291C / func_80142AE4
	ANMWrestler* V = Opponent;
	if (!V || !CurAnim)
	{
		return;
	}
	int32 Kind = 0, AtFrame = -1;
	for (const TPair<ENMEvent, int32>& E : NMNotifies::Query(CurAnim, AnimFrame).Events)
	{
		if (E.Key == ENMEvent::Impact && (E.Value == 1 || E.Value == 2))
		{
			Kind = E.Value;
			AtFrame = AnimFrame;
		}
	}
	static int32 DevKind[2] = { -2, -2 };
	if (DevKind[Slot & 1] == -2)
	{
		DevKind[Slot & 1] = 0;
		FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMMist%d="), (Slot & 1) + 1), DevKind[Slot & 1]);
	}
	if (!Kind && DevKind[Slot & 1] > 0)
	{
		int32 Contact = -1, Unused = 0;
		NMNotifies::FindEvent(CurAnim, ENMEvent::Contact, Unused, &Contact);
		if (AnimFrame == (Contact >= 0 ? Contact : 10))
		{
			Kind = DevKind[Slot & 1];
			AtFrame = AnimFrame;
		}
	}
	if (Kind && GetWorld())
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ANMMistFX* FX = GetWorld()->SpawnActor<ANMMistFX>(ANMMistFX::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, P))
		{
			FX->Launch(this, V, Kind);
			MoveFX = FX;
			MoveFXAnim = CurAnim;
			MoveFXFrame = AtFrame;
		}
	}
	if (MoveFX.IsValid() && MoveFXAnim == CurAnim && AnimFrame == MoveFXFrame + 7)
	{
		V->ApplyFaceState(MoveFX->GetFaceState());
	}
}

void ANMWrestler::StepVictoryTaunt()
{
	// func_800E67F0 steps 5 / 6
	ANMReferee* R = Referee();
	const bool bWinner = R && R->GetWinnerIndex() == Slot;
	if (!bVictoryStance)
	{
		++VictoryTimer;
		if (VictoryTimer == 30 && bWinner)
		{
			R->StopReplayRecording();
		}
		BodyPush(4.f);
		WorldCollide(4.f, KOMaskWhole, 0, nullptr, false);
		if (AnimA2() > 0)
		{
			return;
		}
		CommitAnimEnd();
		if (!bVictoryPart2Done)
		{
			bVictoryPart2Done = true;
			const int32 Next = CurAnimId() + 1;
			PlayNM(Next, 1);
			return;
		}
		const int32 Nf = AnimLengthFrames(CurAnim) & 0xFF;
		VictoryTimer = Nf < 0xB5 ? 0xC3 - Nf : 15;
		if (bWinner)
		{
			R->StopReplayRecording();
		}
		if (NMStanceSource(Row.Stance).Game == ENMStanceGame::NoMercy)
		{
			PlayNM(0x2DD9 + Row.StanceSet(), 3);
		}
		else
		{
			PlayAnim(StanceAnim(), true, 3);
		}
		bVictoryStance = true;
		LastAction = TEXT("WINNER (stance)");
		return;
	}
	const int32 Before = VictoryTimer--;
	if (Before == 1 && bWinner && R->IsReplayArmed())
	{
		R->SetWinnerCamera(false);
		R->StartReplay();
	}
	if (VictoryTimer <= -30)
	{
		VictoryTimer = -30;
	}
}

