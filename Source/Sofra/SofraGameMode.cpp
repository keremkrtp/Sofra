#include "SofraGameMode.h"
#include "SofraDirector.h"
#include "SofraInteractable.h"
#include "SofraPlayerPawn.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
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

	// Servis arasi: ekran kararir, yeni servisle acilir.
	const float Fade = D ? D->GetFade() : 0.f;
	if (Fade > 0.004f)
	{
		DrawRect(FLinearColor(0.f, 0.f, 0.f, FMath::Min(Fade, 1.f)), 0.f, 0.f, Width, Height);
	}
}
