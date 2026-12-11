#include "SofraGuest.h"
#include "SofraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ASofraGuest::ASofraGuest()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	SpillChunkMesh = CubeMesh.Object;
	SpillDropMesh = SphereMesh.Object;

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

void ASofraGuest::BeginPlay()
{
	Super::BeginPlay();
	BodyBase = Body->GetRelativeLocation();
	BodyBaseRotation = Body->GetRelativeRotation();
	HeadBase = HeadPivot->GetRelativeLocation();
	LeanDir = FVector::ForwardVector;
	TrembleSeed = FMath::FRandRange(0.f, 100.f);
	ChewPhase = FMath::FRandRange(0.f, 6.f);
}

// ---------------------------------------------------------------- durumlar

void ASofraGuest::SetStaring(bool bInStaring)
{
	if (bInStaring && !bStaring)
	{
		// Bakis, kafanin o anki yonunden baslar: once kalkar, sonra doner.
		StareFrom = HeadPivot->GetComponentRotation();
		StareTime = 0.f;
	}
	bStaring = bInStaring;
	if (!bInStaring && bAngry)
	{
		bAngry = false;
		PaintEyes(false);
	}
}

void ASofraGuest::SetAngry(bool bInAngry)
{
	if (bInAngry == bAngry)
	{
		return;
	}
	if (!bInAngry)
	{
		bAngry = false;
		PaintEyes(false);
		return;
	}
	// Uyarirken bakiyor olsa da ofke kendi hiziyla yeniden baslar (zaten donmusse yerinde kalir).
	StareFrom = HeadPivot->GetComponentRotation();
	StareTime = 0.f;
	bStaring = true;
	bAngry = true;
	PaintEyes(true);
}

void ASofraGuest::SetEating(bool bInEating)
{
	if (bInEating && !bEating)
	{
		// Herkes ayni anda dalmasin.
		EatStage = EEatStage::Chew;
		EatStageLeft = FMath::FRandRange(0.2f, 1.6f);
	}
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

void ASofraGuest::PaintEyes(bool bGlow)
{
	if (!bGrayboxColors)
	{
		return;
	}
	const FLinearColor Color = bGlow ? AngryEyeColor : FLinearColor::Black;
	const float Glow = bGlow ? AngryEyeGlow : 0.f;
	for (UStaticMeshComponent* Eye : { EyeLeft.Get(), EyeRight.Get() })
	{
		if (!Eye) { continue; }
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Eye->GetMaterial(0)))
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
			MID->SetScalarParameterValue(TEXT("Emissive"), Glow);
		}
		else
		{
			SofraGraybox::Paint(Eye, Color, Glow);
		}
	}
}

// ---------------------------------------------------------------- her kare

void ASofraGuest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const FVector PivotLocation = HeadPivot->GetComponentLocation();
	const FVector Forward = GetActorForwardVector();

	if (bStaring)
	{
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			StareTime += DeltaSeconds;
			const float RaiseTime = FMath::Max(bAngry ? AngryRaiseTime : WarnRaiseTime, 0.01f);
			const float TurnTime = FMath::Max(bAngry ? AngryTurnTime : WarnTurnTime, 0.01f);
			// Donus, bas kalkmaya yuz tutunca baslar. Ani kafa cevirme yok.
			const float TurnStart = RaiseTime * 0.6f;
			const float RaiseAlpha = FMath::SmoothStep(0.f, 1.f, StareTime / RaiseTime);
			const float TurnAlpha = FMath::SmoothStep(0.f, 1.f, (StareTime - TurnStart) / TurnTime);

			const FVector CameraLocation = Camera->GetCameraLocation();
			FRotator Final = (CameraLocation - PivotLocation).Rotation();
			Final.Pitch -= bAngry ? AngryChinDown : WarnChinDown;
			Final.Roll = 0.f;
			// Ara poz: bas kalkmis ama yuz hala tabagin oldugu yonde.
			const FRotator Raised(Final.Pitch, StareFrom.Yaw, 0.f);

			const FQuat Lifted = FQuat::Slerp(StareFrom.Quaternion(), Raised.Quaternion(), RaiseAlpha);
			FRotator HeadRotation = FQuat::Slerp(Lifted, Final.Quaternion(), TurnAlpha).Rotator();

			float TargetLean = 0.f;
			FVector LeanTo = FVector::ForwardVector;
			if (bAngry)
			{
				// Ofkeden titrer, oyuncuya dogru egilir.
				const float T = GetWorld()->GetTimeSeconds() + TrembleSeed;
				const float Shake = AngryTremble * TurnAlpha;
				HeadRotation.Yaw += Shake * (0.6f * FMath::Sin(T * 23.f) + 0.4f * FMath::Sin(T * 37.f));
				HeadRotation.Roll += Shake * (0.6f * FMath::Sin(T * 29.f + 1.3f) + 0.4f * FMath::Sin(T * 41.f));
				TargetLean = AngryLean * TurnAlpha;
				LeanTo = GetActorTransform().InverseTransformVectorNoScale(CameraLocation - GetActorLocation());
			}
			// Uyarida govde kipirdamaz: sadece bas. Sertligi oradan gelir.
			HeadPivot->SetWorldRotation(HeadRotation);
			ApplyLean(DeltaSeconds, TargetLean, LeanTo, 5.f);
			return;
		}
	}

	FVector Target = PivotLocation + Forward * 100.f + FVector(0.f, 0.f, -22.f);
	float Speed = RelaxSpeed;
	float Roll = 0.f;
	float TargetLean = 0.f;

	if (bBowing)
	{
		// Gozler tabakta, bas iyice onde.
		Target = PivotLocation + Forward * 40.f + FVector(0.f, 0.f, -70.f);
		Speed = 6.f;
		TargetLean = 6.f;
	}
	else if (const AActor* Watch = WatchTarget.Get())
	{
		Target = Watch->GetActorLocation() + FVector(0.f, 0.f, WatchHeight);
		Speed = WatchSpeed;
	}
	else if (bEating)
	{
		TickEating(DeltaSeconds, PivotLocation, Target, Speed, Roll, TargetLean);
	}

	FRotator Desired = (Target - PivotLocation).Rotation();
	Desired.Roll = Roll;
	const FRotator NewRotation = FMath::RInterpTo(HeadPivot->GetComponentRotation(), Desired, DeltaSeconds, Speed);
	HeadPivot->SetWorldRotation(NewRotation);
	ApplyLean(DeltaSeconds, TargetLean, FVector::ForwardVector, 6.f);
}

void ASofraGuest::ApplyLean(float DeltaSeconds, float TargetLean, const FVector& LocalDirection, float Speed)
{
	FVector Direction(LocalDirection.X, LocalDirection.Y, 0.f);
	if (!Direction.Normalize())
	{
		Direction = FVector::ForwardVector;
	}
	LeanDir = FMath::VInterpTo(LeanDir, Direction, DeltaSeconds, Speed).GetSafeNormal2D();
	if (LeanDir.IsNearlyZero())
	{
		LeanDir = Direction;
	}
	Lean = FMath::FInterpTo(Lean, TargetLean, DeltaSeconds, Speed);

	// Govde tabanindan (aktorun orijini) LeanDir yonune yatar; bas da onunla gider.
	const FVector Axis = FVector::CrossProduct(FVector::UpVector, LeanDir);
	const FQuat Tilt(Axis, FMath::DegreesToRadians(Lean));
	Body->SetRelativeLocationAndRotation(Tilt.RotateVector(BodyBase), Tilt * BodyBaseRotation.Quaternion());
	HeadPivot->SetRelativeLocation(Tilt.RotateVector(HeadBase));
}

// ---------------------------------------------------------------- vahsi yeme

void ASofraGuest::TickEating(float DeltaSeconds, const FVector& PivotLocation, FVector& OutTarget, float& OutSpeed, float& OutRoll, float& OutLean)
{
	EatStageLeft -= DeltaSeconds;
	if (EatStageLeft <= 0.f)
	{
		NextEatStage();
	}

	const FVector Forward = GetActorForwardVector();
	const FVector Right = GetActorRightVector();

	switch (EatStage)
	{
	case EEatStage::Lunge:
		// Tabaga dalar.
		OutTarget = PivotLocation + Forward * 35.f + FVector(0.f, 0.f, -80.f);
		OutSpeed = 14.f;
		OutLean = 14.f;
		break;
	case EEatStage::Tear:
		// Lokmayi basi yana savurarak koparir.
		OutTarget = PivotLocation + Forward * 90.f + Right * (EatSide * 55.f) + FVector(0.f, 0.f, 8.f);
		OutSpeed = 11.f;
		OutRoll = -EatSide * 16.f;
		OutLean = 5.f;
		break;
	case EEatStage::Chew:
	default:
		// Agzi dolu cigner, gozu tabakta.
		ChewPhase += DeltaSeconds * 13.f;
		OutTarget = PivotLocation + Forward * 100.f + FVector(0.f, 0.f, -30.f + 9.f * FMath::Sin(ChewPhase));
		OutSpeed = 8.f;
		OutLean = 7.f;
		break;
	}
}

void ASofraGuest::NextEatStage()
{
	switch (EatStage)
	{
	case EEatStage::Chew:
		EatStage = EEatStage::Lunge;
		EatStageLeft = FMath::FRandRange(0.18f, 0.3f);
		break;
	case EEatStage::Lunge:
		EatStage = EEatStage::Tear;
		EatStageLeft = FMath::FRandRange(0.3f, 0.45f);
		EatSide = FMath::RandBool() ? 1.f : -1.f;
		if (FMath::FRand() < SpillChance)
		{
			Spill();
		}
		break;
	case EEatStage::Tear:
	default:
		EatStage = EEatStage::Chew;
		EatStageLeft = FMath::FRandRange(0.9f, 2.f);
		break;
	}
}

// ---------------------------------------------------------------- dokulen yemek

void ASofraGuest::SetSpillStyle(const FLinearColor& Color, bool bDrops)
{
	SpillColor = Color;
	bSpillDrops = bDrops;
}

void ASofraGuest::Spill()
{
	UStaticMesh* Mesh = bSpillDrops ? SpillDropMesh.Get() : SpillChunkMesh.Get();
	if (!Mesh || MaxSpill <= 0)
	{
		return;
	}

	const FVector Mouth = HeadPivot->GetComponentLocation() + HeadPivot->GetForwardVector() * 24.f;
	const FVector Forward = GetActorForwardVector();
	const FVector Right = GetActorRightVector();
	const int32 Count = bSpillDrops ? FMath::RandRange(2, 4) : FMath::RandRange(1, 3);

	for (int32 Index = 0; Index < Count; ++Index)
	{
		UStaticMeshComponent* Bit = nullptr;
		if (SpillBits.Num() < MaxSpill)
		{
			Bit = NewObject<UStaticMeshComponent>(this);
			Bit->SetMobility(EComponentMobility::Movable);
			Bit->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
			// Oyuncuya ve birbirine takilmasin.
			Bit->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Bit->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
			Bit->SetGenerateOverlapEvents(false);
			Bit->SetCastShadow(false);
			Bit->SetLinearDamping(0.4f);
			Bit->SetAngularDamping(0.8f);
			Bit->RegisterComponent();
			SpillBits.Add(Bit);
		}
		else
		{
			// Masada en eski kalan parca yeniden kullanilir.
			Bit = SpillBits[SpillCursor % SpillBits.Num()];
			++SpillCursor;
		}
		if (!Bit)
		{
			continue;
		}

		Bit->SetSimulatePhysics(false);
		Bit->SetStaticMesh(Mesh);
		const float Size = bSpillDrops ? FMath::FRandRange(0.018f, 0.03f) : FMath::FRandRange(0.025f, 0.055f);
		Bit->SetWorldScale3D(bSpillDrops
			? FVector(Size, Size, Size * 0.7f)
			: FVector(Size, Size * FMath::FRandRange(0.6f, 1.2f), Size * FMath::FRandRange(0.5f, 1.f)));
		Bit->SetWorldLocationAndRotation(Mouth + FMath::VRand() * 4.f, FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f)), false, nullptr, ETeleportType::TeleportPhysics);

		const float Roughness = bSpillDrops ? 0.25f : 0.9f;
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Bit->GetMaterial(0)))
		{
			MID->SetVectorParameterValue(TEXT("Color"), SpillColor);
			MID->SetScalarParameterValue(TEXT("Roughness"), Roughness);
		}
		else
		{
			SofraGraybox::Paint(Bit, SpillColor, 0.f, Roughness);
		}

		// Sadece fizik: bakis taramasini (Visibility) kesmez.
		Bit->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Bit->SetVisibility(true);
		Bit->SetSimulatePhysics(true);
		const FVector Velocity = Forward * FMath::FRandRange(20.f, 90.f)
			+ Right * (EatSide * FMath::FRandRange(40.f, 130.f))
			+ FVector(0.f, 0.f, FMath::FRandRange(60.f, 160.f));
		Bit->SetPhysicsLinearVelocity(Velocity);
		Bit->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::FRandRange(200.f, 700.f));
	}
}

void ASofraGuest::ClearSpill()
{
	for (UStaticMeshComponent* Bit : SpillBits)
	{
		if (!Bit) { continue; }
		Bit->SetSimulatePhysics(false);
		Bit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bit->SetVisibility(false);
	}
	SpillCursor = 0;
}
