#include "SofraMasked.h"
#include "SofraPerf.h"
#include "SofraBodyAnimInstance.h"
#include "SofraTypes.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const float MaskedSleeveCuffUnits = 41.f;
	const float MaskedUpperClipMin = 0.34f;
	const float MaskedForearmClipMax = 0.58f;
	const float BehindFadeSeconds = 0.60f;
	const float BehindGestureInSeconds = 0.25f;
	const float BehindGestureOutSeconds = 0.30f;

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

	SkeletalBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SkeletalBody"));
	SkeletalBody->SetupAttachment(Root);
	SkeletalBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkeletalBody->SetVisibility(false);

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
	// Yuz isigi: maskenin onunde, biraz asagida; maske yuz gibi okunsun, pelerini maviye boyamasin.
	Glow->SetRelativeLocation(FVector(55.f, 0.f, 160.f));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(2.0f);
	Glow->SetAttenuationRadius(125.f);
	Glow->SetLightColor(FLinearColor(0.84f, 0.87f, 0.92f));
	Glow->SetSpecularScale(0.35f);
	Glow->SetCastShadows(false);

	// Kenar isigi: arkadan ve yukaridan, hafif soguk kul tonu; siluet duvardan ayrilsin ama mavi parlamasin.
	RimLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RimLight"));
	RimLight->SetupAttachment(Root);
	RimLight->SetRelativeLocation(FVector(-48.f, 0.f, 215.f));
	RimLight->SetIntensityUnits(ELightUnits::Candelas);
	RimLight->SetIntensity(3.0f);
	RimLight->SetAttenuationRadius(165.f);
	RimLight->SetLightColor(FLinearColor(0.76f, 0.80f, 0.88f));
	RimLight->SetCastShadows(false);
	RimLight->SetSpecularScale(0.55f);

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
		(*Eye)->SetRelativeLocation(FVector(1.0f, bLeft ? -3.2f : 3.2f, 2.7f));
		(*Eye)->SetRelativeScale3D(FVector(0.006f, 0.014f, 0.009f));
	}
	CloseLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CloseLight"));
	CloseLight->SetupAttachment(CloseRoot);
	// Yuzun onunde ve altinda: los, hafif soguk kul isigi (yakin maske okunsun, maviye donmesin).
	CloseLight->SetRelativeLocation(FVector(13.f, 3.f, -8.f));
	CloseLight->SetIntensityUnits(ELightUnits::Candelas);
	CloseLight->SetIntensity(1.1f);
	CloseLight->SetAttenuationRadius(22.f); // yalniz yuz: yakindaki el/kol aydinlanip patlamasin
	CloseLight->SetLightColor(FLinearColor(0.82f, 0.85f, 0.92f));
	CloseLight->SetCastShadows(false);
	for (UPrimitiveComponent* Part : { (UPrimitiveComponent*)CloseMask, (UPrimitiveComponent*)CloseEyeL, (UPrimitiveComponent*)CloseEyeR })
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetVisibility(false);
	}
	// Yakin yuzun gercek baslikli pelerin govdesi (SM_Maskeli_Govde) ve goz deliklerini karartan ic kure.
	CloseBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CloseBody"));
	CloseBody->SetupAttachment(CloseRoot);
	CloseBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CloseBody->SetCastShadow(false);
	CloseBody->SetVisibility(false);
	CloseHoodBack = MakeChild(CloseRoot, TEXT("CloseHoodBack"), SphereMesh.Object, FVector(-6.0f, 0.f, 0.5f), FRotator::ZeroRotator, FVector(0.11f, 0.125f, 0.175f));
	CloseHoodBack->SetVisibility(false);

	// Ustten egilme: ekranin ust kenarindan kesintisiz inen genis omuz/pelerin, sarkan kas basligi ve kenardaki eller.
	CloseAboveRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CloseAboveRoot"));
	CloseAboveRoot->SetupAttachment(CloseRoot);
	CloseAboveBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CloseAboveBody"));
	CloseAboveBody->SetupAttachment(CloseAboveRoot);
	CloseAboveBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CloseAboveBody->SetCastShadow(false);
	CloseAboveBody->SetVisibility(false);
	CloseAboveParts.Add(MakeChild(CloseAboveRoot, TEXT("CloseAboveNeckFill"), SphereMesh.Object, FVector(-8.5f, 0.f, -12.5f), FRotator(10.f, 0.f, 0.f), FVector(0.12f, 0.22f, 0.18f)));
	CloseAboveParts.Add(MakeChild(CloseAboveRoot, TEXT("CloseAboveBrowDrop"), SphereMesh.Object, FVector(-3.6f, 0.f, 11.8f), FRotator(-18.f, 0.f, 0.f), FVector(0.115f, 0.165f, 0.085f)));
	auto MakeAboveLimb = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Limb = CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
		Limb->SetupAttachment(CloseAboveRoot);
		Limb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Limb->SetCastShadow(false);
		Limb->SetVisibility(false);
		return Limb;
	};
	CloseAboveHandL = MakeAboveLimb(TEXT("CloseAboveHandL"));
	CloseAboveHandR = MakeAboveLimb(TEXT("CloseAboveHandR"));
	CloseAboveSleeveL = MakeAboveLimb(TEXT("CloseAboveSleeveL"));
	CloseAboveSleeveR = MakeAboveLimb(TEXT("CloseAboveSleeveR"));
	CloseAboveRoot->SetVisibility(false, true);
	CloseLight->SetVisibility(false);

	// Ihlal omza el gorseli (Job A): soluk eldivenli el, koyu yen ve golgesiz kisa menzilli dolgu isigi.
	PunishHandR = MakePart(TEXT("PunishHandR"), nullptr);
	PunishSleeveR = MakePart(TEXT("PunishSleeveR"), nullptr);
	PunishLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PunishLight"));
	PunishLight->SetupAttachment(Root);
	PunishLight->SetUsingAbsoluteLocation(true);
	PunishLight->SetIntensityUnits(ELightUnits::Candelas);
	PunishLight->SetIntensity(2.4f);
	PunishLight->SetAttenuationRadius(58.f);
	PunishLight->SetSourceRadius(6.f);
	PunishLight->SetLightColor(FLinearColor(1.0f, 0.90f, 0.78f));
	PunishLight->SetSpecularScale(0.35f);
	PunishLight->SetCastShadows(false);
	PunishLight->SetVisibility(false);

	// Yasli arkasinda belirdiginde maske ve yuksek kollari aydinlatan kucuk golgesiz dolgu isigi.
	BehindLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BehindLight"));
	BehindLight->SetupAttachment(Root);
	BehindLight->SetRelativeLocation(FVector(54.f, 0.f, 186.f));
	BehindLight->SetIntensityUnits(ELightUnits::Candelas);
	BehindLight->SetIntensity(0.f);
	BehindLight->SetAttenuationRadius(185.f);
	BehindLight->SetSourceRadius(6.f);
	BehindLight->SetLightColor(FLinearColor(1.0f, 0.89f, 0.74f));
	BehindLight->SetSpecularScale(0.35f);
	BehindLight->SetCastShadows(false);
	BehindLight->SetVisibility(false);

	// Yaslinin ustunde acilan uzun sol ve sag jest kollari (yalniz SetBehindElder/PlayGesture sirasinda gorunur).
	auto MakeGesturePart = [this](const TCHAR* Name, UStaticMesh* MeshAsset)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
		Part->SetupAttachment(Root);
		Part->SetStaticMesh(MeshAsset);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetVisibility(false);
		return Part;
	};
	GestureHandL = MakeGesturePart(TEXT("GestureHandL"), SphereMesh.Object);
	GestureHandR = MakeGesturePart(TEXT("GestureHandR"), SphereMesh.Object);
	GestureArmL = MakeGesturePart(TEXT("GestureArmL"), CylinderMesh.Object);
	GestureArmR = MakeGesturePart(TEXT("GestureArmR"), CylinderMesh.Object);
	GestureForearmL = MakeGesturePart(TEXT("GestureForearmL"), CylinderMesh.Object);
	GestureForearmR = MakeGesturePart(TEXT("GestureForearmR"), CylinderMesh.Object);
	GestureElbowL = MakeGesturePart(TEXT("GestureElbowL"), SphereMesh.Object);
	GestureElbowR = MakeGesturePart(TEXT("GestureElbowR"), SphereMesh.Object);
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
		for (UStaticMeshComponent* Part : PaleHandParts) { SofraGraybox::Paint(Part, PaleBone, 0.03f, 0.64f); }
		// Gercek el: soluk eldiven tonu (karanlikta da okunsun, beyaz leke gibi patlamasin). Kol koyu kaftan (iki parca).
		bHandModel = SofraLimbs::SetupHand(Hand, true, FLinearColor(0.78f, 0.73f, 0.65f), 0.05f);
		const FLinearColor SleeveTint(0.20f, 0.21f, 0.24f);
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
		// Yakin yuz basligi ve ust pelerin: gercek Maskeli_Govde modeli, M_Sofra_Body ile kollar ve etek kirpilir.
		UMaterialInterface* SharedBodyMaster = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sofra/Materials/M_Sofra_Body.M_Sofra_Body"));
		UTexture* CloakBaseTex = nullptr;
		UTexture* CloakNormalTex = nullptr;
		float CloakMetallic = 0.f;
		if (UMaterialInstanceDynamic* OrigCloseBody = SofraModels::Fit(CloseBody, TEXT("Maskeli_Govde"), SofraModels::EFit::Height, 128.f, FRotator::ZeroRotator, FVector(-12.3f, 0.f, -112.5f)))
		{
			UMaterialInstanceDynamic* CloseBodyMat = OrigCloseBody;
			OrigCloseBody->GetTextureParameterValue(TEXT("BaseTex"), CloakBaseTex);
			OrigCloseBody->GetTextureParameterValue(TEXT("NormalTex"), CloakNormalTex);
			OrigCloseBody->GetScalarParameterValue(TEXT("Metallic"), CloakMetallic);
			if (SharedBodyMaster)
			{
				if (UMaterialInstanceDynamic* ClipMat = CloseBody->CreateDynamicMaterialInstance(0, SharedBodyMaster))
				{
					if (CloakBaseTex) { ClipMat->SetTextureParameterValue(TEXT("BaseTex"), CloakBaseTex); }
					if (CloakNormalTex) { ClipMat->SetTextureParameterValue(TEXT("NormalTex"), CloakNormalTex); }
					ClipMat->SetScalarParameterValue(TEXT("Roughness"), 0.97f);
					ClipMat->SetScalarParameterValue(TEXT("Metallic"), CloakMetallic);
					if (const UStaticMesh* CloseMesh = CloseBody->GetStaticMesh())
					{
						const FBox Box = CloseMesh->GetBoundingBox();
						const float ModelHeight = Box.GetSize().Z;
						ClipMat->SetScalarParameterValue(TEXT("ClipY"), ModelHeight * 0.145f);
						ClipMat->SetScalarParameterValue(TEXT("ClipZMin"), Box.Min.Z + ModelHeight * 0.44f);
						ClipMat->SetScalarParameterValue(TEXT("ClipZMax"), Box.Max.Z + 10.f);
					}
					CloseBodyMat = ClipMat;
				}
			}
			CloseBodyMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.014f, 0.010f, 0.013f));
			CloseBodyMat->SetScalarParameterValue(TEXT("Emissive"), 0.f);
		}
		CloseBody->SetVisibility(bCloseFaceHood && !bCloseFaceAbove);
		SofraGraybox::Paint(CloseHoodBack, FLinearColor(0.001f, 0.001f, 0.001f), 0.f, 1.0f);
		CloseHoodBack->SetVisibility(bCloseFaceHood);

		// Ustten egilme pelerini: genisletilmis Maskeli_Govde + kesintisiz omuz/baslik kutlesi + kenardaki eldivenli eller.
		if (UMaterialInstanceDynamic* OrigAboveBody = SofraModels::Fit(CloseAboveBody, TEXT("Maskeli_Govde"), SofraModels::EFit::Height, 146.f, FRotator::ZeroRotator, FVector(-11.2f, 0.f, -127.5f)))
		{
			const FVector AboveScale = CloseAboveBody->GetRelativeScale3D();
			CloseAboveBody->SetRelativeScale3D(FVector(AboveScale.X, AboveScale.Y * 1.42f, AboveScale.Z));
			UMaterialInstanceDynamic* AboveBodyMat = OrigAboveBody;
			if (SharedBodyMaster)
			{
				if (UMaterialInstanceDynamic* ClipMat = CloseAboveBody->CreateDynamicMaterialInstance(0, SharedBodyMaster))
				{
					if (CloakBaseTex) { ClipMat->SetTextureParameterValue(TEXT("BaseTex"), CloakBaseTex); }
					if (CloakNormalTex) { ClipMat->SetTextureParameterValue(TEXT("NormalTex"), CloakNormalTex); }
					ClipMat->SetScalarParameterValue(TEXT("Roughness"), 1.0f);
					ClipMat->SetScalarParameterValue(TEXT("Metallic"), 0.f);
					if (const UStaticMesh* AboveMesh = CloseAboveBody->GetStaticMesh())
					{
						const FBox Box = AboveMesh->GetBoundingBox();
						const float ModelHeight = Box.GetSize().Z;
						ClipMat->SetScalarParameterValue(TEXT("ClipY"), ModelHeight * 0.30f);
						ClipMat->SetScalarParameterValue(TEXT("ClipZMin"), Box.Min.Z + ModelHeight * 0.22f);
						ClipMat->SetScalarParameterValue(TEXT("ClipZMax"), Box.Max.Z + 10.f);
					}
					AboveBodyMat = ClipMat;
				}
			}
			AboveBodyMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.006f, 0.005f, 0.007f));
			AboveBodyMat->SetScalarParameterValue(TEXT("Emissive"), 0.f);
		}
		for (UStaticMeshComponent* Part : CloseAboveParts)
		{
			if (!Part) { continue; }
			// Derin mat komur siyah: kure kenarinda soluk cizgi olusmadan maskenin ustunde tek yumusak koyu kutle.
			SofraGraybox::Paint(Part, FLinearColor(0.0012f, 0.0010f, 0.0014f), 0.f, 1.0f);
		}
		// Ustten egilirken ekranin iki yan kenarindan oyuncunun omuzlarina inen siyah eldivenli eller ve kollar.
		const FLinearColor AboveGloveTint(0.06f, 0.06f, 0.08f);
		const FLinearColor AboveSleeveTint(0.08f, 0.08f, 0.10f);
		for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
		{
			const bool bRight = (SideIdx == 1);
			const float Side = bRight ? 1.f : -1.f;
			UStaticMeshComponent* HandComp = bRight ? CloseAboveHandR : CloseAboveHandL;
			UStaticMeshComponent* SleeveComp = bRight ? CloseAboveSleeveR : CloseAboveSleeveL;
			if (HandComp && SofraLimbs::SetupHand(HandComp, bRight, AboveGloveTint, 0.f))
			{
				const FVector Palm(9.f, Side * 30.f, 0.f);
				const FVector Forward = FVector(0.22f, -Side * 0.34f, 0.91f).GetSafeNormal();
				const FVector Up = FVector(0.86f, Side * 0.44f, -0.24f).GetSafeNormal();
				const FTransform HandXf = SofraLimbs::HandTransform(bRight, Palm, Forward, Up, 18.f);
				HandComp->SetRelativeTransform(HandXf);
				if (SleeveComp && SofraLimbs::SetupSleeve(SleeveComp, false, AboveSleeveTint))
				{
					const FVector ShoulderPt(-1.f, Side * 34.f, -36.f);
					const FVector WristPt = SofraLimbs::Wrist(bRight, HandXf);
					SleeveComp->SetRelativeTransform(SofraLimbs::SleeveTransform(ShoulderPt, WristPt, 13.f));
				}
			}
		}
		if (CloseAboveHandL && CloseAboveHandR && CloseAboveSleeveL && CloseAboveSleeveR)
		{
			SavedAboveHandL = CloseAboveHandL->GetRelativeTransform();
			SavedAboveHandR = CloseAboveHandR->GetRelativeTransform();
			SavedAboveSleeveL = CloseAboveSleeveL->GetRelativeTransform();
			SavedAboveSleeveR = CloseAboveSleeveR->GetRelativeTransform();
			bSavedAboveLimbs = true;
		}
		if (CloseAboveRoot) { CloseAboveRoot->SetVisibility(bCloseFaceAbove, true); }
		// Ihlalde omza inen soluk eldivenli el ve koyu siyah pelerin yeni.
		if (PunishHandR)
		{
			SofraLimbs::SetupHand(PunishHandR, true, FLinearColor(0.88f, 0.84f, 0.78f), 0.05f);
			if (UMaterialInstanceDynamic* PMat = Cast<UMaterialInstanceDynamic>(PunishHandR->GetMaterial(0)))
			{
				PMat->SetScalarParameterValue(TEXT("Roughness"), 0.65f);
			}
			PunishHandR->SetVisibility(false);
		}
		if (PunishSleeveR)
		{
			SofraLimbs::SetupSleeve(PunishSleeveR, false, FLinearColor(0.015f, 0.012f, 0.016f));
			if (UMaterialInstanceDynamic* SMat = Cast<UMaterialInstanceDynamic>(PunishSleeveR->GetMaterial(0)))
			{
				SMat->SetScalarParameterValue(TEXT("Roughness"), 0.96f);
			}
			PunishSleeveR->SetVisibility(false);
		}
		// Yaslinin ustundeki jest kollari: soluk kemik eller ve koyu kaftan yenleri.
		const FLinearColor GestureHandTint(0.92f, 0.87f, 0.79f);
		const FLinearColor GestureSleeveTint(0.14f, 0.14f, 0.17f);
		if (GestureHandL) { SofraLimbs::SetupHand(GestureHandL, false, GestureHandTint, 0.08f); GestureHandL->SetVisibility(false); }
		if (GestureHandR) { SofraLimbs::SetupHand(GestureHandR, true, GestureHandTint, 0.08f); GestureHandR->SetVisibility(false); }
		float DummyMin = 0.f, DummySpan = 100.f;
		if (GestureArmL) { SetupMaskedClippedSleeve(GestureArmL, GestureSleeveTint, MaskedUpperClipMin, 1.f, DummyMin, DummySpan); GestureArmL->SetVisibility(false); }
		if (GestureArmR) { SetupMaskedClippedSleeve(GestureArmR, GestureSleeveTint, MaskedUpperClipMin, 1.f, DummyMin, DummySpan); GestureArmR->SetVisibility(false); }
		if (GestureForearmL) { SetupMaskedClippedSleeve(GestureForearmL, GestureSleeveTint, 0.f, MaskedForearmClipMax, DummyMin, DummySpan); GestureForearmL->SetVisibility(false); }
		if (GestureForearmR) { SetupMaskedClippedSleeve(GestureForearmR, GestureSleeveTint, 0.f, MaskedForearmClipMax, DummyMin, DummySpan); GestureForearmR->SetVisibility(false); }
		if (GestureElbowL) { SofraGraybox::Paint(GestureElbowL, Cloak, 0.f, 0.96f); GestureElbowL->SetVisibility(false); }
		if (GestureElbowR) { SofraGraybox::Paint(GestureElbowR, Cloak, 0.f, 0.96f); GestureElbowR->SetVisibility(false); }
		// Goz delikleri: soguk, yakinlastikca parlayan isilti.
		CloseEyeMat = SofraGraybox::Paint(CloseEyeL, FLinearColor(0.55f, 0.75f, 1.f), 0.f, 0.5f);
		if (CloseEyeMat) { CloseEyeR->SetMaterial(0, CloseEyeMat); }

		SetupSkeletalBody();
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
	CancelBehindElderImmediate();
	SetPunishShoulderHand(false, FVector::ZeroVector, FRotator::ZeroRotator, 0.f, 0.f);
	EndTakenOverlay();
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
	CancelBehindElderImmediate();
	SetPunishShoulderHand(false, FVector::ZeroVector, FRotator::ZeroRotator, 0.f, 0.f);
	EndTakenOverlay();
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
	bIntroControl = false;
	bIntroMoving = false;
	bEyeBodyPose = false;
	bSuppressReachHand = false;
	ReachAlpha = 0.f;
	SetBodyLean(0.f, 0.f);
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
		if (bIntroControl)
		{
			// Acilis sahnesi: el misafirin kendi eksenindeki sag omzuna kilitlenir (yigilinca da omzu izler).
			HandTarget = Grab->GetActorTransform().TransformPosition(FVector(6.f, 15.f, 102.f));
		}
		else
		{
			HandTarget = Grab->GetActorLocation() + FVector(0.f, 0.f, 112.f) - Grab->GetActorForwardVector() * 8.f
				+ (GetActorLocation() - Grab->GetActorLocation()).GetSafeNormal2D() * 6.f;
		}
	}
	const bool bWant = !bPunishHandActive && !bTakenOverlayActive && State == EState::Walking && ((!bSuppressReachHand && bAtReach && PauseLeft > 1.3f && PauseElapsed > 1.f) || Grab);
	const float GrabRate = (bIntroControl && Grab) ? 2.6f : (Grab ? 1.8f : (bWant ? 0.8f : 1.1f));
	ReachAlpha = FMath::FInterpConstantTo(ReachAlpha, bWant ? 1.f : 0.f, DeltaSeconds, GrabRate);
	const bool bShow = ReachAlpha > 0.01f && State == EState::Walking;
	Hand->SetVisibility(bShow, true);
	Arm->SetVisibility(bShow);
	Forearm->SetVisibility(bShow && bSleeveModel);
	Elbow->SetVisibility(bShow && bSleeveModel);
	if (!bShow)
	{
		return;
	}
	FVector Shoulder = GetActorLocation() + FVector(0.f, 0.f, 152.f);
	if (bIntroControl)
	{
		Shoulder = GetActorLocation() + FVector(0.f, 0.f, 144.f) + GetActorRightVector() * 14.f
			+ GetActorForwardVector() * (BodyLeanForward > 10.f ? 10.f : 0.f);
	}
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
		const FVector Forward = (Flat.GetSafeNormal() + FVector(0.f, 0.f, bIntroControl ? -0.52f : -0.45f)).GetSafeNormal();
		const float HandRoll = bIntroControl ? 18.f : 8.f;
		const float HandScale = bIntroControl ? 24.f : 22.f;
		const FTransform HandXf = SofraLimbs::HandTransform(true, At + Shake, Forward, SofraLimbs::HandUp(true, Forward, HandRoll), HandScale);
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

void ASofraMasked::ShowCloseFace(bool bShow, bool bWithHood, bool bAboveHood)
{
	bCloseFace = bShow;
	bCloseFaceHood = bShow && bWithHood;
	bCloseFaceAbove = bCloseFaceHood && bAboveHood;
	CloseMask->SetVisibility(bShow);
	if (CloseBody) { CloseBody->SetVisibility(bCloseFaceHood && !bCloseFaceAbove); }
	if (CloseHoodBack) { CloseHoodBack->SetVisibility(bCloseFaceHood); }
	if (CloseAboveRoot) { CloseAboveRoot->SetVisibility(bCloseFaceAbove, true); }
	if (Mask)
	{
		Mask->SetVisibility(!bCloseFaceHood);
	}
	CloseEyeL->SetVisibility(bShow);
	CloseEyeR->SetVisibility(bShow);
	if (CloseLight)
	{
		CloseLight->SetSpecularScale(bCloseFaceHood ? 0.35f : 1.f);
		CloseLight->SetVisibility(bShow);
	}
}

void ASofraMasked::PlaceCloseFace(const FVector& Location, const FRotator& Rotation, float EyeGlow, bool bFaceLit)
{
	CloseRoot->SetWorldLocationAndRotation(Location, Rotation);
	// Karanlik turda yalniz goz delikleri isir.
	CloseMask->SetVisibility(bCloseFace && bFaceLit);
	if (CloseBody) { CloseBody->SetVisibility(bCloseFaceHood && !bCloseFaceAbove && bFaceLit); }
	if (CloseHoodBack) { CloseHoodBack->SetVisibility(bCloseFaceHood && bFaceLit); }
	if (CloseAboveRoot) { CloseAboveRoot->SetVisibility(bCloseFaceAbove && bFaceLit, true); }
	CloseLight->SetVisibility(bCloseFace && bFaceLit);
	if (CloseEyeMat)
	{
		CloseEyeMat->SetScalarParameterValue(TEXT("Emissive"), FMath::Lerp(0.6f, 9.f, FMath::Clamp(EyeGlow, 0.f, 1.f)));
	}
}

void ASofraMasked::SetEyeBodyPose(bool bActive, const FVector& FeetLocation, float Yaw, float LeanFwd, float LeanSide, bool bSuppressHand)
{
	bEyeBodyPose = bActive;
	bSuppressReachHand = bActive && bSuppressHand;
	if (bActive)
	{
		EyeBodyFeet = FeetLocation;
		EyeBodyYaw = Yaw;
		EyeBodyLeanFwd = LeanFwd;
		EyeBodyLeanSide = LeanSide;
		SetActorLocation(EyeBodyFeet);
		SetActorRotation(FRotator(0.f, EyeBodyYaw, 0.f));
		SetBodyLean(EyeBodyLeanFwd, EyeBodyLeanSide);
		StageLeanSent = EyeBodyLeanFwd;
	}
	else
	{
		if (WorldPath.IsValidIndex(ReachAt))
		{
			SetActorLocation(WorldPath[ReachAt]);
		}
		else
		{
			FVector Loc = GetActorLocation();
			Loc.Z = 0.f;
			SetActorLocation(Loc);
		}
		StageLeanSent = -1.f;
		SetBodyLean(bAtReach ? ReachLeanDeg : 0.f, 0.f);
	}
}

void ASofraMasked::StageAtReachForEyeTest()
{
	CancelBehindElderImmediate();
	SetPunishShoulderHand(false, FVector::ZeroVector, FRotator::ZeroRotator, 0.f, 0.f);
	EndTakenOverlay();
	EnsurePath();
	if (!WorldPath.IsValidIndex(ReachAt))
	{
		return;
	}
	State = EState::Walking;
	Index = FMath::Min(ReachAt + 1, WorldPath.Num() - 1);
	bAtReach = true;
	bHalted = false;
	bHoldFacing = false;
	bStaged = false;
	bStageMoving = false;
	bEyeBodyPose = false;
	bSuppressReachHand = false;
	PauseLeft = 30.f;
	PauseElapsed = 2.f;
	SetActorLocation(WorldPath[ReachAt]);
	SetActorRotation(FRotator::ZeroRotator);
	SetActorHiddenInGame(false);
	SetLit(true);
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
	TickBehindElder(DeltaSeconds);
	TickHand(DeltaSeconds);
	TickBodyAnimation(DeltaSeconds);
	if (bIntroControl || bBehindElderActive)
	{
		return;
	}
	if (State != EState::Walking)
	{
		return;
	}
	if (bStaged || StageLeanNow > 0.05f)
	{
		// Gosteri suruyor (ya da dogruluyor): yol bekler.
		TickStage(DeltaSeconds);
		return;
	}
	if (bHasSkeletalBody && !bEyeBodyPose)
	{
		// Oyuncunun yanina varip elini omzuna koyarken omzunun ustunden egilir (yuz govdeyle kadraja girer).
		const float WantReachLean = (bAtReach && PauseLeft > 0.f) ? ReachLeanDeg : 0.f;
		if (!FMath::IsNearlyEqual(WantReachLean, StageLeanSent))
		{
			StageLeanSent = WantReachLean;
			SetBodyLean(WantReachLean, 0.f);
		}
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
		if (bEyeBodyPose)
		{
			SetActorRotation(FRotator(0.f, EyeBodyYaw, 0.f));
		}
		else
		{
			FaceCamera(DeltaSeconds);
		}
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

void ASofraMasked::StageAt(const FVector& Feet, float Yaw, float Lean, float Side)
{
	bStaged = true;
	StageFeet = Feet;
	StageYaw = Yaw;
	StageLean = Lean;
	StageSide = Side;
	StageLeanSent = -1.f;
}

FVector ASofraMasked::GetMaskLocation() const
{
	return Mask ? Mask->GetComponentLocation() : GetActorLocation() + FVector(0.f, 0.f, 180.f);
}

float ASofraMasked::GetMaskHeight() const
{
	// Dik dururken maske merkezi ayaklarin (kok) ne kadar ustunde. Iskelette maske bas kemigine bagli
	// oldugundan goreli Z kullanilamaz: dikken dunya yuksekligi olculur ve saklanir.
	if (Mask && StageLeanNow < 0.5f)
	{
		UprightMaskHeight = FMath::Max(static_cast<float>(Mask->GetComponentLocation().Z - GetActorLocation().Z), 120.f);
	}
	return UprightMaskHeight;
}

void ASofraMasked::TickStage(float DeltaSeconds)
{
	const FVector Location = GetActorLocation();
	FVector To = bStaged ? StageFeet - Location : FVector::ZeroVector;
	To.Z = 0.f;
	const float Distance = To.Size();
	const float Step = FMath::Max(WalkSpeed, 170.f) * DeltaSeconds;
	bStageMoving = bStaged && Distance > 2.f;
	if (bStageMoving)
	{
		SetActorLocation(Distance <= Step ? FVector(StageFeet.X, StageFeet.Y, Location.Z) : Location + To / Distance * Step);
	}
	// Yaklasirken dik yurur; yanina varinca (ya da yan degistirirken) egik kalir.
	const float WantLean = (bStaged && Distance < 90.f) ? StageLean : 0.f;
	StageLeanNow = FMath::FInterpTo(StageLeanNow, WantLean, DeltaSeconds, 4.5f);
	if (!bStaged && StageLeanNow <= 0.05f) { StageLeanNow = 0.f; }
	const float WantYaw = (bStageMoving && Distance > 90.f) ? To.Rotation().Yaw : StageYaw;
	const float Yaw = FMath::RInterpTo(FRotator(0.f, GetActorRotation().Yaw, 0.f), FRotator(0.f, WantYaw, 0.f), DeltaSeconds, 6.f).Yaw;
	if (bHasSkeletalBody)
	{
		// Omurgadan egilir (aktor dik kalir); hedef degisince bir kez gonderilir (~0.3 sn yumusak).
		if (!FMath::IsNearlyEqual(WantLean, StageLeanSent))
		{
			StageLeanSent = WantLean;
			SetBodyLean(WantLean, WantLean > 0.f ? StageSide : 0.f);
		}
		SetActorRotation(FRotator(0.f, Yaw, 0.f));
	}
	else
	{
		// Pozitif pitch burnu kaldirir: one egilmek eksi.
		SetActorRotation(FRotator(-StageLeanNow, Yaw, 0.f));
	}
}

namespace
{
	static struct FLogCategorySofraMaskedAnim : public FLogCategory<ELogVerbosity::Log, ELogVerbosity::All>
	{
		FLogCategorySofraMaskedAnim() : FLogCategory(TEXT("LogSofra")) {}
	} LogSofraMaskedAnim;

	FName ResolveMaskedBone(const USkeletalMeshComponent* Comp, const TCHAR* Prefixed, const TCHAR* Short)
	{
		if (!Comp) { return NAME_None; }
		if (Comp->GetBoneIndex(FName(Prefixed)) != INDEX_NONE) { return FName(Prefixed); }
		if (Comp->GetBoneIndex(FName(Short)) != INDEX_NONE) { return FName(Short); }
		return NAME_None;
	}
}

void ASofraMasked::SetupSkeletalBody()
{
	if (!SkeletalBody)
	{
		return;
	}

	const TCHAR* MeshPkg = TEXT("/Game/Sofra/Characters/Anim/SK_Maskeli_Govde");
	const TCHAR* WalkPkg = TEXT("/Game/Sofra/Characters/Anim/A_Masked_Walk");
	const TCHAR* StandPkg = TEXT("/Game/Sofra/Characters/Anim/A_Masked_Stand");

	USkeletalMesh* SkelMesh = FPackageName::DoesPackageExist(MeshPkg)
		? LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Sofra/Characters/Anim/SK_Maskeli_Govde.SK_Maskeli_Govde"))
		: nullptr;
	AnimWalk = FPackageName::DoesPackageExist(WalkPkg)
		? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Sofra/Characters/Anim/A_Masked_Walk.A_Masked_Walk"))
		: nullptr;
	AnimStand = FPackageName::DoesPackageExist(StandPkg)
		? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Sofra/Characters/Anim/A_Masked_Stand.A_Masked_Stand"))
		: nullptr;

	if (!SkelMesh || !AnimWalk || !AnimStand || SofraPerf::NoSkel())
	{
		bHasSkeletalBody = false;
		SkeletalBody->SetVisibility(false);
		if (!bLoggedSkeletalBody)
		{
			bLoggedSkeletalBody = true;
			UE_LOG(LogSofraMaskedAnim, Log, TEXT("Maskeli iskelet: yok, statik govde"));
		}
		return;
	}

	bHasSkeletalBody = true;
	Body->SetVisibility(false);
	Head->SetVisibility(false);

	SkeletalBody->SetSkeletalMeshAsset(SkelMesh);
	SkeletalBody->SetVisibility(true);
	SkeletalBody->SetCastShadow(true);
	SkeletalBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// Boyu 206 cm'ye (baslik tepesi) olcekle: tum misafirlerden belirgin uzun, 230 cm kapidan gecer ve m5'te kadraja sigar.
	// Mixamo +Y ileri -> -90 yaw ile +X ileri.
	const FBoxSphereBounds Bounds = SkelMesh->GetImportedBounds();
	const float RawHeight = FMath::Max(static_cast<float>(Bounds.BoxExtent.Z * 2.f), 1.f);
	const float Scale = 206.f / RawHeight;
	const float MinZ = static_cast<float>(Bounds.Origin.Z - Bounds.BoxExtent.Z);
	SkeletalBody->SetRelativeLocation(FVector(0.f, 0.f, -MinZ * Scale));
	SkeletalBody->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	SkeletalBody->SetRelativeScale3D(FVector(Scale));

	// A_Masked_Walk yer temasindaki ayak kemigi ilerlemesi: 1.0 olcekte 113.74 cm / 44 kare (1.4667 sn).
	constexpr float UnscaledWalkStrideCm = 113.74f;
	WalkStrideCm = UnscaledWalkStrideCm * Scale;
	WalkCycleSeconds = (AnimWalk && AnimWalk->GetPlayLength() > KINDA_SMALL_NUMBER) ? AnimWalk->GetPlayLength() : 1.4667f;
	LastWalkPhase = -1.f;
	bFootPlantPending = false;

	// Neredeyse siyah komur tonu, yalnizca cok hafif soguk iz (uzaktan mavi hayalet gibi gorunmesin; maske tek soluk parca kalir).
	if (UMaterialInstanceDynamic* SkelMat = SkeletalBody->CreateDynamicMaterialInstance(0))
	{
		SkelMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.0040f, 0.0042f, 0.0050f));
		SkelMat->SetScalarParameterValue(TEXT("Roughness"), 0.97f);
		SkelMat->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		SkelMat->SetScalarParameterValue(TEXT("Emissive"), 0.f);
	}

	SkeletalBody->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	SkeletalBody->SetAnimInstanceClass(USofraBodyAnimInstance::StaticClass());
	SkeletalBody->InitAnim(true);
	if (USofraBodyAnimInstance* AnimInst = Cast<USofraBodyAnimInstance>(SkeletalBody->GetAnimInstance()))
	{
		AnimInst->Configure(AnimStand, AnimWalk, 5.f, 0.f);
		// Durusta masaya hafif one egik (~10 derece), yuruyuste dik/uzun siluet (fazla kamburlugu al).
		AnimInst->SetBaseSpinePitch(10.f, -28.f);
		AnimInst->SetSpineLean(BodyLeanForward, BodyLeanSide, 10.f);
		AnimInst->SetBlendState(0.f, 1.f, 1.f);
	}

	BoneHead = ResolveMaskedBone(SkeletalBody, TEXT("mixamorig:Head"), TEXT("Head"));
	BoneNeck = ResolveMaskedBone(SkeletalBody, TEXT("mixamorig:Neck"), TEXT("Neck"));
	BoneSpine2 = ResolveMaskedBone(SkeletalBody, TEXT("mixamorig:Spine2"), TEXT("Spine2"));
	BoneHips = ResolveMaskedBone(SkeletalBody, TEXT("mixamorig:Hips"), TEXT("Hips"));
	BoneShoulderL = ResolveMaskedBone(SkeletalBody, TEXT("mixamorig:LeftShoulder"), TEXT("LeftShoulder"));
	BoneShoulderR = ResolveMaskedBone(SkeletalBody, TEXT("mixamorig:RightShoulder"), TEXT("RightShoulder"));

	// Referans T-pozdaki Head kemigi yonunu hesapla: maske baslik icinde her egilmede tam kilitli kalir.
	RefHeadActorQuat = FQuat::Identity;
	if (BoneHead != NAME_None)
	{
		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		const int32 HeadIdx = RefSkel.FindBoneIndex(BoneHead);
		if (HeadIdx != INDEX_NONE)
		{
			FQuat RefCSQ = FQuat::Identity;
			int32 Cur = HeadIdx;
			while (Cur != INDEX_NONE)
			{
				RefCSQ = RefSkel.GetRefBonePose()[Cur].GetRotation() * RefCSQ;
				Cur = RefSkel.GetParentIndex(Cur);
			}
			RefHeadActorQuat = SkeletalBody->GetRelativeTransform().GetRotation() * RefCSQ;
		}
	}

	if (Mask)
	{
		// Fit() maskeyi (15,0,182) merkezine oturtmak icin mesh orijin farkini RelativeLocation'a ekler: bunu koru!
		constexpr float MaskShrink = 0.80f;
		const FVector FitCenterFix = (Mask->GetRelativeLocation() - FVector(15.f, 0.f, 182.f)) * MaskShrink;
		MaskBaseRot = Mask->GetRelativeRotation().Quaternion();
		Mask->SetRelativeScale3D(Mask->GetRelativeScale3D() * MaskShrink);
		// Derin baslik oyugu merkezi: Head kemiginin ~14.4 cm onunde (yandan da maske profili secilsin), ~8.8 cm yukarisinda.
		MaskBaseOffset = FVector(14.4f, 0.f, 8.8f) + FitCenterFix;
		if (UMaterialInstanceDynamic* MaskMat = Cast<UMaterialInstanceDynamic>(Mask->GetMaterial(0)))
		{
			MaskMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.76f, 0.75f, 0.72f));
			MaskMat->SetScalarParameterValue(TEXT("Roughness"), 0.82f);
			MaskMat->SetScalarParameterValue(TEXT("Metallic"), 0.02f);
			MaskMat->SetScalarParameterValue(TEXT("Emissive"), 0.045f);
		}
	}

	// Iskelet uzerinde gercek pelerin ve derin baslik var: eski ilkel pelerin parcalarini gizle.
	for (UStaticMeshComponent* Part : CloakParts)
	{
		if (Part && Part->GetAttachParent() == Root)
		{
			Part->SetVisibility(false);
		}
	}
	for (UStaticMeshComponent* Part : CloakTrimParts)
	{
		if (Part && Part->GetAttachParent() == Root)
		{
			Part->SetVisibility(false);
		}
	}

	if (!bLoggedSkeletalBody)
	{
		bLoggedSkeletalBody = true;
		UE_LOG(LogSofraMaskedAnim, Log, TEXT("Maskeli iskelet: yuklendi (kemik=%d, head=%s, scale=%.3f)"),
			SkeletalBody->GetNumBones(), *BoneHead.ToString(), Scale);
	}
}

void ASofraMasked::SetBodyLean(float ForwardDeg, float SideDeg)
{
	BodyLeanForward = FMath::Clamp(ForwardDeg, -30.f, 60.f);
	BodyLeanSide = FMath::Clamp(SideDeg, -40.f, 40.f);
	if (bHasSkeletalBody && SkeletalBody)
	{
		if (USofraBodyAnimInstance* AnimInst = Cast<USofraBodyAnimInstance>(SkeletalBody->GetAnimInstance()))
		{
			// ~0.3 sn yumusak gecis (exp interp hizi 10 -> 0.3 sn'de %95).
			AnimInst->SetSpineLean(BodyLeanForward, BodyLeanSide, 10.f);
		}
	}
}

bool ASofraMasked::ConsumeFootPlant()
{
	if (!bFootPlantPending)
	{
		return false;
	}
	bFootPlantPending = false;
	return true;
}

void ASofraMasked::SetIntroPose(const FVector& Feet, float Yaw, bool bMoving, float LeanFwd, float LeanSide)
{
	CancelBehindElderImmediate();
	SetPunishShoulderHand(false, FVector::ZeroVector, FRotator::ZeroRotator, 0.f, 0.f);
	EndTakenOverlay();
	EnsurePath();
	if (!bIntroControl && Hand)
	{
		// Acilis sahnesinde omuz tutusu koyu kaftanda okunsun diye yalniz bu sahnede soluk eldiven tonu verilir.
		if (UMaterialInstanceDynamic* HandMat = Cast<UMaterialInstanceDynamic>(Hand->GetMaterial(0)))
		{
			HandMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.92f, 0.86f, 0.76f));
			HandMat->SetScalarParameterValue(TEXT("Emissive"), 0.10f);
		}
	}
	bIntroControl = true;
	bIntroMoving = bMoving;
	State = EState::Walking;
	bAtReach = false;
	bStaged = false;
	bStageMoving = false;
	bHalted = false;
	bHoldFacing = false;
	PauseLeft = 0.f;
	SetActorHiddenInGame(false);
	SetLit(true);
	SetActorLocationAndRotation(Feet, FRotator(0.f, Yaw, 0.f));
	SetBodyLean(LeanFwd, LeanSide);
}

void ASofraMasked::EndIntroPose()
{
	if (!bIntroControl)
	{
		return;
	}
	if (Hand)
	{
		if (UMaterialInstanceDynamic* HandMat = Cast<UMaterialInstanceDynamic>(Hand->GetMaterial(0)))
		{
			HandMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.78f, 0.73f, 0.65f));
			HandMat->SetScalarParameterValue(TEXT("Emissive"), 0.05f);
		}
	}
	bIntroControl = false;
	bIntroMoving = false;
	SetBodyLean(0.f, 0.f);
	GrabShoulder(nullptr);
	ResetWalk();
}

void ASofraMasked::UpdateOverlayActorVisibility()
{
	const bool bWantOverlay = bPunishHandActive || bTakenOverlayActive;
	const bool bHideMain = bTakenOverlayActive || (bPunishHandActive && State != EState::Walking);
	auto SetMainHidden = [this](bool bHideBody)
	{
		for (USceneComponent* Comp : {
			static_cast<USceneComponent*>(SkeletalBody.Get()),
			static_cast<USceneComponent*>(Body.Get()),
			static_cast<USceneComponent*>(Head.Get()),
			static_cast<USceneComponent*>(Mask.Get()),
			static_cast<USceneComponent*>(EyeLeft.Get()),
			static_cast<USceneComponent*>(EyeRight.Get()),
			static_cast<USceneComponent*>(Glow.Get()),
			static_cast<USceneComponent*>(RimLight.Get()) })
		{
			if (Comp) { Comp->SetHiddenInGame(bHideBody); }
		}
	};

	if (bWantOverlay)
	{
		if (bHideMain && !bOverlayHidBody)
		{
			bOverlayHidBody = true;
			SetMainHidden(true);
		}
		SetActorHiddenInGame(false);
	}
	else
	{
		if (bOverlayHidBody)
		{
			bOverlayHidBody = false;
			SetMainHidden(false);
		}
		if (State != EState::Walking && !bIntroControl && !bBehindElderActive)
		{
			SetActorHiddenInGame(true);
		}
	}
}

void ASofraMasked::SetPunishShoulderHand(bool bShow, const FVector& CameraLoc, const FRotator& CameraRot, float ReachFrac, float PressFrac)
{
	bPunishHandActive = bShow && ReachFrac > 0.01f;
	UpdateOverlayActorVisibility();
	if (!PunishHandR || !PunishSleeveR || !PunishLight)
	{
		return;
	}
	if (!bPunishHandActive)
	{
		PunishHandR->SetVisibility(false);
		PunishSleeveR->SetVisibility(false);
		PunishLight->SetVisibility(false);
		return;
	}

	const FRotationMatrix CamMat(CameraRot);
	const FVector CamFwd = CamMat.GetUnitAxis(EAxis::X);
	const FVector CamRight = CamMat.GetUnitAxis(EAxis::Y);
	const FVector CamUp = CamMat.GetUnitAxis(EAxis::Z);

	const float A = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(ReachFrac, 0.f, 1.f));
	const float P = FMath::Clamp(PressFrac, 0.f, 1.f);

	// Sag alt kosede arkadan oyuncunun omzuna inen soluk eldivenli el (basti aninda hafif asagi coker).
	const FVector StartPalm = CameraLoc + CamFwd * 12.f + CamRight * 34.f + CamUp * (-16.f);
	const FVector LandPalm = CameraLoc + CamFwd * (35.5f + 1.2f * P) + CamRight * (18.5f - 1.2f * P) + CamUp * (-12.8f - 2.0f * P);
	const FVector PalmPos = FMath::Lerp(StartPalm, LandPalm, A);

	const FVector HandFwd = (CamFwd * 0.68f - CamRight * 0.50f - CamUp * (0.52f + 0.10f * P)).GetSafeNormal();
	FVector HandUp = (CamUp * 0.80f - CamFwd * 0.45f - CamRight * 0.36f);
	HandUp = (HandUp - HandFwd * FVector::DotProduct(HandUp, HandFwd)).GetSafeNormal();

	const FTransform HandXf = SofraLimbs::HandTransform(true, PalmPos, HandFwd, HandUp, 17.5f);
	PunishHandR->SetWorldTransform(HandXf);
	PunishHandR->SetVisibility(true);

	const FVector WristPt = SofraLimbs::Wrist(true, HandXf) + HandFwd * 1.4f;
	const FVector ShoulderBack = CameraLoc - CamFwd * 10.f + CamRight * 44.f + CamUp * (-15.f);
	PunishSleeveR->SetWorldTransform(SofraLimbs::SleeveTransform(ShoulderBack, WristPt, 10.5f));
	PunishSleeveR->SetVisibility(true);

	// Yalniz el parmaklarini aydinlatan yumusak golgesiz isik (koyu yeni patlatmaz).
	PunishLight->SetAttenuationRadius(34.f);
	PunishLight->SetWorldLocation(PalmPos + CamUp * 9.f + CamFwd * 4.f - CamRight * 4.f);
	PunishLight->SetIntensity(0.95f * A);
	PunishLight->SetVisibility(true);
}

void ASofraMasked::SetTakenOverlay(bool bShow, const FVector& CameraLoc, const FRotator& CameraRot, float HandsAlpha, float MaskAlpha)
{
	if (!bShow)
	{
		EndTakenOverlay();
		return;
	}
	if (!CloseRoot || !CloseAboveRoot || !CloseAboveHandL || !CloseAboveHandR || !CloseAboveSleeveL || !CloseAboveSleeveR)
	{
		return;
	}

	if (!bTakenOverlayActive)
	{
		bTakenOverlayActive = true;
		SetPunishShoulderHand(false, FVector::ZeroVector, FRotator::ZeroRotator, 0.f, 0.f);
		UpdateOverlayActorVisibility();

		// CloseAboveHandL/R ve kollari dunya uzayinda omuzlara kilitle (maske ustten bagimsiz egilsin).
		for (UStaticMeshComponent* Limb : { CloseAboveHandL.Get(), CloseAboveHandR.Get(), CloseAboveSleeveL.Get(), CloseAboveSleeveR.Get() })
		{
			Limb->SetUsingAbsoluteLocation(true);
			Limb->SetUsingAbsoluteRotation(true);
			Limb->SetUsingAbsoluteScale(true);
		}
		// Iki soluk eldiven ve derin siyah pelerin yeni.
		for (UStaticMeshComponent* HandComp : { CloseAboveHandL.Get(), CloseAboveHandR.Get() })
		{
			if (UMaterialInstanceDynamic* Mat = Cast<UMaterialInstanceDynamic>(HandComp->GetMaterial(0)))
			{
				Mat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.90f, 0.85f, 0.78f));
				Mat->SetScalarParameterValue(TEXT("Emissive"), 0.06f);
				Mat->SetScalarParameterValue(TEXT("Roughness"), 0.65f);
			}
		}
		for (UStaticMeshComponent* SleeveComp : { CloseAboveSleeveL.Get(), CloseAboveSleeveR.Get() })
		{
			if (UMaterialInstanceDynamic* Mat = Cast<UMaterialInstanceDynamic>(SleeveComp->GetMaterial(0)))
			{
				Mat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.015f, 0.012f, 0.016f));
				Mat->SetScalarParameterValue(TEXT("Roughness"), 0.96f);
			}
		}
	}

	const FRotationMatrix CamMat(CameraRot);
	const FVector CamFwd = CamMat.GetUnitAxis(EAxis::X);
	const FVector CamRight = CamMat.GetUnitAxis(EAxis::Y);
	const FVector CamUp = CamMat.GetUnitAxis(EAxis::Z);

	// 1. Iki soluk eldivenli el arkadan iki omzun ustune iner.
	const float HA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(HandsAlpha, 0.f, 1.f));
	const bool bShowHands = HA > 0.01f;
	CloseAboveRoot->SetVisibility(bShowHands || MaskAlpha > 0.01f, false);
	if (bShowHands)
	{
		for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
		{
			const bool bRight = (SideIdx == 1);
			const float Side = bRight ? 1.f : -1.f;
			UStaticMeshComponent* HandComp = bRight ? CloseAboveHandR.Get() : CloseAboveHandL.Get();
			UStaticMeshComponent* SleeveComp = bRight ? CloseAboveSleeveR.Get() : CloseAboveSleeveL.Get();

			const FVector StartPalm = CameraLoc + CamFwd * 10.f + CamRight * (Side * 38.f) + CamUp * (-16.f);
			const FVector LandPalm = CameraLoc + CamFwd * 34.5f + CamRight * (Side * 19.5f) + CamUp * (-12.8f);
			const FVector PalmPos = FMath::Lerp(StartPalm, LandPalm, HA);

			const FVector HandFwd = (CamFwd * 0.68f - CamRight * (Side * 0.48f) - CamUp * 0.52f).GetSafeNormal();
			FVector HandUp = (CamUp * 0.80f - CamFwd * 0.45f - CamRight * (Side * 0.34f));
			HandUp = (HandUp - HandFwd * FVector::DotProduct(HandUp, HandFwd)).GetSafeNormal();

			const FTransform HandXf = SofraLimbs::HandTransform(bRight, PalmPos, HandFwd, HandUp, 17.5f);
			HandComp->SetWorldTransform(HandXf);
			HandComp->SetVisibility(true);

			const FVector WristPt = SofraLimbs::Wrist(bRight, HandXf) + HandFwd * 1.4f;
			const FVector ShoulderBack = CameraLoc - CamFwd * 12.f + CamRight * (Side * 45.f) + CamUp * (-14.f);
			SleeveComp->SetWorldTransform(SofraLimbs::SleeveTransform(ShoulderBack, WristPt, 10.5f));
			SleeveComp->SetVisibility(true);
		}
		if (PunishLight)
		{
			PunishLight->SetAttenuationRadius(48.f);
			PunishLight->SetWorldLocation(CameraLoc + CamFwd * 32.f + CamUp * (-3.f));
			PunishLight->SetIntensity(1.15f * HA);
			PunishLight->SetVisibility(true);
		}
	}
	else
	{
		CloseAboveHandL->SetVisibility(false);
		CloseAboveHandR->SetVisibility(false);
		CloseAboveSleeveL->SetVisibility(false);
		CloseAboveSleeveR->SetVisibility(false);
		if (PunishLight) { PunishLight->SetVisibility(false); }
	}

	// 2. Maskeli'nin basligi ve ters maskesi kadrajin ust kenarindan yakina egilir.
	const float MA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(MaskAlpha, 0.f, 1.f));
	const bool bShowMask = MA > 0.01f;
	if (CloseBody) { CloseBody->SetVisibility(false); }
	if (CloseMask) { CloseMask->SetVisibility(bShowMask); }
	if (CloseEyeL) { CloseEyeL->SetVisibility(bShowMask); }
	if (CloseEyeR) { CloseEyeR->SetVisibility(bShowMask); }
	if (CloseHoodBack) { CloseHoodBack->SetVisibility(bShowMask); }
	if (CloseAboveBody) { CloseAboveBody->SetVisibility(bShowMask); }
	// Kure dolgu parcalari (CloseAboveBrowDrop vb.) ters maske altinda gri yumurta yapmasin diye kapali.
	for (UStaticMeshComponent* Part : CloseAboveParts)
	{
		if (Part) { Part->SetVisibility(false); }
	}
	if (CloseLight)
	{
		CloseLight->SetVisibility(bShowMask);
	}
	if (bShowMask)
	{
		const float ElevRad = FMath::DegreesToRadians(FMath::Lerp(46.f, 22.5f, MA));
		const float DistCm = FMath::Lerp(43.f, 36.f, MA);
		const FVector FaceDir = (CamFwd * FMath::Cos(ElevRad) + CamUp * FMath::Sin(ElevRad)).GetSafeNormal();
		const FVector MaskPos = CameraLoc + FaceDir * DistCm;
		const FVector MaskFwd = -FaceDir;
		FVector MaskUp = -CamUp;
		MaskUp = (MaskUp - MaskFwd * FVector::DotProduct(MaskUp, MaskFwd)).GetSafeNormal();
		const FRotator MaskRot = FRotationMatrix::MakeFromXZ(MaskFwd, MaskUp).Rotator();

		CloseRoot->SetWorldScale3D(FVector(1.0f));
		CloseRoot->SetWorldLocationAndRotation(MaskPos, MaskRot);
		if (CloseLight)
		{
			CloseLight->SetSpecularScale(0.35f);
			CloseLight->SetAttenuationRadius(24.f);
			CloseLight->SetIntensity(1.25f * MA);
		}
		if (CloseEyeMat)
		{
			CloseEyeMat->SetScalarParameterValue(TEXT("Emissive"), FMath::Lerp(1.5f, 6.5f, MA));
		}
	}
}

void ASofraMasked::EndTakenOverlay()
{
	if (!bTakenOverlayActive)
	{
		return;
	}
	bTakenOverlayActive = false;

	// Goz temasi (CloseAbove) bilesenlerini eski goreli konum ve renklerine eksiksiz dondur.
	for (UStaticMeshComponent* Limb : { CloseAboveHandL.Get(), CloseAboveHandR.Get(), CloseAboveSleeveL.Get(), CloseAboveSleeveR.Get() })
	{
		if (!Limb) { continue; }
		Limb->SetUsingAbsoluteLocation(false);
		Limb->SetUsingAbsoluteRotation(false);
		Limb->SetUsingAbsoluteScale(false);
	}
	if (bSavedAboveLimbs)
	{
		if (CloseAboveHandL) { CloseAboveHandL->SetRelativeTransform(SavedAboveHandL); }
		if (CloseAboveHandR) { CloseAboveHandR->SetRelativeTransform(SavedAboveHandR); }
		if (CloseAboveSleeveL) { CloseAboveSleeveL->SetRelativeTransform(SavedAboveSleeveL); }
		if (CloseAboveSleeveR) { CloseAboveSleeveR->SetRelativeTransform(SavedAboveSleeveR); }
	}
	const FLinearColor AboveGloveTint(0.06f, 0.06f, 0.08f);
	const FLinearColor AboveSleeveTint(0.08f, 0.08f, 0.10f);
	for (UStaticMeshComponent* HandComp : { CloseAboveHandL.Get(), CloseAboveHandR.Get() })
	{
		if (UMaterialInstanceDynamic* Mat = HandComp ? Cast<UMaterialInstanceDynamic>(HandComp->GetMaterial(0)) : nullptr)
		{
			Mat->SetVectorParameterValue(TEXT("Tint"), AboveGloveTint);
			Mat->SetScalarParameterValue(TEXT("Emissive"), 0.f);
		}
	}
	for (UStaticMeshComponent* SleeveComp : { CloseAboveSleeveL.Get(), CloseAboveSleeveR.Get() })
	{
		if (UMaterialInstanceDynamic* Mat = SleeveComp ? Cast<UMaterialInstanceDynamic>(SleeveComp->GetMaterial(0)) : nullptr)
		{
			Mat->SetVectorParameterValue(TEXT("Tint"), AboveSleeveTint);
		}
	}

	if (CloseRoot) { CloseRoot->SetWorldScale3D(FVector::OneVector); }
	if (CloseMask) { CloseMask->SetVisibility(false); }
	if (CloseEyeL) { CloseEyeL->SetVisibility(false); }
	if (CloseEyeR) { CloseEyeR->SetVisibility(false); }
	if (CloseBody) { CloseBody->SetVisibility(false); }
	if (CloseHoodBack) { CloseHoodBack->SetVisibility(false); }
	if (CloseAboveRoot) { CloseAboveRoot->SetVisibility(false, true); }
	if (CloseLight)
	{
		CloseLight->SetIntensity(1.1f);
		CloseLight->SetAttenuationRadius(22.f);
		CloseLight->SetVisibility(false);
	}
	if (PunishLight)
	{
		PunishLight->SetVisibility(false);
	}
	UpdateOverlayActorVisibility();
}

void ASofraMasked::TickBodyAnimation(float DeltaSeconds)
{
	if (!bHasSkeletalBody || !SkeletalBody)
	{
		return;
	}

	const bool bMoving = IsMoving();
	SofraPerf::ApplyBody(SkeletalBody, true);
	const float BaseSpeedCmPerSec = (WalkCycleSeconds > KINDA_SMALL_NUMBER) ? (WalkStrideCm / WalkCycleSeconds) : 82.4f;
	const float WalkRate = (BaseSpeedCmPerSec > KINDA_SMALL_NUMBER) ? FMath::Clamp(WalkSpeed / BaseSpeedCmPerSec, 0.4f, 4.0f) : 1.f;
	if (bMoving && (!bLoggedWalkStride || FMath::Abs(WalkSpeed - LastLoggedWalkSpeed) > 1.f))
	{
		bLoggedWalkStride = true;
		LastLoggedWalkSpeed = WalkSpeed;
		UE_LOG(LogSofraMaskedAnim, Log, TEXT("Maskeli adim: adim boyu=%.1f cm, hiz=%.1f cm/sn, oran=%.2f"),
			WalkStrideCm, WalkSpeed, WalkRate);
	}
	const float HideReachArm = (State == EState::Walking && ReachAlpha > 0.01f) ? 1.f : 0.f;
	if (USofraBodyAnimInstance* AnimInst = Cast<USofraBodyAnimInstance>(SkeletalBody->GetAnimInstance()))
	{
		AnimInst->SetBlendState(bMoving ? 1.f : 0.f, 1.f, WalkRate);
		AnimInst->SetSpineLean(BodyLeanForward, BodyLeanSide, 10.f);
		AnimInst->SetArmHide(false, BehindHideArmL);
		AnimInst->SetArmHide(true, FMath::Max(HideReachArm, BehindHideArmR));

		// A_Masked_Walk ayak basma fazlari: sol 0.216 (kare ~10.5/44), sag 0.716 (kare ~32.5/44).
		if (bMoving)
		{
			const float Phase = AnimInst->GetCyclePhaseB();
			auto Crossed = [](float Prev, float Cur, float Target) -> bool
			{
				if (Prev < 0.f) { return false; }
				return (Cur >= Prev) ? (Prev < Target && Cur >= Target) : ((Prev < Target) || (Cur >= Target));
			};
			if (Crossed(LastWalkPhase, Phase, 0.216f) || Crossed(LastWalkPhase, Phase, 0.716f))
			{
				bFootPlantPending = true;
			}
			LastWalkPhase = Phase;
		}
		else
		{
			LastWalkPhase = -1.f;
			bFootPlantPending = false;
		}
	}

	const FTransform SkelRel = SkeletalBody->GetRelativeTransform();
	auto BoneLocal = [&](FName Bone, const FVector& Fallback) -> FVector
	{
		if (Bone == NAME_None) { return Fallback; }
		const FVector CompPos = SkeletalBody->GetBoneLocation(Bone, EBoneSpaces::ComponentSpace);
		return SkelRel.TransformPosition(CompPos);
	};

	const FVector HeadPos = BoneLocal(BoneHead, FVector(0.f, 0.f, 178.f));
	FQuat HeadDeltaQuat = FQuat::Identity;
	if (BoneHead != NAME_None)
	{
		const FQuat CurHeadActorQuat = SkelRel.GetRotation() * SkeletalBody->GetBoneQuaternion(BoneHead, EBoneSpaces::ComponentSpace);
		HeadDeltaQuat = (CurHeadActorQuat * RefHeadActorQuat.Inverse()).GetNormalized();
	}

	// Maske derin baslik icine gomulu olarak kafanin 3B donusunu (one/yana egilme dahil) izler.
	if (Mask)
	{
		const FQuat ExtraBowQuat = (FMath::Abs(BehindMaskBowPitch) > 0.05f)
			? FRotator(-BehindMaskBowPitch, 0.f, 0.f).Quaternion()
			: FQuat::Identity;
		const FQuat FinalHeadQuat = ExtraBowQuat * HeadDeltaQuat;
		Mask->SetRelativeLocation(HeadPos + FinalHeadQuat.RotateVector(MaskBaseOffset));
		Mask->SetRelativeRotation((FinalHeadQuat * MaskBaseRot).Rotator());
	}
	// Yuz isigi maskenin onunde sabit mesafede kalir: one egilince maske isigin icine girip beyaza patlamasin.
	if (Glow)
	{
		Glow->SetRelativeLocation(HeadPos + HeadDeltaQuat.RotateVector(FVector(55.f, 0.f, -18.f)));
	}
	if (EyeLeft && EyeLeft->IsVisible())
	{
		EyeLeft->SetRelativeLocation(HeadPos + HeadDeltaQuat.RotateVector(MaskBaseOffset + FVector(2.5f, -5.5f, 5.f)));
	}
	if (EyeRight && EyeRight->IsVisible())
	{
		EyeRight->SetRelativeLocation(HeadPos + HeadDeltaQuat.RotateVector(MaskBaseOffset + FVector(2.5f, 5.5f, 5.f)));
	}
}

void ASofraMasked::HideBehindGestureLimbs()
{
	for (UStaticMeshComponent* Comp : {
		GestureHandL.Get(), GestureHandR.Get(),
		GestureArmL.Get(), GestureArmR.Get(),
		GestureForearmL.Get(), GestureForearmR.Get(),
		GestureElbowL.Get(), GestureElbowR.Get() })
	{
		if (Comp) { Comp->SetVisibility(false); }
	}
	BehindHideArmL = 0.f;
	BehindHideArmR = 0.f;
	BehindMaskBowPitch = 0.f;
}

void ASofraMasked::CancelBehindElderImmediate()
{
	if (!bBehindElderActive && !bBehindElderTarget && BehindFadeAlpha <= 0.f)
	{
		return;
	}
	bBehindElderActive = false;
	bBehindElderTarget = false;
	BehindFadeAlpha = 0.f;
	BehindGesture = ESofraGesture::None;
	BehindGestureElapsed = 0.f;
	BehindGestureHold = 0.f;
	BehindGestureAlpha = 0.f;
	HideBehindGestureLimbs();
	if (BehindLight)
	{
		BehindLight->SetIntensity(0.f);
		BehindLight->SetVisibility(false);
	}
	if (bSavedBehindMaskMat && Mask)
	{
		if (UMaterialInstanceDynamic* MaskMat = Cast<UMaterialInstanceDynamic>(Mask->GetMaterial(0)))
		{
			MaskMat->SetVectorParameterValue(TEXT("Tint"), SavedBehindMaskTint);
			MaskMat->SetScalarParameterValue(TEXT("Emissive"), SavedBehindMaskEmissive);
		}
	}
	SetBodyLean(0.f, 0.f);
}

void ASofraMasked::SetBehindElder(bool bShow, const AActor* Elder)
{
	bBehindElderTarget = bShow;
	if (!bShow)
	{
		BehindGesture = ESofraGesture::None;
		BehindGestureAlpha = 0.f;
		return;
	}

	// Yasli verilmediyse sahnedeki bElder=true misafiri bul (yedek: (228,0,0), yaw 180).
	const AActor* TargetElder = Elder;
	if (!TargetElder && GetWorld())
	{
		for (TActorIterator<ASofraGuest> It(GetWorld()); It; ++It)
		{
			if (It->bElder)
			{
				TargetElder = *It;
				break;
			}
		}
	}
	if (TargetElder)
	{
		BehindElderAnchor = TargetElder->GetActorLocation();
		BehindElderYaw = TargetElder->GetActorRotation().Yaw;
	}
	else
	{
		BehindElderAnchor = FVector(228.f, 0.f, 0.f);
		BehindElderYaw = 180.f;
	}

	if (!bSavedBehindMaskMat && Mask)
	{
		if (UMaterialInstanceDynamic* MaskMat = Cast<UMaterialInstanceDynamic>(Mask->GetMaterial(0)))
		{
			MaskMat->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Tint")), SavedBehindMaskTint);
			MaskMat->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Emissive")), SavedBehindMaskEmissive);
			bSavedBehindMaskMat = true;
		}
	}

	SetPunishShoulderHand(false, FVector::ZeroVector, FRotator::ZeroRotator, 0.f, 0.f);
	EndTakenOverlay();
	bBehindElderActive = true;
	bIntroControl = false;
	bIntroMoving = false;
	bStaged = false;
	bStageMoving = false;
	bEyeBodyPose = false;
	bAtReach = false;
	GrabTarget.Reset();
	State = EState::Idle;
	SetActorHiddenInGame(false);
	// Yasli arkasindayken yalniz sicak mum dolgu isigi calissin (mavi/soguk parlamasin).
	SetLit(false);

	const FVector ElderFwd = FRotator(0.f, BehindElderYaw, 0.f).Vector();
	const float DistBack = FMath::Lerp(84.f, 48.f, FMath::SmoothStep(0.f, 1.f, BehindFadeAlpha));
	SetActorLocationAndRotation(BehindElderAnchor - ElderFwd * DistBack, FRotator(0.f, BehindElderYaw, 0.f));
}

void ASofraMasked::PlayGesture(ESofraGesture G, float HoldSeconds)
{
	if (G == ESofraGesture::None)
	{
		BehindGesture = ESofraGesture::None;
		BehindGestureElapsed = 0.f;
		BehindGestureHold = 0.f;
		BehindGestureAlpha = 0.f;
		HideBehindGestureLimbs();
		return;
	}
	if (!bBehindElderActive && !bBehindElderTarget)
	{
		SetBehindElder(true, nullptr);
	}
	BehindGesture = G;
	BehindGestureHold = FMath::Max(HoldSeconds, 0.f);
	BehindGestureElapsed = 0.f;
}

void ASofraMasked::TickBehindElder(float DeltaSeconds)
{
	if (!bBehindElderActive)
	{
		return;
	}

	const float FadeTarget = bBehindElderTarget ? 1.f : 0.f;
	BehindFadeAlpha = FMath::FInterpConstantTo(BehindFadeAlpha, FadeTarget, DeltaSeconds, 1.f / BehindFadeSeconds);
	const float SmoothFade = FMath::SmoothStep(0.f, 1.f, BehindFadeAlpha);

	if (!bBehindElderTarget && BehindFadeAlpha <= 0.001f)
	{
		CancelBehindElderImmediate();
		if (State != EState::Walking && !bIntroControl)
		{
			SetActorHiddenInGame(true);
		}
		return;
	}

	// Karanliktan sandalyenin hemen arkasina 0.6 sn icinde suzulur; kaybolurken geriye cekilir.
	const FVector ElderFwd = FRotator(0.f, BehindElderYaw, 0.f).Vector();
	const float DistBack = FMath::Lerp(84.f, 48.f, SmoothFade);
	SetActorLocationAndRotation(BehindElderAnchor - ElderFwd * DistBack, FRotator(0.f, BehindElderYaw, 0.f));

	// Soluk maske mum isigini yakalasin; karanliktan cikarken yavasca aydinlanir.
	if (Mask)
	{
		if (UMaterialInstanceDynamic* MaskMat = Cast<UMaterialInstanceDynamic>(Mask->GetMaterial(0)))
		{
			const FLinearColor DarkMask(0.02f, 0.02f, 0.02f, 1.f);
			const FLinearColor LitMask(1.08f, 1.00f, 0.88f, 1.f);
			MaskMat->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(DarkMask, LitMask, SmoothFade));
			MaskMat->SetScalarParameterValue(TEXT("Emissive"), FMath::Lerp(0.f, 0.11f, SmoothFade));
		}
	}
	if (BehindLight)
	{
		BehindLight->SetRelativeLocation(FVector(56.f, 0.f, 186.f));
		BehindLight->SetIntensity(3.4f * SmoothFade);
		BehindLight->SetVisibility(SmoothFade > 0.01f);
	}

	// Jest zamanlayicisi (~0.25 sn acilma, Hold, ~0.30 sn kapanma).
	if (BehindGesture != ESofraGesture::None)
	{
		BehindGestureElapsed += DeltaSeconds;
		const float HoldEnd = BehindGestureInSeconds + BehindGestureHold;
		const float Total = HoldEnd + BehindGestureOutSeconds;
		if (BehindGestureElapsed < BehindGestureInSeconds)
		{
			BehindGestureAlpha = FMath::SmoothStep(0.f, 1.f, BehindGestureElapsed / BehindGestureInSeconds);
		}
		else if (BehindGestureElapsed < HoldEnd)
		{
			BehindGestureAlpha = 1.f;
		}
		else if (BehindGestureElapsed < Total)
		{
			BehindGestureAlpha = 1.f - FMath::SmoothStep(0.f, 1.f, (BehindGestureElapsed - HoldEnd) / BehindGestureOutSeconds);
		}
		else
		{
			BehindGesture = ESofraGesture::None;
			BehindGestureAlpha = 0.f;
			BehindGestureElapsed = 0.f;
		}
	}
	else
	{
		BehindGestureAlpha = 0.f;
	}

	const float ActiveAlpha = BehindGestureAlpha * SmoothFade;

	// Omurga ve maske egimi: normalde hafif one bakar (6 deg); Bow jestinde yaslinin sariginin ustune egilir.
	const float BowAlpha = (BehindGesture == ESofraGesture::Bow) ? ActiveAlpha : 0.f;
	SetBodyLean(6.f + 26.f * BowAlpha, 0.f);
	BehindMaskBowPitch = 22.f * BowAlpha;

	const bool bUseLeft = ActiveAlpha > 0.01f && (BehindGesture == ESofraGesture::RaiseLeft || BehindGesture == ESofraGesture::BothOnTable);
	const bool bUseRight = ActiveAlpha > 0.01f && (BehindGesture == ESofraGesture::RaiseRight || BehindGesture == ESofraGesture::BothOnTable);
	BehindHideArmL = bUseLeft ? 1.f : 0.f;
	BehindHideArmR = bUseRight ? 1.f : 0.f;

	UStaticMeshComponent* HandComps[2] = { GestureHandL, GestureHandR };
	UStaticMeshComponent* ArmComps[2] = { GestureArmL, GestureArmR };
	UStaticMeshComponent* ForearmComps[2] = { GestureForearmL, GestureForearmR };
	UStaticMeshComponent* ElbowComps[2] = { GestureElbowL, GestureElbowR };
	const bool bActiveSide[2] = { bUseLeft, bUseRight };

	for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
	{
		const bool bRight = (SideIdx == 1);
		const float Side = bRight ? 1.f : -1.f;
		const bool bShow = bActiveSide[SideIdx];
		if (!bShow)
		{
			if (HandComps[SideIdx]) { HandComps[SideIdx]->SetVisibility(false); }
			if (ArmComps[SideIdx]) { ArmComps[SideIdx]->SetVisibility(false); }
			if (ForearmComps[SideIdx]) { ForearmComps[SideIdx]->SetVisibility(false); }
			if (ElbowComps[SideIdx]) { ElbowComps[SideIdx]->SetVisibility(false); }
			continue;
		}

		// Omuz noktasi aktor yerel uzayinda (iskeletin omuz hizasinda, pelerinin icinden cikar).
		const FVector Shoulder(2.f, 21.f * Side, 160.f);
		const FVector RestHand(12.f, 26.f * Side, 134.f);
		FVector TargetHand = RestHand;
		FVector HandFwd = FVector(0.14f, 0.20f * Side, 0.97f).GetSafeNormal();
		FVector HandUp = FVector(-0.98f, -0.08f * Side, 0.14f);
		FVector PoleHint(-0.35f, 0.50f * Side, -0.78f);
		float UpperLen = 38.f;
		float ForearmLen = 36.f;

		if (BehindGesture == ESofraGesture::BothOnTable)
		{
			// Iki uzun kol yaslinin ustunde ve iki yaninda kemer yaparak iner; soluk parmaklar masaya donuk okunur.
			TargetHand = FVector(74.f, 44.f * Side, 148.f);
			HandFwd = FVector(0.58f, -0.16f * Side, -0.80f).GetSafeNormal();
			HandUp = FVector(0.80f, 0.f, 0.58f);
			PoleHint = FVector(-0.20f, 0.78f * Side, 0.58f);
			UpperLen = 42.f;
			ForearmLen = 42.f;
		}
		else
		{
			// RaiseLeft / RaiseRight: yaslinin sariginin ustunde dogal acili yuksek kol, avuc ileri acik.
			TargetHand = FVector(38.f, 46.f * Side, 210.f);
		}

		const FVector Palm = FMath::Lerp(RestHand, TargetHand, ActiveAlpha);
		HandUp = (HandUp - HandFwd * FVector::DotProduct(HandUp, HandFwd)).GetSafeNormal();

		FVector WristAt = Palm;
		if (HandComps[SideIdx])
		{
			const FTransform HandXf = SofraLimbs::HandTransform(bRight, Palm, HandFwd, HandUp, 24.f);
			HandComps[SideIdx]->SetRelativeTransform(HandXf);
			HandComps[SideIdx]->SetVisibility(true);
			if (UMaterialInstanceDynamic* HMat = Cast<UMaterialInstanceDynamic>(HandComps[SideIdx]->GetMaterial(0)))
			{
				HMat->SetScalarParameterValue(TEXT("Emissive"), 0.11f * SmoothFade);
			}
			WristAt = SofraLimbs::Wrist(bRight, HandXf) + HandFwd * 1.5f;
		}

		// Uzun kol icin iki kemikli IK (omuz -> dirsek -> bilek).
		const float MaxLen = UpperLen + ForearmLen;
		constexpr float MaxStretch = 1.08f;

		const FVector Delta = WristAt - Shoulder;
		const float Dist = FMath::Max(static_cast<float>(Delta.Size()), 1.f);
		const FVector Dir = Delta / Dist;
		const float RawScale = Dist > MaxLen * 0.985f ? Dist / (MaxLen * 0.985f) : 1.f;
		const float FinalScale = (Dist > MaxLen * MaxStretch) ? (Dist / MaxLen) : FMath::Min(RawScale, MaxStretch);
		const float L1 = UpperLen * FinalScale;
		const float L2 = ForearmLen * FinalScale;
		const float ClampedDist = FMath::Clamp(Dist, FMath::Abs(L1 - L2) + 0.5f, L1 + L2);
		const float Along = (L1 * L1 + ClampedDist * ClampedDist - L2 * L2) / (2.f * ClampedDist);
		const float Bend = FMath::Sqrt(FMath::Max(L1 * L1 - Along * Along, 0.f));

		FVector PoleDir = PoleHint - Dir * FVector::DotProduct(PoleHint, Dir);
		if (!PoleDir.Normalize())
		{
			PoleDir = FVector(0.f, Side, -1.f).GetSafeNormal();
		}
		const FVector ElbowAt = Shoulder + Dir * Along + PoleDir * Bend;
		const FVector UpperDir = (ElbowAt - Shoulder).GetSafeNormal();
		const FVector ForearmDir = (WristAt - ElbowAt).GetSafeNormal();
		const FVector ShoulderStart = Shoulder - UpperDir * 4.5f;
		const FVector UpperEnd = ElbowAt + UpperDir * 3.5f;
		const FVector ForearmStart = ElbowAt - ForearmDir * 3.5f;

		if (ArmComps[SideIdx])
		{
			ArmComps[SideIdx]->SetRelativeTransform(MaskedClippedSleeveTransform(ShoulderStart, UpperEnd, 15.5f, SleeveZMin, SleeveZSpan, MaskedUpperClipMin, 1.f));
			ArmComps[SideIdx]->SetVisibility(true);
		}
		if (ForearmComps[SideIdx])
		{
			ForearmComps[SideIdx]->SetRelativeTransform(MaskedClippedSleeveTransform(WristAt, ForearmStart, 12.5f, SleeveZMin, SleeveZSpan, 0.f, MaskedForearmClipMax));
			ForearmComps[SideIdx]->SetVisibility(true);
		}
		if (ElbowComps[SideIdx])
		{
			ElbowComps[SideIdx]->SetRelativeLocation(ElbowAt);
			ElbowComps[SideIdx]->SetRelativeScale3D(FVector(0.088f));
			ElbowComps[SideIdx]->SetVisibility(true);
		}
	}
}
