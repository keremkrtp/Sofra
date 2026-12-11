#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraTypes.h"
#include "SofraInteractable.generated.h"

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

	/** Yenildi/icildi: gizle ve etkilesimi kapat. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void Consume();

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void Restore();

	virtual void OnConstruction(const FTransform& Transform) override;
};
