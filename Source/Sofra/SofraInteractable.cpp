#include "SofraInteractable.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ASofraInteractable::ASofraInteractable()
{
	PrimaryActorTick.bCanEverTick = false;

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
		SofraGraybox::Paint(Mesh, GrayboxColor);
	}
}

void ASofraInteractable::Consume()
{
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void ASofraInteractable::Restore()
{
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
}
