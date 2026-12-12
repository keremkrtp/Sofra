#include "SofraMasked.h"
#include "SofraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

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

	Skel = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Skel"));
	Skel->SetupAttachment(Root);
	Skel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skel->SetVisibility(false);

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
	Glow->SetRelativeLocation(FVector(70.f, 0.f, 150.f));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(1.3f);
	Glow->SetAttenuationRadius(320.f);
	Glow->SetLightColor(FLinearColor(0.55f, 0.65f, 0.9f));
	Glow->SetCastShadows(false);
}

void ASofraMasked::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	bMaskFollowsHead = false;
	if (bGrayboxColors)
	{
		// Neredeyse siyah, cok hafif koyu kirmizi izli pelerin ve govde.
		const FLinearColor Cloak(0.007f, 0.0018f, 0.0022f);
		const FLinearColor CloakTrim(0.025f, 0.003f, 0.004f);
		const FLinearColor PaleBone(0.76f, 0.72f, 0.65f);
		SofraGraybox::Paint(Body, Cloak, 0.f, 0.96f);
		SofraGraybox::Paint(Head, Cloak, 0.f, 0.96f);
		// Bos, kemik rengi maske; karanlikta secilsin diye cok hafif isir.
		SofraGraybox::Paint(Mask, FLinearColor(0.85f, 0.82f, 0.74f), 0.25f, 0.45f);
		SofraGraybox::Paint(EyeLeft, FLinearColor::Black);
		SofraGraybox::Paint(EyeRight, FLinearColor::Black);
		SofraGraybox::Paint(Arm, Cloak, 0.f, 0.96f);
		for (UStaticMeshComponent* Part : CloakParts) { SofraGraybox::Paint(Part, Cloak, 0.f, 0.96f); }
		for (UStaticMeshComponent* Part : CloakTrimParts) { SofraGraybox::Paint(Part, CloakTrim, 0.f, 0.92f); }
		// Omzun ustunden inen uzun el: soluk kemik rengi, cok hafif isima (parlayan beyaz leke olmasin).
		for (UStaticMeshComponent* Part : PaleHandParts) { SofraGraybox::Paint(Part, PaleBone, 0.14f, 0.64f); }
		// Gercek el: soluk, kemik rengine yakin ve hafif isiyan (dokudaki ten x Tint). Kol koyu kaftan.
		// Isima dusuk tutulur: los masada parlayan beyaz leke olmasin, parmaklar secilsin.
		bHandModel = SofraLimbs::SetupHand(Hand, true, FLinearColor(1.f, 1.8f, 2.9f), 0.14f);
		bSleeveModel = SofraLimbs::SetupSleeve(Arm, false, FLinearColor(0.9f, 0.85f, 1.1f));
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
			MaskMaterial->SetScalarParameterValue(TEXT("Emissive"), 0.26f);
			MaskMaterial->SetScalarParameterValue(TEXT("Roughness"), 0.42f);
			EyeLeft->SetVisibility(false);
			EyeRight->SetVisibility(false);
		}

		// Iskeletli govde: 200 cm, A pozu. Statik govde ve pelerin parcalari gizlenir; uzanan uzun el (Hand/Arm) kalir.
		if (Skeleton.Init(Skel, TEXT("/Game/Sofra/Characters/Masked/SK_Maskeli/SK_Maskeli"), TEXT("SK_Maskeli")))
		{
			Skel->SetVisibility(true);
			if (UMaterialInstanceDynamic* SkinMaterial = Skel->CreateDynamicMaterialInstance(0))
			{
				SkinMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.085f, 0.024f, 0.030f));
				SkinMaterial->SetScalarParameterValue(TEXT("Emissive"), 0.f);
			}
			Body->SetVisibility(false);
			Head->SetVisibility(false);
			EyeLeft->SetVisibility(false);
			EyeRight->SetVisibility(false);
			for (const TArray<TObjectPtr<UStaticMeshComponent>>* Parts : { &CloakParts, &CloakTrimParts })
			{
				for (UStaticMeshComponent* Part : *Parts)
				{
					if (Part && Part->GetAttachParent() == Root) { Part->SetVisibility(false); }
				}
			}
			if (const FSofraSkeleton::FBone* HeadBone = Skeleton.Find(TEXT("Head")))
			{
				// Dinlenme pozunda maske koke gore neredeyse, kafa kemigine gore de orada kalir (TickSkeleton tasir).
				MaskFromHead = Mask->GetRelativeTransform().GetRelativeTransform(FTransform(HeadBone->RefRot, HeadBone->RefPos, HeadBone->RefScale));
				bMaskFollowsHead = true;
			}
			TickSkeleton(0.f);
		}
		else
		{
			Skel->SetVisibility(false);
		}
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
	if (Skeleton.IsValid())
	{
		UE_LOG(LogTemp, Log, TEXT("Maskeli iskelet: maske %s gorunur=%d, kafa %s, kafa olcegi %s"), *Mask->GetComponentLocation().ToString(), Mask->IsVisible() ? 1 : 0,
			*Skel->GetComponentTransform().TransformPosition(Skeleton.Location(TEXT("Head"))).ToString(), *Skeleton.Find(TEXT("Head"))->RefScale.ToString());
	}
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
	Hand->SetVisibility(false, true);
	Arm->SetVisibility(false);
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
	const bool bWant = State == EState::Walking && bAtReach && PauseLeft > 1.3f && PauseElapsed > 1.f;
	ReachAlpha = FMath::FInterpConstantTo(ReachAlpha, bWant ? 1.f : 0.f, DeltaSeconds, bWant ? 0.8f : 1.1f);
	const bool bShow = ReachAlpha > 0.01f && State == EState::Walking;
	Hand->SetVisibility(bShow, true);
	Arm->SetVisibility(bShow);
	if (!bShow)
	{
		return;
	}
	// Iskelette uzun kol iskeletin sag omzundan cikar (iskeletin kendi sag kolu o sirada gizlenir).
	const FVector Shoulder = Skeleton.IsValid()
		? Skel->GetComponentTransform().TransformPosition(Skeleton.Location(TEXT("RightArm")))
		: GetActorLocation() + FVector(0.f, 0.f, 152.f);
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
	// Iskelette kol dirsekten kirilir: ust kol omuzdan disa ve yukari kalkar, uzun on kol dirsekten masaya iner.
	FVector ArmStart = Shoulder;
	if (Skeleton.IsValid())
	{
		const float Upper = Skeleton.Find(TEXT("RightArm"))->Length;
		const float Blend = FMath::SmoothStep(0.f, 1.f, ReachAlpha);
		const FVector ToTarget = (ArmEnd - Shoulder).GetSafeNormal();
		const FVector Raised = (ToTarget + GetActorRightVector() * 0.7f + FVector(0.f, 0.f, 0.55f)).GetSafeNormal();
		const FVector ElbowDir = FMath::Lerp(FVector(0.f, 0.f, -1.f), Raised, Blend).GetSafeNormal();
		ArmStart = Shoulder + ElbowDir * Upper;
		ReachElbow = Skel->GetComponentTransform().InverseTransformPosition(ArmStart);
	}
	if (bSleeveModel)
	{
		Arm->SetWorldTransform(SofraLimbs::SleeveTransform(ArmStart, ArmEnd, 12.f));
	}
	else
	{
		const FVector Delta = ArmEnd - ArmStart;
		Arm->SetWorldLocationAndRotation(ArmStart + Delta * 0.5f, FRotationMatrix::MakeFromZ(Delta).Rotator());
		Arm->SetWorldScale3D(FVector(0.075f, 0.075f, FMath::Max(Delta.Size(), 1.f) / 100.f));
	}
}

void ASofraMasked::TickSkeleton(float DeltaSeconds)
{
	if (!Skeleton.IsValid() || (DeltaSeconds > 0.f && IsHidden()))
	{
		return;
	}
	const FSofraSkeleton& S = Skeleton;

	// Yuruyus: adim boyu ~70 cm, her adim yarim dongu. Durunca bacaklar yavasca toplanir.
	const bool bMoving = IsMoving();
	WalkAmount = DeltaSeconds > 0.f ? FMath::FInterpTo(WalkAmount, bMoving ? 1.f : 0.f, DeltaSeconds, 5.f) : 0.f;
	if (bMoving)
	{
		WalkPhase += DeltaSeconds * PI * WalkSpeed / 70.f;
	}
	const float Amount = WalkAmount;
	const float Swing = FMath::DegreesToRadians(24.f) * Amount;
	const FSofraSkeleton::FBone* Hips = S.Find(TEXT("Hips"));
	const float LegLen = S.Find(TEXT("LeftUpLeg"))->Length + S.Find(TEXT("LeftLeg"))->Length;
	// Destek bacagi egikken kalca iner (ayak yerde kalsin); her adimda hafif yukari asagi.
	const float Stance = Swing * FMath::Abs(FMath::Sin(WalkPhase));
	S.SetLocation(TEXT("Hips"), Hips->RefPos - FVector(0.f, 0.f, LegLen * (1.f - FMath::Cos(Stance)) + 1.5f * Amount));
	S.SetRotation(TEXT("Hips"), FRotator(0.f, 5.f * Amount * FMath::Sin(WalkPhase), 0.f).Quaternion() * Hips->RefRot);

	static const TCHAR* UpLegs[2] = { TEXT("LeftUpLeg"), TEXT("RightUpLeg") };
	static const TCHAR* Legs[2] = { TEXT("LeftLeg"), TEXT("RightLeg") };
	static const TCHAR* Feet[2] = { TEXT("LeftFoot"), TEXT("RightFoot") };
	static const TCHAR* Clavs[2] = { TEXT("LeftShoulder"), TEXT("RightShoulder") };
	static const TCHAR* Arms[2] = { TEXT("LeftArm"), TEXT("RightArm") };
	static const TCHAR* Fores[2] = { TEXT("LeftForeArm"), TEXT("RightForeArm") };
	static const TCHAR* HandsN[2] = { TEXT("LeftHand"), TEXT("RightHand") };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Out = Side == 1 ? 1.f : -1.f;
		const float Phase = WalkPhase + (Side == 1 ? PI : 0.f);
		const float Thigh = Swing * FMath::Sin(Phase);
		// Bacak one salinirken diz bukulur, yere basinca uzar.
		const float Knee = Amount * FMath::DegreesToRadians(8.f + 45.f * FMath::Max(0.f, FMath::Cos(Phase)));
		S.Aim(UpLegs[Side], FVector(FMath::Sin(Thigh), 0.04f * Out, -FMath::Cos(Thigh)), FVector::ForwardVector, FVector::ForwardVector);
		S.Aim(Legs[Side], FVector(FMath::Sin(Thigh - Knee), 0.03f * Out, -FMath::Cos(Thigh - Knee)), FVector::ForwardVector, FVector::ForwardVector);
		S.Aim(Feet[Side], FVector(1.f, 0.06f * Out, -0.3f + 0.4f * FMath::Max(0.f, FMath::Cos(Phase)) * Amount), FVector::UpVector, FVector::UpVector);
	}

	// Govde: hafif kambur, nefes; omuzlar kalcanin tersine doner.
	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const float Breath = 0.012f * FMath::Sin(Time * 2.f * PI / 5.f);
	const float Hunch = FMath::DegreesToRadians(8.f);
	const FQuat Counter = FRotator(0.f, -7.f * Amount * FMath::Sin(WalkPhase), 0.f).Quaternion();
	S.SetRotation(TEXT("Spine"), Counter * FSofraSkeleton::Tilt(Hunch * 0.3f) * S.Find(TEXT("Spine"))->RefRot);
	S.SetRotation(TEXT("Spine1"), Counter * FSofraSkeleton::Tilt(Hunch * 0.65f + Breath) * S.Find(TEXT("Spine1"))->RefRot);
	const FQuat SpineQ = Counter * FSofraSkeleton::Tilt(Hunch - Breath);
	S.SetRotation(TEXT("Spine2"), SpineQ * S.Find(TEXT("Spine2"))->RefRot);

	// Kafa: oyuncuyu yavasca izler (boyun yarisini alir).
	FRotator WantLook(-12.f, 0.f, 0.f);
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector HeadWorld = Skel->GetComponentTransform().TransformPosition(S.Location(TEXT("Head")));
		const FVector Local = GetActorTransform().InverseTransformVectorNoScale(Camera->GetCameraLocation() - HeadWorld);
		const FRotator ToCam = Local.Rotation();
		WantLook = FRotator(FMath::Clamp(ToCam.Pitch, -45.f, 25.f), FMath::Clamp(FRotator::NormalizeAxis(ToCam.Yaw), -75.f, 75.f), 0.f);
	}
	HeadLook = DeltaSeconds > 0.f ? FMath::RInterpTo(HeadLook, WantLook, DeltaSeconds, 2.5f) : WantLook;
	const FQuat Look = HeadLook.Quaternion();
	S.SetRotation(TEXT("Neck"), FQuat::Slerp(SpineQ, Look, 0.5f) * S.Find(TEXT("Neck"))->RefRot);
	S.SetRotation(TEXT("Head"), Look * S.Find(TEXT("Head"))->RefRot);

	// Kollar: yanda asili, adimlarin tersine sallanir; dirsek hafif bukuk.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Out = Side == 1 ? 1.f : -1.f;
		const float Phase = WalkPhase + (Side == 1 ? PI : 0.f);
		S.Aim(Clavs[Side], SpineQ.RotateVector(S.Find(Clavs[Side])->RefDir) + FVector(0.f, 0.f, -0.06f), SpineQ.RotateVector(FVector::ForwardVector), FVector::ForwardVector);
		const FVector ArmDir(-0.32f * Amount * FMath::Sin(Phase) - 0.05f, 0.2f * Out, -1.f);
		const FVector ForeDir = ArmDir + FVector(0.28f, -0.04f * Out, 0.f);
		S.Aim(Arms[Side], ArmDir, -FVector::ForwardVector, -FVector::ForwardVector);
		S.Aim(Fores[Side], ForeDir, -FVector::ForwardVector, -FVector::ForwardVector);
		S.Aim(HandsN[Side], ForeDir + FVector(0.05f, 0.f, 0.f), -FVector::ForwardVector, -FVector::ForwardVector);
	}
	if (bMaskFollowsHead)
	{
		// Skel koke sifir konumla bagli: kemigin bilesen uzayi koke gore uzaydir.
		Mask->SetRelativeTransform(MaskFromHead * S.Transform(TEXT("Head")));
	}

	// Uzun el masaya uzanirken iskeletin sag ust kolu dirsege uzanir, on kol ve el dirsekte toplanir
	// (uzun on kol ve soluk el oradan devam eder; iki sag el gorunmesin).
	const bool bReaching = ReachAlpha > 0.01f && !IsHidden();
	if (bReaching)
	{
		S.Aim(TEXT("RightArm"), ReachElbow - S.Location(TEXT("RightArm")), -FVector::ForwardVector, -FVector::ForwardVector);
	}
	S.SetScale(TEXT("RightForeArm"), bReaching ? 0.02f : 1.f);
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
	TickSkeleton(DeltaSeconds);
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
