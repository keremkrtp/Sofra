#include "SofraTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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

namespace SofraModels
{
	// Yonetmenle ayni ada ("LogSofra") yazar; ayri kimlik, unity derlemede cakismasin diye.
	static struct FLogCategorySofraModels : public FLogCategory<ELogVerbosity::Log, ELogVerbosity::All>
	{
		FLogCategorySofraModels() : FLogCategory(TEXT("LogSofra")) {}
	} LogSofraModels;

	static const TCHAR* const PropNames[] = { TEXT("Masa"), TEXT("Sandalye"), TEXT("Kapi"), TEXT("Ekmek"), TEXT("Kase"), TEXT("Tabak"), TEXT("Kasik"), TEXT("Kadeh"), TEXT("Tuzluk"), TEXT("Samdan"), TEXT("Can"), TEXT("Kilim"), TEXT("Sini"), TEXT("Mumluk"), TEXT("Sandik"), TEXT("Raf") };
	static const TCHAR* const CharacterNames[] = { TEXT("Maske_Misafir"), TEXT("Maske_Maskeli"), TEXT("Maske_Yasli"), TEXT("Misafir_Govde"), TEXT("Maskeli_Govde") };

	UStaticMesh* Find(FName Name)
	{
		static TMap<FName, TWeakObjectPtr<UStaticMesh>> Cache;
		if (const TWeakObjectPtr<UStaticMesh>* Found = Cache.Find(Name))
		{
			if (Found->IsValid()) { return Found->Get(); }
		}
		for (const TCHAR* Folder : { TEXT("Props"), TEXT("Characters") })
		{
			const FString Package = FString::Printf(TEXT("/Game/Sofra/%s/%s/SM_%s"), Folder, *Name.ToString(), *Name.ToString());
			if (!FPackageName::DoesPackageExist(Package)) { continue; }
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.SM_%s"), *Package, *Name.ToString())))
			{
				Cache.Add(Name, Mesh);
				return Mesh;
			}
		}
		return nullptr;
	}

	bool Solve(const UStaticMesh* Mesh, EFit Mode, float TargetCm, const FRotator& Rotation, float& OutScale, FVector& OutOffset, bool bCenter)
	{
		if (!Mesh) { return false; }
		const FBox Local = Mesh->GetBoundingBox();
		FBox Turned(ForceInit);
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Point((Corner & 1) ? Local.Max.X : Local.Min.X, (Corner & 2) ? Local.Max.Y : Local.Min.Y, (Corner & 4) ? Local.Max.Z : Local.Min.Z);
			Turned += Rotation.RotateVector(Point);
		}
		const FVector Size = Turned.GetSize();
		const double Dim = Mode == EFit::Height ? Size.Z : (Mode == EFit::Width ? FMath::Max(Size.X, Size.Y) : Size.GetMax());
		if (Dim < KINDA_SMALL_NUMBER) { return false; }
		OutScale = TargetCm / Dim;
		FVector Anchor = Turned.GetCenter();
		if (!bCenter) { Anchor.Z = Turned.Min.Z; }
		OutOffset = -Anchor * OutScale;
		return true;
	}

	UMaterialInstanceDynamic* Fit(UStaticMeshComponent* Comp, FName Name, EFit Mode, float TargetCm, const FRotator& Rotation, const FVector& Base, bool bCenter)
	{
		UStaticMesh* Mesh = Comp ? Find(Name) : nullptr;
		float Scale = 1.f;
		FVector Offset = FVector::ZeroVector;
		if (!Solve(Mesh, Mode, TargetCm, Rotation, Scale, Offset, bCenter)) { return nullptr; }
		const USceneComponent* Parent = Comp->GetAttachParent();
		const FVector ParentScale = Parent ? Parent->GetComponentScale() : FVector::OneVector;
		// Onceden boyanmis (duz renk) bilesende eski materyal kalmasin: modelin kendi materyali kullanilir.
		Comp->EmptyOverrideMaterials();
		Comp->SetStaticMesh(Mesh);
		Comp->SetUsingAbsoluteScale(true);
		Comp->SetRelativeScale3D(FVector(Scale));
		Comp->SetRelativeRotation(Rotation);
		Comp->SetRelativeLocation((Base + Offset) / ParentScale);
		return Comp->CreateDynamicMaterialInstance(0, Mesh->GetMaterial(0));
	}

	void LogLoaded()
	{
		int32 Loaded = 0;
		int32 Total = 0;
		FString Missing;
		const auto Check = [&](const TCHAR* Name)
		{
			++Total;
			if (Find(Name)) { ++Loaded; }
			else { Missing += (Missing.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(Name); }
		};
		for (const TCHAR* Name : PropNames) { Check(Name); }
		for (const TCHAR* Name : CharacterNames) { Check(Name); }
		UE_LOG(LogSofraModels, Log, TEXT("Modeller: %d/%d yuklendi%s"), Loaded, Total, Missing.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (eksik: %s)"), *Missing));
	}
}
