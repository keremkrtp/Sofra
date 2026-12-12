#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraGuest.generated.h"

class UAnimSequence;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class ASofraCandle;
class USoundAttenuation;
class USoundBase;

/** Masa ritueli jestleri (Dua ve Ritim): misafirler, yasli, Maskeli ve oyuncu elleri icin ortak. */
UENUM(BlueprintType)
enum class ESofraGesture : uint8
{
	None,
	RaiseLeft,
	RaiseRight,
	BothOnTable,
	Bow
};

/** Elin durabilecegi hazir yerler (misafire gore). */
enum class ESofraHandPose : uint8
{
	Table,     // masanin kenarinda, bekliyor
	Lap,       // kucakta (bas egikken)
	Plate,     // tabagin ustunde
	Mouth,     // agizda
	Center,    // gogus onunde, iki el bir arada
	Raise,     // havada (kadeh kaldirma, can sallama)
	PourSide   // yana uzanmis (kadehi yere dokme)
};

/** Yerken sag elde ne var. */
enum class ESofraEatStyle : uint8
{
	None,
	Bread,
	Spoon
};

/** Sofradaki misafir. Kafasi ve elleri kodla oynar; gercek rig gelince ayni cagrilar animasyon surer. */
UCLASS()
class SOFRA_API ASofraGuest : public AActor
{
	GENERATED_BODY()

public:
	/** Yonetmen sessizlik gereken anlarda (acilis, ceza, goz temasi, yanma, final, sarsinti isareti) kapatir. */
	static bool bEatSoundsMuted;
	/** Bu serviste calan yeme sesi sayisi (log icin; yonetmen sifirlar). */
	static int32 EatSoundCount;
	ASofraGuest();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Body;

	/** Kafa bu pivotun etrafinda doner. +X yuzun baktigi yon. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<USceneComponent> HeadPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Head;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Mask;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> EyeLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> EyeRight;

	/** Eller ve kollar: ayri aktor degil, misafirin bileseni. Golge atmazlar. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> HandLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> HandRight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> ArmLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> ArmRight;

	/** Sag eldeki lokma ya da kasik. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> HandProp;

	/** Corba ve yahni servisinde sag eldeki gercek kasik modeli (SM_Kasik). */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HandSpoon;

	/** Ekmek servisinde elde tutulan koparilmis ekmek parcasi (SM_Ekmek). */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HandBread;

	/** Kadehten yere dokulen sarap. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> PourStream;

	/** Masanin basindaki yasli mi? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bElder = false;

	/** Corbada sabirsizlanip kurali bozan ve herkesin dondugu misafir. Hicbiri isaretli degilse yonetmen birini secer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bImpatient = false;

	/** Lokma agza varinca calan isirma/cigneme sesleri (ekmek, et). Bossa /Game/Sofra/Audio/S_Guest_Bite_1..3 yuklenir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TArray<TObjectPtr<USoundBase>> BiteEatSounds;

	/** Kasik agza varinca calan kasik ve hupurtu sesleri (corba). Bossa /Game/Sofra/Audio/S_Guest_Spoon_1..3 yuklenir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TArray<TObjectPtr<USoundBase>> SpoonEatSounds;

	/** Yeme seslerinin yuksekligi. Alti misafir birden yedigi icin dusuk tutulur. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	float EatVolume = 0.35f;

	/** Oyuncuya donerken kafa hizi. Yuksek deger ani donus demek. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float StareSpeed = 16.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float RelaxSpeed = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	bool bGrayboxColors = true;

	/** Kafayi oyuncunun kamerasina cevir / birak. Bakarken eller oldugu yerde donar. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetStaring(bool bInStaring);

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetEating(bool bInEating);

	/** Basini one eg, ellerini kucagina cek (maskeli iceri girince). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetBowing(bool bInBowing);

	/** Kafayi bir aktore cevir (corbada yasliyi beklerken). nullptr: birak. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetWatchTarget(AActor* Target, float Speed = 4.f, float Height = 120.f);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsStaring() const { return bStaring; }

	/** Oyuncuya donup kisa bir bas egme: onay. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void Nod();

	/** Kisa durtme (~0.6 sn): misafirin omzu ve dirsegi oyuncuya dogru itilir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void PlayNudge();

	/** Komsuya kisa bas ve omuz bakisi (~0.5 sn, yalnizca ust govde). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void PlayGlance(bool bRightSide);

	/** Basin donme noktasi (dunya): goz temasi gosterisinde yuz buraya egilir. */
	FVector GetHeadLocation() const;

	/** Yeme dongusunu bastan baslat: el once tabaga, sonra agza gider. Period: bir lokmanin suresi (sn). */
	void RestartEat(float Period);

	/** Oldugu gibi don (yakalanan misafir yerken havada kalir; yemiyorsa heykel: bas egik, eller masada duz ve hareketsiz). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetFrozen(bool bInFrozen);

	/** Dua ritueli jesti: ~0.25 sn poz alir, HoldSeconds tutar, ~0.30 sn icinde geri doner. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void PlayGesture(ESofraGesture G, float HoldSeconds);

	/** Ritim ritueli masa vurusu: bLeftHand sol/sag el, bStrong guclu yuksek kalkis ve sert duz vurus. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void PlayTableTap(bool bLeftHand, bool bStrong);

	/** Yasli sus isareti: sag kol yukari, acik avuc masaya donuk ("sus"). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetSilenceHand(bool bRaised);
	/** Yeme eli: true ise sol elle yer (yalanci misafir, cift can sonrasi el degisimi). */
	void SetEatLeft(bool bInLeft) { bEatLeft = bInLeft; }
	bool IsEatLeft() const { return bEatLeft; }

	void SetEatStyle(ESofraEatStyle Style);

	/** Eli hazir bir yere gotur. Wobble: sallama genligi (cm). */
	void SetHandPose(bool bRight, ESofraHandPose Pose, float Speed = 7.f, float Wobble = 0.f);

	/** Eli dunyadaki bir noktaya uzat (kol boyu kadar). Isaret etmek, uzatmak, almak icin. */
	void SetHandWorld(bool bRight, const FVector& WorldTarget, float Speed = 7.f, float Wobble = 0.f);

	/** Eli serbest birak: beklerken masaya, yerken tabak-agiz arasina, bas egikken kucaga doner. */
	void ReleaseHand(bool bRight);
	void ReleaseHands();

	FVector GetHandLocation(bool bRight) const;

	/** Sag el yandayken yere sarap akar. */
	void SetPouring(bool bInPouring) { bPouring = bInPouring; }

	/** Kurali bozan gosterisi yardimcilari: derin bas egme (eller masada), elde ekmek, koyulastirma. */
	void SetDeepBow(bool bInDeepBow);
	void SetShowHandBread(bool bInShow);
	void SetBreakerDarken(bool bInDarken);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FHandState
	{
		FVector Local = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
		bool bScripted = false;
		bool bWorld = false;
		float Speed = 7.f;
		float Wobble = 0.f;
		/** Elin ice donusu (derece): 0 avuc asagi, 90 avuc iceri. */
		float Roll = 18.f;
		/** El hizi (yerel, cm/sn): yay modeli yavas kalkip yavas durur; yatay hareketde el kavisle kalkar. */
		FVector Vel = FVector::ZeroVector;
		float Lift = 0.f;
	};

	// Gercek el ve kaftan kolu modelleri takildi mi (yoksa kure ve silindir).
	bool bHandModels = false;
	bool bSleeveModels = false;
	float SleeveZMin = 0.f;
	float SleeveZSpan = 100.f;

	FVector PoseLocation(bool bRight, ESofraHandPose Pose) const;
	void TickHands(float DeltaSeconds);

	/** Lokma ya da kasik agza varinca bir yeme sesi calar (yerin kafadan, yakinda duyulur). */
	void PlayEatSound();
	bool bEatSoundsLoaded = false;
	float LastEatSoundAt = -10.f;
	/** Ses havuzlarini yukler; ilk cagrida 'Yeme sesleri: ...' satirini yazar. */
	void LoadEatSounds();

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> EatAttenuation;

	bool bStaring = false;
	bool bEating = false;
	bool bEatLeft = false;
	bool bBowing = false;
	bool bFrozen = false;
	bool bPouring = false;
	TWeakObjectPtr<AActor> WatchTarget;
	float WatchSpeed = 4.f;
	float WatchHeight = 120.f;
	float EatPhase = 0.f;
	float EatPeriod = 2.6f;
	float NodLeft = 0.f;
	ESofraEatStyle EatStyle = ESofraEatStyle::None;
	bool bHasSpoonModel = false;
	bool bHasBreadModel = false;
	bool bTableSpoonSearched = false;
	TWeakObjectPtr<UStaticMeshComponent> TableSpoonMesh;
	FHandState Hands[2];

	/** Nefes animasyonu: yalnizca govde cok hafif inip kalkar, kafa ve kol hedefleri degismez. */
	FVector BodyBaseLoc = FVector::ZeroVector;
	FVector BodyBaseScale = FVector::OneVector;
	float BreathPhase = 0.f;
	float BreathSpeed = 1.3f;
	bool bBodyBaseCaptured = false;

	/** Lokma ve kasigin baglandigi tutma cerceveleri (avuc ortasi, olceksiz). */
	UPROPERTY()
	TObjectPtr<USceneComponent> GripLeft;

	UPROPERTY()
	TObjectPtr<USceneComponent> GripRight;

	/** Kaftan kollari ve eller icin yalnizca gorsel alt bilesenler (gercek modeller yuklenemezse yedek). */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ForearmLeft;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ForearmRight;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ElbowLeft;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ElbowRight;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SleeveParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CuffTrimParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CuffInnerParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SkinParts;

	// Iskelet govde ve oturus/bas egme animasyonu (Content/Sofra/Characters/Anim).
	void SetupSkeletalBody();
	void TickBodyAnimation(float DeltaSeconds);
	void ApplyGlanceToHead(FRotator& Desired, float& Speed) const;
	FVector GetAnimatedShoulder(bool bRight) const;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> SkeletalBody;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimSitIdle;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimSitBow;

	bool bHasSkeletalBody = false;
	FName BoneNeck = NAME_None;
	FName BoneShoulderL = NAME_None;
	FName BoneShoulderR = NAME_None;
	FName BoneArmL = NAME_None;
	FName BoneArmR = NAME_None;
	FVector LiveShoulder[2] = { FVector(0.f, -16.f, 95.f), FVector(0.f, 16.f, 95.f) };
	FVector HeadPivotBaseLoc = FVector(0.f, 0.f, 108.f);
	FVector SkelBodyBaseLoc = FVector(-1.0f, 0.f, 1.0f);
	float NudgeLeft = 0.f;
	/** Uzak hedefe (tuz, kadeh, komsu) uzanirken govde egilmesi (derece): omuz hedefe yaklasir, dirsek bukuk kalir. */
	float ReachLeanForward = 0.f;
	float ReachLeanSide = 0.f;
	float NudgeSide = 1.f;
	float GlanceLeft = 0.f;
	float GlanceSide = 1.f;
	TWeakObjectPtr<UStaticMeshComponent> ShoulderCap[2];

	// Kurali bozan gosterisi durumu (eller masada derin egilme, zorunlu ekmek, mum sonunce koyulasma).
	bool bDeepBow = false;
	bool bForceHandBread = false;
	bool bBreakerDarken = false;
	bool bHandBreadBaseSaved = false;
	FVector HandBreadBaseLoc = FVector::ZeroVector;
	FVector HandBreadBaseScale = FVector::OneVector;
	TArray<TPair<TWeakObjectPtr<class UMaterialInstanceDynamic>, FLinearColor>> BreakerSavedTints;

	// Dua ve Ritim ritueli jest, vurus, sus eli ve heykel donma durumu (mevcut davranisa ek).
	struct FTableTapState
	{
		bool bActive = false;
		bool bStrong = false;
		bool bHitTriggered = false;
		float Elapsed = 0.f;
		float Duration = 0.26f;
	};
	void TickGestureTimers(float DeltaSeconds);
	void TriggerTapCandleFlicker();

	ESofraGesture ActiveGesture = ESofraGesture::None;
	float GestureElapsed = 0.f;
	float GestureHold = 0.f;
	float GestureAlpha = 0.f;

	bool bSilenceHand = false;
	float SilenceAlpha = 0.f;

	FTableTapState TableTap[2];
	float TapBodyDip = 0.f;
	TWeakObjectPtr<ASofraCandle> TapFlickerCandle;
	float TapFlickerLeft = 0.f;

	bool bFrozenStatue = false;
	float FrozenSettleTime = 0.f;
	float LastElderHandGlow[2] = { -1.f, -1.f };
};
