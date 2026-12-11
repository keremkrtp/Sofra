#include "SofraGuest.h"
#include "SofraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

ASofraGuest::ASofraGuest()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// Aktorun orijini zeminde, +X misafirin baktigi yon.
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetStaticMesh(ConeMesh.Object);
	Body->SetRelativeLocation(FVector(0.f, 0.f, 62.f));
	Body->SetRelativeScale3D(FVector(0.72f, 0.72f, 1.24f));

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
}

void ASofraGuest::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	EatRate = FMath::FRandRange(1.6f, 2.6f);
	EatPhase = FMath::FRandRange(0.f, 6.f);
	if (bGrayboxColors)
	{
		const FLinearColor Robe = bElder ? FLinearColor(0.16f, 0.02f, 0.02f) : FLinearColor(0.035f, 0.03f, 0.04f);
		SofraGraybox::Paint(Body, Robe);
		SofraGraybox::Paint(Head, Robe);
		SofraGraybox::Paint(Mask, bElder ? FLinearColor(0.8f, 0.65f, 0.3f) : FLinearColor(0.8f, 0.76f, 0.66f), 0.f, 0.5f);
		SofraGraybox::Paint(EyeLeft, FLinearColor::Black);
		SofraGraybox::Paint(EyeRight, FLinearColor::Black);
	}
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

void ASofraGuest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const FVector PivotLocation = HeadPivot->GetComponentLocation();
	FVector Target = PivotLocation + GetActorForwardVector() * 100.f + FVector(0.f, 0.f, -22.f);
	float Speed = RelaxSpeed;

	if (bStaring)
	{
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			Target = Camera->GetCameraLocation();
			Speed = StareSpeed;
		}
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
		// Tabaga dogru egilip kalkma.
		EatPhase += DeltaSeconds * EatRate;
		const float Dip = 0.5f + 0.5f * FMath::Sin(EatPhase);
		Target = PivotLocation + GetActorForwardVector() * 100.f + FVector(0.f, 0.f, -30.f - 60.f * Dip);
		Speed = 5.f;
	}

	const FRotator Desired = (Target - PivotLocation).Rotation();
	const FRotator NewRotation = FMath::RInterpTo(HeadPivot->GetComponentRotation(), Desired, DeltaSeconds, Speed);
	HeadPivot->SetWorldRotation(NewRotation);
}
