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
	if (bPaused || bTitle)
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
	// Parlak mum isiginda kaybolmasin: once koyu kalin cizgi, ustune ince acik renk.
	if (!bPaused && !bTitle)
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
	if (MaskOn > 0.01f)
	{
		// Satir satir: her satirda iki delik araligi acik kalir, gerisi siyah serit (kenarlar puruzsuz).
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
	const float HintAlpha = (!bPaused && !bTitle && D) ? D->GetControlsHintAlpha() : 0.f;
	if (HintAlpha > 0.01f)
	{
		const float TextScale = Height / 720.f;
		const float PillW = 760.f * TextScale;
		const float PillH = 30.f * TextScale;
		const float PillY = Height * 0.955f;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.52f * HintAlpha), CenterX - PillW * 0.5f, PillY - PillH * 0.5f, PillW, PillH);
		DrawMenuText(
			TEXT("Fare: bak    Sol tu\u015F (bas\u0131l\u0131 tut): sa\u011F el    Sa\u011F tu\u015F (bas\u0131l\u0131 tut): sol el    ESC: duraklat"),
			CenterX, PillY, FMath::RoundToInt32(13.f * TextScale), FLinearColor(0.90f, 0.85f, 0.76f, 0.85f * HintAlpha), 0, false, true);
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
	const float CardAlpha = D ? D->GetCardAlpha() : 0.f;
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
		DrawCardLine(D->GetCardTitle(), bSub ? (bMulti ? 0.39f : 0.43f) : 0.48f, FMath::RoundToInt32(46.f * TextScale), FLinearColor(0.96f, 0.88f, 0.7f, CardAlpha));
		for (int32 LineIdx = 0; LineIdx < SubLines.Num(); ++LineIdx)
		{
			const float LineY = bMulti ? (0.54f + LineIdx * 0.072f) : 0.59f;
			const int32 SubSize = FMath::RoundToInt32((bMulti ? 18.f : 19.f) * TextScale);
			DrawCardLine(SubLines[LineIdx], LineY, SubSize, FLinearColor(0.82f, 0.78f, 0.70f, CardAlpha));
		}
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

void ASofraHUD::DrawMenuText(const FString& Text, float X, float CenterY, int32 PointSize, const FLinearColor& Color, int32 Align, bool bBold, bool bShadow)
{
	if (!Canvas || Text.IsEmpty())
	{
		return;
	}
	if (FSlateApplication::IsInitialized())
	{
		// Slate fontu (Roboto): buyuk boyda net ve Turkce karakterleri cizer.
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", FMath::Max(PointSize, 8));
		const FVector2D Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font));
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

void ASofraHUD::DrawMenuRows(const FString* Labels, const FString* Values, int32 Count, int32 Selected, float StartYRatio, float StepYRatio, float BoxWidthBase)
{
	if (!Canvas || !Labels || Count <= 0)
	{
		return;
	}
	const float Width = Canvas->ClipX;
	const float Height = Canvas->ClipY;
	const float TextScale = Height / 720.f;
	const float CenterX = Width * 0.5f;
	const float BoxW = BoxWidthBase * TextScale;
	const float BoxH = 38.f * TextScale;
	const float BoxLeft = CenterX - BoxW * 0.5f;
	const float MarkerX = BoxLeft + 18.f * TextScale;
	const float LabelX = BoxLeft + 42.f * TextScale;
	const float ValueX = BoxLeft + BoxW - 22.f * TextScale;
	const int32 RowFontSize = FMath::RoundToInt32(19.f * TextScale);
	const bool bCanMeasure = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer();
	const FSlateFontInfo MeasureFont = bCanMeasure ? FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(RowFontSize, 8)) : FSlateFontInfo();

	MenuHitRows.Reset(Count);
	MenuTextScale = TextScale;

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float RowY = Height * (StartYRatio + Index * StepYRatio);
		const float BoxTop = RowY - BoxH * 0.5f;
		const bool bSel = (Index == Selected);
		if (bSel)
		{
			DrawRect(FLinearColor(0.86f, 0.72f, 0.44f, 0.22f), BoxLeft, BoxTop, BoxW, BoxH);
			DrawRect(FLinearColor(0.98f, 0.88f, 0.62f, 0.95f), BoxLeft, BoxTop, 5.f * TextScale, BoxH);
			DrawRect(FLinearColor(0.94f, 0.82f, 0.56f, 0.45f), BoxLeft, BoxTop, BoxW, 1.f);
			DrawRect(FLinearColor(0.94f, 0.82f, 0.56f, 0.45f), BoxLeft, BoxTop + BoxH - 1.f, BoxW, 1.f);
			DrawMenuText(TEXT(">"), MarkerX, RowY, RowFontSize, FLinearColor(1.0f, 0.90f, 0.62f, 1.f), -1, true, true);
		}
		const FLinearColor RowColor = bSel ? FLinearColor(1.0f, 0.96f, 0.84f, 1.f) : FLinearColor(0.76f, 0.71f, 0.62f, 0.92f);
		DrawMenuText(Labels[Index], LabelX, RowY, RowFontSize, RowColor, -1, true, true);
		const bool bHasVal = Values && !Values[Index].IsEmpty();
		float ValW = 100.f * TextScale;
		if (bHasVal)
		{
			if (bCanMeasure)
			{
				ValW = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Values[Index], MeasureFont).X);
			}
			const FLinearColor ValColor = bSel ? FLinearColor(1.0f, 0.92f, 0.68f, 1.f) : FLinearColor(0.72f, 0.67f, 0.58f, 0.90f);
			DrawMenuText(Values[Index], ValueX, RowY, RowFontSize, ValColor, 1, true, true);
		}
		FMenuHitRow Hit;
		Hit.Left = BoxLeft;
		Hit.Right = BoxLeft + BoxW;
		Hit.Top = BoxTop;
		Hit.Bottom = BoxTop + BoxH;
		Hit.ValueLeft = ValueX - ValW;
		Hit.ValueMidX = ValueX - ValW * 0.5f;
		Hit.bHasValue = bHasVal;
		MenuHitRows.Add(Hit);
	}
	// Gercek girdi testi (-SofraInputLog) menu satirlarinin ekrandaki yerini bu satirlardan okur.
	static const bool bLogRows = FParse::Param(FCommandLine::Get(), TEXT("SofraInputLog"));
	static FString LastRows;
	if (bLogRows)
	{
		FString Rows;
		for (const FMenuHitRow& Row : MenuHitRows)
		{
			Rows += FString::Printf(TEXT(" [%.0f %.0f]"), (Row.Left + Row.Right) * 0.5f, (Row.Top + Row.Bottom) * 0.5f);
		}
		if (Rows != LastRows)
		{
			LastRows = Rows;
			UE_LOG(LogTemp, Log, TEXT("GIRDI menu satirlari (%s, ekran %.0fx%.0f):%s"), *Labels[0], Width, Height, *Rows);
		}
	}
}

void ASofraHUD::UpdateMenuMouseHover(ASofraDirector* D)
{
	if (!D || !D->IsMenuOpen() || MenuHitRows.Num() == 0)
	{
		return;
	}
	const APlayerController* PC = GetOwningPlayerController();
	float MX = 0.f;
	float MY = 0.f;
	if (!PC || !PC->GetMousePosition(MX, MY))
	{
		return;
	}
	if (!bHasMenuMouse)
	{
		LastMenuMouseX = MX;
		LastMenuMouseY = MY;
		bHasMenuMouse = true;
		return;
	}
	// Fare oynamadiysa klavye secimini ezme.
	if (FMath::Abs(MX - LastMenuMouseX) < 0.5f && FMath::Abs(MY - LastMenuMouseY) < 0.5f)
	{
		return;
	}
	LastMenuMouseX = MX;
	LastMenuMouseY = MY;
	for (int32 Index = 0; Index < MenuHitRows.Num(); ++Index)
	{
		const FMenuHitRow& Row = MenuHitRows[Index];
		if (MX >= Row.Left && MX <= Row.Right && MY >= Row.Top && MY <= Row.Bottom)
		{
			D->SetMenuSelection(Index);
			break;
		}
	}
}

void ASofraHUD::HandleMenuClick(ASofraDirector* D)
{
	if (!D || !D->IsMenuOpen() || MenuHitRows.Num() == 0)
	{
		return;
	}
	const APlayerController* PC = GetOwningPlayerController();
	float MX = 0.f;
	float MY = 0.f;
	if (!PC || !PC->GetMousePosition(MX, MY))
	{
		return;
	}
	for (int32 Index = 0; Index < MenuHitRows.Num(); ++Index)
	{
		const FMenuHitRow& Row = MenuHitRows[Index];
		if (MX >= Row.Left && MX <= Row.Right && MY >= Row.Top && MY <= Row.Bottom)
		{
			D->SetMenuSelection(Index);
			if (Row.bHasValue)
			{
				// < ve > isaretlerinin ya da satirin sol/sag yarisinin tiklanmasi degeri azaltir/artirir.
				int32 Delta = 1;
				if (MX >= Row.ValueLeft - 10.f * MenuTextScale)
				{
					Delta = (MX < Row.ValueMidX) ? -1 : 1;
				}
				else
				{
					Delta = (MX < (Row.Left + Row.Right) * 0.5f) ? -1 : 1;
				}
				D->PauseMenuAdjust(Delta);
			}
			else
			{
				D->PauseMenuSelect();
			}
			break;
		}
	}
}

void ASofraHUD::DrawPauseMenu(const ASofraDirector* D)
{
	if (!Canvas || !D)
	{
		return;
	}
	const float Width = Canvas->ClipX;
	const float Height = Canvas->ClipY;
	const float TextScale = Height / 720.f;
	const float CenterX = Width * 0.5f;

	// Sahneyi yaklasik %70 karart.
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.72f), 0.f, 0.f, Width, Height);

	// Baslik ve alt cizgi.
	DrawMenuText(TEXT("DURAKLATILDI"), CenterX, Height * 0.135f, FMath::RoundToInt32(34.f * TextScale), FLinearColor(0.96f, 0.88f, 0.70f, 1.f), 0, true, true);
	const float LineW = 480.f * TextScale;
	DrawRect(FLinearColor(0.82f, 0.70f, 0.48f, 0.45f), CenterX - LineW * 0.5f, Height * 0.19f, LineW, FMath::Max(1.5f * TextScale, 1.f));

	const int32 Qual = D->GetQualityLevel();
	const TCHAR* QualLabel = Qual == 0 ? TEXT("< D\u00DC\u015E\u00DCK >") : (Qual == 2 ? TEXT("< Y\u00DCKSEK >") : TEXT("< ORTA >"));
	const FString Labels[8] = {
		TEXT("DEVAM"),
		TEXT("FARE HIZI"),
		TEXT("SES"),
		TEXT("Y EKSEN\u0130"),
		TEXT("G\u00D6R\u00DCNT\u00DC"),
		TEXT("FPS"),
		TEXT("BA\u015ETAN BA\u015ELA"),
		TEXT("\u00C7IKI\u015E")
	};
	const FString Values[8] = {
		FString(),
		FString::Printf(TEXT("< %.1f >"), D->GetMouseSpeed()),
		FString::Printf(TEXT("< %d >"), D->GetVolumePercent()),
		D->GetInvertY() ? TEXT("< TERS >") : TEXT("< NORMAL >"),
		QualLabel,
		D->GetShowFps() ? TEXT("< A\u00C7IK >") : TEXT("< KAPALI >"),
		FString(),
		FString()
	};

	DrawMenuRows(Labels, Values, 8, D->GetPauseSelection(), 0.26f, 0.068f, 500.f);

	// Alt cizgi ve kontroller (yalniz tuslar, kurallar degil).
	const float FootLineW = 720.f * TextScale;
	DrawRect(FLinearColor(0.82f, 0.70f, 0.48f, 0.28f), CenterX - FootLineW * 0.5f, Height * 0.815f, FootLineW, 1.f);
	DrawMenuText(
		TEXT("Fare: bak    Sol tu\u015F (bas\u0131l\u0131 tut): sa\u011F el    Sa\u011F tu\u015F (bas\u0131l\u0131 tut): sol el    ESC: duraklat"),
		CenterX, Height * 0.88f, FMath::RoundToInt32(14.f * TextScale), FLinearColor(0.76f, 0.71f, 0.62f, 0.82f), 0, false, true);
}

void ASofraHUD::DrawTitleMenu(const ASofraDirector* D)
{
	if (!Canvas || !D)
	{
		return;
	}
	const float Width = Canvas->ClipX;
	const float Height = Canvas->ClipY;
	const float TextScale = Height / 720.f;
	const float CenterX = Width * 0.5f;

	// Sahneyi yaklasik %35 karart (ayarlar acikken okunurluk icin hafifce daha koyu).
	const bool bSettings = D->IsTitleSettings();
	DrawRect(FLinearColor(0.f, 0.f, 0.f, bSettings ? 0.55f : 0.35f), 0.f, 0.f, Width, Height);

	if (!bSettings)
	{
		// Buyuk SOFRA basligi ve ince altin cizgi.
		DrawMenuText(TEXT("SOFRA"), CenterX, Height * 0.20f, FMath::RoundToInt32(66.f * TextScale), FLinearColor(0.96f, 0.88f, 0.70f, 1.f), 0, true, true);
		const float LineW = 340.f * TextScale;
		DrawRect(FLinearColor(0.82f, 0.70f, 0.48f, 0.50f), CenterX - LineW * 0.5f, Height * 0.295f, LineW, FMath::Max(1.5f * TextScale, 1.f));

		const FString Labels[3] = {
			TEXT("BA\u015ELA"),
			TEXT("AYARLAR"),
			TEXT("\u00C7IKI\u015E")
		};
		DrawMenuRows(Labels, nullptr, 3, D->GetTitleSelection(), 0.585f, 0.085f, 340.f);
	}
	else
	{
		DrawMenuText(TEXT("AYARLAR"), CenterX, Height * 0.145f, FMath::RoundToInt32(34.f * TextScale), FLinearColor(0.96f, 0.88f, 0.70f, 1.f), 0, true, true);
		const float LineW = 480.f * TextScale;
		DrawRect(FLinearColor(0.82f, 0.70f, 0.48f, 0.45f), CenterX - LineW * 0.5f, Height * 0.205f, LineW, FMath::Max(1.5f * TextScale, 1.f));

		const int32 Qual = D->GetQualityLevel();
		const TCHAR* QualLabel = Qual == 0 ? TEXT("< D\u00DC\u015E\u00DCK >") : (Qual == 2 ? TEXT("< Y\u00DCKSEK >") : TEXT("< ORTA >"));
		const FString Labels[6] = {
			TEXT("FARE HIZI"),
			TEXT("SES"),
			TEXT("Y EKSEN\u0130"),
			TEXT("G\u00D6R\u00DCNT\u00DC"),
			TEXT("FPS"),
			TEXT("GER\u0130")
		};
		const FString Values[6] = {
			FString::Printf(TEXT("< %.1f >"), D->GetMouseSpeed()),
			FString::Printf(TEXT("< %d >"), D->GetVolumePercent()),
			D->GetInvertY() ? TEXT("< TERS >") : TEXT("< NORMAL >"),
			QualLabel,
			D->GetShowFps() ? TEXT("< A\u00C7IK >") : TEXT("< KAPALI >"),
			FString()
		};
		DrawMenuRows(Labels, Values, 6, D->GetTitleSelection(), 0.285f, 0.078f, 500.f);
	}
}
