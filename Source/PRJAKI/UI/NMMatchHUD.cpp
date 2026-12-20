#include "UI/NMMatchHUD.h"

#include "Match/NMMatchGameMode.h"
#include "Wrestler/NMWrestler.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void ANMMatchHUD::DrawHUD()
{
	Super::DrawHUD();
	const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	if (!GM || !Canvas)
	{
		return;
	}
	UFont* Font = GEngine->GetMediumFont();
	const float S = Canvas->ClipY / 1080.f;
	static const bool bDebug = FParse::Param(FCommandLine::Get(), TEXT("NMDebugHUD"));
	for (int32 i = 0; i < 2 && bDebug; ++i)
	{
		const ANMWrestler* W = GM->GetWrestler(i);
		if (!W)
		{
			continue;
		}
		const FString Text = FString::Printf(TEXT("%s\n%s\n%s"), *W->GetDisplayName(),
			*UEnum::GetDisplayValueAsText(W->GetFighterState()).ToString(), *W->LastAction);
		const float X = i == 0 ? 40.f * S : Canvas->ClipX - 420.f * S;
		DrawText(Text, i == 0 ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor(0.4f, 0.8f, 1.f), X, 40.f * S, Font, 1.4f * S);
	}
	if (bShowControls)
	{
		DrawText(TEXT("Stick/D-pad move | A grapple (hold = strong) | X strike (hold = strong, A+X combo) | in grapple: D-pad + A/X = move | RB block | LB pin | B run (hold B on a diagonal run into a corner, or B + diagonal at a corner = climb; release to dive, Y / RB climbs down) | Y ring in/out | RT weapon | R-stick flick taunt (full spirit = SPECIAL; then strong grapple + R-stick = special)"),
			FLinearColor(1.f, 1.f, 1.f, 0.6f), 40.f * S, 8.f * S, Font, 0.9f * S);
	}
}
