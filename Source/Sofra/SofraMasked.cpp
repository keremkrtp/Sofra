#include "SofraMasked.h"
#include "SofraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const float MaskedSleeveCuffUnits = 41.f;
	const float MaskedUpperClipMin = 0.34f;
	const float MaskedForearmClipMax = 0.58f;

	bool SetupMaskedClippedSleeve(UStaticMeshComponent* Comp, const FLinearColor& Tint, float FracMin, float FracMax, float& OutZMin, float& OutZSpan)
	{
		if (!SofraLimbs::SetupSleeve(Comp, false, Tint))
		{
			return false;
		}
		const UStaticMesh* Mesh = Comp->GetStaticMesh();
		if (!Mesh)
		{
			return false;
		}
		const FBox Box = Mesh->GetBoundingBox();
		OutZMin = Box.Min.Z;
		OutZSpan = FMath::Max(static_cast<float>(Box.GetSize().Z), 1.f);

		UMaterialInterface* BodyMaster = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sofra/Materials/M_Sofra_Body.M_Sofra_Body"));
		UMaterialInstanceDynamic* OrigMat = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(0));
		if (BodyMaster && OrigMat)
		{
			UTexture* BaseTex = nullptr;
			UTexture* NormalTex = nullptr;
			float Metallic = 0.f;
			float Roughness = 0.9f;
			OrigMat->GetTextureParameterValue(TEXT("BaseTex"), BaseTex);
			OrigMat->GetTextureParameterValue(TEXT("NormalTex"), NormalTex);
			OrigMat->GetScalarParameterValue(TEXT("Metallic"), Metallic);
			OrigMat->GetScalarParameterValue(TEXT("Roughness"), Roughness);
			if (UMaterialInstanceDynamic* ClipMat = Comp->CreateDynamicMaterialInstance(0, BodyMaster))
			{
				if (BaseTex) { ClipMat->SetTextureParameterValue(TEXT("BaseTex"), BaseTex); }
				if (NormalTex) { ClipMat->SetTextureParameterValue(TEXT("NormalTex"), NormalTex); }
				ClipMat->SetVectorParameterValue(TEXT("Tint"), Tint);
				ClipMat->SetScalarParameterValue(TEXT("Emissive"), 0.f);
				ClipMat->SetScalarParameterValue(TEXT("Metallic"), Metallic);
				ClipMat->SetScalarParameterValue(TEXT("Roughness"), Roughness);
				ClipMat->SetScalarParameterValue(TEXT("ClipY"), 100000.f);
				ClipMat->SetScalarParameterValue(TEXT("ClipZMin"), FracMin <= 0.f ? (Box.Min.Z - 10.f) : (Box.Min.Z + OutZSpan * FracMin));
				ClipMat->SetScalarParameterValue(TEXT("ClipZMax"), FracMax >= 1.f ? (Box.Max.Z + 10.f) : (Box.Min.Z + OutZSpan * FracMax));
			}
		}
		return true;
	}

	FTransform MaskedClippedSleeveTransform(const FVector& StartPt, const FVector& EndPt, float WidthCm, float ZMin, float ZSpan, float FracStart, float FracEnd)
	{
		const FVector Delta = EndPt - StartPt;
		const float Len = FMath::Max(static_cast<float>(Delta.Size()), 1.f);
		const FVector AxisZ = Delta / Len;
		const float LocalStart = ZMin + ZSpan * FracStart;
		const float SliceUnits = FMath::Max(ZSpan * (FracEnd - FracStart), 1.f);
		const float ScaleZ = Len / SliceUnits;
		const float Width = WidthCm / MaskedSleeveCuffUnits;
		const FVector Origin = StartPt - AxisZ * (LocalStart * ScaleZ);
		return FTransform(FRotationMatrix::MakeFromZ(AxisZ).ToQuat(), Origin, FVector(Width, Width, ScaleZ));
	}
}

ASofraMasked::ASofraMasked()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	// Orijin zeminde, +X baktigi yon. Misafirlerden belirgin sekilde uzun.
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetStaticMesh(ConeMesh.Object);
	Body->SetRelativeLocation(FVector(0.f, 0.f, 95.f));
	Body->SetRelativeScale3D(FVector(0.8f, 0.8f, 1.9f));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Root);
	Head->SetStaticMesh(SphereMesh.Object);
	Head->SetRelativeLocation(FVector(0.f, 0.f, 188.f));
	Head->SetRelativeScale3D(FVector(0.32f));
	Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Mask = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mask"));
	Mask->SetupAttachment(Root);
	Mask->SetStaticMesh(CubeMesh.Object);
	Mask->SetRelativeLocation(FVector(15.f, 0.f, 182.f));
	Mask->SetRelativeScale3D(FVector(0.05f, 0.3f, 0.5f));
	Mask->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mask->SetCastShadow(false);

	// Misafirlerinkinden buyuk, dikine uzun goz oyuklari.
	EyeLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EyeLeft"));
	EyeLeft->SetupAttachment(Root);
	EyeLeft->SetStaticMesh(SphereMesh.Object);
	EyeLeft->SetRelativeLocation(FVector(17.5f, -7.f, 190.f));
	EyeLeft->SetRelativeScale3D(FVector(0.03f, 0.055f, 0.1f));
	EyeLeft->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EyeLeft->SetCastShadow(false);

	EyeRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EyeRight"));
	EyeRight->SetupAttachment(Root);
	EyeRight->SetStaticMesh(SphereMesh.Object);
	EyeRight->SetRelativeLocation(FVector(17.5f, 7.f, 190.f));
	EyeRight->SetRelativeScale3D(FVector(0.03f, 0.055f, 0.1f));
	EyeRight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EyeRight->SetCastShadow(false);

	// Uzun koyu pelerin silueti (zemine kadar inen katmanlar, omuz ve baslik): carpismasiz ve golgesiz.
	auto MakeChild = [this](USceneComponent* Parent, const FString& Name, UStaticMesh* MeshAsset, const FVector& Loc, const FRotator& Rot, const FVector& Scale)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(*Name));
		Part->SetupAttachment(Parent);
		Part->SetStaticMesh(MeshAsset);
		Part->SetRelativeLocationAndRotation(Loc, Rot);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		return Part;
	};
	// Genis koyu omuzlar, bas arkasinda dar baslik ve yere kadar genisleyen pelerin (duz silindir kenari yok).
	CloakParts.Add(MakeChild(Root, TEXT("CloakHood"), SphereMesh.Object, FVector(-3.5f, 0.f, 181.f), FRotator(4.f, 0.f, 0.f), FVector(0.28f, 0.30f, 0.42f)));
	CloakParts.Add(MakeChild(Root, TEXT("CloakCollar"), SphereMesh.Object, FVector(-3.f, 0.f, 157.f), FRotator(0.f, 0.f, 0.f), FVector(0.32f, 0.48f, 0.20f)));
	CloakParts.Add(MakeChild(Root, TEXT("CloakShoulderLeft"), SphereMesh.Object, FVector(-3.f, -15.5f, 134.f), FRotator(0.f, 0.f, -8.f), FVector(0.30f, 0.24f, 0.54f)));
	CloakParts.Add(MakeChild(Root, TEXT("CloakShoulderRight"), SphereMesh.Object, FVector(-3.f, 15.5f, 134.f), FRotator(0.f, 0.f, 8.f), FVector(0.30f, 0.24f, 0.54f)));
	CloakParts.Add(MakeChild(Root, TEXT("CloakBody"), ConeMesh.Object, FVector(-7.f, 0.f, 86.f), FRotator::ZeroRotator, FVector(0.72f, 0.94f, 1.92f)));
	CloakParts.Add(MakeChild(Root, TEXT("CloakFlankLeft"), ConeMesh.Object, FVector(-4.f, -12.f, 76.f), FRotator(0.f, 0.f, -4.f), FVector(0.50f, 0.48f, 1.78f)));
	CloakParts.Add(MakeChild(Root, TEXT("CloakFlankRight"), ConeMesh.Object, FVector(-4.f, 12.f, 76.f), FRotator(0.f, 0.f, 4.f), FVector(0.50f, 0.48f, 1.78f)));
	CloakTrimParts.Add(MakeChild(Root, TEXT("CloakCollarTrim"), SphereMesh.Object, FVector(-1.f, 0.f, 161.f), FRotator(0.f, 0.f, 0.f), FVector(0.28f, 0.34f, 0.08f)));

	// El ve kol dunya konumuyla surulur (TickHand). Hand yalnizca pivot olarak kullanilir, alt parcalar uzun soluk eli kurar.
	auto MakePart = [this](const TCHAR* Name, UStaticMesh* MeshAsset)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
		Part->SetupAttachment(Root);
		Part->SetStaticMesh(MeshAsset);
		Part->SetUsingAbsoluteLocation(true);
		Part->SetUsingAbsoluteRotation(true);
		Part->SetUsingAbsoluteScale(true);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetVisibility(false);
		return Part;
	};
	Hand = MakePart(TEXT("Hand"), nullptr);
	Hand->SetWorldScale3D(FVector::OneVector);
	Arm = MakePart(TEXT("Arm"), CylinderMesh.Object);
	Forearm = MakePart(TEXT("Forearm"), CylinderMesh.Object);
	Elbow = MakePart(TEXT("Elbow"), SphereMesh.Object);

	// Omzun ustunden inen uzun, soluk el ve koyu pelerin manseti (kol ucunun golgeledigi alandan one cikar).
	CloakParts.Add(MakeChild(Hand, TEXT("ReachCuffFlare"), ConeMesh.Object, FVector(1.5f, 0.f, 0.3f), FRotator(80.f, 0.f, 0.f), FVector(0.088f, 0.088f, 0.14f)));
	CloakTrimParts.Add(MakeChild(Hand, TEXT("ReachCuffTrim"), CylinderMesh.Object, FVector(6.8f, 0.f, -0.1f), FRotator(84.f, 0.f, 0.f), FVector(0.090f, 0.090f, 0.015f)));
	PaleHandParts.Add(MakeChild(Hand, TEXT("ReachWrist"), CylinderMesh.Object, FVector(9.6f, 0.f, -0.2f), FRotator(88.f, 0.f, 0.f), FVector(0.044f, 0.036f, 0.075f)));
	PaleHandParts.Add(MakeChild(Hand, TEXT("ReachPalm"), SphereMesh.Object, FVector(14.0f, 0.f, -0.4f), FRotator(-3.f, 0.f, 0.f), FVector(0.105f, 0.078f, 0.022f)));
	// Dort uzun, ince, hafif kivrik parmak ve sol tarafta basparmak.
	const float FingerY[4] = { -2.65f, -0.88f, 0.88f, 2.55f };
	const float FingerLen[4] = { 0.068f, 0.078f, 0.072f, 0.058f };
	const float FingerTipLen[4] = { 0.052f, 0.060f, 0.054f, 0.044f };
	const float FingerYaw[4] = { -4.f, -1.f, 2.f, 5.f };
	for (int32 i = 0; i < 4; ++i)
	{
		const float BaseX = 18.2f + (i == 1 ? 0.45f : (i == 3 ? -0.45f : 0.f));
		const float ProxHalf = FingerLen[i] * 50.f;
		const float TipHalf = FingerTipLen[i] * 50.f;
		PaleHandParts.Add(MakeChild(Hand, FString::Printf(TEXT("ReachFingerProx_%d"), i), SphereMesh.Object,
			FVector(BaseX + ProxHalf * 0.55f, FingerY[i], -0.65f), FRotator(-6.f, FingerYaw[i], 0.f), FVector(FingerLen[i], 0.016f, 0.014f)));
		PaleHandParts.Add(MakeChild(Hand, FString::Printf(TEXT("ReachFingerTip_%d"), i), SphereMesh.Object,
			FVector(BaseX + ProxHalf * 1.15f + TipHalf * 0.45f, FingerY[i] + FingerYaw[i] * 0.06f, -1.30f), FRotator(-14.f, FingerYaw[i], 0.f), FVector(FingerTipLen[i], 0.013f, 0.012f)));
	}
	PaleHandParts.Add(MakeChild(Hand, TEXT("ReachThumbProx"), SphereMesh.Object, FVector(15.4f, -3.8f, -0.55f), FRotator(-6.f, -30.f, 0.f), FVector(0.054f, 0.018f, 0.015f)));
	PaleHandParts.Add(MakeChild(Hand, TEXT("ReachThumbTip"), SphereMesh.Object, FVector(17.8f, -5.2f, -1.0f), FRotator(-12.f, -24.f, 0.f), FVector(0.044f, 0.015f, 0.013f)));
	Hand->SetVisibility(false, true);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Root);
	// Yuz isigi: maskenin onunde, biraz asagida; maske yuz gibi (golgeli oyuklar) okunsun, kisa menzil.
	Glow->SetRelativeLocation(FVector(55.f, 0.f, 160.f));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(3.2f);
	Glow->SetAttenuationRadius(190.f);
	Glow->SetLightColor(FLinearColor(0.55f, 0.65f, 0.9f));
	Glow->SetCastShadows(false);

	// Kenar isigi: arkadan ve yukaridan, cok los ve soguk; 1280x720'de boy, omuz ve kol secilsin.
	RimLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RimLight"));
	RimLight->SetupAttachment(Root);
	RimLight->SetRelativeLocation(FVector(-48.f, 0.f, 215.f));
	RimLight->SetIntensityUnits(ELightUnits::Candelas);
	RimLight->SetIntensity(9.f);
	RimLight->SetAttenuationRadius(170.f);
	RimLight->SetLightColor(FLinearColor(0.45f, 0.58f, 1.f));
	RimLight->SetCastShadows(false);
	RimLight->SetSpecularScale(1.6f);

	// Goz temasi icin yakin yuz: govdeden bagimsiz, yonetmen dunyada yerlestirir (mutlak konum ve yon).
	CloseRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CloseRoot"));
	CloseRoot->SetupAttachment(Root);
	CloseRoot->SetUsingAbsoluteLocation(true);
	CloseRoot->SetUsingAbsoluteRotation(true);
	CloseRoot->SetUsingAbsoluteScale(true);
	CloseMask = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CloseMask"));
	CloseMask->SetupAttachment(CloseRoot);
	CloseMask->SetStaticMesh(CubeMesh.Object);
	CloseMask->SetRelativeScale3D(FVector(0.03f, 0.15f, 0.2f));
	for (TObjectPtr<UStaticMeshComponent>* Eye : { &CloseEyeL, &CloseEyeR })
	{
		const bool bLeft = Eye == &CloseEyeL;
		*Eye = CreateDefaultSubobject<UStaticMeshComponent>(bLeft ? TEXT("CloseEyeL") : TEXT("CloseEyeR"));
		(*Eye)->SetupAttachment(CloseRoot);
		(*Eye)->SetStaticMesh(SphereMesh.Object);
		(*Eye)->SetRelativeLocation(FVector(0.5f, bLeft ? -3.1f : 3.1f, 3.2f));
		(*Eye)->SetRelativeScale3D(FVector(0.006f, 0.014f, 0.009f));
	}
	CloseLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CloseLight"));
	CloseLight->SetupAttachment(CloseRoot);
	// Yuzun onunde ve altinda: los, soguk, alttan vuran isik (burun ve goz oyuklari golgede kalsin).
	CloseLight->SetRelativeLocation(FVector(22.f, 6.f, -14.f));
	CloseLight->SetIntensityUnits(ELightUnits::Candelas);
	CloseLight->SetIntensity(1.2f);
	CloseLight->SetAttenuationRadius(48.f);
	CloseLight->SetLightColor(FLinearColor(0.5f, 0.62f, 1.f));
	CloseLight->SetCastShadows(false);
	for (UPrimitiveComponent* Part : { (UPrimitiveComponent*)CloseMask, (UPrimitiveComponent*)CloseEyeL, (UPrimitiveComponent*)CloseEyeR })
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetVisibility(false);
	}
	CloseLight->SetVisibility(false);
}

void ASofraMasked::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (bGrayboxColors)
	{
		// Neredeyse siyah, cok hafif koyu kirmizi izli pelerin ve govde.
		// Kenar isiginda kumas parlasin diye biraz daha acik ve daha az mat.
		const FLinearColor Cloak(0.013f, 0.005f, 0.007f);
		const FLinearColor CloakTrim(0.025f, 0.003f, 0.004f);
		const FLinearColor PaleBone(0.76f, 0.72f, 0.65f);
		SofraGraybox::Paint(Body, Cloak, 0.f, 0.96f);
		SofraGraybox::Paint(Head, Cloak, 0.f, 0.96f);
		// Bos, kemik rengi maske; karanlikta secilsin diye cok hafif isir.
		SofraGraybox::Paint(Mask, FLinearColor(0.85f, 0.82f, 0.74f), 0.25f, 0.45f);
		SofraGraybox::Paint(EyeLeft, FLinearColor::Black);
		SofraGraybox::Paint(EyeRight, FLinearColor::Black);
		SofraGraybox::Paint(Arm, Cloak, 0.f, 0.96f);
		for (UStaticMeshComponent* Part : CloakParts) { SofraGraybox::Paint(Part, Cloak, 0.f, 0.78f); }
		SofraGraybox::Paint(Forearm, Cloak, 0.f, 0.96f);
		SofraGraybox::Paint(Elbow, Cloak, 0.f, 0.96f);
		for (UStaticMeshComponent* Part : CloakTrimParts) { SofraGraybox::Paint(Part, CloakTrim, 0.f, 0.92f); }
		// Omzun ustunden inen uzun el: soluk kemik rengi, cok hafif isima (parlayan beyaz leke olmasin).
		for (UStaticMeshComponent* Part : PaleHandParts) { SofraGraybox::Paint(Part, PaleBone, 0.14f, 0.64f); }
		// Gercek el: soluk, kemik rengine yakin ve hafif isiyan (dokudaki ten x Tint). Kol koyu kaftan (iki parca).
		// Isima dusuk tutulur: los masada parlayan beyaz leke olmasin, parmaklar secilsin.
		bHandModel = SofraLimbs::SetupHand(Hand, true, FLinearColor(1.f, 1.8f, 2.9f), 0.14f);
		const FLinearColor SleeveTint(0.9f, 0.85f, 1.1f);
		bSleeveModel = SetupMaskedClippedSleeve(Arm, SleeveTint, MaskedUpperClipMin, 1.f, SleeveZMin, SleeveZSpan)
			&& SetupMaskedClippedSleeve(Forearm, SleeveTint, 0.f, MaskedForearmClipMax, SleeveZMin, SleeveZSpan);
		if (bHandModel)
		{
			// Gercek el varken koddan kurulan el ve manset parcalari cikar (cift el olmasin).
			// Hand gorunurlugu alt parcalara yayildigi icin gorunurluk degil oyunda-gizli kullanilir.
			for (USceneComponent* Child : Hand->GetAttachChildren()) { if (Child) { Child->SetHiddenInGame(true); } }
		}

		// Govde: A pozundaki kollar M_Sofra_Body ile kirpilir, pelerin omuzlari ve yanlari kapatir.
		if (UMaterialInstanceDynamic* OrigMat = SofraModels::Fit(Body, TEXT("Maskeli_Govde"), SofraModels::EFit::Height, 200.f))
		{
			UMaterialInstanceDynamic* BodyMaterial = OrigMat;
			if (UMaterialInterface* BodyMaster = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sofra/Materials/M_Sofra_Body.M_Sofra_Body")))
			{
				UTexture* BaseTex = nullptr;
				UTexture* NormalTex = nullptr;
				float Metallic = 0.f;
				OrigMat->GetTextureParameterValue(TEXT("BaseTex"), BaseTex);
				OrigMat->GetTextureParameterValue(TEXT("NormalTex"), NormalTex);
				OrigMat->GetScalarParameterValue(TEXT("Metallic"), Metallic);
				if (UMaterialInstanceDynamic* ClipMat = Body->CreateDynamicMaterialInstance(0, BodyMaster))
				{
					if (BaseTex) { ClipMat->SetTextureParameterValue(TEXT("BaseTex"), BaseTex); }
					if (NormalTex) { ClipMat->SetTextureParameterValue(TEXT("NormalTex"), NormalTex); }
					ClipMat->SetScalarParameterValue(TEXT("Roughness"), 0.95f);
					ClipMat->SetScalarParameterValue(TEXT("Metallic"), Metallic);
					if (const UStaticMesh* BodyMesh = Body->GetStaticMesh())
					{
						const FBox Box = BodyMesh->GetBoundingBox();
						const float ModelHeight = Box.GetSize().Z;
						ClipMat->SetScalarParameterValue(TEXT("ClipY"), ModelHeight * 0.118f);
						ClipMat->SetScalarParameterValue(TEXT("ClipZMin"), Box.Min.Z + ModelHeight * 0.24f);
					}
					BodyMaterial = ClipMat;
				}
			}
			BodyMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.085f, 0.024f, 0.030f));
			BodyMaterial->SetScalarParameterValue(TEXT("Emissive"), 0.f);
			Head->SetVisibility(false);
		}

		// Gercek maske: en parlak parca olsun diye soluk ton ve cok hafif kendinden isima.
		if (UMaterialInstanceDynamic* MaskMaterial = SofraModels::Fit(Mask, TEXT("Maske_Maskeli"), SofraModels::EFit::Height, 46.f, FRotator::ZeroRotator, FVector(15.f, 0.f, 182.f), true))
		{
			MaskMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.40f, 1.38f, 1.32f));
			// Isima dusuk: yuz isigiyla burun ve goz oyuklari golgelensin (duz gri leke olmasin).
			MaskMaterial->SetScalarParameterValue(TEXT("Emissive"), 0.12f);
			MaskMaterial->SetScalarParameterValue(TEXT("Roughness"), 0.42f);
			EyeLeft->SetVisibility(false);
			EyeRight->SetVisibility(false);
		}
		// Yakin yuz: ayni maske, yuz boyunda (~21 cm), ortalanmis; ayni soluk ton, cok az isima.
		if (UMaterialInstanceDynamic* CloseMat = SofraModels::Fit(CloseMask, TEXT("Maske_Maskeli"), SofraModels::EFit::Height, CloseFaceHeight, FRotator::ZeroRotator, FVector::ZeroVector, true))
		{
			CloseMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.25f, 1.24f, 1.2f));
			CloseMat->SetScalarParameterValue(TEXT("Emissive"), 0.03f);
			CloseMat->SetScalarParameterValue(TEXT("Roughness"), 0.4f);
		}
		else
		{
			SofraGraybox::Paint(CloseMask, FLinearColor(0.6f, 0.6f, 0.58f), 0.03f, 0.4f);
		}
		CloseMask->SetVisibility(bCloseFace);
		// Goz delikleri: soguk, yakinlastikca parlayan isilti.
		CloseEyeMat = SofraGraybox::Paint(CloseEyeL, FLinearColor(0.55f, 0.75f, 1.f), 0.f, 0.5f);
		if (CloseEyeMat) { CloseEyeR->SetMaterial(0, CloseEyeMat); }
	}
}

void ASofraMasked::BeginPlay()
{
	Super::BeginPlay();
	EnsurePath();
	if (State == EState::Idle)
	{
		SetActorHiddenInGame(true);
	}
}

void ASofraMasked::EnsurePath()
{
	if (BasePath.Num() == 0)
	{
		const FTransform Start = GetActorTransform();
		for (const FVector& Point : Path)
		{
			BasePath.Add(Start.TransformPosition(Point));
		}
		BaseWalkSpeed = WalkSpeed;
		BasePauseSeconds = PauseSeconds;
	}
	if (WorldPath.Num() == 0)
	{
		WorldPath = BasePath;
	}
}

void ASofraMasked::BeginWalk()
{
	EnsurePath();
	if (WorldPath.Num() < 2)
	{
		// Yol yoksa yurunemez: hemen bitmis say ki servis takilmasin.
		State = EState::Finished;
		SetActorHiddenInGame(true);
		return;
	}
	SetActorLocation(WorldPath[0]);
	SetActorRotation(FRotator(0.f, (WorldPath[1] - WorldPath[0]).Rotation().Yaw, 0.f));
	Index = 1;
	PauseLeft = 0.f;
	bHalted = false;
	bAtReach = false;
	ReachAlpha = 0.f;
	State = EState::Walking;
	SetActorHiddenInGame(false);
}

void ASofraMasked::ResetWalk()
{
	EnsurePath();
	// Ihlallerle degisen yol ve hiz ilk haline doner.
	WorldPath = BasePath;
	WalkSpeed = BaseWalkSpeed;
	PauseSeconds = BasePauseSeconds;
	State = EState::Idle;
	Index = 0;
	PauseLeft = 0.f;
	bHalted = false;
	bAtReach = false;
	ReachAlpha = 0.f;
	GrabTarget.Reset();
	Hand->SetVisibility(false, true);
	Arm->SetVisibility(false);
	Forearm->SetVisibility(false);
	Elbow->SetVisibility(false);
	SetActorHiddenInGame(true);
}

void ASofraMasked::ComeCloser(const FVector& PlayerLocation)
{
	WalkSpeed *= 1.3f;
	PauseSeconds += 1.5f;
	if (WorldPath.IsValidIndex(ReachAt))
	{
		// Ensede durdugu yer her seferinde oyuncuya biraz daha yakin (en fazla 45 cm kalana kadar).
		FVector ToPlayer = PlayerLocation - WorldPath[ReachAt];
		ToPlayer.Z = 0.f;
		const float Step = FMath::Min(22.f, ToPlayer.Size() - 45.f);
		if (Step > 0.f)
		{
			WorldPath[ReachAt] += ToPlayer.GetSafeNormal() * Step;
		}
	}
}

void ASofraMasked::TickHand(float DeltaSeconds)
{
	// Ensede beklerken: bir saniye sonra el omzun ustunden masaya iner, gitmeden once geri cekilir.
	// Goturmede el misafirin omzuna iner ve onu izler (daha hizli).
	const AActor* Grab = GrabTarget.Get();
	if (Grab)
	{
		HandTarget = Grab->GetActorLocation() + FVector(0.f, 0.f, 112.f) - Grab->GetActorForwardVector() * 8.f
			+ (GetActorLocation() - Grab->GetActorLocation()).GetSafeNormal2D() * 6.f;
	}
	const bool bWant = State == EState::Walking && ((bAtReach && PauseLeft > 1.3f && PauseElapsed > 1.f) || Grab);
	ReachAlpha = FMath::FInterpConstantTo(ReachAlpha, bWant ? 1.f : 0.f, DeltaSeconds, Grab ? 1.8f : (bWant ? 0.8f : 1.1f));
	const bool bShow = ReachAlpha > 0.01f && State == EState::Walking;
	Hand->SetVisibility(bShow, true);
	Arm->SetVisibility(bShow);
	Forearm->SetVisibility(bShow && bSleeveModel);
	Elbow->SetVisibility(bShow && bSleeveModel);
	if (!bShow)
	{
		return;
	}
	const FVector Shoulder = GetActorLocation() + FVector(0.f, 0.f, 152.f);
	const FVector Rest = Shoulder + FVector(0.f, 0.f, -35.f);
	const FVector At = FMath::Lerp(Rest, HandTarget, FMath::SmoothStep(0.f, 1.f, ReachAlpha));
	FVector Flat = At - Shoulder;
	Flat.Z = 0.f;
	FVector ArmEnd = At;
	if (bHandModel)
	{
		// Uzun, kemikli el: avuc asagi, parmaklar masaya dogru hafif egik; yavasca titrer.
		const float Time = GetWorld()->GetTimeSeconds();
		const FVector Shake(0.f, 0.f, 0.25f * FMath::Sin(Time * 9.f) * ReachAlpha);
		const FVector Forward = (Flat.GetSafeNormal() + FVector(0.f, 0.f, -0.45f)).GetSafeNormal();
		const FTransform HandXf = SofraLimbs::HandTransform(true, At + Shake, Forward, SofraLimbs::HandUp(true, Forward, 8.f), 22.f);
		Hand->SetWorldTransform(HandXf);
		ArmEnd = SofraLimbs::Wrist(true, HandXf) + Forward * 1.5f;
	}
	else
	{
		Hand->SetWorldLocationAndRotation(At, FRotator(0.f, Flat.Rotation().Yaw, 0.f));
	}
	if (bSleeveModel)
	{
		// Uzun kol icin iki kemikli IK; yakinda dirsek disa ve asagi bukulur, uzakta duz uzanir.
		constexpr float UpperLen = 46.f;
		constexpr float ForearmLen = 44.f;
		constexpr float MaxLen = UpperLen + ForearmLen;
		constexpr float MaxStretch = 1.08f;

		const FVector Delta = ArmEnd - Shoulder;
		const float Dist = FMath::Max(static_cast<float>(Delta.Size()), 1.f);
		const FVector Dir = Delta / Dist;
		const float RawScale = Dist > MaxLen * 0.985f ? Dist / (MaxLen * 0.985f) : 1.f;
		const float FinalScale = (Dist > MaxLen * MaxStretch) ? (Dist / MaxLen) : FMath::Min(RawScale, MaxStretch);
		const float L1 = UpperLen * FinalScale;
		const float L2 = ForearmLen * FinalScale;
		const float ClampedDist = FMath::Clamp(Dist, FMath::Abs(L1 - L2) + 0.5f, L1 + L2);
		const float Along = (L1 * L1 + ClampedDist * ClampedDist - L2 * L2) / (2.f * ClampedDist);
		const float Bend = FMath::Sqrt(FMath::Max(L1 * L1 - Along * Along, 0.f));

		const FVector PoleHint = (GetActorRightVector() * 0.45f + FVector(0.f, 0.f, -0.89f)).GetSafeNormal();
		FVector PoleDir = PoleHint - Dir * FVector::DotProduct(PoleHint, Dir);
		if (!PoleDir.Normalize())
		{
			PoleDir = FVector(0.f, 0.f, -1.f);
		}
		const FVector ElbowAt = Shoulder + Dir * Along + PoleDir * Bend;
		const FVector UpperDir = (ElbowAt - Shoulder).GetSafeNormal();
		const FVector ForearmDir = (ArmEnd - ElbowAt).GetSafeNormal();
		const FVector UpperEnd = ElbowAt + UpperDir * 3.2f;
		const FVector ForearmStart = ElbowAt - ForearmDir * 3.2f;

		Arm->SetWorldTransform(MaskedClippedSleeveTransform(Shoulder, UpperEnd, 15.5f, SleeveZMin, SleeveZSpan, MaskedUpperClipMin, 1.f));
		Forearm->SetWorldTransform(MaskedClippedSleeveTransform(ArmEnd, ForearmStart, 12.5f, SleeveZMin, SleeveZSpan, 0.f, MaskedForearmClipMax));
		Elbow->SetWorldLocation(ElbowAt);
		Elbow->SetWorldScale3D(FVector(0.088f));
	}
	else
	{
		const FVector Delta = ArmEnd - Shoulder;
		Arm->SetWorldLocationAndRotation(Shoulder + Delta * 0.5f, FRotationMatrix::MakeFromZ(Delta).Rotator());
		Arm->SetWorldScale3D(FVector(0.075f, 0.075f, FMath::Max(Delta.Size(), 1.f) / 100.f));
	}
}

void ASofraMasked::GrabShoulder(AActor* Guest)
{
	GrabTarget = Guest;
}

void ASofraMasked::SetLit(bool bInLit)
{
	Glow->SetVisibility(bInLit);
	RimLight->SetVisibility(bInLit);
}

void ASofraMasked::ShowCloseFace(bool bShow)
{
	bCloseFace = bShow;
	CloseMask->SetVisibility(bShow);
	CloseEyeL->SetVisibility(bShow);
	CloseEyeR->SetVisibility(bShow);
	CloseLight->SetVisibility(bShow);
}

void ASofraMasked::PlaceCloseFace(const FVector& Location, const FRotator& Rotation, float EyeGlow, bool bFaceLit)
{
	CloseRoot->SetWorldLocationAndRotation(Location, Rotation);
	// Karanlik turda yalniz goz delikleri isir.
	CloseMask->SetVisibility(bCloseFace && bFaceLit);
	CloseLight->SetVisibility(bCloseFace && bFaceLit);
	if (CloseEyeMat)
	{
		CloseEyeMat->SetScalarParameterValue(TEXT("Emissive"), FMath::Lerp(0.6f, 9.f, FMath::Clamp(EyeGlow, 0.f, 1.f)));
	}
}

void ASofraMasked::SetHalted(bool bInHalted)
{
	bHalted = bInHalted;
}

FVector ASofraMasked::GetGazePoint() const
{
	return GetActorLocation() + FVector(0.f, 0.f, GazeHeight);
}

void ASofraMasked::HoldFor(float Seconds, const FVector& FacePoint)
{
	PauseLeft = Seconds;
	PauseElapsed = 0.f;
	bAtReach = false;
	bHoldFacing = true;
	HoldFacePoint = FacePoint;
}

void ASofraMasked::FaceCamera(float DeltaSeconds)
{
	if (bHoldFacing && !bHalted)
	{
		const FRotator Want(0.f, (HoldFacePoint - GetActorLocation()).Rotation().Yaw, 0.f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, 6.f));
		return;
	}
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FRotator Want(0.f, (Camera->GetCameraLocation() - GetActorLocation()).Rotation().Yaw, 0.f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, 6.f));
	}
}

void ASofraMasked::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickHand(DeltaSeconds);
	if (State != EState::Walking)
	{
		return;
	}
	if (bHalted)
	{
		FaceCamera(DeltaSeconds);
		return;
	}
	if (PauseLeft > 0.f)
	{
		PauseLeft -= DeltaSeconds;
		PauseElapsed += DeltaSeconds;
		FaceCamera(DeltaSeconds);
		return;
	}
	bAtReach = false;
	bHoldFacing = false;

	const FVector Location = GetActorLocation();
	const FVector Goal = WorldPath[Index];
	FVector Delta = Goal - Location;
	Delta.Z = 0.f;
	const float Distance = Delta.Size();
	const float Step = WalkSpeed * DeltaSeconds;

	if (Distance <= Step)
	{
		SetActorLocation(Goal);
		if (PauseAt.Contains(Index))
		{
			PauseLeft = PauseSeconds;
			PauseElapsed = 0.f;
			bAtReach = Index == ReachAt;
		}
		++Index;
		if (Index >= WorldPath.Num())
		{
			State = EState::Finished;
			SetActorHiddenInGame(true);
		}
		return;
	}

	const FVector Direction = Delta / Distance;
	SetActorLocation(Location + Direction * Step);
	const FRotator Want(0.f, Direction.Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, 5.f));
}
