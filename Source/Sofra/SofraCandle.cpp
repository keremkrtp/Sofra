#include "SofraCandle.h"
#include "SofraTypes.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const float SmokeSeconds = 2.4f;
}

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
	Flame->SetRelativeRotation(FRotator::ZeroRotator);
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
		// Samdan modeli mumuyla birlikte gelir: fitili alevin hemen altinda (17.5 cm) biter, ayagi masaya iner.
		bModel = SofraModels::Fit(Wax, TEXT("Samdan"), SofraModels::EFit::Height, 17.5f + StandHeight, FRotator(0.f, FlickerSeed * 3.6f, 0.f), FVector(0.f, 0.f, -StandHeight)) != nullptr;
		if (!bModel) { SofraGraybox::Paint(Wax, FLinearColor(0.75f, 0.68f, 0.5f)); }
		FlameMaterial = SofraGraybox::Paint(Flame, FLinearColor(1.f, 0.55f, 0.15f), 40.f);
	}
	Light->SetIntensity(BaseIntensity);
	Light->SetCastShadows(bCastShadows);
}

void ASofraCandle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bLit)
	{
		// Sonen fitilden ince gri duman yukselir: mumun az once sondugu hemen okunsun.
		if (SmokeLeft > 0.f)
		{
			SmokeLeft -= DeltaSeconds;
			const float Alpha = 1.f - FMath::Max(SmokeLeft, 0.f) / SmokeSeconds;
			Flame->SetRelativeLocation(FVector(1.5f * FMath::Sin(Alpha * 7.5f), 0.7f * FMath::Cos(Alpha * 5.f), 19.2f + 16.f * Alpha));
			const float ThinXY = 0.0115f * (1.f - 0.30f * Alpha);
			const float TallZ = (0.065f + 0.135f * Alpha) * (1.f - 0.40f * Alpha);
			Flame->SetRelativeScale3D(FVector(ThinXY, ThinXY, TallZ));
			if (FlameMaterial)
			{
				FlameMaterial->SetScalarParameterValue(TEXT("Emissive"), FMath::Lerp(0.42f, 0.04f, Alpha));
			}
			if (SmokeLeft <= 0.f)
			{
				Flame->SetVisibility(false);
			}
		}
		return;
	}
	const float T = GetWorld()->GetTimeSeconds() + FlickerSeed;
	const float SlowWave = FMath::Sin(T * 5.7f) * 0.5f + FMath::Sin(T * 11.f) * 0.5f;
	const float FastWave = FMath::Sin(T * 27.3f + 0.7f);
	const float DimBoost = FMath::Clamp(1.f - Dim, 0.f, 1.f);
	float Flicker = 1.f + 0.06f * SlowWave + 0.045f * FastWave;
	// Kisilan alev cirpinir.
	Flicker += DimBoost * 0.35f * FMath::Sin(T * 41.f) * FMath::Sin(T * 7.3f);
	const float ClampedFlicker = FMath::Max(Flicker, 0.1f);
	Light->SetIntensity(BaseIntensity * Dim * ClampedFlicker);

	// Alev goruntusu de isikla uyumlu hafifce titrer (olcek, salinim ve isima; Dim/Extinguish ile uyumlu).
	const float DimSize = FMath::Lerp(0.55f, 1.f, FMath::Clamp(Dim, 0.f, 1.f));
	const float HeightPulse = 1.f + 0.08f * SlowWave + 0.05f * FastWave + DimBoost * 0.14f * FMath::Sin(T * 37.f);
	const float WidthPulse = 1.f - 0.035f * SlowWave + 0.025f * FMath::Sin(T * 19.1f);
	const float SwayAmp = 0.12f + DimBoost * 0.22f;
	const float SwayX = SwayAmp * FMath::Sin(T * 8.3f + 1.1f);
	const float SwayY = SwayAmp * FMath::Sin(T * 13.7f + 2.4f);
	const float ScaleZ = 0.04f * DimSize * FMath::Clamp(HeightPulse, 0.72f, 1.24f);
	const float ScaleXY = 0.022f * DimSize * FMath::Clamp(WidthPulse, 0.85f, 1.15f);
	Flame->SetRelativeScale3D(FVector(ScaleXY, ScaleXY, ScaleZ));
	Flame->SetRelativeLocation(FVector(SwayX, SwayY, 18.5f + (ScaleZ - 0.04f) * 50.f));
	Flame->SetRelativeRotation(FRotator(SwayX * 26.f, 0.f, -SwayY * 26.f));
	if (FlameMaterial)
	{
		FlameMaterial->SetScalarParameterValue(TEXT("Emissive"), 40.f * FMath::Clamp(Dim, 0.2f, 1.f) * FMath::Clamp(ClampedFlicker, 0.85f, 1.15f));
	}
}

void ASofraCandle::Extinguish()
{
	if (!bLit)
	{
		return;
	}
	bLit = false;
	Light->SetVisibility(false);
	Flame->SetRelativeRotation(FRotator::ZeroRotator);
	if (FlameMaterial)
	{
		// Alev yerine duman: ayni sekil, gri ve isimasiz.
		FlameMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.35f, 0.35f, 0.38f));
		FlameMaterial->SetScalarParameterValue(TEXT("Emissive"), 0.6f);
		SmokeLeft = SmokeSeconds;
	}
	else
	{
		Flame->SetVisibility(false);
	}
}

void ASofraCandle::Relight()
{
	bLit = true;
	Dim = 1.f;
	SmokeLeft = 0.f;
	if (FlameMaterial)
	{
		FlameMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.55f, 0.15f));
		FlameMaterial->SetScalarParameterValue(TEXT("Emissive"), 40.f);
	}
	Flame->SetRelativeLocation(FVector(0.f, 0.f, 18.5f));
	Flame->SetRelativeRotation(FRotator::ZeroRotator);
	Flame->SetRelativeScale3D(FVector(0.022f, 0.022f, 0.04f));
	Light->SetVisibility(true);
	Flame->SetVisibility(true);
}
