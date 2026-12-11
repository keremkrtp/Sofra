#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "SofraGameMode.generated.h"

/** Ekranin ortasinda kucuk bir nokta. Yazi yok. */
UCLASS()
class SOFRA_API ASofraHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};

UCLASS()
class SOFRA_API ASofraGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASofraGameMode();

	virtual void StartPlay() override;
};

/** Haritada yonetmen yoksa temel sekillerden bir test sofrasi kurar. */
namespace SofraTestScene
{
	void Build(UWorld* World);
}
