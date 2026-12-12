// El isi geri bildirim halkalari (ortak sistem): zaman halkasi, sonuc efektleri, pop'lar, corba denge yayi.
// Kural yazilmaz: halka yalniz "simdi, su kadar vaktin var" ve "oldu / olmadi" der. Yazi, rakam, ok yok.

#include "SofraGameMode.h"
#include "SofraDirector.h"
#include "Engine/Canvas.h"

namespace
{
	const FLinearColor RingCream(FColor(0xF3, 0xE6, 0xCF));
	const FLinearColor RingAmber(FColor(0xD8, 0xA3, 0x76));
	const FLinearColor RingRed(0.86f, 0.13f, 0.08f, 1.f);
	const FLinearColor RingGold(1.f, 0.80f, 0.36f, 1.f);

	FLinearColor WithAlpha(FLinearColor C, float A) { C.A = FMath::Clamp(A, 0.f, 1.f); return C; }
}

void ASofraHUD::DrawRingArc(float X, float Y, float Radius, const FLinearColor& Color, float Thick, float StartDeg, float EndDeg, float Scale)
{
	// Once koyu ince kontur (mum isiginda kaybolmasin), ustune renkli cizgi.
	const int32 Segments = FMath::Clamp(FMath::RoundToInt32(FMath::Abs(EndDeg - StartDeg) / 7.5f), 3, 64);
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const FLinearColor C = Pass == 0 ? FLinearColor(0.05f, 0.03f, 0.02f, 0.55f * Color.A) : Color;
		const float T = Pass == 0 ? Thick * 1.5f + 1.2f * Scale : Thick * 1.5f;
		for (int32 I = 0; I < Segments; ++I)
		{
			const float A = FMath::DegreesToRadians(FMath::Lerp(StartDeg, EndDeg, static_cast<float>(I) / Segments));
			const float B = FMath::DegreesToRadians(FMath::Lerp(StartDeg, EndDeg, static_cast<float>(I + 1) / Segments));
			DrawLine(X + Radius * FMath::Cos(A), Y + Radius * FMath::Sin(A), X + Radius * FMath::Cos(B), Y + Radius * FMath::Sin(B), C, T);
		}
	}
}

void ASofraHUD::DrawTaskRings(const ASofraDirector* D, float Scale)
{
	if (!D || !Canvas) { return; }
	const float Now = D->GetRingNow();
	auto ToScreen = [this](const FVector& World, FVector2D& Out) -> bool
	{
		const FVector P = Project(World, false);
		if (P.Z <= 0.f) { return false; }
		Out = FVector2D(P.X, P.Y);
		return Out.X > -200.f && Out.Y > -200.f && Out.X < Canvas->ClipX + 200.f && Out.Y < Canvas->ClipY + 200.f;
	};
	const float Inner = 14.f * Scale;
	const float Outer = 55.f * Scale;

	// 1. Zaman halkasi: dis halka ic hedef cembere dogru daralir; krem -> kehribar -> kirmizi, son %30 atar.
	FVector At;
	float Frac = 0.f;
	FVector2D S;
	if (!D->IsBalanceArcOn() && D->GetTimingRing(At, Frac) && ToScreen(At, S))
	{
		const FLinearColor Col = Frac < 0.5f ? FMath::Lerp(RingCream, RingAmber, Frac / 0.5f) : FMath::Lerp(RingAmber, RingRed, (Frac - 0.5f) / 0.5f);
		const float Beat = Frac > 0.7f ? 0.5f + 0.5f * FMath::Sin(Now * 18.f) : 0.f;
		const float R = FMath::Lerp(Outer, Inner, Frac) + Beat * 1.5f * Scale;
		DrawRingArc(S.X, S.Y, Inner, WithAlpha(RingCream, 0.85f), 1.6f * Scale, 0.f, 360.f, Scale);
		DrawRingArc(S.X, S.Y, R, WithAlpha(Col, 0.95f), (2.4f + Beat * 1.2f) * Scale, 0.f, 360.f, Scale);
	}

	// 2. Sonuc efektleri ve pop'lar.
	for (const FSofraRingFx& Fx : D->GetRingFx())
	{
		const float Age = Now - Fx.T0;
		if (Age < 0.f || Age > 0.6f || !ToScreen(Fx.At, S)) { continue; }
		if (Fx.Kind == 1)
		{
			// Basari: altin halka disari genisleyip solar.
			const float A = Age / 0.3f;
			if (A > 1.f) { continue; }
			DrawRingArc(S.X, S.Y, Inner * (1.3f + 1.6f * A), WithAlpha(RingGold, 1.f - A), (3.2f - 1.5f * A) * Scale, 0.f, 360.f, Scale);
			DrawRingArc(S.X, S.Y, Inner * 0.7f, WithAlpha(RingGold, 0.8f * (1.f - A)), 2.f * Scale, 0.f, 360.f, Scale);
		}
		else if (Fx.Kind == 2)
		{
			// Hata: kirmizi halka 0.25 sn titrer, sonra parcalanip disari dagilir.
			const float R = Inner * 1.5f;
			if (Age < 0.25f)
			{
				const float Shake = 3.f * Scale * FMath::Sin(Age * 95.f);
				DrawRingArc(S.X + Shake, S.Y, R, WithAlpha(RingRed, 1.f), 3.f * Scale, 0.f, 360.f, Scale);
			}
			else
			{
				const float B = (Age - 0.25f) / 0.3f;
				if (B > 1.f) { continue; }
				for (int32 P = 0; P < 8; ++P)
				{
					const float Mid = P * 45.f + 10.f * B;
					const FVector2D Off = FVector2D(FMath::Cos(FMath::DegreesToRadians(Mid)), FMath::Sin(FMath::DegreesToRadians(Mid))) * 18.f * Scale * B;
					DrawRingArc(S.X + Off.X, S.Y + Off.Y, R + 6.f * Scale * B, WithAlpha(RingRed, 1.f - B), 3.f * Scale, Mid - 14.f, Mid + 14.f, Scale);
				}
			}
		}
		else if (Fx.Kind == 3)
		{
			// Uyari: kehribar titreme, kirilmaz.
			const float A = Age / 0.4f;
			if (A > 1.f) { continue; }
			const float Shake = 2.5f * Scale * FMath::Sin(Age * 80.f) * (1.f - A);
			DrawRingArc(S.X + Shake, S.Y, Inner * 1.5f, WithAlpha(RingAmber, 1.f - A * A), 2.8f * Scale, 0.f, 360.f, Scale);
		}
		else if (Fx.Kind == 4)
		{
			// Bos tik: kucuk gri pop.
			const float A = Age / 0.3f;
			if (A > 1.f) { continue; }
			DrawRingArc(S.X, S.Y, FMath::Lerp(8.f, 18.f, A) * Scale, FLinearColor(0.78f, 0.76f, 0.72f, 0.75f * (1.f - A)), 1.8f * Scale, 0.f, 360.f, Scale);
		}
		else if (Fx.Kind == 5)
		{
			// Dalga: sirasi gelen misafirin ekmeginde kucuk, sonuk halka yanip soner (daralmaz).
			const float A = Age / 0.55f;
			if (A > 1.f) { continue; }
			DrawRingArc(S.X, S.Y, 10.f * Scale, WithAlpha(RingCream, 0.6f * FMath::Sin(PI * A)), 1.6f * Scale, 0.f, 360.f, Scale);
		}
	}

	// 3. Denge yayi (corba: yatay). Buyuk ve kalin; kasik goruluyorken hemen ustunde, kasik agza giderken
	//    ekranin alt-ortasinda sabit (yumusak gecis). Isaret kasigin egimiyle AYNI yone kayar.
	//    Ilerleme (agza yolculuk) yayin altinda dolan ince cizgi.
	float Tilt = 0.f, Progress = 0.f;
	bool bBig = false;
	static FVector2D ArcApex(0.f, 0.f);
	static double ArcSeen = -10.0;
	if (D->GetBalanceArc(At, Tilt, Progress, bBig))
	{
		const double NowReal = FPlatformTime::Seconds();
		const float Dt = FMath::Clamp(static_cast<float>(NowReal - ArcSeen), 0.f, 0.1f);
		const float R = (bBig ? 185.f : 170.f) * Scale;
		const float Span = 52.f;
		const FVector2D Fixed(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.60f);
		FVector2D Target = Fixed;
		if (Progress < 0.35f && ToScreen(At, S) && S.Y > Canvas->ClipY * 0.25f && S.Y < Canvas->ClipY * 0.92f)
		{
			// Yayin tepesi kasigin hemen ustunde; yay ekrandan tasmasin.
			Target = FVector2D(FMath::Clamp(S.X, R, Canvas->ClipX - R), FMath::Max(S.Y - 100.f * Scale, 20.f * Scale));
		}
		if (NowReal - ArcSeen > 0.4) { ArcApex = Target; }
		else { ArcApex = FMath::Lerp(ArcApex, Target, 1.f - FMath::Exp(-7.f * Dt)); }
		ArcSeen = NowReal;
		const FVector2D C0(ArcApex.X, ArcApex.Y + R);
		const float AbsT = FMath::Min(FMath::Abs(Tilt), 1.2f);
		const float Glow = AbsT > 0.6f ? FMath::Clamp((AbsT - 0.6f) / 0.4f, 0.f, 1.f) : 0.f;
		// Yay: ortada genis acik dilim (guvenli), kenarlar kehribar -> kirmizi.
		const int32 Parts = 20;
		for (int32 P = 0; P < Parts; ++P)
		{
			const float T0 = -1.f + 2.f * P / Parts;
			const float T1 = -1.f + 2.f * (P + 1) / Parts;
			const float Mid = FMath::Abs(0.5f * (T0 + T1));
			const bool bSafe = Mid < 0.6f;
			FLinearColor Col = bSafe ? WithAlpha(RingCream, 0.75f) : WithAlpha(FMath::Lerp(RingAmber, RingRed, FMath::Clamp((Mid - 0.6f) / 0.3f, 0.f, 1.f)), 0.95f);
			if (Glow > 0.f) { Col = FMath::Lerp(Col, WithAlpha(RingRed, 1.f), Glow * (bSafe ? 0.45f : 0.2f)); }
			DrawRingArc(C0.X, C0.Y, R, Col, (bSafe ? 5.5f : 4.f) * Scale, -90.f + T0 * Span, -90.f + T1 * Span, Scale);
		}
		// Egim isareti: yay uzerinde buyuk dolu damla + merkeze dogru kalin cizgi.
		const float Ang = FMath::DegreesToRadians(-90.f + FMath::Clamp(Tilt, -1.1f, 1.1f) * Span);
		const FLinearColor MC = AbsT < 0.5f ? RingCream : (AbsT < 0.8f ? FMath::Lerp(RingCream, RingAmber, (AbsT - 0.5f) / 0.3f) : FMath::Lerp(RingAmber, RingRed, FMath::Min((AbsT - 0.8f) / 0.2f, 1.f)));
		const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
		const FVector2D M = C0 + Dir * R;
		DrawLine(M.X - Dir.X * 6.f * Scale, M.Y - Dir.Y * 6.f * Scale, M.X - Dir.X * 46.f * Scale, M.Y - Dir.Y * 46.f * Scale, FLinearColor(0.05f, 0.03f, 0.02f, 0.6f), 8.f * Scale);
		DrawLine(M.X - Dir.X * 6.f * Scale, M.Y - Dir.Y * 6.f * Scale, M.X - Dir.X * 44.f * Scale, M.Y - Dir.Y * 44.f * Scale, WithAlpha(MC, 1.f), 4.5f * Scale);
		for (float Rr = 3.f; Rr <= 11.f; Rr += 2.5f) { DrawRingArc(M.X, M.Y, Rr * Scale, WithAlpha(MC, 1.f), 2.f * Scale, 0.f, 360.f, Scale); }
		// Ilerleme: yayin uclari arasinda, altta ince cizgi soldan saga dolar.
		const float EndA = FMath::DegreesToRadians(-90.f + Span);
		const float LineY = C0.Y + R * FMath::Sin(EndA) + 22.f * Scale;
		const float HalfW = R * FMath::Cos(EndA) * 0.8f;
		DrawLine(C0.X - HalfW, LineY, C0.X + HalfW, LineY, FLinearColor(0.05f, 0.03f, 0.02f, 0.55f), 5.f * Scale);
		DrawLine(C0.X - HalfW, LineY, C0.X + HalfW, LineY, WithAlpha(RingCream, 0.3f), 2.f * Scale);
		if (Progress > 0.01f) { DrawLine(C0.X - HalfW, LineY, C0.X - HalfW + 2.f * HalfW * FMath::Clamp(Progress, 0.f, 1.f), LineY, WithAlpha(RingGold, 0.95f), 3.5f * Scale); }
	}
	// 4. Kadeh dikey gostergesi (corba yayinin dikeyi): kadehin yaninda cubuk; yaslinin isareti altin cizgi,
	//    hemen altinda krem kalin bant (dogru yer), ustu kirmizi; oyuncu isareti buyuk; ilerleme yaninda dolan cizgi.
	float GE = 0.f, GP = 0.f, GB = 0.f, GPr = 0.f;
	bool bGGood = false, bGAbove = false;
	if (D->GetGobletGauge(At, GE, GP, GB, GPr, bGGood, bGAbove) && ToScreen(At, S))
	{
		const float Hh = 240.f * Scale;
		const float X = FMath::Clamp(S.X + (S.X > Canvas->ClipX * 0.5f ? -95.f : 95.f) * Scale, 50.f * Scale, Canvas->ClipX - 50.f * Scale);
		const float Y0 = FMath::Clamp(S.Y + Hh * 0.45f, Hh + 24.f * Scale, Canvas->ClipY - 24.f * Scale);
		auto YOf = [Y0, Hh](float V) { return Y0 - FMath::Clamp(V, 0.f, 1.f) * Hh; };
		const FLinearColor Dark(0.05f, 0.03f, 0.02f, 0.6f);
		DrawLine(X, Y0, X, Y0 - Hh, Dark, 11.f * Scale);
		DrawLine(X, Y0, X, Y0 - Hh, WithAlpha(RingCream, 0.25f), 3.f * Scale);
		DrawLine(X, YOf(GE), X, Y0 - Hh, WithAlpha(RingRed, 0.6f), 5.f * Scale);
		DrawLine(X, YOf(GE), X, YOf(GE - GB), WithAlpha(RingCream, 0.9f), 9.f * Scale);
		DrawLine(X - 18.f * Scale, YOf(GE), X + 18.f * Scale, YOf(GE), WithAlpha(RingGold, 1.f), 4.f * Scale);
		const FLinearColor PCol = bGAbove ? RingRed : (bGGood ? RingGold : RingAmber);
		const float PY = YOf(GP);
		DrawLine(X - 26.f * Scale, PY, X + 26.f * Scale, PY, Dark, 9.f * Scale);
		DrawLine(X - 24.f * Scale, PY, X + 24.f * Scale, PY, WithAlpha(PCol, 1.f), 5.f * Scale);
		for (float Rr = 3.f; Rr <= 10.f; Rr += 2.5f) { DrawRingArc(X, PY, Rr * Scale, WithAlpha(PCol, 1.f), 2.f * Scale, 0.f, 360.f, Scale); }
		DrawLine(X + 34.f * Scale, Y0, X + 34.f * Scale, Y0 - Hh, Dark, 5.f * Scale);
		if (GPr > 0.01f) { DrawLine(X + 34.f * Scale, Y0, X + 34.f * Scale, Y0 - Hh * GPr, WithAlpha(RingGold, 0.95f), 3.5f * Scale); }
	}
}
