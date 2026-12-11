#include "SofraCandle.h"
#include "SofraTypes.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ASofraCandle::ASofraCandle()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// Aktorun orijini mumun tabani.
	Wax = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wax"));
	Wax->SetupAttachment(Root);
	Wax->SetStaticMesh(CylinderMesh.Object);
	Wax->SetRelativeLocation(FVector(0.f, 0.f, 8.f));
	Wax->SetRelativeScale3D(FVector(0.045f, 0.045f, 0.16f));
	Wax->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Flame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flame"));
	Flame->SetupAttachment(Root);
	Flame->SetStaticMesh(SphereMesh.Object);
	Flame->SetRelativeLocation(FVector(0.f, 0.f, 18.5f));
	Flame->SetRelativeScale3D(FVector(0.022f, 0.022f, 0.04f));
	Flame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flame->SetCastShadow(false);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0.f, 0.f, 23.f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(BaseIntensity);
	Light->SetAttenuationRadius(700.f);
	Light->SetSourceRadius(1.5f);
	Light->SetLightColor(FLinearColor(1.f, 0.62f, 0.3f));
	Light->SetCastShadows(true);
}

void ASofraCandle::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	FlickerSeed = FMath::FRandRange(0.f, 100.f);
	if (bGrayboxColors)
	{
		SofraGraybox::Paint(Wax, FLinearColor(0.75f, 0.68f, 0.5f));
		SofraGraybox::Paint(Flame, FLinearColor(1.f, 0.55f, 0.15f), 40.f);
	}
	Light->SetIntensity(BaseIntensity);
	Light->SetCastShadows(bCastShadows);
}

void ASofraCandle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bLit)
	{
		return;
	}
	const float T = GetWorld()->GetTimeSeconds() + FlickerSeed;
	float Flicker = 1.f + 0.07f * FMath::Sin(T * 11.f) + 0.05f * FMath::Sin(T * 27.3f);
	// Kisilan alev cirpinir.
	Flicker += (1.f - Dim) * 0.35f * FMath::Sin(T * 41.f) * FMath::Sin(T * 7.3f);
	Light->SetIntensity(BaseIntensity * Dim * FMath::Max(Flicker, 0.1f));
}

void ASofraCandle::Extinguish()
{
	bLit = false;
	Light->SetVisibility(false);
	Flame->SetVisibility(false);
}

void ASofraCandle::Relight()
{
	bLit = true;
	Dim = 1.f;
	Light->SetVisibility(true);
	Flame->SetVisibility(true);
}
