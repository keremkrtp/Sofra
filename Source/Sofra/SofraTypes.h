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
	// Tur 12: oynanis sirasi ekmek, corba, DUA, maskeli, RITIM, tuz, kadeh (ASofraDirector::PlayOrder).
	Prayer,
	Rhythm,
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

/**
 * Eller (El_Sag, El_Sol) ve kaftan kollari (Kol_Koyu, Kol_Kirmizi). Tripo elleri dosyada egik duruyor: parmak yonu,
 * el sirti, avuc ortasi ve bilek modelden olculup burada tutulur; donusumler ebeveyn uzayinda hesaplanir
 * (oyuncu ve maskeli dunya, misafir aktor uzayi kullanir). Model yoksa Setup* false doner, cagiran kure/silindire duser.
 */
namespace SofraLimbs
{
	/** Ele modeli ve ten rengini takar. Emissive: karanlikta okunsun diye hafif isima. */
	SOFRA_API bool SetupHand(UStaticMeshComponent* Comp, bool bRight, const FLinearColor& Tint, float Emissive = 0.05f);

	/** Kaftan kolunu takar: bRed ise kirmizi (misafir, yasli), degilse koyu (oyuncu, maskeli). */
	SOFRA_API bool SetupSleeve(UStaticMeshComponent* Comp, bool bRed, const FLinearColor& Tint);

	/**
	 * El sirtinin yonu: dunya yukarisi, parmak ekseni etrafinda RollDeg kadar ice cevrilmis (0 avuc asagi,
	 * 90 basparmak yukarda, avuc iceri bakar).
	 */
	SOFRA_API FVector HandUp(bool bRight, const FVector& Forward, float RollDeg);

	/** Avuc ortasi Palm'da, parmaklar Forward'a, el sirti Up'a bakan el; boyu LengthCm (bilekten parmak ucuna). */
	SOFRA_API FTransform HandTransform(bool bRight, const FVector& Palm, const FVector& Forward, const FVector& Up, float LengthCm = 19.f);

	/** HandTransform'un bilegi (kolun bittigi yer). */
	SOFRA_API FVector Wrist(bool bRight, const FTransform& Hand);

	/** Omuzdan bilege kaftan kolu; manset (genis uc) bilekte, capi CuffCm. */
	SOFRA_API FTransform SleeveTransform(const FVector& Shoulder, const FVector& WristPoint, float CuffCm);
}
