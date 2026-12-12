#include "SofraGameMode.h"
#include "SofraDirector.h"
#include "SofraInteractable.h"
#include "SofraPlayerPawn.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TextureResource.h"

ASofraGameMode::ASofraGameMode()
{
	DefaultPawnClass = ASofraPlayerPawn::StaticClass();
	HUDClass = ASofraHUD::StaticClass();
}

void ASofraGameMode::StartPlay()
{
	// Sahne sorumlusunun haritasinda yonetmen zaten vardir; bos haritada test sahnesi kurulur.
	if (!ASofraDirector::Get(this))
	{
		SofraTestScene::Build(GetWorld());
	}
	Super::StartPlay();
}

void ASofraHUD::EnsureVignette()
{
	if (Vignette)
	{
		return;
	}
	const int32 Size = 128;
	Vignette = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	if (!Vignette || !Vignette->GetPlatformData() || Vignette->GetPlatformData()->Mips.Num() == 0)
	{
		Vignette = nullptr;
		return;
	}
	Vignette->SRGB = false;
	Vignette->AddressX = TA_Clamp;
	Vignette->AddressY = TA_Clamp;
	FTexture2DMipMap& Mip = Vignette->GetPlatformData()->Mips[0];
	uint8* Pixels = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			// Ortada saydam, kenarlarda ve koselerde opak.
			const float DX = (X + 0.5f) / Size * 2.f - 1.f;
			const float DY = (Y + 0.5f) / Size * 2.f - 1.f;
			const float Radius = FMath::Sqrt(DX * DX + DY * DY);
			const float Alpha = FMath::Pow(FMath::Clamp((Radius - 0.5f) / 0.75f, 0.f, 1.f), 1.4f);
			uint8* Pixel = Pixels + (Y * Size + X) * 4;
			Pixel[0] = 255;
			Pixel[1] = 255;
			Pixel[2] = 255;
			Pixel[3] = static_cast<uint8>(FMath::RoundToInt(Alpha * 255.f));
		}
	}
	Mip.BulkData.Unlock();
	Vignette->UpdateResource();
}

void ASofraHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}

	if (!Director.IsValid())
	{
		Director = ASofraDirector::Get(this);
	}
	const ASofraDirector* D = Director.Get();
	const bool bPaused = D && D->IsPaused();
	const bool bTitle = D && D->IsTitleScreen();
	if (D && D->IsMenuOpen())
	{
		UpdateMenuMouseHover(Director.Get());
	}
	else
	{
		MenuHitRows.Reset();
		bHasMenuMouse = false;
	}
	const ASofraPlayerPawn* Pawn = Cast<ASofraPlayerPawn>(GetOwningPawn());
	const float Width = Canvas->ClipX;
	const float Height = Canvas->ClipY;
	const float Scale = FMath::Max(Height / 720.f, 1.f);

	// Kenar efektleri: maskeli yaklasinca kararma, ihlalde kizarma.
	EnsureVignette();
	if (Vignette && D)
	{
		const float Dread = D->GetDread();
		if (Dread > 0.01f)
		{
			DrawTexture(Vignette, 0.f, 0.f, Width, Height, 0.f, 0.f, 1.f, 1.f, FLinearColor(0.f, 0.f, 0.f, FMath::Min(Dread, 1.f)));
		}
		const float Hurt = D->GetHurt();
		if (Hurt > 0.01f)
		{
			DrawTexture(Vignette, 0.f, 0.f, Width, Height, 0.f, 0.f, 1.f, 1.f, FLinearColor(0.f, 0.f, 0.f, 0.7f * Hurt));
			DrawTexture(Vignette, 0.f, 0.f, Width, Height, 0.f, 0.f, 1.f, 1.f, FLinearColor(0.7f, 0.f, 0.f, 0.85f * Hurt));
		}
	}

	// Nisangah: nokta; tiklaninca bir sey olacaksa halka. Duraklatma acikken gizlenir.
	const ASofraInteractable* Focus = Pawn ? Pawn->GetFocus() : nullptr;
	const bool bRing = D ? D->WantsRing(Focus) : Focus != nullptr;
	const float CenterX = Width * 0.5f;
	const float CenterY = Height * 0.5f;
	// Acilis sahnesi / final aynasi: nisangah, ipucu ve halkalar gizli.
	const bool bCutscene = D && D->IsCutsceneActive();
	if (!bPaused && !bTitle && !bCutscene) { DrawTaskRings(D, Scale); }
	// Parlak mum isiginda kaybolmasin: once koyu kalin cizgi, ustune ince acik renk.
	// Zaman halkasi / denge yayi gorunurken nisangah gizli (halka ile ust uste binmesin).
	const bool bRingTask = D && D->IsRingTaskOn();
	if (!bPaused && !bTitle && !bCutscene && !bRingTask && !DrawUiAim(D, bRing))
	{
		if (bRing)
		{
			const float Radius = 17.f * Scale;
			const int32 Segments = 32;
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				const FLinearColor Color = Pass == 0 ? FLinearColor(0.f, 0.f, 0.f, 0.9f) : FLinearColor(1.f, 0.93f, 0.7f, 1.f);
				const float Thick = (Pass == 0 ? 6.f : 2.5f) * Scale;
				for (int32 Index = 0; Index < Segments; ++Index)
				{
					const float A = 2.f * PI * Index / Segments;
					const float B = 2.f * PI * (Index + 1) / Segments;
					DrawLine(CenterX + Radius * FMath::Cos(A), CenterY + Radius * FMath::Sin(A), CenterX + Radius * FMath::Cos(B), CenterY + Radius * FMath::Sin(B), Color, Thick);
				}
			}
		}
		const float Dot = (bRing ? 5.f : 4.f) * Scale;
		const float DotOut = Dot + 4.f * Scale;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.9f), CenterX - DotOut * 0.5f, CenterY - DotOut * 0.5f, DotOut, DotOut);
		DrawRect(FLinearColor(1.f, 0.96f, 0.82f, 1.f), CenterX - Dot * 0.5f, CenterY - Dot * 0.5f, Dot, Dot);
	}

	// Final: maske yuze gelir. Ekran kararir, iki goz deligi kalir (kareli izgara: delik disi siyah).
	const float MaskOn = D ? D->GetMaskOn() : 0.f;
	if (MaskOn > 0.01f && !FParse::Param(FCommandLine::Get(), TEXT("SofraOldMaskEyes")))
	{
		// Yatik badem iki delik, yumusak kenarli alfa dokusu (SofraFonts.cpp).
		DrawMaskEyes(MaskOn);
	}
	else if (MaskOn > 0.01f)
	{
		// Eski cizim (karsilastirma icin): satir satir, her satirda iki delik araligi acik kalir.
		const int32 Rows = 240;
		const float RowH = Height / Rows;
		// Delikler maske yaklastikca kuculur.
		const float EyeX = Width * 0.17f;
		const float RadX = Width * FMath::Lerp(0.34f, 0.115f, MaskOn);
		const float RadY = Height * FMath::Lerp(0.6f, 0.15f, MaskOn);
		const FLinearColor Black(0.f, 0.f, 0.f, FMath::Min(MaskOn * 1.6f, 1.f));
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const float Y = ((Row + 0.5f) * RowH - CenterY * 0.96f) / RadY;
			const float Top = Row * RowH;
			if (FMath::Abs(Y) >= 1.f) { DrawRect(Black, 0.f, Top, Width, RowH + 0.5f); continue; }
			const float Half = RadX * FMath::Sqrt(1.f - Y * Y);
			const float L1 = CenterX - EyeX - Half;
			const float R1 = CenterX - EyeX + Half;
			const float L2 = CenterX + EyeX - Half;
			const float R2 = CenterX + EyeX + Half;
			if (L1 > 0.f) { DrawRect(Black, 0.f, Top, L1, RowH + 0.5f); }
			if (L2 > R1) { DrawRect(Black, R1, Top, L2 - R1, RowH + 0.5f); }
			if (R2 < Width) { DrawRect(Black, R2, Top, Width - R2, RowH + 0.5f); }
		}
	}

	// Ilk servis kontrol satiri: sahne ustunde, kararmanin altinda; duraklatma ve acilis ekraninda gizli.
	const float HintAlpha = (!bPaused && !bTitle && !bCutscene && D) ? D->GetControlsHintAlpha() : 0.f;
	if (HintAlpha > 0.01f)
	{
		const float TextScale = Height / 720.f;
		const float PillW = 760.f * TextScale;
		const float PillH = 30.f * TextScale;
		const float PillY = Height * 0.955f;
		DrawRect(FLinearColor(FLinearColor(FColor(0x19, 0x13, 0x14)).R, FLinearColor(FColor(0x19, 0x13, 0x14)).G, FLinearColor(FColor(0x19, 0x13, 0x14)).B, 0.6f * HintAlpha), CenterX - PillW * 0.5f, PillY - PillH * 0.5f, PillW, PillH);
		DrawMenuText(
			*D->GetControlsHintText(),
			CenterX, PillY, FMath::RoundToInt32(13.f * TextScale), FLinearColor(FColor(0xF3, 0xE6, 0xCF)) * FLinearColor(1.f, 1.f, 1.f, 0.9f * HintAlpha), 0, false, true);
	}

	if (bTitle)
	{
		DrawTitleMenu(D);
	}

	// Servis arasi ve acilis gecisi: ekran kararir, yeni servisle acilir.
	const float Fade = D ? D->GetFade() : 0.f;
	if (Fade > 0.004f)
	{
		DrawRect(FLinearColor(0.f, 0.f, 0.f, FMath::Min(Fade, 1.f)), 0.f, 0.f, Width, Height);
	}

	// Yazili kartlar (acilis, servis basligi, yanma, kapanis, jenerik): siyah zemin ustune acik renk, ortali.
	// Oyun sonu ekrani jenerik kartinin yerini alir (ekip adlari orada, dugmenin altinda).
	const float CardAlpha = (D && !D->IsCreditsScreen()) ? D->GetCardAlpha() : 0.f;
	if (CardAlpha > 0.01f)
	{
		const float TextScale = Height / 720.f;
		const FString& Sub = D->GetCardSub();
		const bool bSub = !Sub.IsEmpty();
		TArray<FString> SubLines;
		if (bSub)
		{
			Sub.ParseIntoArrayLines(SubLines, true);
		}
		const bool bMulti = SubLines.Num() > 1;
		// Serif (Crimson Text): baslik kartlari SemiBold ~%15 buyuk; cumle kartlari (final, yanma) Regular, daha kucuk, acik harf araligi.
		// Cok satirli alt yazi (jenerik adlari) sans (Lato), tek satirlik (acilis cumlesi) serif.
		const FString& Title = D->GetCardTitle();
		const bool bSentence = Title.EndsWith(TEXT("."));
		const FLinearColor Cream(FColor(0xF3, 0xE6, 0xCF));
		DrawMenuText(Title, Width * 0.5f, Height * (bSub ? (bMulti ? 0.39f : 0.43f) : 0.48f),
			FMath::RoundToInt32((bSentence ? 36.f : 53.f) * TextScale), Cream * FLinearColor(1.f, 1.f, 1.f, CardAlpha), 0, false, false,
			bSentence ? FontSerif : FontSerifBold, bSentence ? 1.4f * TextScale : 0.f);
		for (int32 LineIdx = 0; LineIdx < SubLines.Num(); ++LineIdx)
		{
			const float LineY = bMulti ? (0.54f + LineIdx * 0.072f) : 0.59f;
			const int32 SubSize = FMath::RoundToInt32((bMulti ? 17.f : 22.f) * TextScale);
			DrawMenuText(SubLines[LineIdx], Width * 0.5f, Height * LineY, SubSize, Cream * FLinearColor(0.85f, 0.85f, 0.85f, CardAlpha), 0, false, false,
				bMulti ? FontSans : FontSerif);
		}
	}

	// Oyun sonu ekrani (finalden sonra): jenerik kartinin ustune.
	if (D && D->IsCreditsScreen() && !bTitle)
	{
		DrawEndScreen(D);
	}

	if (bPaused)
	{
		DrawPauseMenu(D);
	}

	// Sag ust kose FPS sayaci (~0.5 sn yumusatilmis, kucuk ve soluk).
	const double Now = FPlatformTime::Seconds();
	if (LastFpsTime > 0.0)
	{
		const float RawDt = FMath::Clamp(static_cast<float>(Now - LastFpsTime), 0.0005f, 0.5f);
		const float Alpha = 1.f - FMath::Exp(-RawDt / 0.5f);
		SmoothedFrameTime = FMath::Lerp(SmoothedFrameTime, RawDt, Alpha);
	}
	LastFpsTime = Now;
	if (D && D->GetShowFps())
	{
		const float TextScale = Height / 720.f;
		const int32 Fps = FMath::Clamp(FMath::RoundToInt(1.f / FMath::Max(SmoothedFrameTime, 0.001f)), 1, 999);
		DrawMenuText(
			FString::Printf(TEXT("%d FPS"), Fps),
			Width - 16.f * TextScale,
			20.f * TextScale,
			FMath::RoundToInt32(13.f * TextScale),
			FLinearColor(0.82f, 0.77f, 0.68f, 0.58f),
			1, false, true);
	}
}

void ASofraHUD::DrawCardLine(const FString& Text, float CenterY, int32 PointSize, const FLinearColor& Color)
{
	if (!Canvas || Text.IsEmpty())
	{
		return;
	}
	DrawMenuText(Text, Canvas->ClipX * 0.5f, Canvas->ClipY * CenterY, PointSize, Color, 0, true, false);
}

void ASofraHUD::DrawMenuText(const FString& Text, float X, float CenterY, int32 PointSize, const FLinearColor& Color, int32 Align, bool bBold, bool bShadow, int32 FontRole, float LetterSpacing)
{
	if (!Canvas || Text.IsEmpty())
	{
		return;
	}
	if (FSlateApplication::IsInitialized())
	{
		// Slate fontu: Lato / Crimson Text (SofraFonts.cpp), yuklenemezse Roboto. Turkce karakterleri cizer.
		const FSlateFontInfo Font = MakeFont(FontRole >= 0 ? FontRole : (bBold ? FontSansBold : FontSans), PointSize);
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		FVector2D Size(Measure->Measure(Text, Font));
		const float Spacing = LetterSpacing > 0.f && Text.Len() > 1 ? LetterSpacing : 0.f;
		Size.X += Spacing * (Text.Len() - 1);
		float DrawX = X - Size.X * 0.5f;
		if (Align < 0) { DrawX = X; }
		else if (Align > 0) { DrawX = X - Size.X; }
		const float DrawY = CenterY - Size.Y * 0.5f;
		// Motor, UFont'u olmayan yazi ogesini cizmez: calisma ani onbellekli bos bir font verilir,
		// harfler yukaridaki Slate fontundan gelir.
		if (!CardFont)
		{
			CardFont = NewObject<UFont>(this);
			CardFont->FontCacheType = EFontCacheType::Runtime;
		}
		if (bShadow)
		{
			FCanvasTextItem ShadowItem(FVector2D(FMath::RoundToFloat(DrawX + 1.5f), FMath::RoundToFloat(DrawY + 1.5f)), FText::FromString(Text), Font, FLinearColor(0.f, 0.f, 0.f, Color.A * 0.75f));
			ShadowItem.Font = CardFont;
			ShadowItem.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(ShadowItem);
		}
		if (Spacing > 0.f)
		{
			// Acik harf araligi: her harf, onceki harflerin olculen genisligi (kerning korunur) + aralik kadar saga.
			for (int32 Index = 0; Index < Text.Len(); ++Index)
			{
				const float CharX = DrawX + (Index > 0 ? static_cast<float>(Measure->Measure(Text.Left(Index), Font).X) : 0.f) + Spacing * Index;
				FCanvasTextItem CharItem(FVector2D(FMath::RoundToFloat(CharX), FMath::RoundToFloat(DrawY)), FText::FromString(Text.Mid(Index, 1)), Font, Color);
				CharItem.Font = CardFont;
				CharItem.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(CharItem);
			}
			return;
		}
		FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(DrawX), FMath::RoundToFloat(DrawY)), FText::FromString(Text), Font, Color);
		Item.Font = CardFont;
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
		return;
	}
	// Slate yoksa motorun eski fontu (Turkce karakterler eksik olabilir).
	UFont* Legacy = GEngine ? GEngine->GetLargeFont() : nullptr;
	const float LegacyScale = PointSize / 14.f;
	float TextWidth = 0.f;
	float TextHeight = 0.f;
	GetTextSize(Text, TextWidth, TextHeight, Legacy, LegacyScale);
	float DrawX = X - TextWidth * 0.5f;
	if (Align < 0) { DrawX = X; }
	else if (Align > 0) { DrawX = X - TextWidth; }
	DrawText(Text, Color, DrawX, CenterY - TextHeight * 0.5f, Legacy, LegacyScale);
}

// Menu, ayarlar, oyun sonu ve nisangah cizimi: SofraMenuDraw.cpp.
