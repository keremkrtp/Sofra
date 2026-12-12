// Yazi tipleri (Crimson Text: basliklar ve kartlar, Lato: menu ve kucuk yazilar) ve final maskesinin goz delikleri.
// Fontlar editor ice aktarmasi olmadan, Content/Sofra/Fonts altindaki ham TTF dosyalarindan calisma aninda yuklenir
// (paketli build'de DefaultGame.ini DirectoriesToAlwaysStageAsNonUFS ile gelir). Yuklenemeyen rol Roboto'ya duser.

#include "SofraGameMode.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "TextureResource.h"

DEFINE_LOG_CATEGORY_STATIC(LogSofra, Log, All);

namespace
{
	// Sira: FontSans, FontSansBold, FontSerif, FontSerifBold.
	const TCHAR* const SofraFontFiles[4] = {
		TEXT("Lato-Regular.ttf"),
		TEXT("Lato-Bold.ttf"),
		TEXT("CrimsonText-Regular.ttf"),
		TEXT("CrimsonText-SemiBold.ttf"),
	};
}

void ASofraHUD::EnsureFonts()
{
	if (bFontsTried || !FSlateApplication::IsInitialized())
	{
		return;
	}
	bFontsTried = true;
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Sofra/Fonts"));
	TSharedRef<FSlateFontCache> FontCache = FSlateApplication::Get().GetRenderer()->GetFontCache();
	int32 Loaded = 0;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FString Path = Dir / SofraFontFiles[Index];
		// Dosya var mi, TrueType/OpenType imzasi dogru mu (bozuk ya da eksik dosya FreeType'a hic verilmez).
		bool bOk = false;
		TArray<uint8> Head;
		TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path));
		if (Reader && Reader->TotalSize() > 1024)
		{
			Head.SetNumUninitialized(4);
			Reader->Serialize(Head.GetData(), 4);
			const uint32 Tag = (uint32(Head[0]) << 24) | (uint32(Head[1]) << 16) | (uint32(Head[2]) << 8) | uint32(Head[3]);
			bOk = Tag == 0x00010000u || Tag == 0x74727565u /*true*/ || Tag == 0x4F54544Fu /*OTTO*/;
		}
		Reader.Reset();
		TSharedPtr<FStandaloneCompositeFont> Font;
		int32 Attributes = 0;
		if (bOk)
		{
			Font = MakeShared<FStandaloneCompositeFont>(FName(SofraFontFiles[Index]), Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			// FreeType yuzu gercekten acildi mi: acilamayan yuzun ozellik kumesi bos doner.
			Attributes = FontCache->GetFontAttributes(Font->DefaultTypeface.Fonts[0].Font).Num();
			bOk = Attributes > 0;
		}
		if (bOk)
		{
			UiFonts[Index] = Font;
			++Loaded;
		}
		else
		{
			UE_LOG(LogSofra, Warning, TEXT("Yazi tipi: %s yuklenemedi, Roboto kullaniliyor (%s)"), SofraFontFiles[Index], *Path);
		}
	}
	UE_LOG(LogSofra, Log, TEXT("Yazi tipi: %d/4 yuklendi (serif=%s+%s, sans=%s+%s)"), Loaded,
		UiFonts[FontSerif].IsValid() ? TEXT("CrimsonText-Regular") : TEXT("Roboto"),
		UiFonts[FontSerifBold].IsValid() ? TEXT("CrimsonText-SemiBold") : TEXT("Roboto"),
		UiFonts[FontSans].IsValid() ? TEXT("Lato-Regular") : TEXT("Roboto"),
		UiFonts[FontSansBold].IsValid() ? TEXT("Lato-Bold") : TEXT("Roboto"));
}

FSlateFontInfo ASofraHUD::MakeFont(int32 FontRole, int32 PointSize)
{
	EnsureFonts();
	const int32 Size = FMath::Max(PointSize, 8);
	if (FontRole >= 0 && FontRole < 4 && UiFonts[FontRole].IsValid())
	{
		return FSlateFontInfo(UiFonts[FontRole], Size);
	}
	const bool bBold = FontRole == FontSansBold || FontRole == FontSerifBold;
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

void ASofraHUD::DrawMaskEyes(float MaskOn)
{
	if (!Canvas)
	{
		return;
	}
	const float Width = Canvas->ClipX;
	const float Height = Canvas->ClipY;
	// Doku ekran oraninda, ~960 sutun: bilinear buyutme + analitik yumusak kenar = basamaksiz kenar.
	const int32 TW = 960;
	const int32 TH = FMath::Clamp(FMath::RoundToInt32(TW * Height / FMath::Max(Width, 1.f)), 64, 1200);
	if (!MaskEyesTex || MaskEyesTex->GetSizeX() != TW || MaskEyesTex->GetSizeY() != TH)
	{
		MaskEyesTex = UTexture2D::CreateTransient(TW, TH, PF_B8G8R8A8);
		if (!MaskEyesTex)
		{
			return;
		}
		MaskEyesTex->SRGB = false;
		MaskEyesTex->Filter = TF_Bilinear;
		MaskEyesTex->AddressX = TA_Clamp;
		MaskEyesTex->AddressY = TA_Clamp;
		MaskEyesTex->UpdateResource();
		MaskEyesBuiltFor = -1.f;
	}
	if (FMath::Abs(MaskEyesBuiltFor - MaskOn) > 0.002f)
	{
		MaskEyesBuiltFor = MaskOn;
		// Eski cizimle ayni yer ve boyut: delik merkezleri ortadan +-%17 genislik, maske yaklastikca kuculur.
		const float CenterX = Width * 0.5f;
		const float CenterY = Height * 0.5f * 0.96f;
		const float EyeX = Width * 0.17f;
		const float RadX = Width * FMath::Lerp(0.34f, 0.115f, MaskOn);
		const float RadY = Height * FMath::Lerp(0.6f, 0.15f, MaskOn) * 1.12f;
		// Kenar yumusakligi 6-10 px (ekran yuksekligiyle).
		const float Feather = FMath::Clamp(8.f * Height / 1080.f, 6.f, 10.f);
		const float PxX = Width / TW;
		const float PxY = Height / TH;

		// Yatik badem: orta cizgi dis uca dogru yukari kalkar, yari yukseklik (1-u^2)^0.8 (uclar sivri).
		struct FCol { bool bIn; float C; float H; float SlopeTop; float SlopeBot; };
		auto Shape = [&](float U, float Sgn, float& C, float& H)
		{
			const float O = U * Sgn;
			C = CenterY - RadY * (0.06f * O + 0.14f * FMath::Square(FMath::Max(O, 0.f)));
			H = RadY * FMath::Pow(FMath::Max(1.f - U * U, 0.f), 0.8f);
		};
		TArray<FCol> Cols[2];
		for (int32 Eye = 0; Eye < 2; ++Eye)
		{
			const float Sgn = Eye == 0 ? -1.f : 1.f;
			const float EyeCX = CenterX + Sgn * EyeX;
			Cols[Eye].SetNum(TW);
			for (int32 X = 0; X < TW; ++X)
			{
				const float PX = (X + 0.5f) * PxX;
				const float U = (PX - EyeCX) / RadX;
				FCol& Col = Cols[Eye][X];
				Col.bIn = FMath::Abs(U) < 1.f;
				float C0, H0, C1, H1, C2, H2;
				Shape(U, Sgn, C0, H0);
				const float E = 0.002f;
				Shape(U - E, Sgn, C1, H1);
				Shape(U + E, Sgn, C2, H2);
				Col.C = C0;
				Col.H = H0;
				const float Dx = 2.f * E * RadX;
				Col.SlopeTop = ((C2 - H2) - (C1 - H1)) / Dx;
				Col.SlopeBot = ((C2 + H2) - (C1 + H1)) / Dx;
			}
		}
		// Uc noktalari (sol/sag uc) once hesaplanir: piksel dongusunde pow yok.
		FVector2f Tips[2][2];
		for (int32 Eye = 0; Eye < 2; ++Eye)
		{
			const float Sgn = Eye == 0 ? -1.f : 1.f;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const float U = Side == 0 ? -1.f : 1.f;
				float C, H;
				Shape(U, Sgn, C, H);
				Tips[Eye][Side] = FVector2f(CenterX + Sgn * EyeX + U * RadX, C);
			}
		}
		auto TipDist = [&](int32 Eye, float PX, float PY)
		{
			const FVector2f& Tip = Tips[Eye][PX < CenterX + (Eye == 0 ? -EyeX : EyeX) ? 0 : 1];
			return FMath::Sqrt(FMath::Square(PX - Tip.X) + FMath::Square(PY - Tip.Y));
		};
		uint8* Data = new uint8[TW * TH * 4];
		for (int32 Y = 0; Y < TH; ++Y)
		{
			const float PY = (Y + 0.5f) * PxY;
			uint8* Row = Data + Y * TW * 4;
			for (int32 X = 0; X < TW; ++X)
			{
				const float PX = (X + 0.5f) * PxX;
				float Dist = BIG_NUMBER;
				for (int32 Eye = 0; Eye < 2; ++Eye)
				{
					const FCol& Col = Cols[Eye][X];
					float D;
					if (Col.bIn)
					{
						const bool bTop = PY < Col.C;
						const float Slope = bTop ? Col.SlopeTop : Col.SlopeBot;
						D = (FMath::Abs(PY - Col.C) - Col.H) / FMath::Sqrt(1.f + Slope * Slope);
						// Sivri uca yakin disarida: uca olan uzaklik daha dogru.
						if (D > 0.f) { D = FMath::Min(D, TipDist(Eye, PX, PY)); }
					}
					else
					{
						D = TipDist(Eye, PX, PY);
					}
					Dist = FMath::Min(Dist, D);
				}
				const float T = FMath::Clamp((Dist + Feather * 0.5f) / Feather, 0.f, 1.f);
				const float A = T * T * (3.f - 2.f * T);
				Row[X * 4 + 0] = 0;
				Row[X * 4 + 1] = 0;
				Row[X * 4 + 2] = 0;
				Row[X * 4 + 3] = static_cast<uint8>(FMath::RoundToInt32(A * 255.f));
			}
		}
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, TW, TH);
		MaskEyesTex->UpdateTextureRegions(0, 1, Region, TW * 4, 4, Data,
			[](uint8* SrcData, const FUpdateTextureRegion2D* Regions)
			{
				delete[] SrcData;
				delete Regions;
			});
	}
	DrawTexture(MaskEyesTex, 0.f, 0.f, Width, Height, 0.f, 0.f, 1.f, 1.f, FLinearColor(1.f, 1.f, 1.f, FMath::Min(MaskOn * 1.6f, 1.f)), BLEND_Translucent);
}
