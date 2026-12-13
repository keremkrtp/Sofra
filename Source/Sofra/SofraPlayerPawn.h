#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "SofraGuest.h"
#include "SofraPlayerPawn.generated.h"

class UAnimSequence;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class ASofraCandle;
class ASofraInteractable;
class ASofraDirector;
struct FInputActionValue;

/** Sandalyeden kalkamayan oyuncu: sadece bakar ve onundekilerle etkilesir. */
UCLASS()
class SOFRA_API ASofraPlayerPawn : public APawn
{
	GENERATED_BODY()

public:
	ASofraPlayerPawn();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UCameraComponent> Camera;

	/** Birinci sahis sag el ve kol: beklerken masada durur, tiklayinca uzanir, nesneyi tutar. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> HandMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> ArmMesh;

	/** Sol el ve kol: sag fare tusuyla uzanir (ekranin solunda). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> LeftHandMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> LeftArmMesh;

	/** Kadehten yere dokulen sarap. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> PourStream;

	/** Eldeki lokma: agza giderken gorunur. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> MorselMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	// Mouse2D degeri motorun AxisConfig hassasiyetiyle (0.07) carpilmis gelir. Gercek girdi testinde
	// 0.12 ile 720 sayim yalniz 6 derece cevirdi; 1.4 x 0.07 ~ 0.1 derece/sayim (tabaktan yasliya rahat).
	float LookSensitivity = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	bool bInvertY = false;

	/** Duraklatma menusundeki fare hizi carpani (0.3 - 2.5). */
	void SetMouseSpeedScale(float InScale) { MouseSpeedScale = FMath::Clamp(InScale, 0.3f, 2.5f); }
	float GetMouseSpeedScale() const { return MouseSpeedScale; }

	/** Oturus yonune gore saga sola en fazla kac derece bakilabilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float MaxYaw = 105.f;

	/** Bakis yumusakligi: kamera fareyi bu hizla takip eder (dusuk = agir). 0: yumusatma yok, fare dogrudan cevirir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float LookSmoothing = 0.f;

	/** Kafa saniyede en fazla kac derece doner. 0: sinir yok. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float MaxTurnRate = 0.f;

	/** Mum sonerken bakisin muma donme suresi. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float CandleFocusTurnTime = 0.4f;

	/** Mum sondukten sonra bakis mumda kac saniye kilitli kalir. 0: donus biter bitmez serbest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float CandleFocusHold = 0.f;

	/** Muma donus en fazla bu kadar surer (cagiran daha uzun istese de). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float CandleFocusMaxTime = 0.4f;

	/** Muma donerken fare yok sayilsin mi. Kapali: fare oynarsa donus hemen biter, oyuncu kendi bakar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	bool bCandleFocusLocksMouse = false;

	/** Odaklanirken mum net, arkasi bulanik olsun (alan derinligi). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	bool bCandleFocusBlur = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float CandleFocusFstop = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float MinPitch = -65.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float MaxPitch = 40.f;

	/** Goz temasi sirasinda dikey bakis sinirlarini genisletir, bitince eski haline dondurur. */
	void SetEyeContactPitchLimits(bool bWide);

	/** Kol mesafesi (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float Reach = 135.f;

	/** Elin bekledigi yer: goz hizasina gore ileri, saga, yukari (cm). Masanin kenari. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Hand")
	FVector HandRest = FVector(44.0f, 30.5f, -42.2f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Hand")
	FVector ShoulderOffset = FVector(-6.f, 36.f, -49.f);

	/** Oyuncuyu verilen noktaya oturtur. Konum goz hizasidir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SitAt(const FTransform& Seat);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	ASofraInteractable* GetFocus() const { return Focus.Get(); }

	/** El bir kez o noktaya uzanir ve geri doner. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ReachTo(const FVector& WorldPoint, bool bLeft = false);

	/** Tutulan nesne hangi elde (true: sol). SetHeldActor'dan once cagrilir. */
	void SetHeldLeft(bool bLeft) { bHeldLeft = bLeft; }

	/** El bu nesneyi tutar (nullptr: birak). ReleaseAfter > 0 ise o kadar saniye sonra kendiliginden birakir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetHeldActor(AActor* Actor, float ReleaseAfter = 0.f);

	/** Tutulan nesneden yere sarap akar (Seconds kadar). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void StartPour(float Seconds);

	/**
	 * Lokma eli: yonetmen her karede hedef verir (el yemege uzanir, lokmayi agza goturur).
	 * bActive=false: el yerine doner. bMorsel: elde lokma gorunsun.
	 */
	void SetBiteHand(bool bLeft, bool bActive, const FVector& WorldPoint, bool bMorsel);

	/** Lokmanin goturuldugu yer: bakisin hemen alti (agiz). */
	FVector GetMouthPoint() const;
	/** Elin o anki dunya konumu (komsu bilege uzanirken hedef). */
	FVector GetHandWorld(bool bLeft) const { return bLeft ? LeftHandLocation : HandLocation; }

	/** Lokmanin rengi (yemege gore). */
	void SetMorselColor(const FLinearColor& Color);

	/** Yalnizca goruntu testi (-SofraSpoonShot) icin birinci sahis gorsel onizleme (oynanisi degistirmez). */
	void SetVisualPreview(bool bEnable, int32 Mode, float Tilt = 0.f, bool bLeftHand = false);

	/** Acilis sahnesi kamera gecisi: senaryo konumu/yonu ustune fareyle +/-25 derece bakilabilir. */
	void SetIntroCamera(const FVector& WorldPos, const FRotator& BaseRot, float FovDeg, float HandsAlpha, float OffsetDecay = 0.f);
	void ClearIntroCamera(const FTransform& Seat);
	bool IsIntroCameraActive() const { return bIntroCamActive; }

	/** Ihlal aninda kisa keskin irkilme (0.15 sn) ve hareket bulanikligini bastirma. */
	void PlayPunishJolt(float Duration = 0.15f);
	void SetMotionBlurSuppressed(bool bSuppress);

	/** Son can goturulme kamerasi (Job B): geriye cekilme, yukari egim ve el gizleme. */
	void SetTakenCamera(const FVector& WorldPos, const FRotator& WorldRot, float FovDeg, bool bHideHands);
	void ClearTakenCamera(const FTransform& Seat);
	bool IsTakenCameraActive() const { return bTakenCamActive; }

	/** Dua ritueli birinci sahis el jesti (~0.25 sn poz, HoldSeconds tutus, ~0.30 sn donus; Bow el oynatmaz). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void PlayHandGesture(ESofraGesture G, float HoldSeconds);

	/** Ritim ritueli masa kenari parmak vurusu (kamerasiz kucuk el sekmesi). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void PlayHandTap(bool bLeftHand, bool bStrong);

	/** Birinci sahis oturan oyuncu govdesini kurar ve goster/gizle kontrolunu saglar. */
	void BuildSeatedBody();
	void SetSeatedBodyVisible(bool bVisible);

	/** Bakisi kisa bir irkilmeyle verilen yone cevir (oturus yonune gore yaw, pitch). Ihlalde bakanlari gorsun diye. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void FlinchTo(float Yaw, float Pitch);

	/**
	 * Bakisi, nereye bakiyor olursa olsun, verilen noktaya cevirir ve orada kilitler (fare yok sayilir).
	 * TurnSeconds icinde doner, toplam Seconds boyunca kilitli kalir. Mum sonerken kullanilir.
	 */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	/** bLong: mum odaginin kisa sinirini atlar (ogretme bakislari). bLock: fare odagi bozamaz (yandaki basini cevirir). */
	void FocusOn(const FVector& WorldPoint, float Seconds, float TurnSeconds, bool bLong = false, bool bLock = false);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsFocusing() const { return FocusLeft > 0.f; }

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

private:
	void EnsureInputAssets();
	void ApplyLook();
	void SyncLook();
	void TickHand(float DeltaSeconds);
	void TickLook(float DeltaSeconds);
	void OnLook(const FInputActionValue& Value);
	void OnInteract(const FInputActionValue& Value);
	void OnInteractReleased(const FInputActionValue& Value);
	void OnInteractLeft(const FInputActionValue& Value);
	void OnInteractLeftReleased(const FInputActionValue& Value);
	void OnAnyKey();
	void OnPauseToggle();
	void OnMenuUp();
	void OnMenuDown();
	void OnMenuLeft();
	void OnMenuRight();
	void OnMenuSelect();
	void OnMenuClick();
	ASofraDirector* GetDirector();

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractAction;

	/** Sag fare tusu: sol el. */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractLeftAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	TWeakObjectPtr<ASofraInteractable> Focus;
	TWeakObjectPtr<ASofraDirector> Director;
	TWeakObjectPtr<AActor> HeldActor;

	float BaseYaw = 0.f;
	float LookYaw = 0.f;
	float LookPitch = -8.f;
	float MouseSpeedScale = 1.f;

	FVector HandLocation = FVector::ZeroVector;
	FVector LeftHandLocation = FVector::ZeroVector;
	bool bHeldLeft = false;
	bool bReachLeftHand = false;
	FVector ReachPoint = FVector::ZeroVector;
	float ReachLeft = 0.f;
	float HeldRelease = 0.f;
	float PourLeft = 0.f;
	float PourTotal = 0.f;
	float FlinchLeft = 0.f;
	float FlinchYaw = 0.f;
	float FlinchPitch = 0.f;

	// Farenin istedigi yon; kamera (LookYaw/LookPitch) buna yumusakca gider.
	float TargetYaw = 0.f;
	float TargetPitch = -8.f;
	// Son uygulanan bakis: baska kod (test) kamerayi cevirdiyse anlamak icin.
	FRotator AppliedRotation = FRotator::ZeroRotator;
	bool bLookApplied = false;

	// Muma odak.
	FVector FocusPoint = FVector::ZeroVector;
	float FocusLeft = 0.f;
	bool bFocusLock = false;
	float FocusElapsed = 0.f;
	float FocusTurn = 0.7f;
	float FocusFromYaw = 0.f;
	float FocusFromPitch = 0.f;
	float BlurWeight = 0.f;
	bool bHandPlaced = false;

	// Gercek el ve kaftan kolu modelleri takildi mi (yoksa kure ve silindir).
	bool bHandModels = false;
	bool bSleeveModels = false;
	// Elin ice donusu (derece) ve onceki karedeki yeri (hiza gore bilek egilir). 0 sag, 1 sol.
	float HandRoll[2] = { 22.f, 22.f };
	FVector PrevHand[2] = { FVector::ZeroVector, FVector::ZeroVector };

	// Lokma eli (yonetmen surer).
	bool bBiteHand = false;
	bool bBiteLeft = false;
	bool bBiteMorsel = false;
	FVector BitePoint = FVector::ZeroVector;

	/** Birinci sahis kaftan yenleri, manset ve parmakli eller icin yalnizca gorsel alt bilesenler. */
	UPROPERTY()
	TObjectPtr<USceneComponent> WristRight;

	UPROPERTY()
	TObjectPtr<USceneComponent> WristLeft;

	/** Corba ve yahni servisinde elde tutulan kasik modeli (SM_Kasik). */
	UPROPERTY()
	TObjectPtr<USceneComponent> SpoonPivot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SpoonMesh;

	bool bHasSpoonModel = false;

	/** Oyuncunun tabagi yanindaki yatan kasik bileseni (eldeyken gizlenir). */
	TWeakObjectPtr<UStaticMeshComponent> TableSpoonMesh;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SleeveParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CuffTrimParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CuffInnerParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SkinParts;

	// Birinci sahis el dolgu isigi ve gorsel yardimcilar (oynanisa dokunmaz).
	void SetupHandVisuals();
	void UpdateHandFillLight(float DeltaSeconds, float RightLiftCm, float LeftLiftCm);
	void ApplyVisualPreviewOverride(FVector& InOutWant, bool& InOutUseLeft, float& InOutSpeed);
	void UpdateSpoonAndMorselVisuals(float DeltaSeconds, const FVector& ActiveHand, const FRotator& ActiveHandRot, bool bUseLeft, const ASofraDirector* ActiveDirector, int32 ActiveServiceInt);
	void TriggerSpillStain(const FVector& SpoonWorldPos, float TiltSign);

	UPROPERTY()
	TObjectPtr<UPointLightComponent> HandFillLight;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SpoonSoupMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SpoonSoupSheen;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SpoonDripStream;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SpoonDripDrops;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SpoonSteamMotes;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SpillStainParts;

	UPROPERTY()
	TObjectPtr<USceneComponent> BreadPivot;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BreadPieceMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BreadCrumbFace;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BreadCrumbParts;

	bool bHasBreadPieceModel = false;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SpoonMat;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SpoonSoupMat;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SpoonSheenMat;

	TWeakObjectPtr<UStaticMeshComponent> DirectorSpoonHidden;

	float HandFillAlpha = 0.f;
	float HandFillSideY = 0.f;
	float HandFillCandleScale = 1.f;
	float HandFillCandleCheck = -1.f;

	bool bPrevSpoonOn = false;
	float PrevSpoonTilt = 0.f;
	int32 PrevSpoonBites = -1;
	float PrevSpoonHurt = 0.f;
	FVector LastSpoonBowlWorld = FVector::ZeroVector;
	float SpillStainLeft = 0.f;
	FVector SpillStainCenter = FVector::ZeroVector;
	bool bSpoonSoupIsStew = false;

	bool bVisualPreview = false;
	int32 VisualPreviewMode = 0;
	float VisualPreviewTilt = 0.f;
	bool bVisualPreviewLeft = false;

	// Acilis sahnesi kamera ve el gizleme durumu.
	void TickIntroCamera(float DeltaSeconds);
	void SetIntroHandsHidden(bool bInHidden);
	bool bIntroCamActive = false;
	bool bIntroHandsHidden = false;
	FVector IntroCamPos = FVector::ZeroVector;
	FRotator IntroCamBaseRot = FRotator::ZeroRotator;
	float IntroCamFov = 85.f;
	float IntroHandsAlpha = 0.f;
	float IntroOffsetYaw = 0.f;
	float IntroOffsetPitch = 0.f;
	float IntroOffsetDecay = 0.f;

	// Goz temasi sirasinda gecici genisletilen dikey bakis sinirlari.
	bool bEyePitchWide = false;
	float SavedMinPitch = -65.f;
	float SavedMaxPitch = 40.f;

	// Ihlal kamerasi: kisa irkilme ve bulaniklik bastirma.
	float PunishJoltLeft = 0.f;
	float PunishJoltDuration = 0.15f;
	bool bSuppressMotionBlur = false;

	// Son can goturulme kamerasi (Job B).
	bool bTakenCamActive = false;
	FVector TakenCamPos = FVector::ZeroVector;
	FRotator TakenCamRot = FRotator::ZeroRotator;
	float TakenCamFov = 85.f;

	// Dua ve Ritim birinci sahis el jestleri ve masa vurusu (mevcut el gorevlerine dokunmaz).
	struct FHandTapState
	{
		bool bActive = false;
		bool bStrong = false;
		bool bHitTriggered = false;
		float Elapsed = 0.f;
		float Duration = 0.24f;
	};
	void TickHandGestures(float DeltaSeconds);
	void TriggerPlayerTapCandleFlicker(bool bLeftHand);

	ESofraGesture HandGesture = ESofraGesture::None;
	float HandGestureElapsed = 0.f;
	float HandGestureHold = 0.f;
	float HandGestureAlpha = 0.f;
	FHandTapState HandTap[2]; // 0 sag, 1 sol
	TWeakObjectPtr<ASofraCandle> PlayerTapCandle;
	float PlayerTapCandleLeft = 0.f;

	// Birinci sahis oturan oyuncu govdesi ve omuz-dirsek baglantisi (kamera egimine bagli degil).
	void ApplySeatedBodyVisibility();
	void TickSeatedBody(float DeltaSeconds);

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> SeatedBody;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> SeatedBodyAnim;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> UpperArmMesh[2]; // 0 sag, 1 sol

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ElbowCapMesh[2];

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ShoulderCapMesh[2];

	bool bSeatedBodyReady = false;
	bool bSeatedBodyVisible = true;
	float UpperSleeveZMin = 0.f;
	float UpperSleeveZSpan = 100.f;
};
