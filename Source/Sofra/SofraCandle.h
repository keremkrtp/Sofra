#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraCandle.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

/** Mum. bLifeCandle isaretli olanlar oyuncunun canidir. */
UCLASS()
class SOFRA_API ASofraCandle : public AActor
{
	GENERATED_BODY()

public:
	ASofraCandle();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Wax;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Flame;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UPointLightComponent> Light;

	/** Oyuncunun onundeki uc can mumundan biri mi? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bLifeCandle = false;

	/** Kandela cinsinden isik siddeti. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float BaseIntensity = 14.f;

	/** Golge atan nokta isiklar pahalidir; her mumda acma. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bCastShadows = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	bool bGrayboxColors = true;

	/** Mumun altindaki samdan ayaginin boyu (cm). Samdan modeli aktorun bu kadar altindan baslar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float StandHeight = 0.f;

	/** Samdan modeli takildi mi (takilmadiysa sahne graybox ayak koyar). */
	bool HasModel() const { return bModel; }

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void Extinguish();

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void Relight();

	/** Isigi kis (1 = normal). Kisildikca alev daha cok titrer. Maskeli yaklasinca kullanilir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetDim(float Scale) { Dim = Scale; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsLit() const { return bLit; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> FlameMaterial;

	bool bLit = true;
	bool bModel = false;
	float FlickerSeed = 0.f;
	float Dim = 1.f;
	/** Sondukten sonra fitilden yukselen duman icin sayac (sn). */
	float SmokeLeft = 0.f;
};
