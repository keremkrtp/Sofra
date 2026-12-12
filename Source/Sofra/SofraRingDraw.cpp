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
	if (D->GetTimingRing(At, Frac) && ToScreen(At, S))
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

	// 3. Corba denge yayi: kasigin ustunde; ortasi guvenli (|egim| < 0.7), kenarlar kizarir; isaret kasigin egimi.
	float Tilt = 0.f, Progress = 0.f;
	bool bBig = false;
	if (D->GetBalanceArc(At, Tilt, Progress, bBig) && ToScreen(At, S))
	{
		const float R = (bBig ? 60.f : 46.f) * Scale;
		const float Span = 60.f;
		const float AbsT = FMath::Min(FMath::Abs(Tilt), 1.2f);
		// Yay parcalari: her parca kendi egim degerinin rengini alir.
		const int32 Parts = 12;
		for (int32 P = 0; P < Parts; ++P)
		{
			const float T0 = -1.f + 2.f * P / Parts;
			const float T1 = -1.f + 2.f * (P + 1) / Parts;
			const float Mid = FMath::Abs(0.5f * (T0 + T1));
			FLinearColor C = Mid < 0.7f ? WithAlpha(RingCream, 0.55f) : WithAlpha(FMath::Lerp(RingAmber, RingRed, (Mid - 0.7f) / 0.3f), 0.85f);
			// Isaret kenara yaklastikca butun yay kizarir.
			if (AbsT > 0.6f) { C = FMath::Lerp(C, WithAlpha(RingRed, 0.95f), FMath::Clamp((AbsT - 0.6f) / 0.4f, 0.f, 1.f) * 0.6f); }
			DrawRingArc(S.X, S.Y, R, C, 2.2f * Scale, -90.f + T0 * Span, -90.f + T1 * Span, Scale);
		}
		// Egim isareti: yay ustunde kucuk halka + merkeze dogru kisa cizgi.
		const float Ang = FMath::DegreesToRadians(-90.f + FMath::Clamp(Tilt, -1.1f, 1.1f) * Span);
		const FLinearColor MC = AbsT < 0.5f ? RingCream : (AbsT < 0.8f ? FMath::Lerp(RingCream, RingAmber, (AbsT - 0.5f) / 0.3f) : FMath::Lerp(RingAmber, RingRed, FMath::Min((AbsT - 0.8f) / 0.2f, 1.f)));
		const FVector2D M(S.X + R * FMath::Cos(Ang), S.Y + R * FMath::Sin(Ang));
		DrawRingArc(M.X, M.Y, 5.5f * Scale, WithAlpha(MC, 1.f), 2.6f * Scale, 0.f, 360.f, Scale);
		DrawLine(M.X, M.Y, S.X + (R - 14.f * Scale) * FMath::Cos(Ang), S.Y + (R - 14.f * Scale) * FMath::Sin(Ang), WithAlpha(MC, 0.9f), 2.f * Scale);
		// Agza yolculuk: kasigin cevresinde dolan cember (tepeden saat yonunde).
		DrawRingArc(S.X, S.Y, 12.f * Scale, WithAlpha(RingCream, 0.25f), 1.4f * Scale, 0.f, 360.f, Scale);
		if (Progress > 0.01f) { DrawRingArc(S.X, S.Y, 12.f * Scale, WithAlpha(RingGold, 0.9f), 2.2f * Scale, -90.f, -90.f + 360.f * FMath::Clamp(Progress, 0.f, 1.f), Scale); }
	}
}
