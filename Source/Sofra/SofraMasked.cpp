#include "SofraMasked.h"
#include "SofraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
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

	// El ve kol dunya konumuyla surulur (TickHand).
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
	Hand = MakePart(TEXT("Hand"), SphereMesh.Object);
	Hand->SetWorldScale3D(FVector(0.26f, 0.13f, 0.05f));
	Arm = MakePart(TEXT("Arm"), CylinderMesh.Object);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Root);
	Glow->SetRelativeLocation(FVector(70.f, 0.f, 150.f));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(2.5f);
	Glow->SetAttenuationRadius(320.f);
	Glow->SetLightColor(FLinearColor(0.55f, 0.7f, 1.f));
	Glow->SetCastShadows(false);
}

void ASofraMasked::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (bGrayboxColors)
	{
		const FLinearColor Robe(0.05f, 0.045f, 0.06f);
		SofraGraybox::Paint(Body, Robe);
		SofraGraybox::Paint(Head, Robe);
		// Bos, kemik rengi maske; karanlikta secilsin diye hafif isir.
		SofraGraybox::Paint(Mask, FLinearColor(0.85f, 0.82f, 0.74f), 0.6f, 0.5f);
		SofraGraybox::Paint(EyeLeft, FLinearColor::Black);
		SofraGraybox::Paint(EyeRight, FLinearColor::Black);
		// El maske gibi kemik rengi ve hafif isir: los masada hemen secilsin.
		SofraGraybox::Paint(Hand, FLinearColor(0.85f, 0.82f, 0.74f), 0.9f, 0.5f);
		SofraGraybox::Paint(Arm, Robe);
		// Gercek el: soluk, kemik rengine yakin ve hafif isiyan (dokudaki ten x Tint). Kol koyu kaftan.
		bHandModel = SofraLimbs::SetupHand(Hand, true, FLinearColor(2.2f, 4.4f, 8.f), 0.55f);
		bSleeveModel = SofraLimbs::SetupSleeve(Arm, false, FLinearColor(0.9f, 0.85f, 1.1f));

		// Govde: A pozunda, statik (rig yok). Uzun gorunsun diye 2 m; kendi kafasi var, kure kafa gizlenir.
		if (UMaterialInstanceDynamic* BodyMaterial = SofraModels::Fit(Body, TEXT("Maskeli_Govde"), SofraModels::EFit::Height, 200.f))
		{
			BodyMaterial->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.4f, 0.38f, 0.45f));
			Head->SetVisibility(false);
		}

		// Gercek maske: uzun kalkan bicimli, goz yariklari modelde. Karanlikta secilsin diye hafif isir.
		if (UMaterialInstanceDynamic* MaskMaterial = SofraModels::Fit(Mask, TEXT("Maske_Maskeli"), SofraModels::EFit::Height, 46.f, FRotator::ZeroRotator, FVector(15.f, 0.f, 182.f), true))
		{
			MaskMaterial->SetScalarParameterValue(TEXT("Emissive"), 0.5f);
			EyeLeft->SetVisibility(false);
			EyeRight->SetVisibility(false);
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
	Hand->SetVisibility(false);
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
	Hand->SetVisibility(bShow);
	Arm->SetVisibility(bShow);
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
		Arm->SetWorldTransform(SofraLimbs::SleeveTransform(Shoulder, ArmEnd, 12.f));
	}
	else
	{
		const FVector Delta = ArmEnd - Shoulder;
		Arm->SetWorldLocationAndRotation(Shoulder + Delta * 0.5f, FRotationMatrix::MakeFromZ(Delta).Rotator());
		Arm->SetWorldScale3D(FVector(0.075f, 0.075f, FMath::Max(Delta.Size(), 1.f) / 100.f));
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
