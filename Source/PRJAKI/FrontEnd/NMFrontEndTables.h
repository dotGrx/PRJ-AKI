// King of the Ring's and Pay Per View's tables in the shape No Mercy's code reads them, rebuilt when their assets change.
#pragma once

#include "CoreMinimal.h"

/** kind: 0 / 1 across in the left / right half, 2 / 3 down */
struct FNMKotrLine
{
	int16 X0 = 0, Y0 = 0, X1 = 0, Y1 = 0;
	uint8 Kind = 0, Width = 0;
};

struct FNMKotrTables
{
	/** {A, B, next, page}; A / B -1 = a winner still to come; next 0 = the final, else bit 7 = side B. */
	int8 Template[17][15][4];
	int16 Pos[17][15][6];
	bool HasPos[17][15];
	TArray<FNMKotrLine> LinesL[9];
	TArray<FNMKotrLine> LinesR[9];
	int8 LineBase[2][8][2];
	int8 LineWidth[4][5][8][2];
	uint8 LineShade[2][8];
	/** by time limit index (0 = none, counted as 60) */
	uint8 SimMinutes[6];
	uint8 SimMethods[9];
	int16 PageScroll[7];
	int16 MarkPos[4][2];
	int16 FinalLogoX[7][10];

	FNMKotrTables();
};

struct FNMPpvTables
{
	int32 KindWord[17];
	uint16 ButtonSet[17][3];
	int16 Shape18[13][4];
	int16 Shape21[4][4];
	int16 Shape39[6][4];
	int16 Shape3A[4][4];
	int16 Shape3B[4][4];
	int16 Shape49[4][4];
	ANSICHAR Grid[6][32];
	uint8 Entry[2][3];
	int32 SpaceAdvance[3];

	FNMPpvTables();
};

const FNMKotrTables& NMKotrTables();
const FNMPpvTables& NMPpvTables();
