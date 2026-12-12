#include "SofraGuest.h"
#include "SofraDirector.h"
#include "SofraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Sag omuz (misafire gore); sol icin Y eksi.
	const FVector ShoulderRight(4.f, 17.f, 99.f);
	const float ArmReach = 96.f;
	const float NodDuration = 1.3f;

	// Iskeletli govde (SK_Misafir, 175 cm, A pozu, +X'e bakar). Aktorde 34 cm asagi: kalca eklemi ~53 cm,
	// sandalye oturagi 42 cm. Kollar modelde kisa (omuz-avuc ~49 cm): uzak hedefe govde one egilerek uzanir.
	const TCHAR* SkelMeshPackage = TEXT("/Game/Sofra/Characters/Guest/SK_Misafir/SK_Misafir");
	const FVector SkelOffset(0.f, 0.f, -34.f);
	const float SkelPalm = 7.f;                  // bilekten avuc ortasina
	const FVector SkelMouthFromHead(11.f, 0.f, 0.5f); // kafa ekleminden agza (dinlenme pozunda)

	/** Kalcadan one egilme: yukari ekseni +X'e dogru Angle (radyan) kadar yatirir. */
	FQuat SkelTilt(float Angle)
	{
		return FQuat::FindBetweenNormals(FVector::UpVector, FVector(FMath::Sin(Angle), 0.f, FMath::Cos(Angle)));
	}

	/** Yon + kutup vektorunden ortonormal cerceve (X = yon, Y = kutup). */
	FQuat SkelFrame(const FVector& InDir, const FVector& InPole)
	{
		const FVector Dir = InDir.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		FVector Pole = InPole - Dir * FVector::DotProduct(InPole, Dir);
		if (!Pole.Normalize())
		{
			Pole = FVector::UpVector - Dir * Dir.Z;
			if (!Pole.Normalize()) { Pole = FVector::ForwardVector; }
		}
		return FMatrix(Dir, Pole, FVector::CrossProduct(Dir, Pole), FVector::ZeroVector).ToQuat();
	}
}

ASofraGuest::ASofraGuest()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	// Aktorun orijini zeminde, +X misafirin baktigi yon.
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetStaticMesh(ConeMesh.Object);
	Body->SetRelativeLocation(FVector(0.f, 0.f, 62.f));
	Body->SetRelativeScale3D(FVector(0.72f, 0.72f, 1.24f));

	Skel = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Skel"));
	Skel->SetupAttachment(Root);
	Skel->SetRelativeLocation(SkelOffset);
	Skel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skel->SetVisibility(false);

	HeadPivot = CreateDefaultSubobject<USceneComponent>(TEXT("HeadPivot"));
	HeadPivot->SetupAttachment(Root);
	HeadPivot->SetRelativeLocation(FVector(0.f, 0.f, 120.f));

	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(HeadPivot);
	Head->SetStaticMesh(SphereMesh.Object);
	Head->SetRelativeScale3D(FVector(0.3f));

	Mask = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mask"));
	Mask->SetupAttachment(HeadPivot);
	Mask->SetStaticMesh(CubeMesh.Object);
	Mask->SetRelativeLocation(FVector(13.f, 0.f, 0.f));
	Mask->SetRelativeScale3D(FVector(0.05f, 0.21f, 0.26f));
	Mask->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	EyeLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EyeLeft"));
	EyeLeft->SetupAttachment(HeadPivot);
	EyeLeft->SetStaticMesh(SphereMesh.Object);
	EyeLeft->SetRelativeLocation(FVector(15.5f, -5.f, 3.f));
	EyeLeft->SetRelativeScale3D(FVector(0.03f, 0.05f, 0.035f));
	EyeLeft->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EyeLeft->SetCastShadow(false);

	EyeRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EyeRight"));
	EyeRight->SetupAttachment(HeadPivot);
	EyeRight->SetStaticMesh(SphereMesh.Object);
	EyeRight->SetRelativeLocation(FVector(15.5f, 5.f, 3.f));
	EyeRight->SetRelativeScale3D(FVector(0.03f, 0.05f, 0.035f));
	EyeRight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EyeRight->SetCastShadow(false);

	// Eller, kollar ve elde tutulanlar: carpismasiz, golgesiz.
	auto MakePart = [this](const TCHAR* Name, UStaticMesh* MeshAsset, const FVector& Scale)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
		Part->SetupAttachment(Root);
		Part->SetStaticMesh(MeshAsset);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		return Part;
	};
	HandLeft = MakePart(TEXT("HandLeft"), SphereMesh.Object, FVector::OneVector);
	HandRight = MakePart(TEXT("HandRight"), SphereMesh.Object, FVector::OneVector);
	ArmLeft = MakePart(TEXT("ArmLeft"), CylinderMesh.Object, FVector(0.055f, 0.055f, 0.3f));
	ArmRight = MakePart(TEXT("ArmRight"), CylinderMesh.Object, FVector(0.055f, 0.055f, 0.3f));
	ForearmLeft = MakePart(TEXT("ForearmLeft"), CylinderMesh.Object, FVector(0.055f, 0.055f, 0.3f));
	ForearmRight = MakePart(TEXT("ForearmRight"), CylinderMesh.Object, FVector(0.055f, 0.055f, 0.3f));
	ElbowLeft = MakePart(TEXT("ElbowLeft"), SphereMesh.Object, FVector(0.079f, 0.079f, 0.079f));
	ElbowRight = MakePart(TEXT("ElbowRight"), SphereMesh.Object, FVector(0.079f, 0.079f, 0.079f));
	HandLeft->SetVisibility(false, false);
	HandRight->SetVisibility(false, false);
	ArmLeft->SetVisibility(false, false);
	ArmRight->SetVisibility(false, false);
	ForearmLeft->SetVisibility(false, false);
	ForearmRight->SetVisibility(false, false);
	SleeveParts.Add(ElbowLeft);
	SleeveParts.Add(ElbowRight);

	// Kaftan yenleri ve parmakli/basparmakli eller: hareket kodu Arm/Hand bilesenlerini surer, alt parcalar izler.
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
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const bool bRight = Index == 1;
		const float Side = bRight ? 1.f : -1.f;
		const TCHAR* Tag = bRight ? TEXT("Right") : TEXT("Left");
		UStaticMeshComponent* Arm = bRight ? ArmRight.Get() : ArmLeft.Get();
		UStaticMeshComponent* Forearm = bRight ? ForearmRight.Get() : ForearmLeft.Get();
		UStaticMeshComponent* Hand = bRight ? HandRight.Get() : HandLeft.Get();

		// Omuz kapagi: M_Sofra_Body kirpmasindan kalan duz kesik acikligini kaftan rengiyle kapatir.
		SleeveParts.Add(MakeChild(Root, FString::Printf(TEXT("ShoulderCap_%s"), Tag), SphereMesh.Object, FVector(-0.5f, 16.0f * Side, 94.5f), FRotator(-6.f, 0.f, -10.f * Side), FVector(0.19f, 0.115f, 0.225f)));

		// Ust kol (Arm yerel Z: -50 omuz, +50 dirsek): omuz kapagiyla kesintisiz birlesen kaftan yeni.
		SleeveParts.Add(MakeChild(Arm, FString::Printf(TEXT("ArmUpper_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(1.42f, 1.42f, 1.02f)));
		SleeveParts.Add(MakeChild(Arm, FString::Printf(TEXT("ArmUpperFlare_%s"), Tag), ConeMesh.Object, FVector(0.f, 0.f, -8.f), FRotator::ZeroRotator, FVector(1.58f, 1.58f, 0.78f)));

		// On kol (Forearm yerel Z: -50 dirsek, +50 el): bilekte genisleyen kaftan yeni ve manset.
		SleeveParts.Add(MakeChild(Forearm, FString::Printf(TEXT("ArmForearm_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, -16.f), FRotator::ZeroRotator, FVector(1.26f, 1.26f, 0.68f)));
		SleeveParts.Add(MakeChild(Forearm, FString::Printf(TEXT("ArmCuffFlare_%s"), Tag), ConeMesh.Object, FVector(0.f, 0.f, 12.f), FRotator(180.f, 0.f, 0.f), FVector(1.54f, 1.54f, 0.28f)));
		SleeveParts.Add(MakeChild(Forearm, FString::Printf(TEXT("ArmCuff_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, 31.f), FRotator::ZeroRotator, FVector(1.54f, 1.54f, 0.14f)));
		CuffTrimParts.Add(MakeChild(Forearm, FString::Printf(TEXT("ArmCuffTrim_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, 37.5f), FRotator::ZeroRotator, FVector(1.59f, 1.59f, 0.036f)));
		CuffInnerParts.Add(MakeChild(Forearm, FString::Printf(TEXT("ArmCuffInner_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, 39.2f), FRotator::ZeroRotator, FVector(1.32f, 1.32f, 0.012f)));
		SkinParts.Add(MakeChild(Forearm, FString::Printf(TEXT("ArmWrist_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, 44.f), FRotator::ZeroRotator, FVector(0.70f, 0.70f, 0.16f)));

		// Yassi avuc, hafif kivrik parmak kutlesi ve ic tarafta basparmak.
		SkinParts.Add(MakeChild(Hand, FString::Printf(TEXT("HandPalm_%s"), Tag), SphereMesh.Object, FVector(-0.8f, 0.f, 0.f), FRotator(-4.f, 0.f, 0.f), FVector(0.090f, 0.076f, 0.026f)));
		SkinParts.Add(MakeChild(Hand, FString::Printf(TEXT("HandFingers_%s"), Tag), SphereMesh.Object, FVector(2.9f, 0.25f * Side, -0.45f), FRotator(-11.f, -4.f * Side, 0.f), FVector(0.084f, 0.070f, 0.022f)));
		SkinParts.Add(MakeChild(Hand, FString::Printf(TEXT("HandThumb_%s"), Tag), SphereMesh.Object, FVector(1.1f, -3.2f * Side, -0.35f), FRotator(-9.f, -32.f * Side, 0.f), FVector(0.058f, 0.025f, 0.021f)));
	}
	// Eldeki lokma: sag elin parmak ucuna bagli kucuk, yuvarlatilmis parca (yemek rengi servise gore).
	HandProp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HandProp"));
	// Tutma cercevesi: avuc ortasinda, olceksiz. Gercek el modelinin kendi ekseni egik oldugu icin lokma ve kasik buna baglanir.
	GripLeft = CreateDefaultSubobject<USceneComponent>(TEXT("GripLeft"));
	GripLeft->SetupAttachment(Root);
	GripRight = CreateDefaultSubobject<USceneComponent>(TEXT("GripRight"));
	GripRight->SetupAttachment(Root);
	HandProp->SetupAttachment(GripRight);
	HandProp->SetStaticMesh(SphereMesh.Object);
	HandProp->SetRelativeLocationAndRotation(FVector(5.8f, -0.5f, 0.5f), FRotator(12.f, 18.f, -8.f));
	HandProp->SetRelativeScale3D(FVector(0.036f, 0.028f, 0.024f));
	HandProp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HandProp->SetCastShadow(false);
	HandProp->SetVisibility(false);
	HandSpoon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HandSpoon"));
	HandSpoon->SetupAttachment(GripRight);
	HandSpoon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HandSpoon->SetCastShadow(false);
	HandSpoon->SetVisibility(false);
	PourStream = MakePart(TEXT("PourStream"), CylinderMesh.Object, FVector(0.022f, 0.022f, 1.f));
	PourStream->SetVisibility(false);

	Hands[0].Local = PoseLocation(false, ESofraHandPose::Table);
	Hands[1].Local = PoseLocation(true, ESofraHandPose::Table);
}

void ASofraGuest::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	EatPeriod = FMath::FRandRange(2.3f, 3.2f);
	EatPhase = FMath::FRand();
	if (bGrayboxColors)
	{
		const FLinearColor Robe = bElder ? FLinearColor(0.16f, 0.02f, 0.02f) : FLinearColor(0.035f, 0.03f, 0.04f);
		const FLinearColor Sleeve = bElder ? FLinearColor(0.22f, 0.04f, 0.03f) : FLinearColor(0.075f, 0.065f, 0.085f);
		const FLinearColor Skin = bElder ? FLinearColor(0.8f, 0.65f, 0.3f) : FLinearColor(0.8f, 0.76f, 0.66f);
		SofraGraybox::Paint(Body, Robe);
		SofraGraybox::Paint(Head, Robe);
		SofraGraybox::Paint(Mask, Skin, 0.f, 0.5f);
		SofraGraybox::Paint(EyeLeft, FLinearColor::Black);
		SofraGraybox::Paint(EyeRight, FLinearColor::Black);
		// Eller maske renginde: koyu cubbenin ve masanin onunde hemen secilsin.
		SofraGraybox::Paint(HandLeft, Skin, 0.05f, 0.6f);
		SofraGraybox::Paint(HandRight, Skin, 0.05f, 0.6f);
		SofraGraybox::Paint(ArmLeft, Sleeve);
		SofraGraybox::Paint(ArmRight, Sleeve);
		for (UStaticMeshComponent* Part : SleeveParts) { SofraGraybox::Paint(Part, Sleeve, 0.f, 0.94f); }
		for (UStaticMeshComponent* Part : CuffTrimParts) { SofraGraybox::Paint(Part, Skin * 0.35f, 0.f, 0.92f); }
		for (UStaticMeshComponent* Part : CuffInnerParts) { SofraGraybox::Paint(Part, FLinearColor(0.008f, 0.004f, 0.004f), 0.f, 1.f); }
		for (UStaticMeshComponent* Part : SkinParts) { SofraGraybox::Paint(Part, Skin, 0.02f, 0.72f); }
		SofraGraybox::Paint(PourStream, FLinearColor(0.45f, 0.01f, 0.02f), 1.5f, 0.3f);

		// Gercek eller (Tripo). Yaslinin eli biraz daha soluk ve sari.
		const FLinearColor HandTint = bElder ? FLinearColor(0.95f, 0.9f, 0.75f) : FLinearColor(0.85f, 0.8f, 0.76f);
		bHandModels = SofraLimbs::SetupHand(HandLeft, false, HandTint) && SofraLimbs::SetupHand(HandRight, true, HandTint);
		if (bHandModels)
		{
			// Gercek el ve kol modelleri varken koddan kurulan yen/el parcalari gorunmez (cift kol, cift el olmasin).
			// Yalniz omuz kapagi kalir: govde kirpmasinin acikligini kapatir, modelde karsiligi yok.
			for (UStaticMeshComponent* Part : { HandLeft.Get(), HandRight.Get(), ArmLeft.Get(), ArmRight.Get() }) { Part->SetVisibility(true, false); }
			for (UStaticMeshComponent* Part : SleeveParts) { Part->SetVisibility(Part->GetName().StartsWith(TEXT("ShoulderCap")), false); }
			for (UStaticMeshComponent* Part : CuffTrimParts) { Part->SetVisibility(false, false); }
			for (UStaticMeshComponent* Part : CuffInnerParts) { Part->SetVisibility(false, false); }
			for (UStaticMeshComponent* Part : SkinParts) { Part->SetVisibility(false, false); }
		}

		// Gercek govde: ayakta, A pozunda tek parca model. Materyal (M_Sofra_Body) yerel konuma gore kirpar:
		// govde bileseninde kafa ve kollar gizlenir, kafa bileseninde yalniz boyun ustu gorunur.
		// Olcek 175 cm; 42 cm asagi indirilir ki omuz (99) ve kafa (120) graybox'taki yerlerine gelsin:
		// bel sandalyeye oturur, bacaklar zeminin altinda kalir. Kirpma esikleri model birimi (model ~98 birim).
		const float BodyDrop = -42.f;
		const float NeckZ = 108.f;
		float HeadLift = 0.f;
		if (UMaterialInstanceDynamic* BodyMaterial = SofraModels::Fit(Body, TEXT("Misafir_Govde"), SofraModels::EFit::Height, 175.f, FRotator::ZeroRotator, FVector(0.f, 0.f, BodyDrop)))
		{
			BodyMaterial->SetScalarParameterValue(TEXT("ClipZMax"), 84.5f);
			BodyMaterial->SetScalarParameterValue(TEXT("ClipY"), 11.f);
			// Bel alti: etek sandalyenin oturagindan (42 cm) asagi tasmasin.
			BodyMaterial->SetScalarParameterValue(TEXT("ClipZMin"), 47.f);
			// Kumas: misafirlerde koyu, yaslida kirmizi. Kol silindirleri ayni tonda, eller ten rengi.
			// Kol rengi = dokudaki kaftan rengi (0.13, 0.037, 0.035) x Tint.
			BodyMaterial->SetVectorParameterValue(TEXT("Tint"), bElder ? FLinearColor(1.0f, 0.32f, 0.3f) : FLinearColor(0.36f, 0.34f, 0.4f));
			const FLinearColor Cloth = bElder ? FLinearColor(0.13f, 0.012f, 0.0105f) : FLinearColor(0.047f, 0.013f, 0.014f);
			const FLinearColor CuffTrim = bElder ? FLinearColor(0.20f, 0.095f, 0.042f) : FLinearColor(0.11f, 0.072f, 0.048f);
			const FLinearColor HandSkin(0.25f, 0.135f, 0.09f);
			SofraGraybox::Paint(ArmLeft, Cloth, 0.f, 0.94f);
			SofraGraybox::Paint(ArmRight, Cloth, 0.f, 0.94f);
			SofraGraybox::Paint(HandLeft, HandSkin, 0.f, 0.78f);
			SofraGraybox::Paint(HandRight, HandSkin, 0.f, 0.78f);
			for (UStaticMeshComponent* Part : SleeveParts) { SofraGraybox::Paint(Part, Cloth, 0.f, 0.94f); }
			for (UStaticMeshComponent* Part : CuffTrimParts) { SofraGraybox::Paint(Part, CuffTrim, 0.f, 0.92f); }
			for (UStaticMeshComponent* Part : SkinParts) { SofraGraybox::Paint(Part, HandSkin, 0.f, 0.78f); }
			// Kaftan kolu modeli: dokudaki kirmizi (0.245, 0.056, 0.052) x Tint = yukaridaki kumas rengi.
			const FLinearColor SleeveTint = bElder ? FLinearColor(0.53f, 0.21f, 0.2f) : FLinearColor(0.19f, 0.23f, 0.27f);
			bSleeveModels = SofraLimbs::SetupSleeve(ArmLeft, true, SleeveTint) && SofraLimbs::SetupSleeve(ArmRight, true, SleeveTint);

			// Kafa: donus ekseni boyunda olsun diye HeadPivot boyna iner; maske ayni kadar yukari kayar.
			HeadLift = 120.f - NeckZ;
			HeadPivot->SetRelativeLocation(FVector(0.f, 0.f, NeckZ));
			if (UMaterialInstanceDynamic* HeadMaterial = SofraModels::Fit(Head, TEXT("Misafir_Govde"), SofraModels::EFit::Height, 175.f, FRotator::ZeroRotator, FVector(0.f, 0.f, BodyDrop - NeckZ)))
			{
				HeadMaterial->SetScalarParameterValue(TEXT("ClipZMin"), 82.5f);
				HeadMaterial->SetScalarParameterValue(TEXT("ClipY"), 6.5f);
			}
		}
		const bool bBodyModel = HeadLift > 0.f;

		// Gercek maske: HeadPivot'a bagli, kafayla birlikte doner. Goz delikleri modelde var; kure gozler gizlenir.
		// Kafa kuresi graybox'ta iri (30 cm): maskeler MODELLER.md olcusunden biraz buyuk tutulur.
		bool bMaskModel = false;
		if (bElder)
		{
			// Yasli: kavuk + sarik + yarim maske tek parca; kafayi icine alir.
			bMaskModel = SofraModels::Fit(Mask, TEXT("Maske_Yasli"), SofraModels::EFit::Height, 42.f, FRotator::ZeroRotator, FVector(1.f, 0.f, -9.f + HeadLift)) != nullptr;
			if (bMaskModel && !bBodyModel) { Head->SetRelativeScale3D(FVector(0.2f)); }
		}
		else
		{
			// Model kafada yuz one cikik ve kucuk: maske biraz one ve asagi gelir.
			const FVector MaskAt = bBodyModel ? FVector(10.5f, 0.f, -4.f + HeadLift) : FVector(11.f, 0.f, -1.f);
			UMaterialInstanceDynamic* MaskMaterial = SofraModels::Fit(Mask, TEXT("Maske_Misafir"), SofraModels::EFit::Height, bBodyModel ? 22.f : 25.f, FRotator::ZeroRotator, MaskAt, true);
			bMaskModel = MaskMaterial != nullptr;
			if (bMaskModel)
			{
				// Acik renk maske mumun dibinde patliyor: biraz koyulastir.
				MaskMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.7f, 0.67f, 0.6f));
				if (!bBodyModel) { Head->SetRelativeScale3D(FVector(0.25f)); }
			}
		}
		if (bMaskModel)
		{
			EyeLeft->SetVisibility(false);
			EyeRight->SetVisibility(false);
		}

		// Corba/yahni kasigi: duz beyaz cubuk yerine iceri aktarilan SM_Kasik modeli (+Y cukur -> -96 yaw ile ileri ve hafif ice).
		bHasSpoonModel = SofraModels::Fit(HandSpoon, TEXT("Kasik"), SofraModels::EFit::Longest, 20.f, FRotator(0.f, -96.f, 0.f), FVector(5.8f, -0.8f, 1.3f), true) != nullptr;
		HandSpoon->SetVisibility(false);
	}
	SetEatStyle(EatStyle);
	SetupSkeleton();
}

const ASofraGuest::FSkelBone* ASofraGuest::FindSkelBone(const TCHAR* Name) const
{
	const FName Key(Name);
	return SkelBones.FindByPredicate([&Key](const FSkelBone& Bone) { return Bone.Name == Key; });
}

FVector ASofraGuest::GetSkelLocation(const TCHAR* Name) const
{
	const FSkelBone* Bone = FindSkelBone(Name);
	return Bone ? Skel->GetBoneLocationByName(Bone->Bone, EBoneSpaces::ComponentSpace) : FVector::ZeroVector;
}

void ASofraGuest::SetSkelRotation(const TCHAR* Name, const FQuat& Rotation)
{
	if (const FSkelBone* Bone = FindSkelBone(Name))
	{
		FTransform Xf = Skel->GetBoneTransformByName(Bone->Bone, EBoneSpaces::ComponentSpace);
		Xf.SetRotation(Rotation.GetNormalized());
		Skel->SetBoneTransformByName(Bone->Bone, Xf, EBoneSpaces::ComponentSpace);
	}
}

void ASofraGuest::AimSkelBone(const TCHAR* Name, const FVector& NewDir, const FVector& NewPole, const FVector& RefPole)
{
	if (const FSkelBone* Bone = FindSkelBone(Name))
	{
		const FQuat Delta = SkelFrame(NewDir, NewPole) * SkelFrame(Bone->RefDir, RefPole).Inverse();
		SetSkelRotation(Name, Delta * Bone->RefRot);
	}
}

void ASofraGuest::SetupSkeleton()
{
	bSkeletal = false;
	SkelBones.Reset();
	USkeletalMesh* Mesh = nullptr;
	if (bGrayboxColors && FPackageName::DoesPackageExist(SkelMeshPackage))
	{
		Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s.SK_Misafir"), SkelMeshPackage));
	}
	if (!Mesh)
	{
		Skel->SetVisibility(false);
		return;
	}

	// Kemikler: kisa ad, dinlenme yonu icin cocuk eklem. Meshte "mixamorig:" oneki ':' ya da '_' ile gelebilir.
	const FReferenceSkeleton& RefSkel = Mesh->GetRefSkeleton();
	const TArray<FTransform>& LocalPose = RefSkel.GetRefBonePose();
	TArray<FTransform> CompPose;
	CompPose.SetNum(LocalPose.Num());
	for (int32 Index = 0; Index < LocalPose.Num(); ++Index)
	{
		const int32 Parent = RefSkel.GetParentIndex(Index);
		CompPose[Index] = Parent >= 0 ? LocalPose[Index] * CompPose[Parent] : LocalPose[Index];
	}
	auto Resolve = [&RefSkel](const TCHAR* Short) -> int32
	{
		for (const TCHAR* Prefix : { TEXT("mixamorig:"), TEXT("mixamorig_"), TEXT("") })
		{
			const int32 Found = RefSkel.FindBoneIndex(FName(*FString::Printf(TEXT("%s%s"), Prefix, Short)));
			if (Found != INDEX_NONE) { return Found; }
		}
		return INDEX_NONE;
	};
	struct FDef { const TCHAR* Name; const TCHAR* Child; };
	static const FDef Defs[] = {
		{ TEXT("Hips"), TEXT("Spine") }, { TEXT("Spine"), TEXT("Spine1") }, { TEXT("Spine1"), TEXT("Spine2") },
		{ TEXT("Spine2"), TEXT("Neck") }, { TEXT("Neck"), TEXT("Head") }, { TEXT("Head"), nullptr },
		{ TEXT("LeftShoulder"), TEXT("LeftArm") }, { TEXT("LeftArm"), TEXT("LeftForeArm") }, { TEXT("LeftForeArm"), TEXT("LeftHand") }, { TEXT("LeftHand"), nullptr },
		{ TEXT("RightShoulder"), TEXT("RightArm") }, { TEXT("RightArm"), TEXT("RightForeArm") }, { TEXT("RightForeArm"), TEXT("RightHand") }, { TEXT("RightHand"), nullptr },
		{ TEXT("LeftUpLeg"), TEXT("LeftLeg") }, { TEXT("LeftLeg"), TEXT("LeftFoot") }, { TEXT("LeftFoot"), TEXT("LeftToeBase") },
		{ TEXT("RightUpLeg"), TEXT("RightLeg") }, { TEXT("RightLeg"), TEXT("RightFoot") }, { TEXT("RightFoot"), TEXT("RightToeBase") },
	};
	for (const FDef& Def : Defs)
	{
		const int32 Index = Resolve(Def.Name);
		if (Index == INDEX_NONE)
		{
			UE_LOG(LogTemp, Warning, TEXT("SofraGuest: SK_Misafir'de kemik yok: %s (iskelet kullanilmiyor)"), Def.Name);
			SkelBones.Reset();
			Skel->SetVisibility(false);
			return;
		}
		FSkelBone Bone;
		Bone.Name = Def.Name;
		Bone.Bone = RefSkel.GetBoneName(Index);
		Bone.RefRot = CompPose[Index].GetRotation();
		Bone.RefPos = CompPose[Index].GetLocation();
		if (Def.Child)
		{
			const int32 Child = Resolve(Def.Child);
			const FVector ToChild = Child != INDEX_NONE ? CompPose[Child].GetLocation() - Bone.RefPos : FVector::UpVector;
			Bone.RefDir = ToChild.GetSafeNormal();
			Bone.Length = ToChild.Size();
		}
		SkelBones.Add(Bone);
	}
	// El kemiginin cocugu yok (parmak kemigi yok): dinlenmede on kolun devami sayilir.
	for (const TCHAR* Side : { TEXT("Left"), TEXT("Right") })
	{
		const FSkelBone* Fore = FindSkelBone(*FString::Printf(TEXT("%sForeArm"), Side));
		FSkelBone* HandBone = const_cast<FSkelBone*>(FindSkelBone(*FString::Printf(TEXT("%sHand"), Side)));
		HandBone->RefDir = Fore->RefDir;
		HandBone->Length = 16.f;
	}

	Skel->SetSkinnedAssetAndUpdate(Mesh, true);
	if (Skel->BoneSpaceTransforms.Num() != LocalPose.Num())
	{
		Skel->AllocateTransformData();
	}
	Skel->SetVisibility(true);
	bSkeletal = true;
	if (UMaterialInstanceDynamic* Material = Skel->CreateDynamicMaterialInstance(0))
	{
		Material->SetVectorParameterValue(TEXT("Tint"), bElder ? FLinearColor(1.0f, 0.32f, 0.3f) : FLinearColor(0.36f, 0.34f, 0.4f));
	}

	// Govde, kafa, kollar ve eller artik iskeletli meshten: eski parcalar gizlenir (Body'nin carpismasi kalir).
	for (UStaticMeshComponent* Part : { Body.Get(), Head.Get(), EyeLeft.Get(), EyeRight.Get(), HandLeft.Get(), HandRight.Get(), ArmLeft.Get(), ArmRight.Get(),
		ForearmLeft.Get(), ForearmRight.Get(), ElbowLeft.Get(), ElbowRight.Get() })
	{
		if (Part) { Part->SetVisibility(false, false); }
	}
	for (const TArray<TObjectPtr<UStaticMeshComponent>>* Parts : { &SleeveParts, &CuffTrimParts, &CuffInnerParts, &SkinParts })
	{
		for (UStaticMeshComponent* Part : *Parts) { if (Part) { Part->SetVisibility(false, false); } }
	}

	// Kafa pivotu boyundan (eski govde) kafa eklemine tasinir; maske yuzde ayni yerde kalsin diye ters kaydirilir.
	const FVector HeadAt = FindSkelBone(TEXT("Head"))->RefPos + SkelOffset;
	const FVector OldPivot = HeadPivot->GetRelativeLocation();
	HeadPivot->SetRelativeLocation(HeadAt);
	const UStaticMesh* MaskMesh = Mask->GetStaticMesh();
	if (MaskMesh && !MaskMesh->GetPathName().StartsWith(TEXT("/Engine/")))
	{
		Mask->AddRelativeLocation(OldPivot - HeadAt);
	}
	else
	{
		Mask->SetVisibility(false);
	}
	SkelMouth = HeadAt + SkelMouthFromHead;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Hands[Index].Local = PoseLocation(Index == 1, ESofraHandPose::Table);
	}
	TickSkeleton(0.f);
}

void ASofraGuest::TickSkeleton(float DeltaSeconds)
{
	if (!bSkeletal || SkelBones.Num() == 0)
	{
		return;
	}
	const bool bLive = !bFrozen;

	// Oturus: uyluk one, baldir asagi, ayak yerde.
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const bool bRight = Index == 1;
		const float Out = bRight ? 1.f : -1.f;
		AimSkelBone(bRight ? TEXT("RightUpLeg") : TEXT("LeftUpLeg"), FVector(1.f, 0.06f * Out, -0.12f), FVector::UpVector, FVector::ForwardVector);
		AimSkelBone(bRight ? TEXT("RightLeg") : TEXT("LeftLeg"), FVector(0.08f, 0.02f * Out, -1.f), FVector::ForwardVector, FVector::ForwardVector);
		AimSkelBone(bRight ? TEXT("RightFoot") : TEXT("LeftFoot"), FVector(1.f, 0.05f * Out, -0.35f), FVector::UpVector, FVector::UpVector);
	}

	// One egilme: el omzun uzandigindan uzaktaysa (tabak, can, kadeh uzatma) govde kalcadan one gelir.
	const FSkelBone* HipsBone = FindSkelBone(TEXT("Hips"));
	const FSkelBone* ArmBones[2] = { FindSkelBone(TEXT("LeftArm")), FindSkelBone(TEXT("RightArm")) };
	const FSkelBone* ForeBones[2] = { FindSkelBone(TEXT("LeftForeArm")), FindSkelBone(TEXT("RightForeArm")) };
	const float Reach = ArmBones[1]->Length + ForeBones[1]->Length + SkelPalm;
	float WantLean = 0.f;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FVector RestShoulder = ArmBones[Index]->RefPos + SkelOffset;
		// Kol dumduz gerilmesin: uzanilabilen boyun %82'sinden otesi icin one egilir (dirsek bukuk kalir).
		const float Excess = FVector::Dist(Hands[Index].Local, RestShoulder) - Reach * 0.82f;
		if (Excess > 0.f)
		{
			const float Torso = FMath::Max(ArmBones[Index]->RefPos.Z - HipsBone->RefPos.Z, 10.f);
			WantLean = FMath::Max(WantLean, FMath::Asin(FMath::Min(Excess / Torso, 0.5f)));
		}
	}
	if (bBowing)
	{
		WantLean += FMath::DegreesToRadians(18.f);
	}
	else if (bEating && !bStaring)
	{
		// Yerken hafif tabaga dogru; lokma agza giderken biraz dogrulur.
		WantLean += FMath::DegreesToRadians(EatPhase < 0.45f ? 6.f : 3.f);
	}
	WantLean = FMath::Min(WantLean, FMath::DegreesToRadians(32.f));
	if (DeltaSeconds <= 0.f)
	{
		SkelLean = WantLean;
	}
	else if (bLive)
	{
		SkelLean = FMath::FInterpTo(SkelLean, WantLean, DeltaSeconds, 3.5f);
		SkelBreathPhase += DeltaSeconds * (2.f * PI / 4.2f);
	}
	const float Breath = 0.016f * FMath::Sin(SkelBreathPhase + EatPeriod * 5.f);

	// Bakis: kafa pivotunun yonu. Govde donusun bir kismini alir (omuz da doner), boyun yarisini, kafa tamamini.
	const FRotator LookRot = HeadPivot->GetRelativeRotation();
	const FQuat Look = LookRot.Quaternion();
	const float Yaw = FMath::Clamp(FRotator::NormalizeAxis(LookRot.Yaw), -90.f, 90.f);
	const FQuat SpineQ[3] = {
		FRotator(0.f, Yaw * 0.05f, 0.f).Quaternion() * SkelTilt(SkelLean * 0.3f),
		FRotator(0.f, Yaw * 0.1f, 0.f).Quaternion() * SkelTilt(SkelLean * 0.65f + Breath),
		FRotator(0.f, Yaw * 0.2f, 0.f).Quaternion() * SkelTilt(SkelLean - Breath),
	};
	SetSkelRotation(TEXT("Spine"), SpineQ[0] * FindSkelBone(TEXT("Spine"))->RefRot);
	SetSkelRotation(TEXT("Spine1"), SpineQ[1] * FindSkelBone(TEXT("Spine1"))->RefRot);
	SetSkelRotation(TEXT("Spine2"), SpineQ[2] * FindSkelBone(TEXT("Spine2"))->RefRot);
	SetSkelRotation(TEXT("Neck"), FQuat::Slerp(SpineQ[2], Look, 0.5f) * FindSkelBone(TEXT("Neck"))->RefRot);
	SetSkelRotation(TEXT("Head"), Look * FindSkelBone(TEXT("Head"))->RefRot);

	// Kollar: kopucuk omuzla kalkar ve one gelir, kol iki kemikli IK ile bilege uzanir; dirsek disa ve asagi bukulur.
	static const TCHAR* ClavNames[2] = { TEXT("LeftShoulder"), TEXT("RightShoulder") };
	static const TCHAR* ArmNames[2] = { TEXT("LeftArm"), TEXT("RightArm") };
	static const TCHAR* ForeNames[2] = { TEXT("LeftForeArm"), TEXT("RightForeArm") };
	static const TCHAR* HandNames[2] = { TEXT("LeftHand"), TEXT("RightHand") };
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float Out = Index == 1 ? 1.f : -1.f;
		const FVector Target = Hands[Index].Local - SkelOffset;
		const FVector HandDir = Hands[Index].Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);

		const FVector RestS = GetSkelLocation(ArmNames[Index]);
		const float Lift = FMath::Clamp((Target.Z - RestS.Z) / 35.f, 0.f, 1.f);
		const float Reach2 = FMath::Clamp((Target.X - RestS.X) / 50.f, 0.f, 1.f);
		const FVector ClavDir = SpineQ[2].RotateVector(FindSkelBone(ClavNames[Index])->RefDir) + FVector(0.12f * Reach2, 0.f, 0.3f * Lift + Breath * 0.5f);
		AimSkelBone(ClavNames[Index], ClavDir, SpineQ[2].RotateVector(FVector::ForwardVector), FVector::ForwardVector);

		const FVector Shoulder = GetSkelLocation(ArmNames[Index]);
		const float L1 = ArmBones[Index]->Length;
		const float L2 = ForeBones[Index]->Length;
		const FVector ToWrist = Target - HandDir * SkelPalm - Shoulder;
		const FVector Dir = ToWrist.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const float Dist = FMath::Clamp(ToWrist.Size(), FMath::Abs(L1 - L2) + 0.5f, (L1 + L2) * 0.999f);
		const float Along = (L1 * L1 + Dist * Dist - L2 * L2) / (2.f * Dist);
		const float Bend = FMath::Sqrt(FMath::Max(L1 * L1 - Along * Along, 0.f));
		const FVector Hint(-0.3f, 0.65f * Out, -0.7f);
		FVector Pole = Hint - Dir * FVector::DotProduct(Hint, Dir);
		if (!Pole.Normalize())
		{
			Pole = FVector(0.f, Out, -1.f).GetSafeNormal();
		}
		const FVector Elbow = Shoulder + Dir * Along + Pole * Bend;
		const FVector Wrist = Shoulder + Dir * Dist;
		AimSkelBone(ArmNames[Index], Elbow - Shoulder, Pole, -FVector::ForwardVector);
		AimSkelBone(ForeNames[Index], Wrist - Elbow, Pole, -FVector::ForwardVector);
		const FVector HandPole = FQuat(HandDir, FMath::DegreesToRadians(Hands[Index].Twist * Out)).RotateVector(Pole);
		AimSkelBone(HandNames[Index], HandDir, HandPole, -FVector::ForwardVector);
		SkelShoulder[Index] = Shoulder + SkelOffset;
	}

	// Kafa pivotu (maske, bakis hesabi) kafa eklemini izler; lokmanin gidecegi agiz da oradan.
	const FVector HeadAt = GetSkelLocation(TEXT("Head")) + SkelOffset;
	HeadPivot->SetRelativeLocation(HeadAt);
	SkelMouth = HeadAt + Look.RotateVector(SkelMouthFromHead);
}

void ASofraGuest::SetStaring(bool bInStaring)
{
	bStaring = bInStaring;
}

void ASofraGuest::SetEating(bool bInEating)
{
	bEating = bInEating;
}

void ASofraGuest::SetBowing(bool bInBowing)
{
	bBowing = bInBowing;
}

void ASofraGuest::SetWatchTarget(AActor* Target, float Speed, float Height)
{
	WatchTarget = Target;
	WatchSpeed = Speed;
	WatchHeight = Height;
}

void ASofraGuest::Nod()
{
	NodLeft = NodDuration;
}

void ASofraGuest::RestartEat(float Period)
{
	EatPhase = 0.f;
	EatPeriod = FMath::Max(Period, 0.5f);
}

void ASofraGuest::SetEatStyle(ESofraEatStyle Style)
{
	EatStyle = Style;
	if (!bGrayboxColors)
	{
		return;
	}
	if (Style == ESofraEatStyle::Spoon)
	{
		// Kasik: elden ileri uzanan ince, acik renk bir cubuk (model yuklenemezse yedek).
		HandProp->SetRelativeScale3D(FVector(0.17f, 0.028f, 0.014f));
		SofraGraybox::Paint(HandProp, FLinearColor(0.7f, 0.7f, 0.72f), 0.05f, 0.3f);
	}
	else
	{
		// Kucuk lokma: ekmek servisinde ekmek rengi, ucuncu serviste (kavurma/et) koyu et rengi.
		const ASofraDirector* Director = GetWorld() ? ASofraDirector::Get(this) : nullptr;
		const ESofraService Service = Director ? Director->GetService() : ESofraService::Bread;
		const bool bMeat = Service == ESofraService::Masked;
		const FLinearColor BiteColor = bMeat ? FLinearColor(0.14f, 0.045f, 0.020f) : FLinearColor(0.19f, 0.105f, 0.042f);
		const float BiteRoughness = bMeat ? 0.62f : 0.94f;
		HandProp->SetRelativeScale3D(FVector(0.036f, 0.028f, 0.024f));
		SofraGraybox::Paint(HandProp, BiteColor, 0.f, BiteRoughness);
	}
}

FVector ASofraGuest::PoseLocation(bool bRight, ESofraHandPose Pose) const
{
	const float Side = bRight ? 1.f : -1.f;
	if (bSkeletal)
	{
		// Iskeletli govdenin olcusune gore: masa 75 cm ve 43 cm onde, tabak 66 cm onde, agiz kafa ekleminden.
		switch (Pose)
		{
		case ESofraHandPose::Lap: return FVector(28.f, 12.f * Side, 62.f);
		case ESofraHandPose::Plate: return FVector(57.f, 5.f * Side, 80.f);
		case ESofraHandPose::Mouth: return SkelMouth + FVector(8.f, 1.5f * Side, -4.f);
		case ESofraHandPose::Center: return FVector(42.f, 4.f * Side, 90.f);
		case ESofraHandPose::Raise: return FVector(36.f, 17.f * Side, 117.f);
		case ESofraHandPose::PourSide: return FVector(6.f, 50.f * Side, 104.f);
		default: return FVector(40.f, 15.f * Side, 78.f);
		}
	}
	switch (Pose)
	{
	case ESofraHandPose::Lap: return FVector(30.f, 11.f * Side, 62.f);
	case ESofraHandPose::Plate: return FVector(63.f, 6.f * Side, 82.f);
	case ESofraHandPose::Mouth: return FVector(19.f, 5.5f * Side, 98.f);
	case ESofraHandPose::Center: return FVector(46.f, 4.f * Side, 92.f);
	case ESofraHandPose::Raise: return FVector(40.f, 16.f * Side, 124.f);
	case ESofraHandPose::PourSide: return FVector(4.f, 54.f * Side, 104.f);
	default: return FVector(50.f, 13.f * Side, 79.f);
	}
}

void ASofraGuest::SetHandPose(bool bRight, ESofraHandPose Pose, float Speed, float Wobble)
{
	FHandState& Hand = Hands[bRight ? 1 : 0];
	Hand.bScripted = true;
	Hand.bWorld = false;
	Hand.Target = PoseLocation(bRight, Pose);
	Hand.Speed = Speed;
	Hand.Wobble = Wobble;
}

void ASofraGuest::SetHandWorld(bool bRight, const FVector& WorldTarget, float Speed, float Wobble)
{
	FHandState& Hand = Hands[bRight ? 1 : 0];
	Hand.bScripted = true;
	Hand.bWorld = true;
	Hand.Target = WorldTarget;
	Hand.Speed = Speed;
	Hand.Wobble = Wobble;
}

void ASofraGuest::ReleaseHand(bool bRight)
{
	FHandState& Hand = Hands[bRight ? 1 : 0];
	Hand.bScripted = false;
	Hand.bWorld = false;
	Hand.Wobble = 0.f;
}

void ASofraGuest::ReleaseHands()
{
	ReleaseHand(false);
	ReleaseHand(true);
}

FVector ASofraGuest::GetHandLocation(bool bRight) const
{
	return GetActorTransform().TransformPosition(Hands[bRight ? 1 : 0].Local);
}

void ASofraGuest::TickHands(float DeltaSeconds)
{
	const float Time = GetWorld()->GetTimeSeconds();
	// Oyuncuya bakarken ya da yakalaninca eller oldugu yerde kalir.
	const bool bHold = bStaring || bFrozen;
	if (bEating && !bBowing && !bHold)
	{
		EatPhase = FMath::Frac(EatPhase + DeltaSeconds / EatPeriod);
	}

	UStaticMeshComponent* HandComps[2] = { HandLeft, HandRight };
	UStaticMeshComponent* ArmComps[2] = { ArmLeft, ArmRight };
	UStaticMeshComponent* ForearmComps[2] = { ForearmLeft, ForearmRight };
	UStaticMeshComponent* ElbowComps[2] = { ElbowLeft, ElbowRight };
	USceneComponent* GripComps[2] = { GripLeft, GripRight };
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const bool bRight = Index == 1;
		const float Side = bRight ? 1.f : -1.f;
		FHandState& Hand = Hands[Index];
		FVector Want = Hand.Local;
		float Speed = Hand.Speed;
		if (Hand.bScripted)
		{
			Want = Hand.bWorld ? GetActorTransform().InverseTransformPosition(Hand.Target) : Hand.Target;
		}
		else if (!bHold)
		{
			Speed = 6.f;
			if (bBowing)
			{
				Want = PoseLocation(bRight, ESofraHandPose::Lap);
			}
			else if (bEating && bRight != bEatLeft)
			{
				// Lokma: once tabaga, sonra agza (yeme eli: sag, el degisince sol).
				Want = PoseLocation(bRight, EatPhase < 0.45f ? ESofraHandPose::Plate : ESofraHandPose::Mouth);
			}
			else
			{
				Want = PoseLocation(bRight, ESofraHandPose::Table);
			}
		}

		const FVector Shoulder(ShoulderRight.X, ShoulderRight.Y * Side, ShoulderRight.Z);
		const FVector Stretch = Want - Shoulder;
		if (Stretch.SizeSquared() > FMath::Square(ArmReach))
		{
			Want = Shoulder + Stretch.GetSafeNormal() * ArmReach;
		}
		if (Hand.bScripted && Hand.Wobble > 0.f && !bHold)
		{
			Want.Z += Hand.Wobble * FMath::Sin(Time * 21.f);
			Want.Y += Hand.Wobble * 0.6f * FMath::Sin(Time * 17.f + 1.f);
		}

		Hand.Local = FMath::VInterpTo(Hand.Local, Want, DeltaSeconds, Speed);
		const bool bEatSide = bEating && bRight != bEatLeft;
		if (bSkeletal)
		{
			// Iskelet: kemikleri TickSkeleton surer. Burada yalniz parmak yonu ve tutma cercevesi.
			const bool bMouth = !Hand.bScripted && !bHold && !bBowing && bEatSide && EatPhase >= 0.45f;
			const FVector ArmDir = Hand.Local - SkelShoulder[Index];
			FVector Forward = FVector(ArmDir.X, ArmDir.Y, ArmDir.Z * 0.3f).GetSafeNormal();
			Forward = (Forward + (bMouth ? FVector(0.f, bRight ? -0.35f : 0.35f, 0.5f) : FVector(0.f, 0.f, -0.25f))).GetSafeNormal();
			float WantTwist = 0.f;
			if (bMouth)
			{
				// Agza yaklastikca bilek bukulur ve avuc yuze doner: parmak uclari (lokma) agza gelir.
				const FVector ToMouth = SkelMouth - Hand.Local;
				const float Near = FMath::Clamp(1.f - (ToMouth.Size() - 10.f) / 30.f, 0.f, 1.f);
				Forward = FMath::Lerp(Forward, ToMouth.GetSafeNormal(), Near).GetSafeNormal(UE_SMALL_NUMBER, Forward);
				WantTwist = 150.f * Near;
			}
			if (!bHold)
			{
				Hand.Twist = FMath::FInterpTo(Hand.Twist, WantTwist, DeltaSeconds, 6.f);
				Hand.Dir = (Hand.Dir + (Forward - Hand.Dir) * FMath::Min(DeltaSeconds * 8.f, 1.f)).GetSafeNormal(UE_SMALL_NUMBER, Forward);
			}
			const FRotator GripRot = Hand.Dir.Rotation();
			GripComps[Index]->SetRelativeLocationAndRotation(Hand.Local, FRotator(FMath::Clamp(GripRot.Pitch * 0.45f, -25.f, 25.f), GripRot.Yaw, 0.f));
			continue;
		}
		if (bHandModels)
		{
			// Gercek el: avuc ortasi Hand.Local'de. Masada bekleyen el nefesle hafifce oynar.
			const bool bIdle = !Hand.bScripted && !bHold && !(bEatSide && !bBowing);
			FVector Show = Hand.Local;
			if (bIdle)
			{
				Show.Z += 0.35f * FMath::Sin(Time * 1.3f + EatPeriod * 3.f + Index * 1.7f);
			}
			const bool bMouth = !Hand.bScripted && !bHold && !bBowing && bEatSide && EatPhase >= 0.45f;
			const FVector ArmDir = Show - Shoulder;
			FVector Forward = FVector(ArmDir.X, ArmDir.Y, ArmDir.Z * 0.3f).GetSafeNormal();
			// Agza giderken parmaklar yukari ve ice, masada gevsek ve hafif asagi.
			Forward = (Forward + (bMouth ? FVector(0.f, bRight ? -0.35f : 0.35f, 0.5f) : FVector(0.f, 0.f, -0.25f))).GetSafeNormal();
			const float WantRoll = bMouth ? 78.f : (Hand.bScripted ? 55.f : (bBowing ? 10.f : (bEatSide ? 32.f : 18.f)));
			Hand.Roll = FMath::FInterpTo(Hand.Roll, WantRoll, DeltaSeconds, 5.f);
			const FTransform HandXf = SofraLimbs::HandTransform(bRight, Show, Forward, SofraLimbs::HandUp(bRight, Forward, Hand.Roll), 18.f);
			HandComps[Index]->SetRelativeTransform(HandXf);
			// Lokma ve kasik bu cerceveye baglidir: avuc ortasi, parmak yonu (yuvarlanma yok, kasik duz kalir).
			const FRotator GripRot = Forward.Rotation();
			GripComps[Index]->SetRelativeLocationAndRotation(Show, FRotator(FMath::Clamp(GripRot.Pitch * 0.45f, -25.f, 25.f), GripRot.Yaw, 0.f));

			// Kaftan kolu omuzdan bilege duz uzanir (model tek parca, dirsek yok); manset bilegi biraz orter.
			const FVector WristAt = SofraLimbs::Wrist(bRight, HandXf) + Forward * 1.5f;
			if (bSleeveModels)
			{
				ArmComps[Index]->SetRelativeTransform(SofraLimbs::SleeveTransform(Shoulder, WristAt, 10.5f));
			}
			else
			{
				const FVector Delta = WristAt - Shoulder;
				ArmComps[Index]->SetRelativeLocationAndRotation(Shoulder + Delta * 0.5f, FRotationMatrix::MakeFromZ(Delta).Rotator());
				ArmComps[Index]->SetRelativeScale3D(FVector(0.055f, 0.055f, FMath::Max(Delta.Size(), 1.f) / 100.f));
			}
			continue;
		}

		// Model yoksa: iki kemikli IK, sabit boylu ust kol ve on kol; dirsek disa ve asagi bukulur.
		const float UpperLen = 35.f;
		const float ForearmLen = 34.f;
		const FVector Delta = Hand.Local - Shoulder;
		const float Dist = FMath::Max(Delta.Size(), 1.f);
		const FVector Dir = Delta / Dist;
		const float MaxLen = UpperLen + ForearmLen;
		const float StretchScale = Dist > MaxLen * 0.985f ? Dist / (MaxLen * 0.985f) : 1.f;
		const float L1 = UpperLen * StretchScale;
		const float L2 = ForearmLen * StretchScale;
		const float ClampedDist = FMath::Clamp(Dist, FMath::Abs(L1 - L2) + 0.5f, L1 + L2 - 0.1f);
		const float Along = (L1 * L1 + ClampedDist * ClampedDist - L2 * L2) / (2.f * ClampedDist);
		const float Bend = FMath::Sqrt(FMath::Max(L1 * L1 - Along * Along, 0.f));

		const FVector PoleHint(0.f, 0.65f * Side, -0.76f);
		FVector PoleDir = PoleHint - Dir * FVector::DotProduct(PoleHint, Dir);
		if (!PoleDir.Normalize())
		{
			PoleDir = FVector(0.f, Side, -1.f).GetSafeNormal();
		}
		const FVector Elbow = Shoulder + Dir * Along + PoleDir * Bend;

		const FVector UpperDelta = Elbow - Shoulder;
		ArmComps[Index]->SetRelativeLocationAndRotation(Shoulder + UpperDelta * 0.5f, FRotationMatrix::MakeFromZ(UpperDelta).Rotator());
		ArmComps[Index]->SetRelativeScale3D(FVector(0.055f, 0.055f, FMath::Max(UpperDelta.Size(), 1.f) / 100.f));
		ElbowComps[Index]->SetRelativeLocation(Elbow);

		const FVector ForearmDelta = Hand.Local - Elbow;
		ForearmComps[Index]->SetRelativeLocationAndRotation(Elbow + ForearmDelta * 0.5f, FRotationMatrix::MakeFromZ(ForearmDelta).Rotator());
		ForearmComps[Index]->SetRelativeScale3D(FVector(0.055f, 0.055f, FMath::Max(ForearmDelta.Size(), 1.f) / 100.f));

		// El on kolun yonunu izler; bilek avucla uyumlu acida bulusur.
		const FRotator ForearmRot = ForearmDelta.Rotation();
		const FRotator HandRot(FMath::Clamp(ForearmRot.Pitch * 0.45f, -25.f, 25.f), ForearmRot.Yaw, 0.f);
		HandComps[Index]->SetRelativeLocationAndRotation(Hand.Local, HandRot);
		GripComps[Index]->SetRelativeLocationAndRotation(Hand.Local, HandRot);
	}

	// Sag eldeki lokma/kasik: sadece yerken (yakalanip donunca da elde kalir).
	bool bShowProp = false;
	const int32 EatHand = bEatLeft ? 0 : 1;
	if (bEating && !bBowing && !Hands[EatHand].bScripted)
	{
		bShowProp = EatStyle == ESofraEatStyle::Spoon || (EatStyle == ESofraEatStyle::Bread && EatPhase > 0.3f && EatPhase < 0.85f);
	}
	// Kasik modeli yeme elini izler (yalanci, el degisimi): gorunus ayni, yalniz bagli oldugu el degisir.
	USceneComponent* EatComp = bEatLeft ? GripLeft.Get() : GripRight.Get();
	if (EatComp && HandSpoon->GetAttachParent() != EatComp)
	{
		HandSpoon->AttachToComponent(EatComp, FAttachmentTransformRules::KeepRelativeTransform);
	}
	if (EatComp && HandProp->GetAttachParent() != EatComp)
	{
		HandProp->AttachToComponent(EatComp, FAttachmentTransformRules::KeepRelativeTransform);
	}
	const bool bShowSpoon = bShowProp && EatStyle == ESofraEatStyle::Spoon && bHasSpoonModel;
	HandSpoon->SetVisibility(bShowSpoon);
	if (!bTableSpoonSearched && GetWorld())
	{
		bTableSpoonSearched = true;
		const FVector PlateSpot = GetActorLocation() + GetActorForwardVector() * 66.f;
		float BestDistSq = FMath::Square(45.f);
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		{
			if (!It->ActorHasTag(TEXT("Sofra.TableSpoon"))) { continue; }
			const float DistSq = FVector::DistSquared2D(It->GetActorLocation(), PlateSpot);
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				TableSpoonMesh = It->GetStaticMeshComponent();
			}
		}
	}
	if (UStaticMeshComponent* LyingSpoon = TableSpoonMesh.Get())
	{
		// Kasik eldeyken tabagin yanindaki yatan kasik gorunmesin.
		LyingSpoon->SetVisibility(!bShowSpoon);
	}
	HandProp->SetVisibility(bShowProp && !bShowSpoon);
	if (bShowProp && !bShowSpoon)
	{
		HandProp->SetRelativeLocation(EatStyle == ESofraEatStyle::Spoon ? FVector(8.f, 0.f, 1.f) : FVector(5.8f, bEatLeft ? 0.5f : -0.5f, 0.5f));
	}

	// Yere dokulen sarap: el yana uzanmisken, elden zemine inen ince kirmizi cizgi.
	// Hangi el yana uzanmissa o doker (kadeh sol elde, eski ipuclari sag elde olabilir).
	const int32 PourHand = FMath::Abs(Hands[0].Local.Y) > FMath::Abs(Hands[1].Local.Y) ? 0 : 1;
	const bool bStream = bPouring && FMath::Abs(Hands[PourHand].Local.Y) > 38.f;
	PourStream->SetVisibility(bStream);
	if (bStream)
	{
		const FVector Top = Hands[PourHand].Local + FVector(0.f, PourHand == 0 ? -10.f : 10.f, -2.f);
		PourStream->SetRelativeLocation(FVector(Top.X, Top.Y, Top.Z * 0.5f));
		PourStream->SetRelativeScale3D(FVector(0.022f, 0.022f, Top.Z / 100.f));
	}
}

void ASofraGuest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickHands(DeltaSeconds);

	if (NodLeft > 0.f)
	{
		NodLeft -= DeltaSeconds;
	}
	if (bFrozen && !bStaring)
	{
		TickSkeleton(DeltaSeconds);
		return;
	}

	const FVector PivotLocation = HeadPivot->GetComponentLocation();
	FVector Target = PivotLocation + GetActorForwardVector() * 100.f + FVector(0.f, 0.f, -22.f);
	float Speed = RelaxSpeed;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);

	if (bStaring && Camera)
	{
		Target = Camera->GetCameraLocation();
		Speed = StareSpeed;
	}
	else if (NodLeft > 0.f && Camera)
	{
		// Oyuncuya don, basini bir kez indir kaldir.
		const float Alpha = 1.f - NodLeft / NodDuration;
		const float Dip = FMath::Sin(PI * FMath::Clamp((Alpha - 0.3f) / 0.5f, 0.f, 1.f));
		Target = Camera->GetCameraLocation() - FVector(0.f, 0.f, 90.f * Dip);
		Speed = 10.f;
	}
	else if (bBowing)
	{
		// Gozler tabakta, bas iyice onde.
		Target = PivotLocation + GetActorForwardVector() * 40.f + FVector(0.f, 0.f, -70.f);
		Speed = 6.f;
	}
	else if (const AActor* Watch = WatchTarget.Get())
	{
		Target = Watch->GetActorLocation() + FVector(0.f, 0.f, WatchHeight);
		Speed = WatchSpeed;
	}
	else if (bEating)
	{
		// El tabaktayken tabaga bakar, lokma agza giderken basini kaldirir.
		const float Dip = EatPhase < 0.5f ? 1.f : 0.25f;
		Target = PivotLocation + GetActorForwardVector() * 100.f + FVector(0.f, 0.f, -30.f - 55.f * Dip);
		Speed = 4.f;
	}

	const FRotator Desired = (Target - PivotLocation).Rotation();
	const FRotator NewRotation = FMath::RInterpTo(HeadPivot->GetComponentRotation(), Desired, DeltaSeconds, Speed);
	HeadPivot->SetWorldRotation(NewRotation);
	TickSkeleton(DeltaSeconds);
}
