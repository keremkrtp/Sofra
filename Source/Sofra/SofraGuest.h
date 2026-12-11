#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraGuest.generated.h"

class UStaticMeshComponent;

/** Sofradaki misafir. Kafasi kodla doner; govde animasyonu sonra eklenecek. */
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

	/** Oyuncuya donerken kafa hizi. Yuksek deger ani donus demek. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float StareSpeed = 16.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float RelaxSpeed = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	bool bGrayboxColors = true;

	/** Kafayi oyuncunun kamerasina cevir / birak. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetStaring(bool bInStaring);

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

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	bool bStaring = false;
	bool bEating = false;
	bool bBowing = false;
	TWeakObjectPtr<AActor> WatchTarget;
	float WatchSpeed = 4.f;
	float WatchHeight = 120.f;
	float EatPhase = 0.f;
	float EatRate = 1.f;
};
