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
	if (WorldPath.Num() > 0)
	{
		return;
	}
	const FTransform Start = GetActorTransform();
	for (const FVector& Point : Path)
	{
		WorldPath.Add(Start.TransformPosition(Point));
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
	State = EState::Walking;
	SetActorHiddenInGame(false);
}

void ASofraMasked::ResetWalk()
{
	EnsurePath();
	State = EState::Idle;
	Index = 0;
	PauseLeft = 0.f;
	bHalted = false;
	SetActorHiddenInGame(true);
}

void ASofraMasked::SetHalted(bool bInHalted)
{
	bHalted = bInHalted;
}

FVector ASofraMasked::GetGazePoint() const
{
	return GetActorLocation() + FVector(0.f, 0.f, GazeHeight);
}

void ASofraMasked::FaceCamera(float DeltaSeconds)
{
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FRotator Want(0.f, (Camera->GetCameraLocation() - GetActorLocation()).Rotation().Yaw, 0.f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, 6.f));
	}
}

void ASofraMasked::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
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
		FaceCamera(DeltaSeconds);
		return;
	}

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
