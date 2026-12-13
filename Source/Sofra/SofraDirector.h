#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraTypes.h"
#include "SofraDirector.generated.h"

class ASofraGuest;
class ASofraCandle;
class ASofraInteractable;
class ASofraMasked;
class ASofraPlayerPawn;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;

/**
 * Yemegi yoneten aktor: kurallari tutar, oyuncunun eylemlerini denetler,
 * ihlalde misafirleri oyuncuya cevirir, mum sondurur.
 * Haritada bir tane olmali. Yoksa oyun modu kuplerden bir test sahnesi kurar.
 */
/** El isi geri bildirim halkasi efekti (HUD DrawTaskRings cizer). Kind: 1 basari, 2 hata, 3 uyari, 4 gri pop, 5 dalga pop. */
struct FSofraRingFx
{
	FVector At = FVector::ZeroVector;
	float T0 = 0.f;
	int32 Kind = 0;
};

UCLASS()
class SOFRA_API ASofraDirector : public AActor
{
	GENERATED_BODY()

public:
	ASofraDirector();

	static ASofraDirector* Get(const UObject* WorldContext);

	/** Oyuncunun oturacagi yer. Bos ise SeatTransform kullanilir. Konum goz hizasidir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	TObjectPtr<AActor> PlayerSeat;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	FTransform SeatTransform;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	TArray<FSofraRule> Rules;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	ESofraService StartingService = ESofraService::Bread;

	/** Ekmek servisi basladiktan kac saniye sonra can calar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float BellTime = 7.5f;

	/** Corba servisinde can erken calar; tuzak, yaslinin henuz baslamamis olmasi. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float SoupBellTime = 3.f;

	/** Corba servisi basladiktan kac saniye sonra sabirsiz misafir kasesine uzanir (ve yakalanir). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float SoupDemoTime = 4.5f;

	/** Corba servisi basladiktan kac saniye sonra yasli ilk kasigi alir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float ElderTime = 11.f;

	/** Maskeli servisi basladiktan kac saniye sonra misafirler basini eger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float MaskedBowTime = 4.5f;

	/** Baslar egilmeden kac saniye once yandaki misafirler oyuncuya doner ("simdi beni izle"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float MaskedOmenLead = 1.5f;

	/** Baslar egildikten kac saniye sonra maskeli kapida belirir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float MaskedEnterDelay = 2.f;

	/** Ihlalden sonra yandaki misafirler dogrusunu kac saniye gosterir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float HintDuration = 3.2f;

	/** Tuz servisi basladiktan kac saniye sonra tuzluk dolasmaya baslar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float SaltStartTime = 2.5f;

	/** Tuzluk bir misafirden digerine kac saniyede bir gecer (el hareketi ~1,07 sn surer). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float SaltHopInterval = 1.1f;

	/** Uzatilan (ya da elde tutulan) tuzluk bu kadar saniye bekletilirse ihlal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float SaltPatience = 7.f;

	/** Kadeh servisi basladiktan kac saniye sonra can calar ve kadehler kalkar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float ToastTime = 3.5f;

	/** Kalkan kadehler kac saniye havada kalir (sonra yere dokulur). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float ToastHold = 3.f;

	/** Herkes doktukten sonra oyuncu kac saniye beklenir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float ToastPatience = 9.f;

	/** Elde nesne varken "yana bakiyor" sayilmak icin gereken aci (derece). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float SideAimDegrees = 22.f;

	/** Servis tamamlaninca sonrakine gecmeden once beklenen sure. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float AdvanceDelay = 2.5f;

	/** Acilis karti ("SOFRA") kac saniye durur; herhangi bir tus ya da tik erken gecer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float IntroTime = 4.f;

	/** Servis basligi karti kac saniye durur. Servis sayaclari bu surede de isler. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float TitleCardTime = 1.5f;

	/** Yemek bitince kapanis karti kac saniye durur (sonra bastan baslar). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float EndCardTime = 5.f;

	/** Ihlalde misafirler oyuncuya kac saniye bakar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float StareDuration = 3.5f;

	/** Kafalar dondukten kac saniye sonra mum soner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float CandleDelay = 0.9f;

	/** Yasak bir seye bu kadar saniye bakarsan yanindaki misafir sana doner (uyari). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float WarningDelay = 0.7f;

	// ---- Yemek: basili tutarak lokma lokma yenir, tabak yasli bitirmeden bitmeli ----

	/** Tusu basili tutunca elin yemege uzanma suresi. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float BiteReachTime = 0.35f;

	/** Lokmanin tabaktan agza gitme suresi. Bu surede tus birakilirsa lokma yenmez. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float BiteCarryTime = 0.9f;

	/** Iki lokma arasi en kisa ara (el geri donerken). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float BiteRestTime = 0.25f;

	/** El uzanmaya basladiktan kac saniye sonra kural denetlenir (elin uzandigi gorulsun). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float BiteCheckDelay = 0.15f;

	/** Her servisteki lokma sayisi (ekmek, corba, misafir, tuz, kadeh). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	TArray<int32> BitesPerService = { 4, 5, 5, 5, 4 };

	// ---- El isleri (tur 10, prototip sayilari): ekmekte sira dalgasi, corbada kasik dengesi.
	/** Ekmek: dalga sayisi (tabak bu kadar lokma). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	int32 WaveCount = 6;
	/** Dalgada bir misafirden digerine gecen sure: ilk / son dalga (sn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	float WaveStepFirst = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	float WaveStepLast = 0.45f;
	/** Oyuncunun sirasindaki pencere (+/- sn): ilk / son dalga. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	float WaveWindowFirst = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	float WaveWindowLast = 1.0f;
	/** Bu dalgadan (0'dan) itibaren dalga yari olasilikla ters yonden gelir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	int32 WaveReverseFrom = 3;
	/** Corba: kasik sayisi, kaseden agza cikis suresi (sn), salinim siddeti. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	int32 SpoonCount = 5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	float SpoonRiseTime = 2.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	float SpoonDrift = 0.95f;
	/** Bu kadar derecelik yatay fare hareketi kasik egimini 1 (dokulme siniri) degistirir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|ElIsi")
	float SpoonDegPerTilt = 28.f;

	/** Yasli tabagini servis basindan kac saniye sonra bitirir (ekmek, corba, misafir, tuz, kadeh). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	TArray<float> MealLength = { 48.f, 58.f, 50.f, 58.f, 52.f };

	// ---- Kurallar birikir: her servis can ile baslar, corbadan itibaren yasli beklenir ----

	/** Can servis basindan en erken / en gec kac saniye sonra calar (rastgele). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float BellDelayMin = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float BellDelayMax = 9.f;

	/** Yasli ilk lokmasini candan en erken / en gec kac saniye sonra alir (rastgele; corbada ElderTime sabit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float ElderDelayMin = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float ElderDelayMax = 6.f;

	// ---- Maskeli baskinlari (servis 4-5: rastgele) ve kural bozan misafirin goturulmesi ----

	/** Servis 4-5: yasli basladiktan su kadar saniye sonra (rastgele aralik) Maskeli yeniden gelir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	float RaidDelayMin = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	float RaidDelayMax = 30.f;

	/** Baskinin habercisi (muzik kisilir, ayak sesi, misafirler egilir) ile girisi arasi. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	float RaidOmenLead = 1.2f;

	/** Rastgele baskinlarda ensede bekleme ve yurume hizi (kisa baskin). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	float RaidNeckPause = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	float RaidWalkSpeed = 230.f;

	// ---- Goz temasi (Maskeli ensede): dizinin sirasi servis 3, 4, 5 (Maskeli, tuz, kadeh). ----
	/** Gercek gecis sayisi (yuz bir yandan girip bakisi kovalar, sonra cekilir). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|EyeContact")
	TArray<int32> EyePasses = { 2, 3, 4 };
	/** Sahte hamle sayisi (yarim girip geri cekilme). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|EyeContact")
	TArray<int32> EyeFeints = { 0, 1, 2 };
	/** Kovalama hizi (derece/sn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|EyeContact")
	TArray<float> EyeChaseSpeed = { 45.f, 70.f, 95.f };
	/** Oyunun toplam suresi (sn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|EyeContact")
	TArray<float> EyeDuration = { 9.f, 12.f, 14.f };
	/** Yuz nisangaha bu acidan yakinsa goz temasi birikir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|EyeContact")
	float EyeContactAngle = 14.f;
	/** Bu kadar birikirse ihlal (sn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|EyeContact")
	float EyeContactLimit = 0.6f;
	/** Uzaklasinca birikimin bosalma hizi (sn/sn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|EyeContact")
	float EyeContactDrain = 0.35f;
	/** Yuzun kameraya uzakligi (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|EyeContact")
	float EyeFaceDistance = 45.f;

	/** Her baskinda kurali bozan bir misafir goturulur (yeri bos kalir). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	bool bTakeGuests = true;

	/** Maskeli kurali bozan misafirin arkasinda bu kadar durur. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	float TakePause = 2.6f;

	/** Misafir sandalyesiyle birlikte bu kadar (cm) geri, karanliga cekilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	float TakePullBack = 140.f;

	/** Maskeli bu kadar (cm) yaklasinca secilen misafir kurali bozar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Raid")
	float TakeNoticeDistance = 280.f;

	/** Zorluk: her serviste can/yasli gecikme araligi bu kadar (sn) genisler. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float DelaySpreadPerService = 0.6f;

	/** Zorluk: her serviste ipucu suresi bu oranda kisalir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float HintShrinkPerService = 0.12f;

	/** Servis 3: yasli basladiktan kac saniye sonra Maskeli'nin habercisi gelir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float MaskedMealDelay = 8.f;

	/** Servis 4: yasli basladiktan kac saniye sonra tuzluk dolasmaya baslar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float SaltMealDelay = 6.f;

	/** Corba: yasli basladiktan kac saniye sonra bir misafir sol eliyle kasiga uzanip yakalanir (0: gosteri yok). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float HandDemoDelay = 4.f;

	/** Servis 5: yasli basladiktan kac saniye sonra can iki kez calar ve kadehler kalkar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float ToastMealDelay = 6.f;

	/** Bakis tabagin yerine bu kadar (cm) yakin geciyorsa yemege bakiyor sayilir (yemek kuculse de). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float FoodAimRadius = 16.f;

	/** Yasli ellerini masaya koyduktan kac saniye sonra servis kapanir. Tabak o ana kadar bitmemisse ihlal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Meal")
	float MealCloseDelay = 5.f;

	/** Lokma yenince calan kisa ses. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> BiteSound;

	/** Oyuncu tusu basili tutuyor mu (bLeftHand: sol el). Girdi de test de buradan girer. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetHoldInput(bool bDown, bool bLeftHand = false);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	int32 GetBitesLeft() const { return BitesLeft; }

	/** Maskeli icerideyken bakis bu acidan (derece, eksi: asagi) yukaridaysa bas kalkmis sayilir. Tabak yaklasik -30. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float HeadDownPitch = -20.f;

	/** Bas kalkinca yandaki hemen uyarir; bu kadar saniye icinde inmezse ihlal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float HeadUpGrace = 2.f;

	/** Maskeli bir muma bu mesafeden yakinsa mum kisilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float CandleDimRadius = 450.f;

	/** Iki ayak sesi arasi sure. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float StepInterval = 0.62f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> MusicLoop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> BellSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> SnuffSound;

	/** Maskelinin ayak sesi (mono olmali: konumdan calinir). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> FootstepSound;

	/** Maskeli icerideyken calan kalp atisi dongusu. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> HeartbeatSound;

	/** Kural bozulunca calan sert ses. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> WrongSound;

	/** Servis dogru tamamlaninca calan yumusak ses. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> RightSound;

	/** Maskeli ensedeyken duyulan nefes (mono: konumdan calinir). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> BreathSound;

	/** Goturme: kapi gicirtisi ve kapanis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> DoorSound;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> AmbienceLoop;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> AmbienceComponent;

	/** Oyuncu bir eylem yapti. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ReportAction(ESofraAction Action, FName Target, AActor* Source);

	/** Oyuncu tikladi. Focus: baktigi nesne (nullptr olabilir). Elinde nesne varsa onu kullanir. */
	void PlayerInteract(ASofraInteractable* Focus);

	/** Oyuncunun baktigi nesne degisti (nullptr: hicbir seye bakmiyor). */
	void ReportFocus(ASofraInteractable* Focus);

	/** Verilen servisin basina atlar, mumlari yeniden yakar. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void JumpToService(ESofraService NewService);
	/** Oynanis sirasindaki N. servis (1-7); ritim kapaliysa atlanir. */
	ESofraService ServiceByNumber(int32 Number) const;
	/** Sirada bir sonraki servis. */
	ESofraService NextInPlay(ESofraService S) const;
	/** Servisin oynanis sirasindaki numarasi (1'den). */
	int32 PlayNumber(ESofraService S) const;

	UFUNCTION(BlueprintPure, Category = "Sofra")
	ESofraService GetService() const { return Service; }

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetFlag(FName Flag);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool HasFlag(FName Flag) const { return Flags.Contains(Flag); }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	int32 GetCandlesLeft() const;

	// HUD icin: ihlal kizarmasi, maskeli kararmasi, servis arasi kararma (0-1).
	float GetHurt() const { return Hurt; }
	float GetDread() const { return Dread; }
	float GetFade() const { return Fade; }
	/** Final: maske yuze gelirken 0 -> 1; HUD ekrani karartip iki goz deligi birakir. */
	float GetMaskOn() const { return MaskOn; }

	// Yazili kartlar (HUD cizer): acilis, servis basligi, yanma, kapanis. Opaklik 0-1.
	const FString& GetCardTitle() const { return CardTitle; }
	const FString& GetCardSub() const { return CardSub; }
	float GetCardAlpha() const { return CardAlpha; }

	/** Acilis ya da jenerik karti ya da son can goturulmesi ekranda mi (herhangi bir tus ya da tik gecer). */
	bool IsIntro() const { return bIntro || bIntroScene || bCredits || bTakenBeatActive; }
	/** Acilis sahnesi, final ayna sahnesi ya da ceza/goturme anlari: nisangah, ipucu ve halkalar gizlenir. */
	bool IsCutsceneActive() const { return bIntroScene || bEndMirrorActive || bTakenBeatActive || bPunishHudHidden; }

	// --- El isi geri bildirim halkasi (ortak sistem; ekmek, corba, tuz, kadeh) ---
	/** Hedef nesnenin ustunde daralan zaman halkasi: Duration sn sonra dis halka ic cembere deger. */
	void ShowTimingRing(const FVector& WorldPos, float Duration, const AActor* Follow = nullptr);
	/** Halkayi sonuclandir: 1 basari (altin parlama), 2 hata (kirmizi titreyip kirilir), 3 uyari (kehribar titreme). At verilmezse acik halkanin yeri. */
	void ResolveRing(int32 Result, const FVector* At = nullptr);
	/** Kucuk halka 'pop'u: bWave = dalganin sirasi gelen misafirin ekmeginde sonuk; degilse gri (bos tik). */
	void PopRing(const FVector& WorldPos, bool bWave);
	/** Corba denge yayi: kasik ustunde guvenli bolge + egim isareti + agza yolculuk cemberi. */
	void ShowBalanceArc(bool bOn, const FVector& WorldPos = FVector::ZeroVector, float Tilt = 0.f, float Progress = 0.f, bool bBig = false);
	bool GetTimingRing(FVector& OutAt, float& OutFrac) const;
	bool GetBalanceArc(FVector& OutAt, float& OutTilt, float& OutProgress, bool& bOutBig) const;
	bool IsBalanceArcOn() const { return bBalanceArc; }
	/** Zaman halkasi ya da denge yayi gorunuyor: nisangah gizlenir (ust uste binmesin). */
	bool IsRingTaskOn() const { return bBalanceArc || bTimingRing || GobletPhase >= 2; }
	const TArray<FSofraRingFx>& GetRingFx() const { return RingFx; }
	float GetRingNow() const;
	static FVector RingPoint(const AActor* Item);
	void SkipIntro();

	/** Su an tiklamak bir sey yapar mi (nisangah halka olur). */
	bool WantsRing(const ASofraInteractable* Focus) const;

	// Duraklatma menusu, acilis ekrani ve ayarlar.
	bool IsPaused() const { return bPaused; }
	bool IsTitleScreen() const { return bTitleScreen; }
	bool IsTitleSettings() const { return bTitleSettings; }
	bool IsMenuOpen() const { return bPaused || bTitleScreen || bCredits; }
	int32 GetTitleSelection() const { return TitleSelection; }
	// Alp'in arayuzu: ayarlar paneli (acilistan ya da duraklatmadan), oyun sonu ekrani, nisangah.
	/** Ayarlar paneli acik mi (acilis ya da duraklatma ustunde). */
	bool IsSettingsOpen() const { return (bTitleScreen && bTitleSettings) || (bPaused && bPauseSettings); }
	/** Ayarlar panelinde secili satir: 0 ses, 1 fare, 2 grafik, 3 y ekseni, 4 fps, 5 geri. */
	int32 GetSettingsSelection() const { return bTitleScreen ? TitleSelection : PauseSelection; }
	/** Ayarlar satirina dogrudan deger (kaydirici: ses 0-100, fare 3-25 onda bir; secenek: sira). */
	void SetSettingsRowValue(int32 Row, int32 Value);
	/** Finalden sonra oyun sonu ekrani (jenerik) acik mi; opakligi 0-1. */
	bool IsCreditsScreen() const { return bCredits; }
	float GetCreditsAlpha() const;
	/** Elde nesne var mi (nisangah alt parantezi icin; yalniz okuma). */
	bool HasHeldItem() const { return Held.IsValid(); }
	/** Son basarili el isinin (lokma, dogru sira, kasik agza) gercek zamani; nisangah atimi buna baglidir. */
	double GetHandSuccessTime() const { return HandSuccessTime; }
	void EnterTitleScreen();
	void SyncMenuCursor();
	void SetMenuSelection(int32 NewSelection);
	bool WasRecentlyUnpaused() const;
	void SetPaused(bool bNewPaused);
	void TogglePause();
	int32 GetPauseSelection() const { return PauseSelection; }
	void PauseMenuMove(int32 Delta);
	void PauseMenuAdjust(int32 Delta);
	void PauseMenuSelect();
	float GetMouseSpeed() const { return MouseSpeedTenths * 0.1f; }
	int32 GetVolumePercent() const { return VolumePercent; }
	bool GetInvertY() const { return bInvertYSetting; }
	int32 GetQualityLevel() const { return QualityLevel; }
	bool GetShowFps() const { return bShowFpsSetting; }
	/** Parlaklik: adim basina 0.1 EV, 0 = -0.5 EV, 5 = bugunku goruntu, BrightnessMaxStep = en parlak. */
	static constexpr int32 BrightnessDefaultStep = 5;
	static constexpr int32 BrightnessMaxStep = 20;
	int32 GetBrightnessStep() const { return BrightnessStep; }
	float GetBrightnessEV() const { return (BrightnessStep - BrightnessDefaultStep) * 0.1f; }
	float GetBrightness01() const { return float(BrightnessStep) / float(BrightnessMaxStep); }
	void RestartFromOpening();
	/** Ilk serviste acilis karti sonrasi kisa sureli kontrol satiri opakligi (0-1). */
	float GetControlsHintAlpha() const { return ControlsHintAlpha; }
	/** Kontrol satirinin yazisi: ilk ekmekte el tuslari, ilk corbada kasik. */
	FString GetControlsHintText() const;
	/** Kasik kalkarken fare kamerayi degil kasigi oynatir. */
	bool WantsSpoonMouse() const { return bSpoonOn || GobletPhase >= 2; }
	/** Kadeh hizalama: dikey fare hareketi (bakis derecesi, yukari arti) kadehi kaldirir/indirir. */
	void AddGobletMouse(float Degrees) { GobletMouse += Degrees; }
	/** Kadeh dikey gostergesi: oyuncu kadehi, yaslinin kadehi, bant (0..1 olcekli), ilerleme. */
	bool GetGobletGauge(FVector& OutAt, float& OutElder, float& OutPlayer, float& OutBand, float& OutProgress, bool& bOutGood, bool& bOutAbove) const;
	/** Gorsel okuma: kasik dengesi aktif mi, mevcut egim (-1..1), ilerleme (0..1) ve el tarafi. */
	bool IsSpoonActive() const { return bSpoonOn; }
	// Gosterge dokulme sinirina gore olceklenir: son kasiklarda guvenli bolge daralir.
	float GetSpoonTilt() const { return SpoonTilt / FMath::Max(SpoonSpillAt, 0.1f); }
	float GetSpoonProgress() const { return SpoonP; }
	bool IsSpoonLeft() const { return bSpoonLeft; }
	/** Kasik egimi icin yatay fare hareketi (bakis derecesi cinsinden). */
	void AddSpoonMouse(float Degrees) { SpoonMouse += Degrees; SpoonMouseAbs += FMath::Abs(Degrees); }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	const FSofraRule* FindViolatedRule(ESofraAction Action, FName Target) const;
	void StartService(bool bRelight);
	void RestartAfterFail();
	void RestartMeal();
	/** Siyah zemin ustune yazi. Tag: log icin ASCII ad. Delay: kararma icin once beklenen sure. */
	void ShowCard(const TCHAR* Tag, const FString& Title, const FString& Sub, float Seconds, float Delay = 0.f);
	void EndIntro();
	void EndCredits();
	void CompleteService();
	void AdvanceService();
	void RingBell();
	void ElderBegins();
	void GuestsFollowElder();
	void SoupDemoReach();
	void SoupDemoCaught();
	void SoupDemoEnd();
	ASofraGuest* FindImpatient() const;
	void ApplyServiceProps();
	void ResetCandleDim();
	void StartHeartbeat();
	void StopHeartbeat();
	void MaskedOmen();
	void GuestsBow();
	void MaskedEnters();
	void TickMasked(float DeltaSeconds);
	void TriggerViolation(FName RuleId);
	/** Servisteki ilk yanlis el: uyari (bilek tutulur, el geri itilir), can gitmez. Uyari verildiyse true. */
	bool WarnWrongHand(const FVector& HandAt, bool bWrongLeft);
	void SnuffNextCandle();
	void EndViolation();
	void Fail();
	void StartWarning();
	void StopWarning();
	ASofraGuest* FindNeighbor() const;
	ASofraGuest* FindElder() const;

	// Geri bildirim: ihlalden sonra yandakiler dogrusunu gosterir, dogru yapinca onaylar.
	void ShowHint();
	void HintStep();
	void EndHint();
	void RestoreWatch(ASofraGuest* Guest);
	void ReleaseHandsLater(ASofraGuest* Guest, float Seconds);
	void TickHands();
	ASofraPlayerPawn* GetPawn() const;
	ASofraInteractable* FindItem(FName ItemId) const;
	void StartMusic();
	void StopMusic();
	void SetMusicPitch(float Pitch);

	// Tasinan nesneler (tuzluk, kadeh) ve masadaki hareketli esyalar.
	void BuildSeating();
	void ResetProps();
	void MoveProp(AActor* Actor, const FVector& Location, const FRotator& Rotation, float Duration, float Delay = 0.f);
	void TickMoves(float DeltaSeconds);
	void PickUp(ASofraInteractable* Item);
	void DropHeld(const FVector& Location);
	void UseHeld();
	void GetAim(float& OutYaw, float& OutPitch) const;
	FTransform GetSeat() const;
	FVector GuestTableSpot(const ASofraGuest* Guest) const;
	FVector HomeLocation(const AActor* Actor) const;
	void SaltHop();
	void DutyTimeout();
	void ToastRaise();
	void ToastPour();
	void ToastWait();

	// Yemek (lokma) mekanigi.
	bool IsMealService() const;
	void StartMeal();
	void TickMeal(float DeltaSeconds);
	void BiteEaten();
	void ElderFinished();
	void CloseMeal();
	/** El su an yemege uzanirsa hangi kural bozulur (yoksa NAME_None). */
	FName MealViolation(bool bLeftHand) const;
	float MealLengthNow() const;

	TWeakObjectPtr<ASofraInteractable> Food;
	bool bHoldInput[2] = { false, false };
	/** 0: bos, 1: el uzaniyor, 2: lokma agza gidiyor, 3: el donuyor. */
	int32 BitePhase = 0;
	float BiteTime = 0.f;
	bool bBiteLeft = false;
	int32 BitesLeft = 0;
	int32 BitesTotal = 0;
	float MealClock = 0.f;
	bool bElderFinished = false;
	/** Testte servis surelerini kisaltir (kurallar ayni yoldan isler). */
	float MealScale = 1.f;
	float ServiceStartTime = 0.f;
	// Olu bekleme olcumu: oyuncunun tabagi bittigi an ve sonrasinda HICBIR SEY olmadan gecen sure.
	float PlateDoneAt = -1.f;
	float IdleAfterPlate = 0.f;
	int32 RaidsThisService = 0;
	bool bRushed = false;
	// RITIM bolumu acik mi (oturmazsa kapatilir: 6 servis).
	bool bRhythmOn = true;

	// ---- RITIM: misafirler tak-tak-TAK vurur; zayif sol el, guclu sag el; Yasli el kaldirinca bir olcu sus.
	struct FRitBar
	{
		float T = 0.f;
		float B = 0.5f;      // vurus araligi
		bool bSilent = false;
		bool bWatch = false;
		bool bGrace = false; // ilk olcu ve kalip degisimi cezasiz
		bool bAlt = false;   // tak-TAK-tak
		int32 Miss = 0;
		bool bBad = false;
		bool bLogged = false;
	};
	struct FRitBeat
	{
		float T = 0.f;
		bool bStrong = false;
		int32 Bar = 0;
		bool bHit = false, bGone = false, bCued = false, bSnd = false, bRing = false;
	};
	TArray<FRitBar> RitBars;
	TArray<FRitBeat> RitBeats;
	bool bRitOn = false;
	bool bRitWarned = false;
	/** Tur 15: ritimde yanlis el uyarisi ayri (ilk OffBeat ve ilk WrongHandBeat ayri ayri uyari). */
	bool bRitWarnedHand = false;
	bool bRitHandUp = false;
	bool bRitPrev[2] = { false, false };
	float RitClock = 0.f;
	float RitEndAt = 0.f;
	int32 RitHits = 0;
	int32 RitTotal = 0;
	int32 RitTestNext = 0;
	int32 RitShotMask = 0;
	float RitTestRelease = -1.f;
	bool bRitTestAll = false;
	// Akis testi odagi gercek taramadan alir (tur 11 odak gerilemesi testte gorulmedi).
	bool bFlowFocusOk = false;
	bool bFlowFocusFail = false;
	void StartRitim();
	void TickRitim(float DeltaSeconds);
	void RitHand(bool bLeft);
	void TickFlowRitim();

	// ---- DUA (yasliyi izle): Yasli bir hareket yapar, misafirler taklit eder; Maskeli yaparsa herkes donar.
	struct FDuaMove
	{
		uint8 Move = 1;      // oyuncu gozunden: 1 sol el, 2 sag el, 3 iki el masaya, 4 bas egme
		bool bMasked = false;
		bool bWatch = false; // 'once izle': yargilanmaz
		float At = 0.f;
		float P = 1.6f;      // pencere
		uint8 State = 0;     // 0 bekliyor, 1 lider oynadi, 2 misafirler oynadi
		bool bDone = false;
	};
	TArray<FDuaMove> DuaMoves;
	bool bDuaOn = false;
	float DuaClock = 0.f;
	float DuaEndAt = 0.f;
	int32 DuaJudged = 0;
	int32 DuaTotal = 0;
	int32 DuaOk = 0;
	bool bDuaWarned = false;
	bool bDuaMaskShown = false;
	bool bDuaPrev[2] = { false, false };
	float DuaPressAt = -1.f;
	uint8 DuaPressMove = 0;
	float DuaPitchTop = 0.f;
	int32 DuaRingFor = -1;
	int32 DuaTestDone = 0;
	void StartDua();
	void TickDua(float DeltaSeconds);
	void DuaAct(uint8 Move, float AtClock);
	void DuaFault(FName Rule, const TCHAR* Why);
	void DuaVisual(int32 Index, bool bLeader);
	FVector DuaRingAt(uint8 Move, bool bCenter);
	bool bDuaTestAll = false;
	int32 DuaShotMask = 0;
	float DuaTestRelease = -1.f;
	void TickFlowDua();
	float LastBumpAt = -10.f;
	/** Maskeli baskini suruyor (habercisinden cikisina kadar): servis saati durur. */
	bool bRaid = false;
	/** Servisin ozel isi (tuzu gecirmek, kadehi dokmek) yapildi. */
	bool bDutyDone = false;
	/** Ilk (ogretici) baskin mi: yandakiler once oyuncuya bakar. */
	bool bTutorialRaid = false;
	/** Bu servisin baskini henuz gelmedi: yasli tabagini bitirmeden once gelir (servis saati onu bekler). */
	bool bRaidPending = false;
	/** Bu baskinda kurali bozacak misafir ve goturme asamasi (0 bekliyor, 1 kurali bozdu, 2 Maskeli arkasinda, 3 geri cekiliyor). */
	TWeakObjectPtr<ASofraGuest> Victim;
	int32 TakePhase = 0;
	float TakeClock = 0.f;
	/** Goturme: Maskeli'nin eli omza indi, misafir irkildi. */
	bool bTakeFlinched = false;

	// Goz temasi oyunu durumu.
	enum class EEyeDir : uint8 { Right = 0, Left = 1, Above = 2, Below = 3 };
	static const TCHAR* EyeDirName(EEyeDir Dir);
	EEyeDir PickNextEyeDir(bool bFirstSegment);
	void BeginEyeSegment(EEyeDir Dir);
	void StartEyeContact();
	void TickEyeContact(float DeltaSeconds);
	void EndEyeContact(bool bViolated);
	void TickEyeDemo(float DeltaSeconds);
	/** Yakin yuzu kameranin cevresinde (koltuga gore yaw/pitch) yerlestirir. */
	void PlaceFace(float RelYaw, float Pitch, float EyeGlow);
	/** Misafirlerin bakabildigi gorunmez nokta (gosteri ve goturme). */
	AActor* GetEyeMark();
	/** 0: yok, 1: suruyor, 2: bu baskinda bitti. */
	int32 EyePhase = 0;
	float EyeClock = 0.f;
	float EyeSegClock = 0.f;
	float EyeFaceYaw = 180.f;
	float EyeFacePitch = -20.f;
	float EyeContact = 0.f;
	float EyeContactMax = 0.f;
	int32 EyeSide = 1;
	EEyeDir EyeDir = EEyeDir::Right;
	int32 EyeVerticalCount = 0;
	bool bEyeFirstEventDone = false;
	/** -SofraEyeShot icin zorlanan yon sirasi (bossa normal kural isler). */
	TArray<EEyeDir> EyeForcedDirs;
	int32 EyeSeg = 0;
	int32 EyePassDone = 0;
	int32 EyePassTotal = 0;
	float EyeSegLength = 3.f;
	float EyeSpeedNow = 45.f;
	/** Her parca: 0 gercek gecis, 1 sahte hamle. */
	TArray<uint8> EyePlan;
	bool bEyeTestStare = false;
	/** Goz temasi ihlalinde yuz ihlal boyunca kalir. */
	bool bEyeHoldFace = false;
	float EyeLogClock = 0.f;
	/** Ogretme: servisteki ilk goz temasi can goturmez (yandaki basini cevirir). */
	bool bEyeWarned = false;
	/** 0..1 yuz nisangaha ne kadar yakin (mum titremesi, kalp, vinyet). */
	float EyeAlarm = 0.f;
	/** Ihlalden sonra dogru davranisi gosteren tekrar (misafir basini obur yana cevirir). */
	bool bEyeReplay = false;
	/** Ogretme bakisi: 0 yok, 1 kamera hedefte, 2 eski yere iniyor (bu surede bas kaldirma sayilmaz). */
	int32 TeachPhase = 0;
	FRotator TeachReturn = FRotator::ZeroRotator;
	FTimerHandle EyeReplayTimer;
	void EyeReplay();
	/** Kamerayi bir noktaya yumusakca cevirir; bas egik kurali bozulmasin diye bakis asagida tutulur. */
	void TeachLook(const FVector& Target, float Seconds, float TurnSeconds, bool bLock = false);
	/** Servis 3 gosterisi: 0 yok, 1 suruyor, 2 bitti. */
	int32 EyeDemoPhase = 0;
	float EyeDemoClock = 0.f;
	int32 EyeDemoSide = 0;
	int32 EyeDemoTurns = 0;
	FVector EyeDemoFacePos = FVector::ZeroVector;
	/** Gosteride Maskeli'nin egilmeyi bitirdigi an (-1: henuz yolda). */
	float EyeDemoArrive = -1.f;
	/** Maskeli'yi misafirin arkasina, Side tarafindan omzunun ustune egilecek bicimde yerlestirir. */
	void StageDemo(class ASofraGuest* Guest, int32 Side);
	FVector EyeDemoMid(const class ASofraGuest* Guest) const;
	TWeakObjectPtr<ASofraGuest> EyeDemoGuest;
	UPROPERTY()
	TObjectPtr<AActor> EyeMark;
	struct FTakenSeat
	{
		TWeakObjectPtr<ASofraGuest> Guest;
		TWeakObjectPtr<AActor> Chair;
		FTransform GuestHome;
		FTransform ChairHome;
	};
	TArray<FTakenSeat> Taken;
	/** Goturmenin yapildigi servisler: servis bastan baslarsa ikinci kez goturulmez. */
	TSet<int32> TakenInService;
	void RaidOmen();
	void PickVictim();
	void TickTake(float DeltaSeconds);
	void FinishTake();
	void RestoreTaken();
	float BellDelayNow();
	float ElderDelayNow();
	float HintTime() const;
	/** Son bozulan kural: ipucu buna gore gosterilir. */
	FName LastRule;
	/** Can ve yasli gecikmeleri; test kosularinda sabit tohum. */
	FRandomStream Rng;
	/** Son basilan tus hangi elin (true: sol el = sag fare tusu). */
	bool bInteractLeft = false;
	/** Tutulan nesne sol elde. */
	bool bHeldLeft = false;
	/** Sol elle uzanip yakalanan misafir gosterisi (corba). */
	TWeakObjectPtr<ASofraGuest> HandDemoGuest;
	FTimerHandle HandDemoTimer;
	void HandDemoReach();
	void HandDemoCaught();
	void HandDemoEnd();
	/** Yalanci misafir (servis 3-5): kurali bilerek erken bozar; LiarQuiet sn kimse karismaz, sonra yakalanir. */
	TWeakObjectPtr<ASofraGuest> Liar;
	/** Yakalanan yalanci: bir sonraki baskinda Maskeli onu goturur. */
	TWeakObjectPtr<ASofraGuest> Marked;
	/** 0 yok, 1 kapiya bakiyor (isaret), 2 kurali bozuyor, 3 yakalandi. */
	int32 LiarPhase = 0;
	float LiarCaughtAt = 0.f;
	float LiarQuiet = 3.f;
	FName LiarRule;
	/** Yalancinin ciktigi servisler: servis bastan baslarsa yinelenmez. */
	TSet<int32> LiarInService;
	FTimerHandle LiarTimer;
	void LiarOmen();
	void LiarBreaks();
	void LiarCaught();
	void LiarEnd();
	/** false: yakalanan misafir goturulmek uzere isaretlenmez (el degisimini kaciran misafir yalniz azarlanir). */
	bool bLiarMark = true;
	/** Cift can (servis 4-5): yeme eli degisir. true = sol elle yenir (sag fare tusu); kadeh de obur ele gecer. */
	bool bEatLeftNow = false;
	/** Bu serviste kalan cift can sayisi (servis 4: 1, servis 5: 2). */
	int32 SwapsLeft = 0;
	/** Siradaki cift canin servis saati (MealClock); cok buyukse henuz kurulmadi. */
	float NextSwapClock = 0.f;
	/** Son cift canin ani; SwapGrace sn boyunca eski el ihlal sayilmaz. */
	float SwapAt = -100.f;
	float SwapGrace = 2.5f;
	float BiteStartedAt = 0.f;
	bool bSwapTaught = false;
	bool CanSwapNow() const;
	void DoubleBell();
	/**
	 * Final (servis 5'ten sonra). 1: herkes oyuncuya doner, yasli maskeyi iter. 2: maske tabakta, oyuncu bekleniyor.
	 * 3: maske takildi. 4: reddedildi, Maskeli geliyor. 5: kaldirildi karti. 6-7: son iki kart.
	 */
	int32 FinalPhase = 0;
	float FinalTime = 0.f;
	float FinalHold = 0.f;
	float MaskOn = 0.f;
	bool bFinalLooking = false;
	float FinalWait = 12.f;
	float FinalHoldNeed = 2.f;
	FVector FinalFrom = FVector::ZeroVector;
	FVector FinalTo = FVector::ZeroVector;
	TWeakObjectPtr<AActor> FinalMask;
	void StartFinal();
	void TickFinal(float DeltaSeconds);
	void TickFinalEnd(float DeltaSeconds);
	/**
	 * Karanlik tur (servis 5, kadeh dokuldukten sonra, ikinci cift candan once; bir kez).
	 * 1: haberci (alevler 1,5 sn titrer). 2: karanlik (mumlar ~%6), 3 sn sonra Maskeli baskini. 3: mumlar yeniden yaniyor.
	 */
	int32 DarkPhase = 0;
	float DarkClock = 0.f;
	float DarkLevel = 1.f;
	bool bDarkDone = false;
	bool bDarkRaid = false;
	float DarkMin = 12.f;
	float DarkLight = 0.06f;
	float DarkRaidAfter = 2.2f;
	float DutyDoneAt = 0.f;
	void TickDark(float DeltaSeconds);
	void FinalSet(int32 Phase);
	void ToastBell();
	void EndRaid();
	void DutyDone();
	/** Tabak dolu kalkti: servis onay sesi olmadan kapanir. */
	bool bQuietClose = false;
	FTimerHandle MealTimer;

	// Otomatik testler (-SofraShot, -SofraFlow, -SofraPauseShot, -SofraTitleShot).
	void RunShotTest();
	void TickFlowTest();
	/** -SofraHuman=<mod>: insan olcutu test oyunculari (acemi, pasif, spam; corbada acemi_corba, durgun). */
	void TickHumanTest();
	int32 HumanMode = 0;
	// Dua/Ritim insan kosulari (12-17): siradaki hamle, basma ani, birakma ani.
	int32 HumanSeq = -1;
	float HumanAt = -1.f;
	float HumanRelease = -1.f;
	bool HumanWrong = false;
	int32 HumanWrongN = 0;
	void TickHumanDuaRitim();
	bool bHumanHeld = false;
	// Insan testi (tuz/kadeh): alt durum, tepki zamanlari, goz temasindan kacis tepkisi.
	int32 HumanSub = 0;
	float HumanSubAt = -1.f;
	int32 HumanStartService = -1;
	int32 HumanSaltTries = 0;
	int32 HumanWrongHand = 0;
	int32 HumanWrongHandWarn = 0;
	float HumanBurnAt = -1.f;
	bool bHumanEyeDanger = false;
	float HumanEyeReactAt = -1.f;
	float HumanEyeAccMax = 0.f;
	int32 HumanEyeViol = 0;
	TArray<FVector2D> HumanGobletSeen;
	void TickHumanEye(float T, float Dt);
	bool bHumanEarlyDone = false;
	bool bHumanBurned = false;
	int32 HumanClicks = 0;
	int32 HumanFaults = 0;
	float HumanReactAt = -1.f;
	float HumanNextTap = 0.f;
	TArray<FVector2D> HumanTilts;
	int32 HumanShots = 0;
	float HumanShotAt = -1.f;
	int32 HumanPrevBites = -1;
	/** Akis testi: komsu jesti kareleri (baslangic, temas, bitis). */
	FString NudgeShotKind;
	float NudgeShotT0 = -1.f;
	int32 NudgeShotK = 0;
	uint8 NudgeShotDone = 0;
	void NudgeShots(const TCHAR* Kind, uint8 Bit);
	/** Son erken-tik cezasinin dalgasi (ardindan bir dalga yalniz itilir). */
	int32 WaveEarlyFaultK = -10;
	void TickPauseShotTest();
	void TickTitleShotTest();
	void TestShot(const TCHAR* Name);
	void AdjustSetting(int32 SettingIndex, int32 Delta, bool bCycleQuality = false);
	void FinishTitleToGame();
	FString SettingsSlotName() const;
	void LoadSettings();
	void SaveSettings() const;
	void ApplySettings();
	void ApplyQualitySettings();
	void OnAppActivationChanged(const bool bIsActive);

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraGuest>> Guests;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraCandle>> Candles;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraInteractable>> Interactables;

	UPROPERTY(Transient)
	TObjectPtr<ASofraMasked> Masked;

	/** "Service.Bread" / "Service.Soup" / "Service.Masked" etiketli aktorler: sadece kendi servisinde gorunur. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> ServiceProps;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HeartComponent;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> StepAttenuation;

	struct FPropMove
	{
		TWeakObjectPtr<AActor> Actor;
		FVector FromLocation = FVector::ZeroVector;
		FVector ToLocation = FVector::ZeroVector;
		FQuat FromRotation = FQuat::Identity;
		FQuat ToRotation = FQuat::Identity;
		float Elapsed = 0.f;
		float Duration = 0.5f;
		float Delay = 0.f;
		bool bStarted = false;
	};
	TArray<FPropMove> Moves;

	/** Nesnelerin haritadaki ilk yerleri: her servis basinda buraya doner. */
	TMap<TWeakObjectPtr<AActor>, FTransform> Home;

	/** Misafirler, oyuncunun sagindakinden baslayip masayi dolasarak solundakine kadar. */
	TArray<TWeakObjectPtr<ASofraGuest>> Seating;

	/** Her misafirin kadehi ("Service.Goblet" etiketli en yakin esya). */
	TMap<TWeakObjectPtr<ASofraGuest>, TWeakObjectPtr<AActor>> GuestGoblets;

	/** "Sofra.Bell" etiketli aktor: yasli onu eliyle calar, misafirler isaret eder. */
	TWeakObjectPtr<AActor> BellActor;

	// Tuzlugun elden ele gecisi: veren sag eliyle uzatir, alan sol eliyle alir.
	TWeakObjectPtr<ASofraGuest> SaltGiver;
	TWeakObjectPtr<ASofraGuest> SaltTaker;
	float SaltHopStart = 0.f;
	bool bSaltOffering = false;

	/** Kadehler misafirlerin sag elinde (kaldirma ve dokme sirasinda). */
	bool bGobletHands = false;

	TArray<TWeakObjectPtr<ASofraGuest>> HintGuests;
	int32 HintPhase = 0;

	float Hurt = 0.f;
	float Dread = 0.f;
	float DreadTarget = 0.f;
	float Fade = 1.f;
	float FadeTarget = 0.f;

	// Kart: CardFrom-CardUntil arasi (dunya zamani) ekranda; o surede zemin siyah tutulur.
	FString CardTitle;
	FString CardSub;
	float CardAlpha = 0.f;
	float CardFrom = 0.f;
	float CardUntil = -1.f;
	bool bCardHeld = false;
	bool bIntro = false;
	float IntroStart = 0.f;
	FTimerHandle IntroTimer;
	bool bCredits = false;
	float CreditsStart = 0.f;
	int32 MaskedStrikes = 0;
	bool bBreathPlayed = false;

	TWeakObjectPtr<ASofraInteractable> Held;
	float HeldSince = 0.f;
	FVector SaltOfferSpot = FVector::ZeroVector;
	int32 SaltIndex = 0;
	// Kadeh el isi: 3 kadeh; kaldir (halka) -> yaslinin kadehinin HEMEN ALTINDA tut (dikey gosterge) -> yasli icince birak (halka).
	float WorkLogClock = 0.f;
	int32 GobletPhase = 0; // 0 yok, 1 kaldirma penceresi, 2 hizalama, 3 yasli iciyor, 4 birakma penceresi
	int32 GobletRound = 0;
	int32 GobletRounds = 3;
	float GobletT = 0.f;
	float GobletPhaseT = 0.f;
	float GobletH = -10.f;
	float GobletE = 0.f;
	float GobletGood = 0.f;
	float GobletAbove = 0.f;
	float GobletMouse = 0.f;
	bool bGobletLeft = true;
	bool bGobletWrongPrev = false;
	float GobletRaiseWin = 2.6f;
	float GobletReleaseWin = 2.5f;
	/** Yaslinin kadeh hizi (cm/sn), bant (cm, prototip 6 -> 4 kolay x1.3), bantta gereken sure (sn). */
	float GobletSpeed[3] = { 4.f, 6.f, 8.f };
	float GobletBand[3] = { 7.f, 6.f, 5.f };
	float GobletNeed[3] = { 2.5f, 3.f, 3.5f };
	FVector GobletAt = FVector::ZeroVector;
	FVector GobletElderBase = FVector::ZeroVector;
	void TickGoblet(float DeltaSeconds);
	void GobletStartRound();
	void GobletEndRound();
	void GobletFault(FName Rule, const TCHAR* Why);
	// Tuz el isi: 3 tur; her tur yakala (daralan halka) -> tabaga BIR kez silk (ayni el) -> saga OBUR elle ver.
	int32 SaltRound = 0;
	int32 SaltRounds = 3;
	int32 SaltShakes = 0;
	/** Uzatilan tuzlugu yakalama penceresi (sn), tur basina (prototip 1.6 -> 1.0, kolay carpan 1.3). */
	float SaltOfferWin[3] = { 2.1f, 1.7f, 1.3f };
	/** Elde tutma penceresi (silk + ver, sn), tur basina (prototip 4.0 -> 2.6, x1.3). */
	float SaltHoldWin[3] = { 5.2f, 4.3f, 3.4f };
	void SaltFail(FName Rule, const TCHAR* Why);
	void SaltNextRound(bool bFromLeft);
	bool bTestWrong = false;

	TSet<FName> Flags;
	TWeakObjectPtr<ASofraGuest> WarningGuest;
	TWeakObjectPtr<ASofraGuest> DemoGuest;
	float StepTime = 0.f;
	ESofraService Service = ESofraService::Bread;
	bool bInViolation = false;
	bool bFailed = false;
	/** Bu serviste yanlis el icin uyari verildi mi (ilki can goturmez). */
	bool bHandWarned = false;
	bool bTestHandWarnSeen = false;
	bool bServiceDone = false;
	float LookTime = 0.f;
	float MusicPitch = 1.f;

	FTimerHandle BellTimer;
	FTimerHandle CandleTimer;
	FTimerHandle StareTimer;
	FTimerHandle WarningTimer;
	FTimerHandle FailTimer;
	FTimerHandle ElderTimer;
	FTimerHandle FollowTimer;
	FTimerHandle AdvanceTimer;
	FTimerHandle MaskedTimer;
	FTimerHandle DemoTimer;
	FTimerHandle SeqTimer;
	FTimerHandle DutyTimer;
	FTimerHandle HintTimer;
	FTimerHandle BellHandTimer;

	FTimerHandle TestTimer;
	int32 TestStep = 0;
	int32 TestSub = 0;
	/** -SofraService=2 kosusu: sol el ve baskinda lokma ihlallerini dener. */
	bool bTestAlt = false;
	int32 TestMark = 0;
	/** Goturme goruntuleri: 0 bekle, 1-2 goturulene bak ve goruntule, 3 baskin bitsin, 4 bos sandalyeye bak. */
	int32 TestTake = 0;
	float TestTakeTime = 0.f;
	int32 TestRaidShot = -1;
	/** -SofraInputLog: gercek girdi testi icin lokma/girdi olaylari loga yazilir. */
	bool bInputLog = false;
	/** -SofraService=3 kosusu: tuz servisinde bilerek yanar; ayni servisin bastan basladigi ve goturulenin geri gelmedigi olculur. */
	bool bTestFail = false;
	int32 TestFailPhase = 0;
	int32 TestFailTaken = 0;
	/** Yalanci misafir testi: goruntu asamasi, goruntusu alinan servis, bilerek ornek alma (-SofraService=3). */
	int32 TestLiar = 0;
	int32 TestLiarShot = 0;
	int32 TestLiarCopy = 0;
	int32 TestEyeDemo = 0;
	int32 TestEyeShots = 0;
	int32 TestEyeViol = 0;
	float TestEyeTime = 0.f;
	float TestEyeWarnAt = -1.f;
	float TestLiarTime = 0.f;
	/** Cift can testi: goruntu asamasi, gorulen degisim sayisi, bilerek eski elle uzanma (-SofraService=4). */
	int32 TestSwap = 0;
	int32 TestSwapSeen = 0;
	int32 TestSwapWrong = 0;
	bool bTestSwapWrong = false;
	float TestSwapTime = 0.f;
	/** Final testi: -SofraService=5 kosusunda maske once bilerek alinmaz (reddetme yolu), sonra alinir. */
	bool bTestRefuse = false;
	int32 TestFinalSeen = 0;
	/** Karanlik tur testi: 1 kamera kaldirildi, 2 karanlik goruntulendi, 3 baskin goruntulendi, 4 bitti. */
	int32 TestDark = 0;
	float TestDarkTime = 0.f;
	int32 TestDarkGuests = 0;
	float HandDemoCaughtAt = 0.f;
	float TestStepTime = 0.f;

	// Duraklatma menusu ve ayar durumu.
	bool bPaused = false;
	bool bPausedMusic = false;
	bool bPausedHeart = false;
	int32 PauseSelection = 0;
	int32 MouseSpeedTenths = 10;
	int32 VolumePercent = 100;
	bool bInvertYSetting = false;
	/** 0: dusuk, 1: orta (varsayilan), 2: yuksek. */
	int32 QualityLevel = 1;
	int32 SavedQualityLevel = 1;
	bool bQualityFromCmdLine = false;
	bool bQualityFromCVarCmdLine = false;
	bool bShowFpsSetting = false;
	int32 BrightnessStep = BrightnessDefaultStep;
	int32 SavedBrightnessStep = BrightnessDefaultStep;
	bool bBrightnessFromCmdLine = false;
	/** Sahnenin tek sonradan isleme hacmi ve onun ilk ColorGain degeri (varsayilanda birebir geri yazilir). */
	TWeakObjectPtr<class APostProcessVolume> BrightnessVolume;
	FVector4 BrightnessBaseGain = FVector4(1.f, 1.f, 1.f, 1.f);
	bool bBrightnessOverrideBase = false;
	void ApplyBrightness();
	float UnpausedRealTime = -10.f;

	// Ilk servis kontrol ipucu (oturumda yalnizca bir kez, ~7 sn).
	bool bControlsHintShown = false;
	bool bSoupHintShown = false;

	// ---- El isleri durumu.
	bool IsHandWork() const;
	void TickHandWork(float DeltaSeconds);
	void WaveStart(float Wait);
	void WaveEnd(bool bCount);
	void TickWave(float DeltaSeconds, bool bClick, bool bLeft);
	void WaveBreaker();
	void TickWaveBreaker(float DeltaSeconds);
	void FinishWaveBreaker();
	void TickBreakerShotTest(float DeltaSeconds);
	void TickSpoon(float DeltaSeconds, bool bClick, bool bLeft);
	/** El isi hatasi: serviste ilk hata uyari (komsu durter, dogru ornek), sonrakiler ihlal. */
	void WorkFault(FName Rule, const TCHAR* Why, const FVector* At = nullptr);
	FVector SpoonAt = FVector::ZeroVector;
	TArray<TWeakObjectPtr<ASofraGuest>> WaveOrder;
	int32 WaveK = 0;
	int32 WaveDir = 1;
	int32 WavePlayerJ = 0;
	int32 WaveLastJ = -1;
	float WaveT0 = 0.f;
	float WaveStep = 0.55f;
	float WaveWin = 0.3f;
	bool bWaveOn = false;
	bool bWaveTaken = false;
	/** Ust uste kacirilan sira (tiklamadan izleyen oyuncu hemen cezalanmaz). */
	int32 WaveMisses = 0;
	/** Dalga saati (sira oyuncuda iken durur: dalga oyuncuyu bekler). */
	float WaveTime = 0.f;
	bool bWaveWait = false;
	float WaveWaitT = 0.f;
	/** Bu dalga 'once izle' turu mu (yalniz oyunun ilk dalgasi). */
	bool bWaveDemoNow = false;
	/** Oyuncu bu oyunda ilk lokmasini aldi mi (oncesinde erken tik can goturmez). */
	bool bWaveFirstBite = false;
	/** Ekmegi oyuncuya uzatan komsu. */
	TWeakObjectPtr<ASofraGuest> WaveOfferer;
	bool bWaveOfferRight = false;
	/** Erken tikta el aninda uzanir, komsu iter: bu zamana kadar el uzanik. */
	float HandPokeUntil = -1.f;
	bool bHandPokeLeft = false;
	void WaveOffer(bool bOn);
	void WavePoke(bool bLeft);
	/** Ekmek: sira oyuncuda mi (halka/parlama yalniz o zaman). */
	bool IsWaveTurn() const { return bWaveOn && (bWaveWait || WaveLastJ == WavePlayerJ - 1) && !bWaveTaken; }
	double HandSuccessTime = -100.0;
	/** El isi saati (kare basina en cok 0.05 sn ilerler). */
	float WorkClock = 0.f;
	bool bTimingRing = false;
	FVector TimingAt = FVector::ZeroVector;
	float TimingT0 = 0.f;
	float TimingDur = 1.f;
	/** Halka bu nesneyi izler (uzatilan tuzluk elde hareket ederken). */
	TWeakObjectPtr<const AActor> TimingFollow;
	TArray<FSofraRingFx> RingFx;
	bool bBalanceArc = false;
	FVector BalanceAt = FVector::ZeroVector;
	float BalanceTilt = 0.f;
	float BalanceProgress = 0.f;
	bool bBalanceBig = false;
	float HolderPopAt = -1.f;
	/** Basari vurusu: kamera FOV kisa sure yuzde 1.5 daralir. */
	float RingKickAt = -10.f;
	bool bRingKickOn = false;
	/** Servis basina FPS olcumu (gercek zaman; en dusuk 0.5 sn kovalarindan). */
	double FpsTime = 0.0, FpsBucketT = 0.0;
	int32 FpsFrames = 0, FpsBucketN = 0;
	float FpsMin = 0.f;
	int32 AppliedQualityLevel = -1;
	bool bWaveDemo = true;
	int32 WaveBreakerState = 0;
	float WaveBreakerAt = 0.f;
	TWeakObjectPtr<ASofraGuest> WaveBreakerGuest;
	int32 WaveBreakerPhase = 0;
	int32 WaveBreakerShotMask = 0;
	int32 WaveBreakerReturned = 0;
	TWeakObjectPtr<ASofraGuest> WaveBreakerHolder;
	TWeakObjectPtr<ASofraGuest> WaveBreakerNudger;
	TArray<TWeakObjectPtr<ASofraGuest>> WaveBreakerWatchers;
	bool bWorkWarned = false;
	bool bPrevClick = false;
	bool bAutoBite = false;
	float WorkPauseUntil = 0.f;
	bool bSpoonOn = false;
	bool bSpoonLeft = false;
	int32 SpoonHops = 0;
	float SpoonP = 0.f;
	float SpoonTT = 0.f;
	float SpoonTilt = 0.f;
	float SpoonImp = 0.f;
	float SpoonImpT = 0.f;
	float SpoonMouse = 0.f;
	float SpoonMouseAbs = 0.f;
	float SpoonMaxTilt = 0.f;
	/** Dokulme siniri (egim); son iki kasikta dar. */
	float SpoonSpillAt = 1.f;
	/** Dokulen kasigin sirasi: ayni kasik yeniden denenirken kolaylasir (haksiz tekrar olmasin). */
	int32 SpoonSpillK = -1;
	/** Kasigin kaydigi yon (+1/-1) ve hizi (egim/sn); ilk kasik yavas. */
	float SpoonDir = 1.f;
	float SpoonRate = 0.3f;
	/** Bu ilerlemede kayma yonu doner (yalniz ileri kasiklarda). */
	float SpoonFlipAt = 2.f;
	/** Insan testi: dokulme sayisi ve ilk kasikta dokuldu mu. */
	int32 HumanSpills = 0;
	bool bHumanFirstSpill = false;
	TArray<float> SpoonBumps;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> SpoonMesh;
	bool bControlsHintActive = false;
	float ControlsHintElapsed = 0.f;
	float ControlsHintAlpha = 0.f;
	FDelegateHandle AppActivationHandle;

	// -SofraPauseShot testi (duraklatma, ayar ve devam goruntuleri).
	int32 PauseShotStep = 0;
	float PauseShotRealTime = 0.f;
	float PauseShotGameMark = 0.f;

	// Acilis ekrani durumu ve -SofraTitleShot testi.
	bool bTitleScreen = false;
	bool bTitleSettings = false;
	bool bTitleStarting = false;
	bool bIsAutoRun = false;
	int32 TitleSelection = 0;
	float TitleTime = 0.f;
	TWeakObjectPtr<class ACameraActor> TitleCamera;
	int32 TitleShotStep = 0;
	float TitleShotRealTime = 0.f;
	float TitleShotMark = 0.f;

	// Ayarlar paneli duraklatmadan acildi (Geri ve ESC duraklatma paneline doner).
	bool bPauseSettings = false;
	/** Ayarlar paneli satirindan ayar: Enter (secenek ilerler) ya da A/D. Geri satirinda true doner. */
	bool SettingsRowSelect(int32 Row);
	void SettingsRowAdjust(int32 Row, int32 Delta);

	// Acilis sahnesi (~10 sn, yazisiz): kapidan masa boyunca izleme, goturme, yuruyup oturma.
	void StartIntroScene();
	void TickIntroScene(float DeltaSeconds);
	void RequestSkipIntroScene();
	void FinishIntroScene(bool bSkipped);
	void CleanupIntroScene();
	void TickIntroShotTest(float DeltaSeconds);

	bool bIntroScene = false;
	bool bIntroScenePlayed = false;
	bool bIntroSkipping = false;
	bool bIntroReached = false;
	bool bIntroLifted = false;
	bool bIntroGrabbed = false;
	bool bIntroFlinched = false;
	bool bIntroSnuffed = false;
	bool bIntroPulled = false;
	bool bIntroTakenLogged = false;
	bool bIntroRelit = false;
	bool bIntroSeatedLogged = false;
	float IntroSceneTime = 0.f;
	float IntroWalkStepClock = 0.f;
	TWeakObjectPtr<ASofraGuest> IntroTempGuest;
	TWeakObjectPtr<AActor> IntroChair;
	FTransform IntroChairHome = FTransform::Identity;
	TWeakObjectPtr<ASofraCandle> IntroSeatCandle;

	// -SofraIntroShot / -SofraIntroSkip otomatik sahne testi.
	bool bIntroShotTest = false;
	bool bIntroSkipTest = false;
	bool bIntroSkipInjected = false;
	float IntroTestWait = 0.f;
	float IntroTestExitClock = -1.f;
	int32 IntroShotNext = 0;

	// Final ayna sahnesi (son 5 sn, yalnizca normal oyunda): maske goz deliklerinden acilan kapi ve yeni misafir silueti.
	void StartEndingMirror();
	void TickEndingMirror(float DeltaSeconds);
	void CleanupEndingMirror();
	void TickEndMirrorShotTest(float DeltaSeconds);

	bool bEndMirrorActive = false;
	bool bEndMirrorDone = false;
	bool bEndMirrorDoorPlayed = false;
	float EndMirrorTime = 0.f;
	TWeakObjectPtr<AActor> EndMirrorDoor;
	FTransform EndMirrorDoorHome = FTransform::Identity;
	TWeakObjectPtr<AActor> EndMirrorBackdrop;
	TWeakObjectPtr<AActor> EndMirrorGuest;

	// -SofraEndMirrorShot: final ayna sahnesi goruntu testi (e1..e2).
	bool bEndMirrorShotTest = false;
	float EndMirrorTestWait = 0.f;
	int32 EndMirrorShotNext = 0;

	// -SofraBreakerShot: kurali bozan misafir gosterisi goruntu testi (f1h_1..4 + f1h_kurali_bozan).
	bool bBreakerShotTest = false;
	float BreakerTestWait = 0.f;
	float BreakerTestExitClock = -1.f;

	// -SofraEyeShot: dort yonlu goz temasi goruntu testi (e_sag, e_sol, e_ust_1/2/kacis, e_alt_1/2/kacis).
	void TickEyeShotTest(float DeltaSeconds);
	bool bEyeShotTest = false;
	float EyeShotWait = 0.f;
	int32 EyeShotMask = 0;
	float EyeShotEscapeAt = -1.f;
	int32 EyeShotEscapeSeg = -1;
	float EyeShotExitClock = -1.f;

	// Oyuncu cezasi (Job A: can kaybi): kisa irkilme, tum baslar doner, omuzda soluk el, sonen mum.
	void StartPunishBeat();
	void TickPunishBeat(float DeltaSeconds);
	void EndPunishBeat();
	bool bPunishBeatActive = false;
	bool bPunishHudHidden = false;
	bool bPunishGuestsReleased = false;
	float PunishBeatTime = 0.f;
	TWeakObjectPtr<ASofraCandle> PunishCandle;

	// Son can goturulme (Job B: acilis sahnesinin birinci sahis aynasi).
	void StartTakenBeat();
	void TickTakenBeat(float DeltaSeconds);
	void RequestSkipTakenBeat();
	void FinishTakenBeat();
	void CleanupTakenBeat();
	bool bTakenBeatActive = false;
	bool bTakenSkipping = false;
	bool bTakenDoorPlayed = false;
	float TakenTime = 0.f;
	float TakenDuration = 3.4f;
	float TakenSkipFade = 0.f;
	int32 TakenCount = 0;
	FRotator TakenStartRot = FRotator::ZeroRotator;

	// -SofraPunishShot: ceza (p1..p4) ve son can (y1..y5) goruntu testi.
	void TickPunishShotTest(float DeltaSeconds);
	bool bPunishShotTest = false;
	int32 PunishShotStage = 0;
	float PunishShotClock = 0.f;
	int32 PunishShotMask = 0;

	// -SofraGestureShot: Dua ve Ritim jest/vurus goruntu testi (g1..g9, r1..r4).
	void TickGestureShotTest(float DeltaSeconds);
	bool bGestureShotTest = false;
	int32 GestureShotStage = 0;
	float GestureShotClock = 0.f;
	int32 GestureShotMask = 0;
	bool bGestureShotFired = false;

	// -SofraBodyShot: birinci sahis oturan oyuncu govdesi goruntu testi (b1..b9).
	void TickBodyShotTest(float DeltaSeconds);
	bool bBodyShotTest = false;
	int32 BodyShotStage = 0;
	float BodyShotClock = 0.f;
	int32 BodyShotMask = 0;
	bool bBodyShotFired = false;
};
