#include "SofraTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace SofraGraybox
{
	static UMaterialInterface* BaseMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (!Cached.IsValid())
		{
			const TCHAR* Package = TEXT("/Game/Sofra/Materials/M_Sofra_Flat");
			if (FPackageName::DoesPackageExist(Package))
			{
				Cached = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sofra/Materials/M_Sofra_Flat.M_Sofra_Flat"));
			}
		}
		return Cached.Get();
	}

	UMaterialInstanceDynamic* Paint(UStaticMeshComponent* Comp, const FLinearColor& Color, float Emissive, float Roughness)
	{
		UMaterialInterface* Base = BaseMaterial();
		if (!Comp || !Base)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(0, Base);
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
			MID->SetScalarParameterValue(TEXT("Emissive"), Emissive);
			MID->SetScalarParameterValue(TEXT("Roughness"), Roughness);
		}
		return MID;
	}
}
