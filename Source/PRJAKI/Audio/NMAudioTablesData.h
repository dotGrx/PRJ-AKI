#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMAudioTablesData.generated.h"

/** One stem of a sound: the layers that share a reverb send and a channel. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMSfxStem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stem", meta = (ClampMin = "0", ClampMax = "127", ToolTip = "How much of it goes to No Mercy's reverb (0 to 127), before the area's own reverb is added."))
	int32 ReverbSend = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stem", meta = (ToolTip = "The sound's own script plays these layers, so the area's reverb reaches them; clear: a part the script starts on a channel of its own, which the area's reverb doesn't reach."))
	bool bOwnChannel = true;
};

/** One of No Mercy's sound effects. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMSfxStems
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ToolTip = "No Mercy's number for the sound (its asset is SFX_<number>). Entries are in number order."))
	int32 Id = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ToolTip = "It has a recording (not one of the sounds that play until they are stopped)."))
	bool bRendered = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ToolTip = "Its stems (at most four). One: SFX_<number> plays whole; more: SFX_<number>_R<send> / _S<send>, one a stem, start together."))
	TArray<FNMSfxStem> Stems;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Channels", meta = (ClampMin = "0", ClampMax = "255", ToolTip = "Its priority for a sound channel: when all are taken it takes the channels of a lower priority's sound, or is dropped."))
	int32 Priority = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Channels", meta = (ClampMin = "0", ToolTip = "How many of the 24 sound effect channels it holds while it plays (its layers)."))
	int32 Channels = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pitch", meta = (ToolTip = "Each play is transposed by a random whole number of semitones, from Random Pitch Low to High (all its layers alike)."))
	bool bRandomPitch = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pitch", meta = (EditCondition = "bRandomPitch", ToolTip = "The lowest transpose, in semitones."))
	int32 RandomPitchLow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pitch", meta = (EditCondition = "bRandomPitch", ToolTip = "The highest transpose, in semitones."))
	int32 RandomPitchHigh = 0;
};

/** No Mercy's sound effects' stems (DA_NM_SfxStems). */
UCLASS(BlueprintType)
class PRJAKI_API UNMSfxStemsData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sounds", meta = (ToolTip = "Every sound effect, numbers 0 to 180."))
	TArray<FNMSfxStems> Sounds;

	static const UNMSfxStemsData* Get();
};

/** What a music id plays. */
UENUM(BlueprintType)
enum class ENMMusicKind : uint8
{
	Nothing,
	EntranceTheme UMETA(DisplayName = "Entrance theme (streamed)"),
	Sequence UMETA(DisplayName = "Sequence (the arena's match music)"),
	LayeredStems UMETA(DisplayName = "Layered stems (the menus')")
};

/** One of No Mercy's music ids. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMusicEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (ToolTip = "The music id (its asset is MUS_<id>). Entries are in id order."))
	int32 Id = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	ENMMusicKind Kind = ENMMusicKind::Nothing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (ToolTip = "An entrance theme: its number (0 to 49); a sequence: its file; layered stems: the set."))
	int32 Number = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (ToolTip = "Layered stems: which part of the set."))
	int32 Part = 0;
};

/** What each of No Mercy's music ids is (DA_NM_MusicTable). */
UCLASS(BlueprintType)
class PRJAKI_API UNMMusicTableData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (ToolTip = "No Mercy's music ids 0 to 79."))
	TArray<FNMMusicEntry> Music;

	static const UNMMusicTableData* Get();
};

/** The sounds one of No Mercy's prop types makes (No Mercy's sound numbers; 0 none). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMPropSoundSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sounds", meta = (ToolTip = "It hits someone in a swing."))
	int32 SwingHit = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sounds", meta = (ToolTip = "It hits someone, thrown."))
	int32 ThrownHit = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sounds", meta = (ToolTip = "It lands (dropped or thrown)."))
	int32 Lands = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sounds", meta = (ToolTip = "It is kicked."))
	int32 Kicked = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sounds", meta = (ToolTip = "A body lands on it."))
	int32 BodyLandsOnIt = 0;
};

/** No Mercy's prop sounds by prop type. */
UCLASS(BlueprintType)
class PRJAKI_API UNMPropSoundsData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Props", meta = (ToolTip = "By No Mercy's prop type, 0 to 25 (a weapon row's Prop Type or Sound Type)."))
	TArray<FNMPropSoundSet> Types;

	static const UNMPropSoundsData* Get();
};

/** The tracks an arena's match music picks from (DA_<Game>_MatchMusic): VPW2's, Def Jam Vendetta's, WrestleMania 2000's. */
UCLASS(BlueprintType)
class PRJAKI_API UNMMatchMusicData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (ToolTip = "The music ids (MUS_<id>) one is picked from at random for a match."))
	TArray<int32> Tracks;

	static const UNMMatchMusicData* VPW2();
	static const UNMMatchMusicData* DefJam();
	static const UNMMatchMusicData* WM2000();
};
