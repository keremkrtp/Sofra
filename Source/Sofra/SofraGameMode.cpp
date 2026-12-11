#include "SofraGameMode.h"
#include "SofraDirector.h"
#include "SofraInteractable.h"
#include "SofraPlayerPawn.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"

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

void ASofraHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}

	const ASofraPlayerPawn* Pawn = Cast<ASofraPlayerPawn>(GetOwningPawn());
	const bool bHasFocus = Pawn && Pawn->GetFocus() != nullptr;
	const float Size = bHasFocus ? 7.f : 3.f;
	const float X = Canvas->ClipX * 0.5f - Size * 0.5f;
	const float Y = Canvas->ClipY * 0.5f - Size * 0.5f;
	DrawRect(FLinearColor(1.f, 1.f, 1.f, bHasFocus ? 0.9f : 0.45f), X, Y, Size, Size);
}
