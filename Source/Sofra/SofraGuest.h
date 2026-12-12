#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraGuest.generated.h"

class UStaticMeshComponent;
class UPoseableMeshComponent;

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
	ASofraGuest();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Body;

	/** Iskeletli govde (SK_Misafir, Mixamo adli kemikler). Varsa govde, kafa, kollar ve eller bundan cizilir;
	 *  kemikler koddan surulur: oturus, nefes, one egilme, iki kemikli kol IK'si, boyun ve kafadan bakis. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UPoseableMeshComponent> Skel;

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

	/** Kadehten yere dokulen sarap. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> PourStream;

	/** Masanin basindaki yasli mi? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bElder = false;

	/** Corbada sabirsizlanip kurali bozan ve herkesin dondugu misafir. Hicbiri isaretli degilse yonetmen birini secer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bImpatient = false;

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

	/** Yeme dongusunu bastan baslat: el once tabaga, sonra agza gider. Period: bir lokmanin suresi (sn). */
	void RestartEat(float Period);

	/** Oldugu gibi don (yakalanan misafir): eller havada kalir. */
	void SetFrozen(bool bInFrozen) { bFrozen = bInFrozen; }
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
		/** Parmaklarin gosterdigi yon (misafire gore). Iskelette el kemigi buna bakar. */
		FVector Dir = FVector::ForwardVector;
		/** Iskelette elin kendi ekseni etrafinda donusu (derece): agza giderken avuc yuze doner. */
		float Twist = 0.f;
	};

	// Gercek el ve kaftan kolu modelleri takildi mi (yoksa kure ve silindir).
	bool bHandModels = false;
	bool bSleeveModels = false;

	FVector PoseLocation(bool bRight, ESofraHandPose Pose) const;
	void TickHands(float DeltaSeconds);

	// Iskeletli govde. Kemik verisi dinlenme pozundan (A pozu) bir kez okunur.
	struct FSkelBone
	{
		FName Name;  // kisa ad (Spine2, LeftArm ...)
		FName Bone;  // meshteki gercek ad (mixamorig:Spine2 ya da mixamorig_Spine2)
		FQuat RefRot = FQuat::Identity;   // bilesen uzayinda dinlenme donusu
		FVector RefPos = FVector::ZeroVector;
		FVector RefDir = FVector::ForwardVector; // eklemden cocuk ekleme
		float Length = 0.f;
	};
	bool bSkeletal = false;
	TArray<FSkelBone> SkelBones;
	float SkelLean = 0.f;
	float SkelBreathPhase = 0.f;
	FVector SkelShoulder[2] = { FVector(0.f, -18.f, 107.f), FVector(0.f, 18.f, 107.f) };
	FVector SkelMouth = FVector(12.f, 0.f, 124.f);
	void SetupSkeleton();
	void TickSkeleton(float DeltaSeconds);
	const FSkelBone* FindSkelBone(const TCHAR* Name) const;
	/** Kemigi bilesen uzayinda dondurur: dinlenme yonu NewDir'e, dinlenme RefPole'u NewPole'a gelir. */
	void AimSkelBone(const TCHAR* Name, const FVector& NewDir, const FVector& NewPole, const FVector& RefPole);
	void SetSkelRotation(const TCHAR* Name, const FQuat& Rotation);
	FVector GetSkelLocation(const TCHAR* Name) const;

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
	bool bTableSpoonSearched = false;
	TWeakObjectPtr<UStaticMeshComponent> TableSpoonMesh;
	FHandState Hands[2];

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
};
