#include "SofraInteractable.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ASofraInteractable::ASofraInteractable()
{
	// Sadece bakilirken tick atar (parlama nabzi).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetStaticMesh(CubeMesh.Object);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
	Visual->SetupAttachment(Mesh);
	Visual->SetMobility(EComponentMobility::Movable);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Kucuk nesne: golgesi okunmuyor, mum isiginda pahali.
	Visual->SetCastShadow(false);
}

bool ASofraInteractable::UseModel(FName Name, SofraModels::EFit Mode, float TargetCm, float BaseZ, const FRotator& Rotation)
{
	UMaterialInstanceDynamic* ModelMaterial = SofraModels::Fit(Visual, Name, Mode, TargetCm, Rotation, FVector(0.f, 0.f, BaseZ));
	if (!ModelMaterial)
	{
		return false;
	}
	// Parlama nabzi ayni parametreyle ("Emissive") modelin materyalinde calisir.
	Material = ModelMaterial;
	Material->SetScalarParameterValue(TEXT("Emissive"), IdleGlow);
	Mesh->SetVisibility(false);
	return true;
}

void ASofraInteractable::AddHighlightMaterial(UMaterialInstanceDynamic* Extra)
{
	if (!Extra)
	{
		return;
	}
	Extra->SetScalarParameterValue(TEXT("Emissive"), IdleGlow);
	ExtraMaterials.Add(Extra);
}

void ASofraInteractable::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (bGrayboxColors)
	{
		Material = SofraGraybox::Paint(Mesh, GrayboxColor, IdleGlow);
	}
}

void ASofraInteractable::Consume()
{
	SetHighlighted(false);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void ASofraInteractable::Restore()
{
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
}

void ASofraInteractable::SetHighlighted(bool bInHighlighted)
{
	if (bHighlighted == bInHighlighted)
	{
		return;
	}
	bHighlighted = bInHighlighted;
	SetActorTickEnabled(bHighlighted);
	if (!bHighlighted)
	{
		if (Material) { Material->SetScalarParameterValue(TEXT("Emissive"), IdleGlow); }
		for (UMaterialInstanceDynamic* Extra : ExtraMaterials)
		{
			if (Extra) { Extra->SetScalarParameterValue(TEXT("Emissive"), IdleGlow); }
		}
	}
}

void ASofraInteractable::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bHighlighted)
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 7.f);
		const float Glow = FMath::Lerp(FocusGlowMin, FocusGlowMax, Pulse);
		if (Material) { Material->SetScalarParameterValue(TEXT("Emissive"), Glow); }
		for (UMaterialInstanceDynamic* Extra : ExtraMaterials)
		{
			if (Extra) { Extra->SetScalarParameterValue(TEXT("Emissive"), Glow); }
		}
	}
}
