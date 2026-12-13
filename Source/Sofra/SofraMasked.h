#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraGuest.h"
#include "SofraMasked.generated.h"

class UAnimSequence;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * Maskeli: ucuncu serviste odaya girer, masanin etrafini dolasir ve cikar.
 * O icerideyken herkes basini eger. Oyuncunun ensesinde durur, omzunun ustunden masaya elini koyar.
 * Yonetmen yurutur; kendi basina bir sey yapmaz.
 */
UCLASS()
class SOFRA_API ASofraMasked : public AActor
{
	GENERATED_BODY()

public:
	ASofraMasked();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Head;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Mask;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> EyeLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> EyeRight;

	/** Uzun kol ve soluk el: oyuncu basi egikken gorus alanina girer. Golge atmaz. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Hand;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Arm;

	/** Golgesiz, cok los soguk isik: karanlik odada siluet okunsun diye. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UPointLightComponent> Glow;

	/** Yuruyus yolu. Noktalar aktorun yerlestirildigi konuma goredir; ilki kapi, sonuncusu cikis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra", meta = (MakeEditWidget))
	TArray<FVector> Path;

	/** Bu sira numarali noktalara varinca durup oyuncuya doner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	TArray<int32> PauseAt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float PauseSeconds = 5.5f;

	/** Bu sira numarali noktada (oyuncunun ensesi) beklerken elini masaya uzatir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	int32 ReachAt = 3;

	/** Elin kondugu yer (dunya). Yonetmen oyuncunun tabaginin yanina ayarlar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	FVector HandTarget = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float WalkSpeed = 170.f;

	/** Oyuncunun bakisinin olculdugu nokta, zeminden yukseklik. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float GazeHeight = 140.f;

	/** Goz temasi oyununda yakin maskenin boyu (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float CloseFaceHeight = 21.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	bool bGrayboxColors = true;

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void BeginWalk();

	/** Gizle ve basa sar. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ResetWalk();

	/** Ihlalde: oldugu yerde durup oyuncuya doner. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetHalted(bool bInHalted);

	/** Oldugu yerde su kadar saniye durur ve verilen noktaya doner (goturme). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void HoldFor(float Seconds, const FVector& FacePoint);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsWalking() const { return State == EState::Walking; }

	/** Su an adim atiyor mu (durmus ya da beklemiyor). Ayak sesi icin. */
	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsMoving() const { return bIntroControl ? bIntroMoving : ((State == EState::Walking && !bHalted && PauseLeft <= 0.f && !bStaged) || bStageMoving); }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsFinished() const { return State == EState::Finished; }
	/** Yolu hemen bitirir (goturmede kapidan cikti). */
	void FinishNow() { State = EState::Finished; SetActorHiddenInGame(true); }
	/** Oyuncunun ensesindeki duragi gecti mi (goz temasi oynandi). */
	bool IsPastReach() const { return State == EState::Walking && Index > ReachAt; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	FVector GetGazePoint() const;

	/** Oyuncunun ensesinde bekliyor mu (el masada). */
	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsReaching() const { return State == EState::Walking && bAtReach && PauseLeft > 0.f; }

	/** Her ihlalde: daha hizli yurur, ensede daha uzun bekler, bekledigi yer oyuncuya yaklasir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ComeCloser(const FVector& PlayerLocation);

	/** Goturme: el verilen misafirin omzuna iner ve onu izler (nullptr: el geri cekilir). */
	void GrabShoulder(AActor* Guest);

	/** Soguk kenar isigi ve yuz isigi (karanlik turda kapali: orada gorunmemesi tasarim). */
	void SetLit(bool bInLit);

	/** Goz temasi: omuzdan egilen yakin yuz (ayri, dunyada serbest konumlanan maske). */
	void ShowCloseFace(bool bShow, bool bWithHood = false, bool bAboveHood = false);
	/** Yakin yuzu yerlestir: konum, kameraya donuk yon, goz isimasi 0-1, yuz isigi acik mi. */
	void PlaceCloseFace(const FVector& Location, const FRotator& Rotation, float EyeGlow, bool bFaceLit);
	bool IsCloseFaceShown() const { return bCloseFace; }
	/** Yakin yuzun olcegi: oyuncunun onunde 1, uzaktaki misafir gosterisinde buyuk (okunsun). */
	void SetCloseFaceScale(float Scale) { if (CloseRoot) { CloseRoot->SetWorldScale3D(FVector(Scale)); } }

	/** Goz temasi: govdeyi dikey/yatay gecis icin konumlandirir (sandalye arkasi, masa alti) ve kolu gizler. */
	void SetEyeBodyPose(bool bActive, const FVector& FeetLocation, float Yaw, float LeanFwd, float LeanSide, bool bSuppressHand);
	/** -SofraEyeShot testi: Maskeli'yi dogrudan ensedeki bekleme noktasina koyar. */
	void StageAtReachForEyeTest();

	/** Ensedeki bekleyisi uzat (goz temasi oyunu surerken gitmesin). */
	void ExtendPause(float Seconds) { PauseLeft = FMath::Max(PauseLeft, Seconds); }
	void SetPauseLeft(float Seconds) { PauseLeft = Seconds; }

	/** Yolda bir noktada (ense disinda) durmus, oyuncuya donuk bekliyor mu. */
	bool IsPausedAtPoint() const { return State == EState::Walking && PauseLeft > 0.f && !bAtReach && !bHoldFacing && !bHalted; }
	/** Ensedeki noktaya henuz varmadan yolda yuruyor mu (gosteri icin durdurulabilir). */
	bool IsBeforeReach() const { return State == EState::Walking && Index <= ReachAt && !bAtReach && PauseLeft <= 0.f && !bHoldFacing && !bHalted; }

	/** Gosteri: govdesiyle verilen ayak noktasina yurur, Yaw'a doner ve oraya varinca Lean derece one egilir.
	 *  Yol beklemede kalir; EndStage sonrasi dogrulur ve yoluna kaldigi yerden doner.
	 *  Iskelet varsa egilme omurgadan (SetBodyLean, Side derece yana); yoksa butun aktor dondurulur. */
	void StageAt(const FVector& Feet, float Yaw, float Lean, float Side = 0.f);
	void EndStage() { bStaged = false; }
	bool IsStaged() const { return bStaged || StageLeanNow > 0.5f; }
	/** Egilmesini tamamladi mi (gosteri buna gore zamanlanir). */
	bool IsLeaned() const { return bStaged && StageLean > 1.f && StageLeanNow > StageLean * 0.8f; }
	/** Maskenin dunya konumu (kamera ve misafirin bakisi icin). */
	FVector GetMaskLocation() const;
	/** Maske ayaklarin ne kadar ustunde (egilme hesabi icin). */
	float GetMaskHeight() const;

	/** Yolun ilk noktasi: girdigi kapi. */
	FVector GetDoorSpot() const { return BasePath.Num() > 0 ? BasePath[0] : GetActorLocation(); }

	/** Govdeyi omurga kemikleri uzerinden yumusakca (~0.3 sn) one ve yana eger (derece). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetBodyLean(float ForwardDeg, float SideDeg);

	/** Iskelet govde yuklu mu (ayak sesi dongu adim basma anina baglanir). */
	bool HasSkeletalBody() const { return bHasSkeletalBody; }
	/** Yuruyus dongusunde sol/sag ayak yere bastiysa bir kez true doner. */
	bool ConsumeFootPlant();

	/** Acilis sahnesi: Maskeli'yi verilen konum, yon, yurume ve omurga egimiyle dogrudan surer. */
	void SetIntroPose(const FVector& Feet, float Yaw, bool bMoving, float LeanFwd, float LeanSide);
	void EndIntroPose();

	/** Ihlal (Job A): oyuncunun omzuna inen soluk eldivenli el ve koyu yen (kamera uzayinda). */
	void SetPunishShoulderHand(bool bShow, const FVector& CameraLoc, const FRotator& CameraRot, float ReachFrac, float PressFrac);

	/** Son can goturulme (Job B): iki omuzda soluk eller + ustten ters baslik ve maske (CloseAboveHandL/R yeniden kullanilir). */
	void SetTakenOverlay(bool bShow, const FVector& CameraLoc, const FRotator& CameraRot, float HandsAlpha, float MaskAlpha);
	void EndTakenOverlay();

	/** Dua ritueli: Maskeli yaslinin sandalyesinin arkasinda karanliktan belirir/kaybolur (0.6 sn). Elder bos ise sahnedeki yasli bulunur. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetBehindElder(bool bShow, const AActor* Elder = nullptr);

	/** Dua ritueli jesti: uzun kollari yaslinin ustunde acilir (~0.25 sn poz, HoldSeconds tutus, ~0.30 sn donus). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void PlayGesture(ESofraGesture G, float HoldSeconds);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	// Gercek el ve koyu kaftan kolu takildi mi (yoksa kure ve silindir).
	bool bHandModel = false;
	bool bSleeveModel = false;
	TWeakObjectPtr<AActor> GrabTarget;
	/** Arkadan ve yukaridan soguk kenar isigi: pelerinin boyu ve omuzlari secilsin. */
	UPROPERTY()
	TObjectPtr<UPointLightComponent> RimLight;
	/** Yakin yuz: kok (mutlak konum), maske, iki goz deligi isiltisi, soguk yuz isigi. */
	UPROPERTY()
	TObjectPtr<USceneComponent> CloseRoot;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseMask;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseEyeL;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseEyeR;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> CloseLight;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseBody;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseHoodBack;
	/** Ustten egilme icin ayri pelerin, sarkan baslik kenari ve eldivenli eller (alttan gorunumu bozmaz). */
	UPROPERTY()
	TObjectPtr<USceneComponent> CloseAboveRoot;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseAboveBody;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CloseAboveParts;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseAboveHandL;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseAboveHandR;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseAboveSleeveL;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CloseAboveSleeveR;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CloseEyeMat;
	bool bCloseFace = false;
	bool bCloseFaceHood = false;
	bool bCloseFaceAbove = false;
	bool bEyeBodyPose = false;
	bool bSuppressReachHand = false;
	FVector EyeBodyFeet = FVector::ZeroVector;
	float EyeBodyYaw = 0.f;
	float EyeBodyLeanFwd = 0.f;
	float EyeBodyLeanSide = 0.f;
	float SleeveZMin = 0.f;
	float SleeveZSpan = 100.f;
	enum class EState : uint8 { Idle, Walking, Finished };

	void EnsurePath();
	void FaceCamera(float DeltaSeconds);
	void TickHand(float DeltaSeconds);

	TArray<FVector> WorldPath;
	/** Yolun ve hizin ilk hali: her servis basinda buna donulur. */
	TArray<FVector> BasePath;
	float BaseWalkSpeed = 0.f;
	float BasePauseSeconds = 0.f;
	float PauseElapsed = 0.f;
	float ReachAlpha = 0.f;
	bool bAtReach = false;
	EState State = EState::Idle;
	int32 Index = 0;
	float PauseLeft = 0.f;
	bool bHalted = false;
	/** Yolda bir noktaya donup bekleme (kural bozan misafirin arkasinda). */
	bool bHoldFacing = false;
	FVector HoldFacePoint = FVector::ZeroVector;
	// Gosteri (StageAt): hedef ayak noktasi, yon, egim.
	void TickStage(float DeltaSeconds);
	bool bStaged = false;
	bool bStageMoving = false;
	FVector StageFeet = FVector::ZeroVector;
	float StageYaw = 0.f;
	float StageLean = 0.f;
	float StageSide = 0.f;
	float StageLeanSent = -1.f;
	/** Oyuncunun omzuna uzanirken omurga egimi (derece). */
	float ReachLeanDeg = 28.f;
	float StageLeanNow = 0.f;
	mutable float UprightMaskHeight = 180.f;

	/** Pelerin, manset ve uzun soluk el icin yalnizca gorsel alt bilesenler. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Forearm;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Elbow;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CloakParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CloakTrimParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PaleHandParts;

	// Iskelet govde ve yuruyus/durus animasyonu (Content/Sofra/Characters/Anim).
	void SetupSkeletalBody();
	void TickBodyAnimation(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> SkeletalBody;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimWalk;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AnimStand;

	bool bHasSkeletalBody = false;
	bool bLoggedSkeletalBody = false;
	FName BoneHead = NAME_None;
	FName BoneNeck = NAME_None;
	FName BoneSpine2 = NAME_None;
	FName BoneHips = NAME_None;
	FName BoneShoulderL = NAME_None;
	FName BoneShoulderR = NAME_None;
	FVector MaskBaseOffset = FVector(12.5f, 0.f, 8.5f);
	FQuat RefHeadActorQuat = FQuat::Identity;
	FQuat MaskBaseRot = FQuat::Identity;
	float BodyLeanForward = 0.f;
	float BodyLeanSide = 0.f;
	float WalkStrideCm = 120.8f;
	float WalkCycleSeconds = 1.4667f;
	float LastWalkPhase = -1.f;
	float LastLoggedWalkSpeed = -1.f;
	bool bLoggedWalkStride = false;
	bool bFootPlantPending = false;
	bool bIntroControl = false;
	bool bIntroMoving = false;

	// Ihlal omza el gorseli (Job A): golgesiz kisa menzilli isik ve tek soluk el.
	void UpdateOverlayActorVisibility();
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> PunishHandR;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> PunishSleeveR;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> PunishLight;
	bool bPunishHandActive = false;
	bool bTakenOverlayActive = false;
	bool bOverlayHidBody = false;
	bool bSavedAboveLimbs = false;
	FTransform SavedAboveHandL = FTransform::Identity;
	FTransform SavedAboveHandR = FTransform::Identity;
	FTransform SavedAboveSleeveL = FTransform::Identity;
	FTransform SavedAboveSleeveR = FTransform::Identity;

	// Yasli arkasinda belirme ve Dua jestleri (uzun sol/sag kol + golgesiz dolgu isigi).
	void TickBehindElder(float DeltaSeconds);
	void HideBehindGestureLimbs();
	void CancelBehindElderImmediate();

	UPROPERTY()
	TObjectPtr<UPointLightComponent> BehindLight;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GestureHandL;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GestureHandR;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GestureArmL;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GestureArmR;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GestureForearmL;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GestureForearmR;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GestureElbowL;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> GestureElbowR;

	bool bBehindElderActive = false;
	bool bBehindElderTarget = false;
	float BehindFadeAlpha = 0.f;
	FVector BehindElderAnchor = FVector(228.f, 0.f, 0.f);
	float BehindElderYaw = 180.f;

	ESofraGesture BehindGesture = ESofraGesture::None;
	float BehindGestureElapsed = 0.f;
	float BehindGestureHold = 0.f;
	float BehindGestureAlpha = 0.f;
	float BehindMaskBowPitch = 0.f;
	float BehindHideArmL = 0.f;
	float BehindHideArmR = 0.f;

	bool bSavedBehindMaskMat = false;
	FLinearColor SavedBehindMaskTint = FLinearColor(0.76f, 0.75f, 0.72f);
	float SavedBehindMaskEmissive = 0.045f;
};
