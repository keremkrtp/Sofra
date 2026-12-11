#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraGuest.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * Sofradaki misafir. Kafasi kodla doner; govde animasyonu sonra eklenecek.
 * Eski cagin sofrasi: yemegi vahsi yer (tabaga dalar, koparir, cigner), etrafa doker.
 * Uyarirken basini agir agir kaldirip sert bakar; kural bozulunca sinirli bakar.
 */
UCLASS()
class SOFRA_API ASofraGuest : public AActor
{
	GENERATED_BODY()

public:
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

	/** Masanin basindaki yasli mi? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bElder = false;

	/** Corbada sabirsizlanip kurali bozan ve herkesin dondugu misafir. Hicbiri isaretli degilse yonetmen birini secer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bImpatient = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float RelaxSpeed = 2.5f;

	/** Uyari: basini tabaktan kac saniyede kaldirir. Agir olsun, bir anda donmesin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float WarnRaiseTime = 1.3f;

	/** Uyari: kalkmis basi oyuncuya kac saniyede cevirir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float WarnTurnTime = 1.5f;

	/** Sert bakis: cene hafif onde, alttan bakar (derece). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float WarnChinDown = 7.f;

	/** Ihlal: bas ne kadar surede kalkar. Mum CandleDelay (0.9 sn) sonra soner; ondan once donmus olsun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float AngryRaiseTime = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float AngryTurnTime = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float AngryChinDown = 15.f;

	/** Sinirli misafir oyuncuya dogru ne kadar egilir (derece). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float AngryLean = 10.f;

	/** Ofkeden titreme (derece). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float AngryTremble = 1.4f;

	/** Sinirliyken gozler bu renkte yanar (sadece graybox). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	FLinearColor AngryEyeColor = FLinearColor(1.f, 0.08f, 0.02f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Stare")
	float AngryEyeGlow = 6.f;

	/** Koparma aninda yemek dokme ihtimali (0-1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Eat")
	float SpillChance = 0.85f;

	/** Bir misafirin masada ayni anda birakabilecegi en fazla parca. Eskiler geri donusur. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Eat")
	int32 MaxSpill = 12;

	/** Dokulen parcalar: lokma (ekmek, et) ve damla (corba, sarap). Gercek modeller gelince degistirilebilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Eat")
	TObjectPtr<UStaticMesh> SpillChunkMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Eat")
	TObjectPtr<UStaticMesh> SpillDropMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	bool bGrayboxColors = true;

	/** Uyari: basini agir agir kaldirip oyuncuya sert bakar. false: birakir (ofkeyi de). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetStaring(bool bInStaring);

	/** Ihlal: oyuncuya sinirli bakar (egilir, titrer, gozleri yanar). Bakmayi da acar. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetAngry(bool bInAngry);

	/** Bu servisin yemegi ne renk dokulur; bDrops: damla (corba) mi lokma mi. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetSpillStyle(const FLinearColor& Color, bool bDrops);

	/** Masaya dokulenleri kaldir (yeni servis). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ClearSpill();

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetEating(bool bInEating);

	/** Basini one eg (maskeli iceri girince). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetBowing(bool bInBowing);

	/** Kafayi bir aktore cevir (corbada yasliyi beklerken). nullptr: birak. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetWatchTarget(AActor* Target, float Speed = 4.f, float Height = 120.f);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsStaring() const { return bStaring; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsAngry() const { return bAngry; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsEating() const { return bEating; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsBowing() const { return bBowing; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Vahsi yeme dongusu: tabaga dal, kopar (dok), cigne. */
	enum class EEatStage : uint8 { Lunge, Tear, Chew };

	void TickEating(float DeltaSeconds, const FVector& PivotLocation, FVector& OutTarget, float& OutSpeed, float& OutRoll, float& OutLean);
	void NextEatStage();
	void Spill();
	void PaintEyes(bool bGlow);
	void ApplyLean(float DeltaSeconds, float TargetLean, const FVector& LocalDirection, float Speed);

	bool bStaring = false;
	bool bAngry = false;
	bool bEating = false;
	bool bBowing = false;
	TWeakObjectPtr<AActor> WatchTarget;
	float WatchSpeed = 4.f;
	float WatchHeight = 120.f;

	// Bakis: baslangictaki kafa yonunden once kalkar, sonra doner.
	FRotator StareFrom = FRotator::ZeroRotator;
	float StareTime = 0.f;
	float TrembleSeed = 0.f;

	EEatStage EatStage = EEatStage::Chew;
	float EatStageLeft = 0.f;
	float EatSide = 1.f;
	float ChewPhase = 0.f;

	// Govde egilmesi: aktorun tabanindan one dogru.
	float Lean = 0.f;
	FVector LeanDir = FVector::ForwardVector;
	FVector BodyBase = FVector::ZeroVector;
	FVector HeadBase = FVector::ZeroVector;
	FRotator BodyBaseRotation = FRotator::ZeroRotator;

	FLinearColor SpillColor = FLinearColor(0.42f, 0.24f, 0.09f);
	bool bSpillDrops = false;
	int32 SpillCursor = 0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SpillBits;
};
