#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "SofraGameMode.generated.h"

class ASofraDirector;
class UTexture2D;

/**
 * Yazi yok. Ekran ortasinda nokta; tiklanabilir bir seye bakinca halka olur.
 * Ihlalde kenarlar kizarir, maskeli yaklasinca kararir, servis arasi ekran kararip acilir.
 */
UCLASS()
class SOFRA_API ASofraHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void EnsureVignette();

	/** Kenarlara dogru opaklasan beyaz doku; renklendirilip ekrana gerilir. */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Vignette;

	TWeakObjectPtr<ASofraDirector> Director;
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
