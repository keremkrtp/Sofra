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
	if (!bHighlighted && Material)
	{
		Material->SetScalarParameterValue(TEXT("Emissive"), IdleGlow);
	}
}

void ASofraInteractable::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bHighlighted && Material)
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 7.f);
		Material->SetScalarParameterValue(TEXT("Emissive"), FMath::Lerp(FocusGlowMin, FocusGlowMax, Pulse));
	}
}
