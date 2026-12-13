#include "SofraGuest.h"
#include "SofraCandle.h"
#include "SofraPerf.h"
#include "SofraBodyAnimInstance.h"
#include "SofraDirector.h"
#include "SofraTypes.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Sag omuz (misafire gore); sol icin Y eksi.
	const FVector ShoulderRight(4.f, 17.f, 99.f);
	const float ArmReach = 96.f;
	const float NodDuration = 1.3f;
	const float GestureInSeconds = 0.25f;
	const float GestureOutSeconds = 0.30f;
	const float WeakTapDuration = 0.26f;
	const float StrongTapDuration = 0.36f;

	// Kaftan kolu modeli (Kol_Kirmizi) tek parca: iki segment icin M_Sofra_Body ile yerel Z'den kirpilir.
	// Ust kol mansetsiz ust bolumu (genis ucu omuzda, dar ucu dirsekte), on kol mansetli alt bolumu cizer.
	const float SleeveCuffUnits = 41.f;
	const float UpperClipMin = 0.34f;
	const float ForearmClipMax = 0.58f;

	bool SetupClippedSleeve(UStaticMeshComponent* Comp, bool bRed, const FLinearColor& Tint, float FracMin, float FracMax, float& OutZMin, float& OutZSpan)
	{
		if (!SofraLimbs::SetupSleeve(Comp, bRed, Tint))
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

	/** Kirpilmis kol dilimini StartPt (FracStart) -> EndPt (FracEnd) arasina yerlestirir (+Z StartPt -> EndPt). */
	FTransform ClippedSleeveTransform(const FVector& StartPt, const FVector& EndPt, float WidthCm, float ZMin, float ZSpan, float FracStart, float FracEnd)
	{
		const FVector Delta = EndPt - StartPt;
		const float Len = FMath::Max(static_cast<float>(Delta.Size()), 1.f);
		const FVector AxisZ = Delta / Len;
		const float LocalStart = ZMin + ZSpan * FracStart;
		const float SliceUnits = FMath::Max(ZSpan * (FracEnd - FracStart), 1.f);
		const float ScaleZ = Len / SliceUnits;
		const float Width = WidthCm / SleeveCuffUnits;
		const FVector Origin = StartPt - AxisZ * (LocalStart * ScaleZ);
		return FTransform(FRotationMatrix::MakeFromZ(AxisZ).ToQuat(), Origin, FVector(Width, Width, ScaleZ));
	}

	/** Omuz kapaklari ve dirsekler icin dokuma kaftan kumasi (duz renk yerine kumasi andiran doku ve kabartma). */
	void EnsureKaftanClothTextures(UTexture2D*& OutDiffuse, UTexture2D*& OutNormal)
	{
		static UTexture2D* CachedDiff = nullptr;
		static UTexture2D* CachedNorm = nullptr;
		if (CachedDiff && CachedNorm)
		{
			OutDiffuse = CachedDiff;
			OutNormal = CachedNorm;
			return;
		}
		constexpr int32 Size = 128;
		auto Hash = [](int32 X, int32 Y, int32 Seed) -> float
		{
			uint32 H = static_cast<uint32>(X * 374761393 + Y * 668265263 + Seed * 1442695041);
			H = (H ^ (H >> 13)) * 1274126177u;
			return static_cast<float>((H ^ (H >> 16)) & 0xFFFF) / 65535.f;
		};

		TArray<float> HeightMap;
		HeightMap.SetNum(Size * Size);

		CachedDiff = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		CachedNorm = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		if (!CachedDiff || !CachedNorm || !CachedDiff->GetPlatformData() || !CachedNorm->GetPlatformData())
		{
			CachedDiff = CachedNorm = nullptr;
			OutDiffuse = OutNormal = nullptr;
			return;
		}
		CachedDiff->AddToRoot();
		CachedNorm->AddToRoot();
		CachedDiff->SRGB = true;
		CachedNorm->SRGB = false;
		CachedDiff->AddressX = TA_Wrap;
		CachedDiff->AddressY = TA_Wrap;
		CachedNorm->AddressX = TA_Wrap;
		CachedNorm->AddressY = TA_Wrap;

		FTexture2DMipMap& DiffMip = CachedDiff->GetPlatformData()->Mips[0];
		uint8* DiffPx = static_cast<uint8*>(DiffMip.BulkData.Lock(LOCK_READ_WRITE));
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float U = static_cast<float>(X) / Size;
				const float V = static_cast<float>(Y) / Size;
				// Yumusak yun/keten kaftan dokusu: hafif dikey kivrim tonlamasi ve ince kumas tanecigi (kaba cizgisiz).
				const float Fold = 0.5f + 0.5f * FMath::Sin(U * 2.f * PI * 2.f + 0.4f * FMath::Sin(V * 2.f * PI));
				const float SoftMottle = 0.5f + 0.5f * FMath::Sin(U * 2.f * PI * 3.f + V * 2.f * PI * 2.f) * FMath::Cos(V * 2.f * PI * 3.f);
				const float FineWeave = (((X + Y) & 1) == 0 ? 0.54f : 0.46f);
				const float Grain = Hash(X, Y, 17) - 0.5f;
				const float ThreadVar = (Hash(X / 2, 0, 31) - 0.5f) * 0.04f + (Hash(0, Y / 2, 53) - 0.5f) * 0.04f;

				const float H = 0.50f + (Fold - 0.5f) * 0.22f + (FineWeave - 0.5f) * 0.16f + Grain * 0.14f;
				HeightMap[Y * Size + X] = H;

				// Ortalama parlaklik ~205 (linear ~0.62); Tint ile gercek kaftan rengine oturtulur.
				const float Lum = FMath::Clamp(0.77f + (Fold - 0.5f) * 0.10f + (SoftMottle - 0.5f) * 0.08f + (FineWeave - 0.5f) * 0.06f + Grain * 0.09f + ThreadVar, 0.58f, 0.94f);
				const uint8 R = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Lum * 255.f), 0, 255));
				const uint8 G = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Lum * 0.95f * 255.f), 0, 255));
				const uint8 B = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Lum * 0.92f * 255.f), 0, 255));
				uint8* P = DiffPx + (Y * Size + X) * 4;
				P[0] = B;
				P[1] = G;
				P[2] = R;
				P[3] = 255;
			}
		}
		DiffMip.BulkData.Unlock();
		CachedDiff->UpdateResource();

		FTexture2DMipMap& NormMip = CachedNorm->GetPlatformData()->Mips[0];
		uint8* NormPx = static_cast<uint8*>(NormMip.BulkData.Lock(LOCK_READ_WRITE));
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float HL = HeightMap[Y * Size + ((X - 1 + Size) % Size)];
				const float HR = HeightMap[Y * Size + ((X + 1) % Size)];
				const float HU = HeightMap[((Y - 1 + Size) % Size) * Size + X];
				const float HD = HeightMap[((Y + 1) % Size) * Size + X];
				FVector N((HL - HR) * 0.35f, (HU - HD) * 0.35f, 1.f);
				N.Normalize();
				uint8* P = NormPx + (Y * Size + X) * 4;
				P[0] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.Z * 0.5f + 0.5f) * 255.f), 0, 255));
				P[1] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.Y * 0.5f + 0.5f) * 255.f), 0, 255));
				P[2] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.X * 0.5f + 0.5f) * 255.f), 0, 255));
				P[3] = 255;
			}
		}
		NormMip.BulkData.Unlock();
		CachedNorm->UpdateResource();

		OutDiffuse = CachedDiff;
		OutNormal = CachedNorm;
	}

	bool PaintKaftanCloth(UStaticMeshComponent* Comp, const FLinearColor& ClothColor)
	{
		if (!Comp)
		{
			return false;
		}
		UMaterialInterface* PropMaster = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sofra/Materials/M_Sofra_Prop.M_Sofra_Prop"));
		UTexture2D* Diff = nullptr;
		UTexture2D* Norm = nullptr;
		EnsureKaftanClothTextures(Diff, Norm);
		if (!PropMaster || !Diff || !Norm)
		{
			return false;
		}
		UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(0, PropMaster);
		if (!MID)
		{
			return false;
		}
		// Doku ortalama dogrusal parlakligi ~0.62; hafifce koyu tutularak govde kumasina kaynasir.
		const FLinearColor Tint(ClothColor.R / 0.68f, ClothColor.G / 0.68f, ClothColor.B / 0.68f, 1.f);
		MID->SetTextureParameterValue(TEXT("BaseTex"), Diff);
		MID->SetTextureParameterValue(TEXT("NormalTex"), Norm);
		MID->SetVectorParameterValue(TEXT("Tint"), Tint);
		MID->SetScalarParameterValue(TEXT("Emissive"), 0.f);
		MID->SetScalarParameterValue(TEXT("Roughness"), 0.94f);
		MID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		return true;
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

	SkeletalBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SkeletalBody"));
	SkeletalBody->SetupAttachment(Root);
	SkeletalBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkeletalBody->SetVisibility(false);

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
		UStaticMeshComponent* Cap = MakeChild(Root, FString::Printf(TEXT("ShoulderCap_%s"), Tag), SphereMesh.Object, FVector(-0.5f, 16.0f * Side, 94.5f), FRotator(-6.f, 0.f, -10.f * Side), FVector(0.19f, 0.115f, 0.225f));
		SleeveParts.Add(Cap);
		ShoulderCap[Index] = Cap;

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
	HandBread = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HandBread"));
	HandBread->SetupAttachment(GripRight);
	HandBread->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HandBread->SetCastShadow(false);
	HandBread->SetVisibility(false);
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
	BreathPhase = FMath::FRandRange(0.f, 2.f * PI);
	BreathSpeed = FMath::FRandRange(1.15f, 1.55f);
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
			for (UStaticMeshComponent* Part : SleeveParts)
			{
				if (!PaintKaftanCloth(Part, Cloth))
				{
					SofraGraybox::Paint(Part, Cloth, 0.f, 0.94f);
				}
			}
			for (UStaticMeshComponent* Part : CuffTrimParts) { SofraGraybox::Paint(Part, CuffTrim, 0.f, 0.92f); }
			for (UStaticMeshComponent* Part : SkinParts) { SofraGraybox::Paint(Part, HandSkin, 0.f, 0.78f); }
			// Kaftan kolu modeli: dokudaki kirmizi (0.245, 0.056, 0.052) x Tint = yukaridaki kumas rengi.
			// Ust kol ve on kol ayni modelin kirpilmis iki parcasi; dirsek kuresi eklem boslugunu kapatir.
			const FLinearColor SleeveTint = bElder ? FLinearColor(0.53f, 0.21f, 0.2f) : FLinearColor(0.19f, 0.23f, 0.27f);
			const bool bUpperOk = SetupClippedSleeve(ArmLeft, true, SleeveTint, UpperClipMin, 1.f, SleeveZMin, SleeveZSpan)
				&& SetupClippedSleeve(ArmRight, true, SleeveTint, UpperClipMin, 1.f, SleeveZMin, SleeveZSpan);
			const bool bForearmOk = SetupClippedSleeve(ForearmLeft, true, SleeveTint, 0.f, ForearmClipMax, SleeveZMin, SleeveZSpan)
				&& SetupClippedSleeve(ForearmRight, true, SleeveTint, 0.f, ForearmClipMax, SleeveZMin, SleeveZSpan);
			bSleeveModels = bUpperOk && bForearmOk;
			if (bHandModels && bSleeveModels)
			{
				ForearmLeft->SetVisibility(true, false);
				ForearmRight->SetVisibility(true, false);
				ElbowLeft->SetVisibility(true, false);
				ElbowRight->SetVisibility(true, false);
			}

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
		// Ekmek dalgasinda misafir elinde koparilmis gercek ekmek parcasi (SM_Ekmek).
		bHasBreadModel = SofraModels::Fit(HandBread, TEXT("Ekmek"), SofraModels::EFit::Width, 7.2f, FRotator(18.f, 26.f, -12.f), FVector(5.8f, -0.6f, 0.9f), true) != nullptr;
		if (bHasBreadModel)
		{
			const FVector S = HandBread->GetRelativeScale3D();
			HandBread->SetRelativeScale3D(FVector(S.X * 1.08f, S.Y * 0.74f, S.Z * 0.88f));
		}
		HandBread->SetVisibility(false);

		SetupSkeletalBody();
	}
	SetEatStyle(EatStyle);
	if (Body)
	{
		BodyBaseLoc = Body->GetRelativeLocation();
		BodyBaseScale = Body->GetRelativeScale3D();
		bBodyBaseCaptured = true;
	}
}

void ASofraGuest::SetStaring(bool bInStaring)
{
	bStaring = bInStaring;
}

FVector ASofraGuest::GetHeadLocation() const
{
	return HeadPivot ? HeadPivot->GetComponentLocation() : GetActorLocation() + FVector(0.f, 0.f, 115.f);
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

DEFINE_LOG_CATEGORY_STATIC(LogSofraEat, Log, All);
bool ASofraGuest::bEatSoundsMuted = false;
int32 ASofraGuest::EatSoundCount = 0;
// Masa geneli: son calan yeme seslerinin zamanlari (ayni anda en cok 2).
static TArray<float> GEatSoundTimes;
static bool bGEatLogged = false;

void ASofraGuest::LoadEatSounds()
{
	if (!bEatSoundsLoaded)
	{
		bEatSoundsLoaded = true;
		auto LoadInto = [](TArray<TObjectPtr<USoundBase>>& Pool, const TCHAR* Prefix)
		{
			if (Pool.Num() > 0)
			{
				return;
			}
			for (int32 Index = 1; Index <= 3; ++Index)
			{
				const FString Name = FString::Printf(TEXT("%s%d"), Prefix, Index);
				const FString Package = FString::Printf(TEXT("/Game/Sofra/Audio/%s"), *Name);
				if (FPackageName::DoesPackageExist(Package))
				{
					if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, *Name)))
					{
						Pool.Add(Sound);
					}
				}
			}
		};
		LoadInto(BiteEatSounds, TEXT("S_Guest_Bite_"));
		LoadInto(SpoonEatSounds, TEXT("S_Guest_Spoon_"));

		// Yalnizca yakindan duyulur: yanindaki misafirin agzi, masanin karsisi daha kisik.
		EatAttenuation = NewObject<USoundAttenuation>(this);
		EatAttenuation->Attenuation.bAttenuate = true;
		EatAttenuation->Attenuation.bSpatialize = true;
		EatAttenuation->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
		EatAttenuation->Attenuation.AttenuationShapeExtents = FVector(120.f);
		EatAttenuation->Attenuation.FalloffDistance = 900.f;
		if (!bGEatLogged)
		{
			bGEatLogged = true;
			UE_LOG(LogSofraEat, Log, TEXT("Yeme sesleri: isirma %d/3, kasik %d/3 yuklendi."), BiteEatSounds.Num(), SpoonEatSounds.Num());
		}
	}
}

void ASofraGuest::PlayEatSound()
{
	LoadEatSounds();
	const float Now = GetWorld()->GetTimeSeconds();
	// Sessizlik anlari; misafir basina en az 0.9 sn; masada ayni anda en cok 2 ses (~0.8 sn suruyor).
	if (bEatSoundsMuted || Now - LastEatSoundAt < 0.9f) { return; }
	GEatSoundTimes.RemoveAll([Now](float T) { return Now - T > 0.8f || T > Now; });
	if (GEatSoundTimes.Num() >= 2) { return; }

	// Kasikla yerken corba sesi, digerlerinde (ekmek, et) isirma ve cigneme.
	const TArray<TObjectPtr<USoundBase>>& Pool = EatStyle == ESofraEatStyle::Spoon ? SpoonEatSounds : BiteEatSounds;
	if (Pool.Num() == 0)
	{
		return;
	}
	USoundBase* Sound = Pool[FMath::RandRange(0, Pool.Num() - 1)];
	if (Sound)
	{
		LastEatSoundAt = Now;
		GEatSoundTimes.Add(Now);
		++EatSoundCount;
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetHeadLocation(), FRotator::ZeroRotator, EatVolume, FMath::FRandRange(0.92f, 1.08f), 0.f, EatAttenuation);
	}
}

void ASofraGuest::TickHands(float DeltaSeconds)
{
	const float Time = GetWorld()->GetTimeSeconds();
	// Oyuncuya bakarken ya da yakalaninca eller oldugu yerde kalir.
	const bool bHold = bStaring || (bFrozen && !bFrozenStatue);
	// -SofraOldArms: eski kol hareketi (karsilastirma icin).
	static const bool bOldArms = FParse::Param(FCommandLine::Get(), TEXT("SofraOldArms"));
	if (bEating && !bBowing && !bHold && !bFrozenStatue)
	{
		const float PrevPhase = EatPhase;
		EatPhase = FMath::Frac(EatPhase + DeltaSeconds / EatPeriod);
		// El 0.45'te agza yola cikar, ~0.6'da varir: her lokmada bir kez yeme sesi.
		constexpr float BitePhase = 0.6f;
		const bool bWrapped = EatPhase < PrevPhase;
		const bool bReachedMouth = PrevPhase < BitePhase && (EatPhase >= BitePhase || bWrapped);
		if (bReachedMouth && !Hands[bEatLeft ? 0 : 1].bScripted)
		{
			PlayEatSound();
		}
	}

	// Kol boyunu asan hedefte govde one ve yana egilir (TickBodyAnimation uygular); en cok egilmeyi isteyen el belirler.
	float WantLeanForward = 0.f;
	float WantLeanSide = 0.f;

	UStaticMeshComponent* HandComps[2] = { HandLeft, HandRight };
	UStaticMeshComponent* ArmComps[2] = { ArmLeft, ArmRight };
	UStaticMeshComponent* ForearmComps[2] = { ForearmLeft, ForearmRight };
	UStaticMeshComponent* ElbowComps[2] = { ElbowLeft, ElbowRight };
	USceneComponent* GripComps[2] = { GripLeft, GripRight };
	ON_SCOPE_EXIT
	{
		ReachLeanForward = FMath::Clamp(WantLeanForward, 0.f, 30.f);
		ReachLeanSide = FMath::Clamp(WantLeanSide, -25.f, 25.f);
	};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const bool bRight = Index == 1;
		const float Side = bRight ? 1.f : -1.f;
		FHandState& Hand = Hands[Index];
		FVector Want = Hand.Local;
		float Speed = Hand.Speed;
		float PoseOrientAlpha = 0.f;
		FVector PoseForward = FVector::ForwardVector;
		FVector PoseUp = FVector::UpVector;
		bool bSuppressIdleSway = false;
		float ElderRaisedAlpha = 0.f;

		if (Hand.bScripted)
		{
			Want = Hand.bWorld ? GetActorTransform().InverseTransformPosition(Hand.Target) : Hand.Target;
		}
		else if (bFrozenStatue)
		{
			// Heykel donusu: iki el masada duz ve tamamen hareketsiz.
			Want = FVector(46.f, 15.f * Side, 77.2f);
			Speed = 14.f;
			bSuppressIdleSway = true;
			PoseOrientAlpha = 1.f;
			PoseForward = FVector(0.98f, -0.04f * Side, -0.10f).GetSafeNormal();
			PoseUp = FVector(0.10f, 0.f, 0.995f).GetSafeNormal();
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
				if (bOldArms)
				{
					Want = PoseLocation(bRight, EatPhase < 0.45f ? ESofraHandPose::Plate : ESofraHandPose::Mouth);
				}
				else
				{
					// Insan gibi bir lokma: tabagin ustune gelir, parmaklar inip lokmayi alir, el agza kalkar,
					// cigneme boyunca agizda kalir, sonra tabagin biraz ustune iner (bir sonraki lokmaya hazir).
					const FVector Plate = PoseLocation(bRight, ESofraHandPose::Plate);
					const FVector Mouth = PoseLocation(bRight, ESofraHandPose::Mouth);
					if (EatPhase < 0.14f) { Want = Plate + FVector(-5.f, 0.f, 7.f); }
					else if (EatPhase < 0.30f) { Want = Plate + FVector(0.f, 0.f, -1.f); }
					else if (EatPhase < 0.64f) { Want = Mouth; }
					else if (EatPhase < 0.80f) { Want = Mouth + FVector(1.5f, 0.f, -1.5f); }
					else { Want = FMath::Lerp(Plate, Mouth, 0.3f) + FVector(0.f, 0.f, -3.f); }
				}
			}
			else
			{
				Want = PoseLocation(bRight, ESofraHandPose::Table);
			}

			// Yasli sus eli: sag kol yukari, acik avuc masaya donuk.
			if (bRight && SilenceAlpha > 0.001f)
			{
				const FVector SilencePos = bElder ? FVector(34.f, 24.f, 148.f) : FVector(36.f, 20.f, 132.f);
				Want = FMath::Lerp(Want, SilencePos, SilenceAlpha);
				Speed = 26.f;
				bSuppressIdleSway = true;
				PoseOrientAlpha = SilenceAlpha;
				PoseForward = FVector(0.08f, 0.04f, 0.996f).GetSafeNormal();
				PoseUp = FVector(-0.996f, 0.f, 0.08f).GetSafeNormal();
				ElderRaisedAlpha = FMath::Max(ElderRaisedAlpha, SilenceAlpha);
			}
			else if (GestureAlpha > 0.001f && ActiveGesture != ESofraGesture::None)
			{
				const bool bRaiseThis = (ActiveGesture == ESofraGesture::RaiseLeft && !bRight)
					|| (ActiveGesture == ESofraGesture::RaiseRight && bRight);
				if (bRaiseThis)
				{
					// Yasli uzakta oldugu icin kolu daha yuksek ve acik kaldirir; yan misafirlerde dirsek dogal acida bukulur.
					const FVector RaisePos = bElder
						? FVector(24.f, 38.f * Side, 154.f)
						: FVector(22.f, 30.f * Side, 142.f);
					Want = FMath::Lerp(Want, RaisePos, GestureAlpha);
					Speed = 28.f;
					bSuppressIdleSway = true;
					PoseOrientAlpha = GestureAlpha;
					PoseForward = FVector(0.10f, 0.14f * Side, 0.985f).GetSafeNormal();
					PoseUp = FVector(-0.98f, -0.10f * Side, 0.12f);
					PoseUp = (PoseUp - PoseForward * FVector::DotProduct(PoseUp, PoseForward)).GetSafeNormal();
					ElderRaisedAlpha = FMath::Max(ElderRaisedAlpha, GestureAlpha);
				}
				else if (ActiveGesture == ESofraGesture::BothOnTable)
				{
					// Iki avuc tabagin iki yaninda/onunde masaya duz basar; tabak ve kadehten acik kalir.
					const FVector FlatPos(bElder ? 55.f : 49.f, (bElder ? 27.f : 22.f) * Side, bElder ? 77.5f : 76.8f);
					Want = FMath::Lerp(Want, FlatPos, GestureAlpha);
					Speed = 28.f;
					bSuppressIdleSway = true;
					PoseOrientAlpha = GestureAlpha;
					PoseForward = FVector(0.98f, 0.08f * Side, -0.05f).GetSafeNormal();
					PoseUp = FVector(0.05f, 0.f, 0.998f).GetSafeNormal();
				}
				else if (ActiveGesture == ESofraGesture::Bow)
				{
					// Derin egilmede eller masa kenarina cekilir (govdeye girmesin).
					const FVector BowHand(42.f, 14.f * Side, 77.5f);
					Want = FMath::Lerp(Want, BowHand, GestureAlpha);
					Speed = 22.f;
					bSuppressIdleSway = true;
					PoseOrientAlpha = GestureAlpha;
					PoseForward = FVector(0.96f, -0.06f * Side, -0.18f).GetSafeNormal();
					PoseUp = FVector(0.18f, 0.f, 0.98f).GetSafeNormal();
				}
			}
			else if (TableTap[Index].bActive)
			{
				const FTableTapState& Tap = TableTap[Index];
				const float T = Tap.Elapsed;
				bSuppressIdleSway = true;
				Speed = 52.f;
				if (Tap.bStrong)
				{
					// Guclu vurus: yuksek kalkis (0..0.15), hizli duz inis (0.15..0.22), kisa baski ve toparlanma.
					float Lift = 0.f;
					float ForwardPitch = -0.04f;
					float XPos = 53.f;
					if (T < 0.15f)
					{
						Lift = FMath::SmoothStep(0.f, 1.f, T / 0.15f);
						ForwardPitch = FMath::Lerp(-0.08f, 0.42f, Lift);
						XPos = FMath::Lerp(49.f, 46.f, Lift);
					}
					else if (T < 0.22f)
					{
						const float U = (T - 0.15f) / 0.07f;
						Lift = 1.f - U * U;
						ForwardPitch = FMath::Lerp(0.42f, -0.04f, U);
						XPos = FMath::Lerp(46.f, 52.f, U);
					}
					else if (T < 0.29f)
					{
						Lift = 0.f;
						ForwardPitch = -0.04f;
						XPos = 52.f;
					}
					else
					{
						const float U = FMath::Clamp((T - 0.29f) / 0.07f, 0.f, 1.f);
						Lift = 0.08f * FMath::Sin(PI * U);
						ForwardPitch = FMath::Lerp(-0.04f, -0.14f, U);
						XPos = FMath::Lerp(52.f, 50.f, U);
					}
					Want = FVector(XPos, (bElder ? 25.f : 19.5f) * Side, 76.2f + 26.f * Lift);
					PoseOrientAlpha = 1.f;
					PoseForward = FVector(0.92f, 0.06f * Side, ForwardPitch).GetSafeNormal();
					PoseUp = (FVector::UpVector - PoseForward * FVector::DotProduct(FVector::UpVector, PoseForward)).GetSafeNormal();
				}
				else
				{
					// Zayif vurus: kisa parmak ucu kalkisi (0..0.10), hizli dokunus (0.10..0.17), hafif sekme.
					float Lift = 0.f;
					float ForwardPitch = -0.30f;
					if (T < 0.10f)
					{
						Lift = FMath::SmoothStep(0.f, 1.f, T / 0.10f);
						ForwardPitch = FMath::Lerp(-0.22f, -0.36f, Lift);
					}
					else if (T < 0.17f)
					{
						const float U = (T - 0.10f) / 0.07f;
						Lift = 1.f - U * U;
						ForwardPitch = -0.36f;
					}
					else
					{
						const float U = FMath::Clamp((T - 0.17f) / 0.09f, 0.f, 1.f);
						Lift = 0.22f * FMath::Sin(PI * U);
						ForwardPitch = FMath::Lerp(-0.32f, -0.20f, U);
					}
					Want = FVector(48.f, (bElder ? 20.f : 17.5f) * Side, 76.8f + 9.5f * Lift);
					PoseOrientAlpha = 1.f;
					PoseForward = FVector(0.92f, -0.04f * Side, ForwardPitch).GetSafeNormal();
					PoseUp = (FVector::UpVector - PoseForward * FVector::DotProduct(FVector::UpVector, PoseForward)).GetSafeNormal();
				}
			}
		}

		const FVector Shoulder(ShoulderRight.X, ShoulderRight.Y * Side, ShoulderRight.Z);
		const FVector Stretch = Want - Shoulder;
		{
			// Rahat kol boyu ~58 cm (ust kol + on kol, dirsek bukuk); fazlasi govdeden alinir (omurga ~45 cm).
			constexpr float Comfortable = 58.f;
			constexpr float Torso = 45.f;
			const float Dist = Stretch.Size();
			if (Dist > Comfortable && !bBowing)
			{
				const FVector Over = Stretch / Dist * (Dist - Comfortable);
				WantLeanForward = FMath::Max(WantLeanForward, FMath::RadiansToDegrees(FMath::Atan2(FMath::Max(Over.X, 0.f), Torso)));
				const float SideDeg = FMath::RadiansToDegrees(FMath::Atan2(Over.Y, Torso));
				if (FMath::Abs(SideDeg) > FMath::Abs(WantLeanSide)) { WantLeanSide = SideDeg; }
			}
		}
		if (Stretch.SizeSquared() > FMath::Square(ArmReach))
		{
			Want = Shoulder + Stretch.GetSafeNormal() * ArmReach;
		}
		// Yay modeli titremeyi daha cok sondurur: ayni gorunen genlik icin artirilir.
		const float WobbleGain = bOldArms ? 1.f : 2.f;
		if (Hand.bScripted && Hand.Wobble > 0.f && !bHold)
		{
			Want.Z += Hand.Wobble * WobbleGain * FMath::Sin(Time * 21.f);
			Want.Y += Hand.Wobble * WobbleGain * 0.6f * FMath::Sin(Time * 17.f + 1.f);
		}

		if (bOldArms || bSuppressIdleSway || Hand.bScripted)
		{
			// Jest, masaya vurus, sus eli ve heykel pozlari kendi zamanlamasiyla gelir (0.25 sn'de poz, 0.26/0.36 sn
			// vurus) ve yonetmenin surdugu eller (tuz, kadeh: oynanis zamanlamasi buna bagli): yay modeli bunlari
			// geciktirmesin, eski dogrudan izleme kullanilir. Yay yalniz kendi yeme/uzanma hareketinde.
			Hand.Local = FMath::VInterpTo(Hand.Local, Want, DeltaSeconds, Speed);
			Hand.Vel = FVector::ZeroVector;
		}
		else if (bHold)
		{
			Hand.Vel = FVector::ZeroVector;
		}
		else
		{
			// Kritik sonumlu yay: el yavas kalkar, hizlanir, hedefe yumusakca oturur (insan uzanmasinin
			// can egrisi hizi). Hizli izleyen eller (tuz, kadeh, bilek) daha sert yayla geride kalmaz.
			const float W = Speed * (Speed >= 12.f ? 2.f : 1.45f);
			// Kararlilik: uzun karede (yukleme takilmasi) adim basina W*Dt <= 0.25 kalsin, yoksa yay patlar.
			const float StepTime = FMath::Min(DeltaSeconds, 0.1f);
			const int32 Steps = FMath::Clamp(FMath::CeilToInt(StepTime * W / 0.25f), 1, 64);
			const float Dt = StepTime / Steps;
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const FVector Accel = (Want - Hand.Local) * (W * W) - Hand.Vel * (2.f * W);
				Hand.Vel += Accel * Dt;
				Hand.Local += Hand.Vel * Dt;
			}
			if (Hand.Local.ContainsNaN() || Hand.Vel.ContainsNaN())
			{
				Hand.Local = Want;
				Hand.Vel = FVector::ZeroVector;
			}
		}
		// Masada bir yerden bir yere giderken el dumduz kaymaz, kavis cizerek kalkar (yalniz kendi hareketinde;
		// esya tasiyan ya da izleyen el esyadan ayrilmasin).
		{
			const float Horizontal = FVector2D(Hand.Vel.X, Hand.Vel.Y).Size();
			const float WantLift = (!bOldArms && !Hand.bScripted && !bHold) ? FMath::Clamp(Horizontal * 0.045f, 0.f, 6.f) : 0.f;
			Hand.Lift = FMath::FInterpTo(Hand.Lift, WantLift, DeltaSeconds, 8.f);
		}
		const bool bEatSide = bEating && bRight != bEatLeft;
		if (bHandModels)
		{
			// Gercek el: avuc ortasi Hand.Local'de. Masada bekleyen el nefesle hafifce oynar.
			const bool bIdle = !Hand.bScripted && !bHold && !bSuppressIdleSway && !(bEatSide && !bBowing);
			FVector Show = Hand.Local + FVector(0.f, 0.f, Hand.Lift);
			if (bIdle)
			{
				Show.Z += 0.35f * FMath::Sin(Time * 1.3f + EatPeriod * 3.f + Index * 1.7f);
			}
			const bool bMouthPhase = bOldArms ? EatPhase >= 0.45f : (EatPhase >= 0.36f && EatPhase < 0.84f);
			const bool bMouth = !Hand.bScripted && !bHold && !bBowing && bEatSide && bMouthPhase;
			const FVector ArmDir = Show - Shoulder;
			FVector Forward = FVector(ArmDir.X, ArmDir.Y, ArmDir.Z * 0.3f).GetSafeNormal();
			// Agza giderken parmaklar yukari ve ice, masada gevsek ve hafif asagi.
			Forward = (Forward + (bMouth ? FVector(0.f, bRight ? -0.35f : 0.35f, 0.5f) : FVector(0.f, 0.f, -0.25f))).GetSafeNormal();
			const float WantRoll = bMouth ? 78.f : (Hand.bScripted ? 55.f : (bBowing ? 10.f : (bEatSide ? 32.f : 18.f)));
			Hand.Roll = FMath::FInterpTo(Hand.Roll, WantRoll, DeltaSeconds, 5.f);
			FVector HandUpVec = SofraLimbs::HandUp(bRight, Forward, Hand.Roll);
			if (PoseOrientAlpha > 0.001f)
			{
				Forward = FMath::Lerp(Forward, PoseForward, PoseOrientAlpha).GetSafeNormal();
				HandUpVec = FMath::Lerp(HandUpVec, PoseUp, PoseOrientAlpha);
				HandUpVec = (HandUpVec - Forward * FVector::DotProduct(HandUpVec, Forward)).GetSafeNormal();
			}
			const float HandLen = (bElder && ElderRaisedAlpha > 0.01f) ? FMath::Lerp(18.f, 20.5f, ElderRaisedAlpha) : 18.f;
			const FTransform HandXf = SofraLimbs::HandTransform(bRight, Show, Forward, HandUpVec, HandLen);
			HandComps[Index]->SetRelativeTransform(HandXf);
			if (bElder)
			{
				const float WantGlow = FMath::Lerp(0.05f, 0.16f, ElderRaisedAlpha);
				if (FMath::Abs(WantGlow - LastElderHandGlow[Index]) > 0.004f)
				{
					LastElderHandGlow[Index] = WantGlow;
					if (UMaterialInstanceDynamic* HandMat = Cast<UMaterialInstanceDynamic>(HandComps[Index]->GetMaterial(0)))
					{
						HandMat->SetScalarParameterValue(TEXT("Emissive"), WantGlow);
					}
				}
			}
			// Lokma ve kasik bu cerceveye baglidir: avuc ortasi, parmak yonu (yuvarlanma yok, kasik duz kalir).
			const FRotator GripRot = Forward.Rotation();
			GripComps[Index]->SetRelativeLocationAndRotation(Show, FRotator(FMath::Clamp(GripRot.Pitch * 0.45f, -25.f, 25.f), GripRot.Yaw, 0.f));

			// Gercek kol modeli: iki kemikli IK (omuz -> dirsek -> bilek); sabit parca boylari, dirsek disa ve asagi.
			const FVector WristAt = SofraLimbs::Wrist(bRight, HandXf) + Forward * 1.5f;
			if (bSleeveModels)
			{
				constexpr float UpperLen = 34.5f;
				constexpr float ForearmLen = 32.5f;
				constexpr float MaxLen = UpperLen + ForearmLen;
				constexpr float MaxStretch = 1.08f;

				// Omuz baslangici ShoulderCap icinde; iskelet varsa animasyonlu omuzu izler, uzak uzanmalarda en fazla 6 cm one kayar.
				FVector DrawShoulder = GetAnimatedShoulder(bRight);
				// El omuz hizasini gecince omuz biraz kalkar (kadeh, el sallama); el uzaklastikca omuz one gelir.
				const float Above01 = FMath::Clamp((WristAt.Z - DrawShoulder.Z) / 25.f, 0.f, 1.f);
				const float Reach01 = FMath::Clamp((FVector::Dist(WristAt, DrawShoulder) - 40.f) / 25.f, 0.f, 1.f);
				if (!bOldArms)
				{
					DrawShoulder += FVector(2.f * Reach01, 0.f, 2.5f * Above01);
				}
				FVector Delta = WristAt - DrawShoulder;
				float Dist = FMath::Max(static_cast<float>(Delta.Size()), 1.f);
				const FVector BaseDir = Delta / Dist;
				if (Dist > MaxLen * MaxStretch)
				{
					const float Protract = FMath::Min(Dist - MaxLen * MaxStretch, 6.f);
					DrawShoulder += BaseDir * Protract;
					Delta = WristAt - DrawShoulder;
					Dist = FMath::Max(static_cast<float>(Delta.Size()), 1.f);
				}
				const FVector Dir = Delta / Dist;
				// Normal uzanmalarda en fazla %8 esner; hedef daha uzaksa el kopmasin diye kol duz uzanir.
				const float RawScale = Dist > MaxLen * 0.985f ? Dist / (MaxLen * 0.985f) : 1.f;
				const float FinalScale = (Dist > MaxLen * MaxStretch) ? (Dist / MaxLen) : FMath::Min(RawScale, MaxStretch);
				const float L1 = UpperLen * FinalScale;
				const float L2 = ForearmLen * FinalScale;
				const float ClampedDist = FMath::Clamp(Dist, FMath::Abs(L1 - L2) + 0.5f, L1 + L2);
				const float Along = (L1 * L1 + ClampedDist * ClampedDist - L2 * L2) / (2.f * ClampedDist);
				const float Bend = FMath::Sqrt(FMath::Max(L1 * L1 - Along * Along, 0.f));

				// Dirsek yonu: masada disa ve asagi; el yuze ve omuz hizasina gelince dirsek one-asagi ve biraz disa,
				// el yukari kalkinca daha cok disa acilir (insan kolu dirsegi kendiliginden boyle tasir).
				const float Up01 = FMath::Clamp((WristAt.Z - DrawShoulder.Z + 15.f) / 30.f, 0.f, 1.f);
				const float Near01 = FMath::Clamp(1.f - (FVector::Dist2D(WristAt, DrawShoulder) - 15.f) / 35.f, 0.f, 1.f);
				const FVector PoleHint = bOldArms ? FVector(-0.22f, 0.52f * Side, -0.82f)
					: FVector(-0.22f + 0.32f * Near01, (0.52f + 0.3f * Up01) * Side, -0.82f + 0.22f * Up01);
				FVector PoleDir = PoleHint - Dir * FVector::DotProduct(PoleHint, Dir);
				if (!PoleDir.Normalize())
				{
					PoleDir = FVector(0.f, Side, -1.f).GetSafeNormal();
				}
				FVector Elbow = DrawShoulder + Dir * Along + PoleDir * Bend;
				if (NudgeLeft > 0.f && bRight == (NudgeSide > 0.f))
				{
					const float T = 1.f - FMath::Clamp(NudgeLeft / 0.6f, 0.f, 1.f);
					Elbow.Y += NudgeSide * 8.f * FMath::Sin(PI * FMath::Pow(T, 0.7f));
				}

				// Ust kolun genis ucu omuz kapagina gomulur, dar ucu dirsekte on kolla bindirilir; kucuk kure eklemi kapatir.
				const FVector UpperDir = (Elbow - DrawShoulder).GetSafeNormal();
				const FVector ForearmDir = (WristAt - Elbow).GetSafeNormal();
				const FVector ShoulderStart = DrawShoulder - UpperDir * 4.0f;
				const FVector UpperEnd = Elbow + UpperDir * 3.2f;
				const FVector ForearmStart = Elbow - ForearmDir * 3.2f;

				ArmComps[Index]->SetRelativeTransform(ClippedSleeveTransform(ShoulderStart, UpperEnd, 14.5f, SleeveZMin, SleeveZSpan, UpperClipMin, 1.f));
				ForearmComps[Index]->SetRelativeTransform(ClippedSleeveTransform(WristAt, ForearmStart, 11.2f, SleeveZMin, SleeveZSpan, 0.f, ForearmClipMax));
				ElbowComps[Index]->SetRelativeLocation(Elbow);
				ElbowComps[Index]->SetRelativeScale3D(FVector(0.078f));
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
	if (bForceHandBread)
	{
		bShowProp = true;
	}
	// Kasik modeli yeme elini izler (yalanci, el degisimi): gorunus ayni, yalniz bagli oldugu el degisir.
	USceneComponent* EatComp = bEatLeft ? GripLeft.Get() : GripRight.Get();
	if (EatComp && HandSpoon->GetAttachParent() != EatComp)
	{
		HandSpoon->AttachToComponent(EatComp, FAttachmentTransformRules::KeepRelativeTransform);
	}
	if (EatComp && HandBread && HandBread->GetAttachParent() != EatComp)
	{
		HandBread->AttachToComponent(EatComp, FAttachmentTransformRules::KeepRelativeTransform);
	}
	if (EatComp && HandProp->GetAttachParent() != EatComp)
	{
		HandProp->AttachToComponent(EatComp, FAttachmentTransformRules::KeepRelativeTransform);
	}
	const bool bShowSpoon = bShowProp && EatStyle == ESofraEatStyle::Spoon && bHasSpoonModel;
	const ASofraDirector* ActiveDir = GetWorld() ? ASofraDirector::Get(this) : nullptr;
	const bool bBreadService = !ActiveDir || ActiveDir->GetService() == ESofraService::Bread || ActiveDir->GetService() == ESofraService::Goblet;
	const bool bShowBread = bShowProp && EatStyle == ESofraEatStyle::Bread && bBreadService && bHasBreadModel;
	HandSpoon->SetVisibility(bShowSpoon);
	if (HandBread) { HandBread->SetVisibility(bShowBread); }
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
	HandProp->SetVisibility(bShowProp && !bShowSpoon && !bShowBread);
	if (bShowProp && !bShowSpoon && !bShowBread)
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
	TickGestureTimers(DeltaSeconds);
	TickBodyAnimation(DeltaSeconds);
	TickHands(DeltaSeconds);

	// Yalnizca statik govde cok hafif nefesle inip kalkar; iskelet varken animasyon surer.
	if (!bHasSkeletalBody && Body && bBodyBaseCaptured && !bFrozen && GetWorld())
	{
		const float Breath = FMath::Sin(GetWorld()->GetTimeSeconds() * BreathSpeed + BreathPhase);
		Body->SetRelativeLocation(BodyBaseLoc + FVector(0.f, 0.f, Breath * 0.42f));
		Body->SetRelativeScale3D(BodyBaseScale * FVector(1.f + Breath * 0.007f, 1.f + Breath * 0.005f, 1.f));
	}

	if (bBreakerDarken && GetWorld())
	{
		if (const ASofraDirector* ActiveDir = ASofraDirector::Get(this); ActiveDir && ActiveDir->GetService() != ESofraService::Bread)
		{
			SetBreakerDarken(false);
		}
	}

	if (NodLeft > 0.f)
	{
		NodLeft -= DeltaSeconds;
	}
	if (bFrozen && !bStaring && !bFrozenStatue)
	{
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
	else if (bFrozenStatue)
	{
		// Heykel donusu: bas one egik ve tamamen hareketsiz (yaka ustunde dogal aci).
		Target = PivotLocation + GetActorForwardVector() * 44.f + FVector(0.f, 0.f, -76.f);
		Speed = 12.f;
	}
	else if (ActiveGesture == ESofraGesture::Bow && GestureAlpha > 0.01f)
	{
		// Dua bas egmesi: normal egik durustan ve heykel donusundan belirgin sekilde daha derin.
		const FVector DeepTarget = bElder
			? (PivotLocation + GetActorForwardVector() * 20.f + FVector(0.f, 0.f, -106.f))
			: (PivotLocation + GetActorForwardVector() * 32.f + FVector(0.f, 0.f, -96.f));
		Target = FMath::Lerp(Target, DeepTarget, GestureAlpha);
		Speed = 14.f;
	}
	else if (NodLeft > 0.f && Camera)
	{
		// Oyuncuya don, basini bir kez indir kaldir.
		const float Alpha = 1.f - NodLeft / NodDuration;
		const float Dip = FMath::Sin(PI * FMath::Clamp((Alpha - 0.3f) / 0.5f, 0.f, 1.f));
		Target = Camera->GetCameraLocation() - FVector(0.f, 0.f, 90.f * Dip);
		Speed = 10.f;
	}
	else if (bDeepBow)
	{
		// Kurali bozan misafir: bas herkesinkinden daha asagi egilir, eller masada kalir.
		Target = PivotLocation + GetActorForwardVector() * 26.f + FVector(0.f, 0.f, -96.f);
		Speed = 4.2f;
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
	else if (ActiveGesture == ESofraGesture::BothOnTable && GestureAlpha > 0.01f)
	{
		Target.Z -= 24.f * GestureAlpha;
		Speed = FMath::Max(Speed, 10.f);
	}

	FRotator Desired = (Target - PivotLocation).Rotation();
	if (GlanceLeft > 0.f && !bStaring && !bBowing && !bFrozen) { ApplyGlanceToHead(Desired, Speed); }
	const FRotator NewRotation = FMath::RInterpTo(HeadPivot->GetComponentRotation(), Desired, DeltaSeconds, Speed);
	HeadPivot->SetWorldRotation(NewRotation);
}

namespace
{
	static struct FLogCategorySofraGuestAnim : public FLogCategory<ELogVerbosity::Log, ELogVerbosity::All>
	{
		FLogCategorySofraGuestAnim() : FLogCategory(TEXT("LogSofra")) {}
	} LogSofraGuestAnim;

	FName ResolveGuestBone(const USkeletalMeshComponent* Comp, const TCHAR* Prefixed, const TCHAR* Short)
	{
		if (!Comp) { return NAME_None; }
		if (Comp->GetBoneIndex(FName(Prefixed)) != INDEX_NONE) { return FName(Prefixed); }
		if (Comp->GetBoneIndex(FName(Short)) != INDEX_NONE) { return FName(Short); }
		return NAME_None;
	}
}

void ASofraGuest::SetupSkeletalBody()
{
	if (!SkeletalBody)
	{
		return;
	}

	const TCHAR* MeshPkg = TEXT("/Game/Sofra/Characters/Anim/SK_Misafir_Govde");
	const TCHAR* IdlePkg = TEXT("/Game/Sofra/Characters/Anim/A_Sit_Idle_Table");
	const TCHAR* BowPkg = TEXT("/Game/Sofra/Characters/Anim/A_Sit_Bow");

	USkeletalMesh* SkelMesh = FPackageName::DoesPackageExist(MeshPkg)
		? LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Sofra/Characters/Anim/SK_Misafir_Govde.SK_Misafir_Govde"))
		: nullptr;
	AnimSitIdle = FPackageName::DoesPackageExist(IdlePkg)
		? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Sofra/Characters/Anim/A_Sit_Idle_Table.A_Sit_Idle_Table"))
		: nullptr;
	AnimSitBow = FPackageName::DoesPackageExist(BowPkg)
		? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Sofra/Characters/Anim/A_Sit_Bow.A_Sit_Bow"))
		: nullptr;

	static bool bLoggedGuestAnim = false;
	if (!SkelMesh || !AnimSitIdle || !AnimSitBow || SofraPerf::NoSkel())
	{
		bHasSkeletalBody = false;
		SkeletalBody->SetVisibility(false);
		if (!bLoggedGuestAnim)
		{
			bLoggedGuestAnim = true;
			UE_LOG(LogSofraGuestAnim, Log, TEXT("Misafir iskelet: yok, statik govde"));
		}
		return;
	}

	bHasSkeletalBody = true;
	Body->SetVisibility(false);

	SkeletalBody->SetSkeletalMeshAsset(SkelMesh);
	SkeletalBody->SetVisibility(true);
	SkeletalBody->SetCastShadow(true);
	SkeletalBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// A_Sit_Idle_Table sandalyeye otursun (oturak hasiri dizlerden cikmasin), boyun HeadPivot altinda bulussun.
	SkelBodyBaseLoc = FVector(-1.0f, 0.f, 1.0f);
	SkeletalBody->SetRelativeLocation(SkelBodyBaseLoc);
	SkeletalBody->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	SkeletalBody->SetRelativeScale3D(FVector(0.96f));

	// Kumas rengi: statik govdeyle ayni (yasli kirmizi, misafirler koyu).
	if (UMaterialInstanceDynamic* SkelMat = SkeletalBody->CreateDynamicMaterialInstance(0))
	{
		SkelMat->SetVectorParameterValue(TEXT("Tint"), bElder ? FLinearColor(1.0f, 0.32f, 0.3f) : FLinearColor(0.36f, 0.34f, 0.4f));
		SkelMat->SetScalarParameterValue(TEXT("Roughness"), 0.88f);
		SkelMat->SetScalarParameterValue(TEXT("Emissive"), 0.f);
	}

	SkeletalBody->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	SkeletalBody->SetAnimInstanceClass(USofraBodyAnimInstance::StaticClass());
	SkeletalBody->InitAnim(true);
	if (USofraBodyAnimInstance* AnimInst = Cast<USofraBodyAnimInstance>(SkeletalBody->GetAnimInstance()))
	{
		AnimInst->Configure(AnimSitIdle, AnimSitBow, 3.0f, FMath::FRand());
		AnimInst->SetBlendState(bBowing ? 1.f : 0.f, 1.f, 1.f);
	}

	BoneNeck = ResolveGuestBone(SkeletalBody, TEXT("mixamorig:Neck"), TEXT("Neck"));
	BoneShoulderL = ResolveGuestBone(SkeletalBody, TEXT("mixamorig:LeftShoulder"), TEXT("LeftShoulder"));
	BoneShoulderR = ResolveGuestBone(SkeletalBody, TEXT("mixamorig:RightShoulder"), TEXT("RightShoulder"));
	BoneArmL = ResolveGuestBone(SkeletalBody, TEXT("mixamorig:LeftArm"), TEXT("LeftArm"));
	BoneArmR = ResolveGuestBone(SkeletalBody, TEXT("mixamorig:RightArm"), TEXT("RightArm"));
	if (HeadPivot)
	{
		HeadPivotBaseLoc = HeadPivot->GetRelativeLocation();
	}

	if (!bLoggedGuestAnim)
	{
		bLoggedGuestAnim = true;
		UE_LOG(LogSofraGuestAnim, Log, TEXT("Misafir iskelet: yuklendi (kemik=%d, neck=%s, armL=%s)"),
			SkeletalBody->GetNumBones(), *BoneNeck.ToString(), *BoneArmL.ToString());
	}
}

FVector ASofraGuest::GetAnimatedShoulder(bool bRight) const
{
	if (bHasSkeletalBody)
	{
		return LiveShoulder[bRight ? 1 : 0];
	}
	return FVector(0.f, bRight ? 16.0f : -16.0f, 95.0f);
}

void ASofraGuest::PlayNudge()
{
	NudgeLeft = 0.6f;
	NudgeSide = 1.f;
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const float Dot = FVector::DotProduct(Camera->GetCameraLocation() - GetActorLocation(), GetActorRightVector());
		NudgeSide = Dot >= 0.f ? 1.f : -1.f;
	}
}

void ASofraGuest::PlayGlance(bool bRightSide)
{
	if (bFrozen)
	{
		return;
	}
	GlanceLeft = 0.5f;
	GlanceSide = bRightSide ? 1.f : -1.f;
}

void ASofraGuest::ApplyGlanceToHead(FRotator& Desired, float& Speed) const
{
	const float T = 1.f - FMath::Clamp(GlanceLeft / 0.5f, 0.f, 1.f);
	const float Alpha = FMath::Sin(PI * T);
	Desired.Yaw += GlanceSide * 32.f * Alpha;
	Speed = FMath::Max(Speed, 14.f);
}

void ASofraGuest::TickBodyAnimation(float DeltaSeconds)
{
	float NudgePush = 0.f;
	if (NudgeLeft > 0.f)
	{
		NudgeLeft = FMath::Max(NudgeLeft - DeltaSeconds, 0.f);
		const float T = 1.f - FMath::Clamp(NudgeLeft / 0.6f, 0.f, 1.f);
		NudgePush = FMath::Sin(PI * FMath::Pow(T, 0.7f));
	}

	float GlanceAlpha = 0.f;
	if (GlanceLeft > 0.f)
	{
		GlanceLeft = FMath::Max(GlanceLeft - DeltaSeconds, 0.f);
		const float T = 1.f - FMath::Clamp(GlanceLeft / 0.5f, 0.f, 1.f);
		GlanceAlpha = FMath::Sin(PI * T);
	}

	if (!bHasSkeletalBody || !SkeletalBody)
	{
		if (Body && bBodyBaseCaptured && NudgePush > 0.f)
		{
			Body->SetRelativeLocation(BodyBaseLoc + FVector(0.f, NudgeSide * 5.f * NudgePush, 0.f));
		}
		return;
	}

	SkeletalBody->SetRelativeLocation(SkelBodyBaseLoc + FVector(0.f, NudgeSide * 5.5f * NudgePush, 0.f));
	// +X ileri bakan aktorde iskelet -90 yaw ile durur; oyuncuya dogru yana egilme icin pitch/roll uygulanir.
	SkeletalBody->SetRelativeRotation(FRotator(NudgeSide * 6.f * NudgePush, -90.f, 0.f));

	SofraPerf::TickShadowCache(this, SkeletalBody);
	const float Rate = bFrozen ? 0.f : 1.f;
	float GestureSpineLean = 0.f;
	if (bFrozenStatue)
	{
		GestureSpineLean = 6.f;
	}
	else if (ActiveGesture == ESofraGesture::Bow && GestureAlpha > 0.001f)
	{
		GestureSpineLean = (bElder ? 26.f : 20.f) * GestureAlpha;
	}
	else if (ActiveGesture == ESofraGesture::BothOnTable && GestureAlpha > 0.001f)
	{
		GestureSpineLean = (bElder ? 16.f : 13.f) * GestureAlpha;
	}
	else if (TapBodyDip > 0.001f)
	{
		GestureSpineLean = 6.f * TapBodyDip;
	}
	const float WantBowAlpha = (bBowing || bDeepBow || bFrozenStatue) ? 1.f : ((ActiveGesture == ESofraGesture::Bow) ? GestureAlpha : 0.f);
	if (USofraBodyAnimInstance* AnimInst = Cast<USofraBodyAnimInstance>(SkeletalBody->GetAnimInstance()))
	{
		AnimInst->SetBlendState(WantBowAlpha, Rate, Rate);
		// Jest egilmesi (Gemini) hizli izlenir; uzak hedefe uzanma egilmesi (Enes) yavas. Ikisinden buyugu.
		if (GestureSpineLean > ReachLeanForward)
		{
			AnimInst->SetSpineLean(GestureSpineLean, 0.f, 14.f);
		}
		else
		{
			AnimInst->SetSpineLean(ReachLeanForward, ReachLeanSide, 4.f);
		}
		AnimInst->SetSpineYaw(bFrozen ? 0.f : (GlanceSide * 20.f * GlanceAlpha), 16.f);
	}

	const FTransform SkelRel = SkeletalBody->GetRelativeTransform();
	auto BoneLocal = [&](FName Bone, const FVector& Fallback) -> FVector
	{
		if (Bone == NAME_None) { return Fallback; }
		const FVector CompPos = SkeletalBody->GetBoneLocation(Bone, EBoneSpaces::ComponentSpace);
		return SkelRel.TransformPosition(CompPos);
	};

	const FVector NeckPos = BoneLocal(BoneNeck, HeadPivotBaseLoc);
	if (HeadPivot)
	{
		// Kafa donusu kodda kalir; yalnizca boyun noktasi iskeletin hafif nefes ve egilme hareketini izler.
		// Uzanirken egilen govdeyi izlemek icin sinirlar egilme kadar acilir.
		const float LeanX = ReachLeanForward * 0.8f;
		const float LeanY = FMath::Abs(ReachLeanSide) * 0.8f;
		const FVector TargetHeadLoc(
			FMath::Clamp(NeckPos.X, -8.f, 12.f + LeanX),
			FMath::Clamp(NeckPos.Y, -6.f - LeanY, 6.f + LeanY),
			FMath::Clamp(NeckPos.Z - 0.5f, 98.f - ReachLeanForward * 0.4f, 114.f));
		HeadPivot->SetRelativeLocation(FMath::VInterpTo(HeadPivot->GetRelativeLocation(), TargetHeadLoc, DeltaSeconds, 10.f));
	}

	// Omuz noktasi: Shoulder ile Arm kemigi arasindaki omuz yuvasi (kaftan kollari govdeden kopmasin).
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const bool bRight = Index == 1;
		const float Side = bRight ? 1.f : -1.f;
		const FName ArmBone = bRight ? BoneArmR : BoneArmL;
		const FName ShBone = bRight ? BoneShoulderR : BoneShoulderL;
		const FVector Fallback(0.f, 16.0f * Side, 95.0f);
		FVector ArmPos = BoneLocal(ArmBone, Fallback);
		const FVector ShPos = BoneLocal(ShBone, FVector(0.f, 6.f * Side, 98.f));
		// Arm kemigi omuz dis kenarinda; %82 Arm + %18 Shoulder ile kol yuvasi icinde merkezlenir.
		FVector Socket = FMath::Lerp(ShPos, ArmPos, 0.82f);
		const float LeanX = ReachLeanForward * 0.8f;
		const float LeanY = FMath::Abs(ReachLeanSide) * 0.8f;
		Socket.X = FMath::Clamp(Socket.X + 1.5f, -8.f, 12.f + LeanX);
		Socket.Y = FMath::Clamp(Socket.Y, (bRight ? 12.f : -20.f) - LeanY, (bRight ? 20.f : -12.f) + LeanY);
		Socket.Z = FMath::Clamp(Socket.Z - 3.0f, 86.f - ReachLeanForward * 0.4f, 104.f);
		if (NudgePush > 0.f && bRight == (NudgeSide > 0.f))
		{
			Socket.Y += NudgeSide * 6.5f * NudgePush;
			Socket.Z += 1.5f * NudgePush;
		}
		LiveShoulder[Index] = Socket;

		if (UStaticMeshComponent* Cap = ShoulderCap[Index].Get())
		{
			Cap->SetRelativeLocation(Socket + FVector(-1.5f, 0.f, 1.0f));
		}
	}
}

void ASofraGuest::SetDeepBow(bool bInDeepBow)
{
	bDeepBow = bInDeepBow;
}

void ASofraGuest::SetShowHandBread(bool bInShow)
{
	bForceHandBread = bInShow;
	if (!HandBread) { return; }
	if (!bHandBreadBaseSaved)
	{
		HandBreadBaseLoc = HandBread->GetRelativeLocation();
		HandBreadBaseScale = HandBread->GetRelativeScale3D();
		bHandBreadBaseSaved = true;
	}
	if (bInShow)
	{
		// Kurali bozan el havadayken koparilmis ekmek parcasi kameradan acikca okunsun.
		HandBread->SetRelativeLocation(HandBreadBaseLoc + FVector(1.8f, 0.f, 2.6f));
		HandBread->SetRelativeScale3D(HandBreadBaseScale * 1.55f);
	}
	else
	{
		HandBread->SetRelativeLocation(HandBreadBaseLoc);
		HandBread->SetRelativeScale3D(HandBreadBaseScale);
	}
}

void ASofraGuest::SetBreakerDarken(bool bInDarken)
{
	if (bBreakerDarken == bInDarken)
	{
		return;
	}
	bBreakerDarken = bInDarken;
	if (!bInDarken)
	{
		for (const TPair<TWeakObjectPtr<UMaterialInstanceDynamic>, FLinearColor>& Entry : BreakerSavedTints)
		{
			if (UMaterialInstanceDynamic* MID = Entry.Key.Get())
			{
				MID->SetVectorParameterValue(TEXT("Tint"), Entry.Value);
			}
		}
		BreakerSavedTints.Reset();
		return;
	}

	BreakerSavedTints.Reset();
	auto DarkenComp = [this](UMeshComponent* Comp, float Factor)
	{
		if (!Comp) { return; }
		const int32 MatCount = Comp->GetNumMaterials();
		for (int32 Slot = 0; Slot < MatCount; ++Slot)
		{
			if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(Slot)))
			{
				FLinearColor Cur(1.f, 1.f, 1.f, 1.f);
				if (MID->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Tint")), Cur))
				{
					BreakerSavedTints.Emplace(MID, Cur);
					MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Cur.R * Factor, Cur.G * Factor, Cur.B * Factor, Cur.A));
				}
			}
		}
	};
	constexpr float DarkFactor = 0.32f;
	DarkenComp(SkeletalBody, DarkFactor);
	DarkenComp(Body, DarkFactor);
	DarkenComp(Head, DarkFactor);
	DarkenComp(Mask, DarkFactor);
	DarkenComp(ArmLeft, DarkFactor);
	DarkenComp(ArmRight, DarkFactor);
	DarkenComp(ForearmLeft, DarkFactor);
	DarkenComp(ForearmRight, DarkFactor);
	DarkenComp(HandLeft, DarkFactor);
	DarkenComp(HandRight, DarkFactor);
	for (UStaticMeshComponent* Part : SleeveParts) { DarkenComp(Part, DarkFactor); }
}

void ASofraGuest::SetFrozen(bool bInFrozen)
{
	bFrozen = bInFrozen;
	if (bInFrozen)
	{
		GlanceLeft = 0.f;
		// Yemek yerken yakalanan misafir mevcut davranisi korur (kasik havada donar);
		// yemiyorsa heykel pozu (bas egik, eller masada duz ve hareketsiz).
		bFrozenStatue = !bEating;
		FrozenSettleTime = 0.f;
		if (bFrozenStatue)
		{
			ActiveGesture = ESofraGesture::None;
			GestureElapsed = 0.f;
			GestureHold = 0.f;
			GestureAlpha = 0.f;
			bSilenceHand = false;
			SilenceAlpha = 0.f;
			TableTap[0].bActive = false;
			TableTap[1].bActive = false;
			TapBodyDip = 0.f;
		}
	}
	else
	{
		bFrozenStatue = false;
		FrozenSettleTime = 0.f;
	}
}

void ASofraGuest::PlayGesture(ESofraGesture G, float HoldSeconds)
{
	if (G == ESofraGesture::None)
	{
		ActiveGesture = ESofraGesture::None;
		GestureElapsed = 0.f;
		GestureHold = 0.f;
		GestureAlpha = 0.f;
		return;
	}
	if (bFrozen)
	{
		return;
	}
	ActiveGesture = G;
	GestureHold = FMath::Max(HoldSeconds, 0.f);
	GestureElapsed = 0.f;
	TableTap[0].bActive = false;
	TableTap[1].bActive = false;
}

void ASofraGuest::PlayTableTap(bool bLeftHand, bool bStrong)
{
	if (bFrozen)
	{
		return;
	}
	const int32 Idx = bLeftHand ? 0 : 1;
	TableTap[Idx].bActive = true;
	TableTap[Idx].bStrong = bStrong;
	TableTap[Idx].bHitTriggered = false;
	TableTap[Idx].Elapsed = 0.f;
	TableTap[Idx].Duration = bStrong ? StrongTapDuration : WeakTapDuration;
}

void ASofraGuest::SetSilenceHand(bool bRaised)
{
	bSilenceHand = bRaised;
	if (bRaised)
	{
		TableTap[1].bActive = false;
	}
}

void ASofraGuest::TriggerTapCandleFlicker()
{
	if (!GetWorld())
	{
		return;
	}
	// Guclu masa vurusunda en yakin yanik masa mumunun alevini kisa sure titret (mevcut SetDim).
	const FVector HandWorld = GetActorTransform().TransformPosition(FVector(55.f, 18.f, 76.f));
	ASofraCandle* Nearest = nullptr;
	float BestDistSq = FMath::Square(190.f);
	for (TActorIterator<ASofraCandle> It(GetWorld()); It; ++It)
	{
		ASofraCandle* Candle = *It;
		if (!Candle || Candle->bLifeCandle || !Candle->IsLit()) { continue; }
		const float DistSq = FVector::DistSquared2D(Candle->GetActorLocation(), HandWorld);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Nearest = Candle;
		}
	}
	if (Nearest)
	{
		if (ASofraCandle* Prev = TapFlickerCandle.Get(); Prev && Prev != Nearest)
		{
			Prev->SetDim(1.f);
		}
		Nearest->SetDim(0.62f);
		TapFlickerCandle = Nearest;
		TapFlickerLeft = 0.24f;
	}
}

void ASofraGuest::TickGestureTimers(float DeltaSeconds)
{
	if (bFrozenStatue)
	{
		FrozenSettleTime += DeltaSeconds;
	}

	if (ActiveGesture != ESofraGesture::None)
	{
		GestureElapsed += DeltaSeconds;
		const float HoldEnd = GestureInSeconds + GestureHold;
		const float Total = HoldEnd + GestureOutSeconds;
		if (GestureElapsed < GestureInSeconds)
		{
			GestureAlpha = FMath::SmoothStep(0.f, 1.f, GestureElapsed / GestureInSeconds);
		}
		else if (GestureElapsed < HoldEnd)
		{
			GestureAlpha = 1.f;
		}
		else if (GestureElapsed < Total)
		{
			GestureAlpha = 1.f - FMath::SmoothStep(0.f, 1.f, (GestureElapsed - HoldEnd) / GestureOutSeconds);
		}
		else
		{
			ActiveGesture = ESofraGesture::None;
			GestureAlpha = 0.f;
			GestureElapsed = 0.f;
		}
	}
	else
	{
		GestureAlpha = 0.f;
	}

	const float SilenceRate = bSilenceHand ? (1.f / GestureInSeconds) : (1.f / GestureOutSeconds);
	SilenceAlpha = FMath::FInterpConstantTo(SilenceAlpha, bSilenceHand ? 1.f : 0.f, DeltaSeconds, SilenceRate);

	for (int32 Idx = 0; Idx < 2; ++Idx)
	{
		FTableTapState& Tap = TableTap[Idx];
		if (!Tap.bActive) { continue; }
		Tap.Elapsed += DeltaSeconds;
		if (Tap.bStrong && !Tap.bHitTriggered && Tap.Elapsed >= 0.19f)
		{
			Tap.bHitTriggered = true;
			TapBodyDip = 1.f;
			TriggerTapCandleFlicker();
		}
		if (Tap.Elapsed >= Tap.Duration)
		{
			Tap.bActive = false;
			Tap.Elapsed = 0.f;
		}
	}

	TapBodyDip = FMath::FInterpConstantTo(TapBodyDip, 0.f, DeltaSeconds, 5.5f);

	if (TapFlickerLeft > 0.f)
	{
		TapFlickerLeft -= DeltaSeconds;
		if (TapFlickerLeft <= 0.f)
		{
			if (ASofraCandle* Candle = TapFlickerCandle.Get())
			{
				Candle->SetDim(1.f);
			}
			TapFlickerCandle.Reset();
		}
	}
}
