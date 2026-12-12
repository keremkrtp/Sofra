#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraTypes.h"
#include "SofraInteractable.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** Masada oyuncunun etkilesebildigi nesne (ekmek, kadeh, tuzluk...). */
UCLASS()
class SOFRA_API ASofraInteractable : public AActor
{
	GENERATED_BODY()

public:
	ASofraInteractable();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Gercek model (UseModel ile takilir). Takilinca Mesh gizlenir ve yalniz tiklama hacmi olarak kalir. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Visual;

	/**
	 * Aktor olceklendikten SONRA cagir. Modeli hedef olcuye getirir, tabanini aktor orijinine gore BaseZ'ye oturtur.
	 * Model yuklenemezse false doner ve graybox sekil kalir.
	 */
	bool UseModel(FName Name, SofraModels::EFit Mode, float TargetCm, float BaseZ, const FRotator& Rotation = FRotator::ZeroRotator);

	/** Bilesik yemek parcalari icin ek materyal: odak parlamasina katilir. */
	void AddHighlightMaterial(UMaterialInstanceDynamic* Extra);

	/** Kurallarin hedef olarak kullandigi isim: Bread, Soup, Glass, Salt... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	FName ItemId = TEXT("Bread");

	/** Tiklaninca hangi eylem sayilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	ESofraAction Action = ESofraAction::Eat;

	/** Hangi serviste masada durur. Diger servislerde gizlidir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	ESofraService Service = ESofraService::Bread;

	/** Tiklaninca tuketilmez, ele alinir (tuzluk, kadeh). Ne yapilacagi bakis yonune gore belli olur. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	bool bCarry = false;

	/** Temel sekil kullanilirken rengi. Gercek model gelince bGrayboxColors kapatilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	bool bGrayboxColors = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	FLinearColor GrayboxColor = FLinearColor(0.45f, 0.27f, 0.1f);

	/** Bakilmiyorken hafif isima: oyuncunun kendi nesnesi digerlerinden ayrilsin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	float IdleGlow = 0.3f;

	/** Bakilirken isimanin nabiz araligi. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	float FocusGlowMin = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	float FocusGlowMax = 7.f;

	/** Yenildi/icildi: gizle ve etkilesimi kapat. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void Consume();

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void Restore();

	/** Oyuncu bakiyor: nesne nabiz gibi parlar ("buna tiklanir"). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetHighlighted(bool bInHighlighted);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsHighlighted() const { return bHighlighted; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ExtraMaterials;

	bool bHighlighted = false;
};
