#pragma once

#include "CoreMinimal.h"
#include "SofraTypes.generated.h"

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
