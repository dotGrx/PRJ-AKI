#include "FrontEnd/NMFrontEndTables.h"
#include "FrontEnd/NMKotrBracketData.h"
#include "FrontEnd/NMMenuRoomData.h"
#include "FrontEnd/NMPpvLayoutData.h"

#include "Core/NMPaths.h"

FNMKotrTables::FNMKotrTables()
{
	for (int32 N = 0; N < 17; ++N)
	{
		for (int32 M = 0; M < 15; ++M)
		{
			Template[N][M][0] = Template[N][M][1] = -1;
			Template[N][M][2] = Template[N][M][3] = 0;
			FMemory::Memzero(Pos[N][M]);
			HasPos[N][M] = false;
		}
	}
	FMemory::Memzero(LineBase);
	FMemory::Memzero(LineWidth);
	FMemory::Memzero(LineShade);
	FMemory::Memzero(SimMinutes);
	FMemory::Memzero(SimMethods);
	FMemory::Memzero(PageScroll);
	FMemory::Memzero(MarkPos);
	FMemory::Memzero(FinalLogoX);
}

const FNMKotrTables& NMKotrTables()
{
	static TNMTableCache<FNMKotrTables> Cache;
	return Cache.Get([](FNMKotrTables& T)
	{
		const UNMKotrBracketData* D = UNMKotrBracketData::Get();
		if (!D)
		{
			return;
		}
		for (const FNMKotrBracket& B : D->Brackets)
		{
			if (B.Entrants < 0 || B.Entrants > 16)
			{
				continue;
			}
			for (int32 M = 0; M < B.Matches.Num() && M < 15; ++M)
			{
				const FNMKotrBracketMatch& X = B.Matches[M];
				int8* Tp = T.Template[B.Entrants][M];
				Tp[0] = int8(X.FirstEntrant);
				Tp[1] = int8(X.SecondEntrant);
				// the winner's next match: 0 for the final, else the match | 0x80 for its second side
				Tp[2] = int8(uint8(X.WinnerGoesTo < 0 ? 0 : (X.WinnerGoesTo & 0x7F) | (X.bWinnerTakesSecondSide ? 0x80 : 0)));
				Tp[3] = int8(X.Page);
				T.HasPos[B.Entrants][M] = X.bHasPlaces;
				if (X.bHasPlaces)
				{
					int16* P = T.Pos[B.Entrants][M];
					P[0] = int16(X.FirstPlace.X); P[1] = int16(X.FirstPlace.Y);
					P[2] = int16(X.SecondPlace.X); P[3] = int16(X.SecondPlace.Y);
					P[4] = int16(X.WinnerPlace.X); P[5] = int16(X.WinnerPlace.Y);
				}
			}
		}
		const auto Lines = [](const TArray<FNMKotrHalfLines>& From, TArray<FNMKotrLine>* To)
		{
			for (const FNMKotrHalfLines& H : From)
			{
				if (H.Entrants < 0 || H.Entrants > 8)
				{
					continue;
				}
				for (const FNMKotrTreeLine& L : H.Lines)
				{
					FNMKotrLine& Out = To[H.Entrants].AddDefaulted_GetRef();
					Out.X0 = int16(L.Start.X); Out.Y0 = int16(L.Start.Y);
					Out.X1 = int16(L.End.X); Out.Y1 = int16(L.End.Y);
					Out.Kind = uint8(L.Kind);
					Out.Width = uint8(L.Joint);
				}
			}
		};
		Lines(D->LeftLines, T.LinesL);
		Lines(D->RightLines, T.LinesR);
		for (int32 K = 0; K < 2 && K < D->LineCorners.Num(); ++K)
		{
			for (int32 V = 0; V < 8 && V < D->LineCorners[K].Corners.Num(); ++V)
			{
				T.LineBase[K][V][0] = int8(D->LineCorners[K].Corners[V].X);
				T.LineBase[K][V][1] = int8(D->LineCorners[K].Corners[V].Y);
			}
		}
		for (int32 K = 0; K < 4 && K < D->LineJoints.Num(); ++K)
		{
			for (int32 W = 0; W < 5 && W < D->LineJoints[K].Joints.Num(); ++W)
			{
				const TArray<FIntPoint>& C = D->LineJoints[K].Joints[W].Corners;
				for (int32 V = 0; V < 8 && V < C.Num(); ++V)
				{
					T.LineWidth[K][W][V][0] = int8(C[V].X);
					T.LineWidth[K][W][V][1] = int8(C[V].Y);
				}
			}
		}
		for (int32 V = 0; V < 8; ++V)
		{
			T.LineShade[0][V] = D->AcrossShades.IsValidIndex(V) ? uint8(D->AcrossShades[V]) : 0;
			T.LineShade[1][V] = D->DownShades.IsValidIndex(V) ? uint8(D->DownShades[V]) : 0;
		}
		for (int32 I = 0; I < 6 && I < D->SkipMinutes.Num(); ++I)
		{
			T.SimMinutes[I] = uint8(D->SkipMinutes[I]);
		}
		for (int32 I = 0; I < 9 && I < D->SkipMethods.Num(); ++I)
		{
			T.SimMethods[I] = uint8(D->SkipMethods[I]);
		}
		for (int32 I = 0; I < 7 && I < D->PageScroll.Num(); ++I)
		{
			T.PageScroll[I] = int16(D->PageScroll[I]);
		}
		for (int32 I = 0; I < 4 && I < D->BannerMarks.Num(); ++I)
		{
			T.MarkPos[I][0] = int16(D->BannerMarks[I].X);
			T.MarkPos[I][1] = int16(D->BannerMarks[I].Y);
		}
		for (const FNMKotrTitleLogo& L : D->TitleFinalLogo)
		{
			const int32 B = int32(L.Title);
			for (int32 A = 0; B < 7 && A < 10 && A < L.LeftByArena.Num(); ++A)
			{
				T.FinalLogoX[B][A] = int16(L.LeftByArena[A]);
			}
		}
	});
}

FNMPpvTables::FNMPpvTables()
{
	FMemory::Memzero(*this);
}

const FNMPpvTables& NMPpvTables()
{
	static TNMTableCache<FNMPpvTables> Cache;
	return Cache.Get([](FNMPpvTables& T)
	{
		const UNMPpvLayoutData* D = UNMPpvLayoutData::Get();
		if (!D)
		{
			return;
		}
		for (int32 K = 0; K < 17 && K < D->MatchKinds.Num(); ++K)
		{
			T.KindWord[K] = D->MatchKinds[K].Parts;
		}
		for (int32 S = 0; S < 17 && S < D->ButtonSets.Num(); ++S)
		{
			for (int32 I = 0; I < 3 && I < D->ButtonSets[S].Buttons.Num(); ++I)
			{
				T.ButtonSet[S][I] = uint16(UNMPpvLayoutData::ButtonId(D->ButtonSets[S].Buttons[I]));
			}
		}
		const auto Shape = [](const TArray<FNMPpvShapePoint>& From, int16 (*To)[4], int32 Max)
		{
			for (int32 I = 0; I < Max && I < From.Num(); ++I)
			{
				To[I][0] = int16(From[I].Position.X);
				To[I][1] = int16(From[I].Position.Y);
				To[I][2] = int16(From[I].Texel.X);
				To[I][3] = int16(From[I].Texel.Y);
			}
		};
		Shape(D->SetupRowShape, T.Shape18, 13);
		Shape(D->CardPanelShape, T.Shape21, 4);
		Shape(D->KeyboardGridShape, T.Shape39, 6);
		Shape(D->KeyboardLineShape, T.Shape3A, 4);
		Shape(D->KeyboardButtonsShape, T.Shape3B, 4);
		Shape(D->CardButtonsShape, T.Shape49, 4);
		for (int32 R = 0; R < 6 && R < D->KeyboardRows.Num(); ++R)
		{
			const FString& S = D->KeyboardRows[R];
			for (int32 C = 0; C < S.Len() && C < 31; ++C)
			{
				T.Grid[R][C] = ANSICHAR(S[C]);
			}
		}
		T.Entry[0][1] = uint8(D->EventNameLength);
		T.Entry[1][1] = uint8(D->PlaceNameLength);
		T.SpaceAdvance[0] = D->SmallFontSpace;
		T.SpaceAdvance[1] = D->BigFontSpace;
		T.SpaceAdvance[2] = D->KeyboardFontSpace;
	});
}

const UNMKotrBracketData* UNMKotrBracketData::Get()
{
	return Cast<UNMKotrBracketData>(LoadResident(NMPaths::KotrBracketData, StaticClass()));
}

const UNMPpvLayoutData* UNMPpvLayoutData::Get()
{
	return Cast<UNMPpvLayoutData>(LoadResident(NMPaths::PpvLayoutData, StaticClass()));
}

int32 UNMPpvLayoutData::ButtonId(ENMMenuButton B)
{
	// D_8014FE54
	static const int32 Ids[] = { 0, 0x61A, 0x619, 0x61B, 0x61C, 0x61E, 0x61F, 0x622, 0x623, 0x624, 0x625, 0x628, 0x633, 0x641, 0x642, 0x643 };
	const int32 I = int32(B);
	return I >= 0 && I < UE_ARRAY_COUNT(Ids) ? Ids[I] : 0;
}

const UNMMenuRoomData* UNMMenuRoomData::Get()
{
	return Cast<UNMMenuRoomData>(LoadResident(NMPaths::MenuRoomCamera, StaticClass()));
}

FVector UNMMenuRoomData::Eye(ENMMenuRoomView V) const
{
	switch (V)
	{
	case ENMMenuRoomView::MultiPlay: return MultiPlay;
	case ENMMenuRoomView::SinglePlay: return SinglePlay;
	case ENMMenuRoomView::Commissioner: return Commissioner;
	default: return OffRoom;
	}
}
