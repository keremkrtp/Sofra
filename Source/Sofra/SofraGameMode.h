#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/SaveGame.h"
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
	/** Acilis ve duraklatma menulerinde fare sol tiklamasini isler. */
	void HandleMenuClick(ASofraDirector* D);

private:
	struct FMenuHitRow
	{
		float Left = 0.f;
		float Right = 0.f;
		float Top = 0.f;
		float Bottom = 0.f;
		float ValueLeft = 0.f;
		float ValueMidX = 0.f;
		bool bHasValue = false;
	};

	void EnsureVignette();
	void UpdateMenuMouseHover(ASofraDirector* D);

	/** Kart yazisi: ekranin ortasina hizali tek satir. CenterY ekran yuksekligine oran (0-1). */
	void DrawCardLine(const FString& Text, float CenterY, int32 PointSize, const FLinearColor& Color);
	/** Hizali Slate yazisi (Align: -1 sol, 0 orta, 1 sag). Duraklatma menusu ve kontrol satiri icin. */
	void DrawMenuText(const FString& Text, float X, float CenterY, int32 PointSize, const FLinearColor& Color, int32 Align = 0, bool bBold = true, bool bShadow = false);
	/** Duraklatma ve acilis menuleri icin ortak satir cizici. */
	void DrawMenuRows(const FString* Labels, const FString* Values, int32 Count, int32 Selected, float StartYRatio, float StepYRatio, float BoxWidthBase);
	/** Duraklatma ekrani: karartma, ayar satirlari ve kontrol satiri. */
	void DrawPauseMenu(const ASofraDirector* D);
	/** Acilis ekrani: karartma, buyuk SOFRA basligi ve BASLA/AYARLAR/CIKIS ya da ayar satirlari. */
	void DrawTitleMenu(const ASofraDirector* D);

	/** Kenarlara dogru opaklasan beyaz doku; renklendirilip ekrana gerilir. */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Vignette;

	/** Bos, calisma aninda kurulan font: kanvas yazisi gecerli bir UFont ister, harfler Slate fontundan gelir. */
	UPROPERTY(Transient)
	TObjectPtr<class UFont> CardFont;

	TWeakObjectPtr<ASofraDirector> Director;

	/** Sag ust kose FPS sayaci icin ~0.5 sn yumusatilmis kare suresi. */
	double LastFpsTime = 0.0;
	float SmoothedFrameTime = 1.f / 60.f;

	/** Menu fare secimi ve tiklama alanlari (son cizilen menuye ait). */
	TArray<FMenuHitRow> MenuHitRows;
	float LastMenuMouseX = -1.f;
	float LastMenuMouseY = -1.f;
	bool bHasMenuMouse = false;
	float MenuTextScale = 1.f;
};

UCLASS()
class SOFRA_API USofraSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 MouseSpeedTenths = 10;

	UPROPERTY()
	int32 VolumePercent = 100;

	UPROPERTY()
	bool bInvertY = false;

	/** 0: dusuk, 1: orta (varsayilan), 2: yuksek. */
	UPROPERTY()
	int32 QualityLevel = 1;

	UPROPERTY()
	bool bShowFps = false;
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
