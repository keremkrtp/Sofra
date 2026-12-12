#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraSkeleton.h"
#include "SofraMasked.generated.h"

class UPointLightComponent;
class UPoseableMeshComponent;
class UStaticMeshComponent;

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

	/** Iskeletli govde (SK_Maskeli). Varsa yurur (adim, kalca, kol sallama), kafasi oyuncuyu izler. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UPoseableMeshComponent> Skel;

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
	bool IsMoving() const { return State == EState::Walking && !bHalted && PauseLeft <= 0.f; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsFinished() const { return State == EState::Finished; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	FVector GetGazePoint() const;

	/** Oyuncunun ensesinde bekliyor mu (el masada). */
	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsReaching() const { return State == EState::Walking && bAtReach && PauseLeft > 0.f; }

	/** Her ihlalde: daha hizli yurur, ensede daha uzun bekler, bekledigi yer oyuncuya yaklasir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ComeCloser(const FVector& PlayerLocation);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	// Gercek el ve koyu kaftan kolu takildi mi (yoksa kure ve silindir).
	bool bHandModel = false;
	bool bSleeveModel = false;
	enum class EState : uint8 { Idle, Walking, Finished };

	void EnsurePath();
	void FaceCamera(float DeltaSeconds);
	void TickHand(float DeltaSeconds);
	void TickSkeleton(float DeltaSeconds);
	FSofraSkeleton Skeleton;
	float WalkPhase = 0.f;
	float WalkAmount = 0.f;
	FRotator HeadLook = FRotator::ZeroRotator;
	/** Maskenin kafa kemigine gore yeri (dinlenme pozunda olculur); her karede kafayi izler. */
	FTransform MaskFromHead = FTransform::Identity;
	bool bMaskFollowsHead = false;
	/** Uzanirken sag dirsegin yeri (bilesen uzayi): ust kol iskeletten buraya, uzun on kol buradan masaya. */
	FVector ReachElbow = FVector::ZeroVector;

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

	/** Pelerin, manset ve uzun soluk el icin yalnizca gorsel alt bilesenler. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CloakParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> CloakTrimParts;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PaleHandParts;
};
