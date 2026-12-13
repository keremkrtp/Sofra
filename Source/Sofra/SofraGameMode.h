#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/SaveGame.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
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
	/** Menu ogesinin ekrandaki yeri (fare secimi, tiklama, surukleme). Satir sirasi menu secim sirasidir. */
	struct FMenuHitRow
	{
		float Left = 0.f;
		float Right = 0.f;
		float Top = 0.f;
		float Bottom = 0.f;
		/** 0 dugme, 1 kaydirici, 2 secenek dugmeleri. */
		int32 Kind = 0;
		/** Kaydirici izinin ekrandaki sol/sag ucu ve deger araligi. */
		float TrackLeft = 0.f;
		float TrackRight = 0.f;
		int32 MinValue = 0;
		int32 MaxValue = 0;
		int32 Step = 1;
		/** Secenek dugmelerinin yatay araliklari. */
		int32 OptionCount = 0;
		float OptionLeft[3] = { 0.f, 0.f, 0.f };
		float OptionRight[3] = { 0.f, 0.f, 0.f };
		/** Log icin ASCII ad. */
		FString Name;
	};

	void EnsureVignette();

	/** Kart yazisi: ekranin ortasina hizali tek satir. CenterY ekran yuksekligine oran (0-1). */
	void DrawCardLine(const FString& Text, float CenterY, int32 PointSize, const FLinearColor& Color);
	/** Hizali Slate yazisi (Align: -1 sol, 0 orta, 1 sag). Duraklatma menusu ve kontrol satiri icin. */
	/** Role: -1 eski davranis (bBold -> Lato Bold, degilse Lato Regular); FontSans/FontSansBold/FontSerif/FontSerifBold. */
	void DrawMenuText(const FString& Text, float X, float CenterY, int32 PointSize, const FLinearColor& Color, int32 Align = 0, bool bBold = true, bool bShadow = false, int32 FontRole = -1, float LetterSpacing = 0.f);
	/** Yazi tipleri (SofraFonts.cpp): Content/Sofra/Fonts altindaki ham TTF'ler calisma aninda dosya adindan yuklenir. */
	static constexpr int32 FontSans = 0;
	static constexpr int32 FontSansBold = 1;
	static constexpr int32 FontSerif = 2;
	static constexpr int32 FontSerifBold = 3;
	void EnsureFonts();
	FSlateFontInfo MakeFont(int32 FontRole, int32 PointSize);
	TSharedPtr<const struct FCompositeFont> UiFonts[4];
	bool bFontsTried = false;
	/** Final maske: iki yatik badem goz deligi, kenarlari yumusak (SofraFonts.cpp; dusuk cozunurluklu alfa dokusu). */
	void DrawMaskEyes(float MaskOn);
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MaskEyesTex;
	float MaskEyesBuiltFor = -1.f;

	// --- SofraMenuDraw.cpp: Alp'in tasarimi (1920x1080 yerlesim, Yukseklik/1080 olcek, yatayda ortali). ---
	void UpdateMenuMouseHover(ASofraDirector* D);
	/** Acilis ekrani: zemin, logo ve Basla/Ayarlar/Cik ya da ayarlar paneli. */
	void DrawTitleMenu(const ASofraDirector* D);
	/** Duraklatma paneli (Devam et / Ayarlar / Bastan basla / Ana menu) ya da ayarlar paneli. */
	void DrawPauseMenu(const ASofraDirector* D);
	/** Finalden sonra oyun sonu ekrani: zemin, logo, Ana menu dugmesi, ekip adlari. */
	void DrawEndScreen(const ASofraDirector* D);
	/** Dokulu nisangah; dokular yoksa false (DrawHUD duz cizime duser). */
	bool DrawUiAim(const ASofraDirector* D, bool bRing);
	/** SofraRingDraw.cpp: el isi geri bildirim halkalari (zaman halkasi, sonuc, pop, corba denge yayi). */
	void DrawTaskRings(const ASofraDirector* D, float Scale);
	void DrawRingArc(float X, float Y, float Radius, const FLinearColor& Color, float Thick, float StartDeg, float EndDeg, float Scale);
	void EnsureUiTextures();
	void DrawUiTex(int32 Index, float X, float Y, float W, float H, float Alpha = 1.f, float V0 = 0.f, float V1 = 1.f);
	void DrawUiBackground(int32 Index, float Alpha);
	void DrawUiPanel(int32 Index, float ExtraHeight);
	void DrawUiButton(const FString& Label, const TCHAR* Name, float X, float Y, bool bFocus);
	void DrawUiDiamond(float CX, float CY, float Radius, const FLinearColor& Color);
	void DrawSettingsPanel(const ASofraDirector* D);
	void UpdateSliderDrag(ASofraDirector* D);
	void LogMenuLayout(const TCHAR* Screen);
	float UiS() const;
	float UiX(float X) const;
	float UiY(float Y) const;

	/** /Game/Sofra/UI dokulari (sirasi SofraMenuDraw.cpp'de); yuklenemeyen null kalir. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> UiTex;
	bool bUiTried = false;
	FString LastLayoutKey;
	int32 DragRow = -1;
	bool bMenuMouseDown = false;
	int32 PressedRow = -1;
	double AimPulseUntil = 0.0;
	/** Oyun sonu ekranindaki ekip adlari (jenerik karti metni; kart solduktan sonra da kalir). */
	FString CreditsText;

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

	/** Parlaklik adimi (0..ASofraDirector::BrightnessMaxStep); 5 = bugunku goruntu (EV 0). */
	UPROPERTY()
	int32 BrightnessStep = 5;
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
