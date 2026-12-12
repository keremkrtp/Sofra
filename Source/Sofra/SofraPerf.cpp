#include "SofraPerf.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

static TAutoConsoleVariable<int32> CVarSofraSkelShadow(
	TEXT("sofra.SkelShadow"), 1,
	TEXT("Misafir golgesi: 0 iskeletli govde golge dusurmez, 1 her kare guncel (motor varsayilani), ")
	TEXT("2 golge onbellekte tutulur, yalniz parca belirgin oynayinca (0.75 cm / 1.5 derece) yenilenir."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarSofraAnimFreeze(
	TEXT("sofra.AnimFreeze"), 0,
	TEXT("1: iskeletli govde animasyonu duraklatilir, poz sabit kalir (olcum)."),
	ECVF_Default);

namespace
{
	struct FShadowRef
	{
		TWeakObjectPtr<UPrimitiveComponent> Comp;
		FTransform Transform;
		FVector BoundsOrigin = FVector::ZeroVector;
	};
	TMap<TWeakObjectPtr<AActor>, TArray<FShadowRef>> GShadowRefs;

	bool Moved(const FShadowRef& Ref, const UPrimitiveComponent* C)
	{
		const FTransform& Now = C->GetComponentTransform();
		if (FVector::DistSquared(Now.GetLocation(), Ref.Transform.GetLocation()) > FMath::Square(0.75f)) { return true; }
		if (Now.GetRotation().AngularDistance(Ref.Transform.GetRotation()) > FMath::DegreesToRadians(1.5f)) { return true; }
		// Iskeletli govdede poz degisimi (egilme, uzanma) bilesen donusumune yansimaz: sinir kutusu merkezine bakilir.
		return C->IsA<USkeletalMeshComponent>() && FVector::DistSquared(C->Bounds.Origin, Ref.BoundsOrigin) > FMath::Square(0.75f);
	}
}

bool SofraPerf::NoSkel()
{
	static const bool bNoSkel = FParse::Param(FCommandLine::Get(), TEXT("SofraNoSkel"));
	return bNoSkel;
}

void SofraPerf::ApplyBody(USkeletalMeshComponent* Body, bool bPoseChanging)
{
	if (!Body)
	{
		return;
	}
	const bool bCast = CVarSofraSkelShadow.GetValueOnGameThread() != 0;
	if (Body->CastShadow != bCast)
	{
		Body->SetCastShadow(bCast);
	}
	const bool bFreeze = CVarSofraAnimFreeze.GetValueOnGameThread() != 0;
	if (Body->bPauseAnims != bFreeze)
	{
		Body->bPauseAnims = bFreeze;
	}
}

void SofraPerf::TickShadowCache(AActor* Actor, USkeletalMeshComponent* Body)
{
	if (!Actor)
	{
		return;
	}
	ApplyBody(Body, false);
	TArray<FShadowRef>* Refs = GShadowRefs.Find(Actor);
	if (CVarSofraSkelShadow.GetValueOnGameThread() != 2)
	{
		// Onbellek kapali: parcalari motor varsayilanina (her hareket golgeyi yeniler) geri al.
		if (Refs)
		{
			for (const FShadowRef& Ref : *Refs)
			{
				if (UPrimitiveComponent* C = Ref.Comp.Get())
				{
					C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Auto;
					C->MarkRenderStateDirty();
				}
			}
			GShadowRefs.Remove(Actor);
		}
		return;
	}
	if (!Refs)
	{
		// Ilk kare: golge dusuren butun parcalar sanal golge haritasinda "durgun" sayilir (her kare gecersiz kilmaz).
		Refs = &GShadowRefs.Add(Actor);
		TArray<UPrimitiveComponent*> Comps;
		Actor->GetComponents<UPrimitiveComponent>(Comps);
		for (UPrimitiveComponent* C : Comps)
		{
			if (!C->CastShadow)
			{
				continue;
			}
			C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
			C->MarkRenderStateDirty();
			Refs->Add({ C, C->GetComponentTransform(), C->Bounds.Origin });
		}
		return;
	}
	bool bMoved = false;
	for (const FShadowRef& Ref : *Refs)
	{
		const UPrimitiveComponent* C = Ref.Comp.Get();
		if (C && C->IsVisible() && Moved(Ref, C))
		{
			bMoved = true;
			break;
		}
	}
	if (!bMoved)
	{
		return;
	}
	// Belirgin hareket (egilme, bas cevirme, lokma): golgeyi yeni pozla bir kez yeniden ciz.
	for (FShadowRef& Ref : *Refs)
	{
		if (UPrimitiveComponent* C = Ref.Comp.Get())
		{
			C->MarkRenderStateDirty();
			Ref.Transform = C->GetComponentTransform();
			Ref.BoundsOrigin = C->Bounds.Origin;
		}
	}
}
