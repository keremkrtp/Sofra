#pragma once

#include "CoreMinimal.h"
#include "SofraTypes.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** Oyuncunun sofrada yapabildigi eylemler. */
UENUM(BlueprintType)
enum class ESofraAction : uint8
{
	Eat,
	Drink,
	Pass,
	Stand,
	Look
};

/** Yemegin servisleri, sirasiyla. Done: yemek bitti. */
UENUM(BlueprintType)
enum class ESofraService : uint8
{
	Bread,
	Soup,
	Masked,
	Salt,
	Goblet,
	Done
};

/**
 * Yasak kurali: Action (ve verilmisse Target) su kosullarda yasaktir:
 * ActiveWhenFlag bos ya da set edilmis, VE InactiveWhenFlag set edilmemis.
 */
USTRUCT(BlueprintType)
struct FSofraRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	ESofraAction Action = ESofraAction::Eat;

	/** Bos ise bu eylemin her hedefi icin gecerli. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	FName Target;

	/** Bos degilse kural ancak bu bayrak set edilince devreye girer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	FName ActiveWhenFlag;

	/** Bos degilse bu bayrak set edilince kural kalkar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	FName InactiveWhenFlag;
};

/** Gercek modeller gelene kadar temel sekilleri boyamak icin yardimcilar. */
namespace SofraGraybox
{
	SOFRA_API UMaterialInstanceDynamic* Paint(UStaticMeshComponent* Comp, const FLinearColor& Color, float Emissive = 0.f, float Roughness = 0.85f);
}

/**
 * Tripo modelleri: /Game/Sofra/{Props,Characters}/<Ad>/SM_<Ad> (Scripts/import_models.py uretir).
 * Model yuklenemezse Find nullptr doner; cagiran graybox sekle geri duser.
 */
namespace SofraModels
{
	/** Hedef olcu hangi boyuta uygulanir: yukseklik, yatay genislik (X/Y'nin buyugu) ya da en uzun kenar. */
	enum class EFit : uint8
	{
		Height,
		Width,
		Longest
	};

	SOFRA_API UStaticMesh* Find(FName Name);

	/**
	 * Modelin sinirlarindan (bounds) olcek ve yer hesaplar. OutOffset: taban ortasindan (bCenter ise merkezden)
	 * pivota giden vektor, olceklenmis ve Rotation uygulanmis halde.
	 */
	SOFRA_API bool Solve(const UStaticMesh* Mesh, EFit Mode, float TargetCm, const FRotator& Rotation, float& OutScale, FVector& OutOffset, bool bCenter = false);

	/**
	 * Modeli bir alt bilesene takar: mutlak olcek kullanir (ebeveynin bozuk olcegi bulasmaz), taban ortasini
	 * ebeveyn orijinine gore Base'e (cm, ebeveyn eksenlerinde) oturtur. Materyal ornegini doner; model yoksa nullptr.
	 */
	SOFRA_API UMaterialInstanceDynamic* Fit(UStaticMeshComponent* Comp, FName Name, EFit Mode, float TargetCm, const FRotator& Rotation = FRotator::ZeroRotator, const FVector& Base = FVector::ZeroVector, bool bCenter = false);

	/** Tek satir: "Modeller: N/18 yuklendi" (eksikler adlariyla). */
	SOFRA_API void LogLoaded();
}
