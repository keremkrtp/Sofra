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

	// Nisangah: nokta; tiklaninca bir sey olacaksa halka.
	const ASofraInteractable* Focus = Pawn ? Pawn->GetFocus() : nullptr;
	const bool bRing = D ? D->WantsRing(Focus) : Focus != nullptr;
	const float CenterX = Width * 0.5f;
	const float CenterY = Height * 0.5f;
	// Parlak mum isiginda kaybolmasin: once koyu kalin cizgi, ustune ince acik renk.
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

	// Servis arasi: ekran kararir, yeni servisle acilir.
	const float Fade = D ? D->GetFade() : 0.f;
	if (Fade > 0.004f)
	{
		DrawRect(FLinearColor(0.f, 0.f, 0.f, FMath::Min(Fade, 1.f)), 0.f, 0.f, Width, Height);
	}

	// Yazili kartlar (acilis, servis basligi, yanma, kapanis): siyah zemin ustune acik renk, ortali.
	const float CardAlpha = D ? D->GetCardAlpha() : 0.f;
	if (CardAlpha > 0.01f)
	{
		const float TextScale = Height / 720.f;
		const bool bSub = !D->GetCardSub().IsEmpty();
		DrawCardLine(D->GetCardTitle(), bSub ? 0.43f : 0.48f, FMath::RoundToInt32(46.f * TextScale), FLinearColor(0.96f, 0.88f, 0.7f, CardAlpha));
		if (bSub)
		{
			DrawCardLine(D->GetCardSub(), 0.59f, FMath::RoundToInt32(19.f * TextScale), FLinearColor(0.8f, 0.76f, 0.68f, CardAlpha));
		}
	}
}

void ASofraHUD::DrawCardLine(const FString& Text, float CenterY, int32 PointSize, const FLinearColor& Color)
{
	if (!Canvas || Text.IsEmpty())
	{
		return;
	}
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * CenterY);
	if (FSlateApplication::IsInitialized())
	{
		// Slate fontu (Roboto): buyuk boyda net ve Turkce karakterleri cizer.
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(PointSize, 8));
		const FVector2D Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font));
		FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(Center.X - Size.X * 0.5f), FMath::RoundToFloat(Center.Y - Size.Y * 0.5f)), FText::FromString(Text), Font, Color);
		// Motor, UFont'u olmayan yazi ogesini cizmez: calisma ani onbellekli bos bir font verilir,
		// harfler yukaridaki Slate fontundan gelir.
		if (!CardFont)
		{
			CardFont = NewObject<UFont>(this);
			CardFont->FontCacheType = EFontCacheType::Runtime;
		}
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
	DrawText(Text, Color, Center.X - TextWidth * 0.5f, Center.Y - TextHeight * 0.5f, Legacy, LegacyScale);
}
