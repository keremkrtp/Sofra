#include "SofraPlayerPawn.h"
#include "SofraDirector.h"
#include "SofraInteractable.h"
#include "Camera/CameraComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"

ASofraPlayerPawn::ASofraPlayerPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(85.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
}

void ASofraPlayerPawn::EnsureInputAssets()
{
	if (MappingContext)
	{
		return;
	}

	// Girdi asset'leri calisma aninda olusturulur; editorde ayrica asset gerekmez.
	LookAction = NewObject<UInputAction>(this, TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	InteractAction = NewObject<UInputAction>(this, TEXT("IA_Interact"));
	InteractAction->ValueType = EInputActionValueType::Boolean;

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Sofra"));
	MappingContext->MapKey(LookAction, EKeys::Mouse2D);
	MappingContext->MapKey(InteractAction, EKeys::LeftMouseButton);
	MappingContext->MapKey(InteractAction, EKeys::E);
}

void ASofraPlayerPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	EnsureInputAssets();

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ASofraPlayerPawn::OnLook);
		Input->BindAction(InteractAction, ETriggerEvent::Started, this, &ASofraPlayerPawn::OnInteract);
	}
}

void ASofraPlayerPawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	EnsureInputAssets();

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->ClearAllMappings();
			Subsystem->AddMappingContext(MappingContext, 0);
		}
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
	ApplyLook();
}

void ASofraPlayerPawn::SitAt(const FTransform& Seat)
{
	SetActorLocation(Seat.GetLocation());
	BaseYaw = Seat.Rotator().Yaw;
	LookYaw = 0.f;
	LookPitch = -8.f;
	SetActorRotation(FRotator(0.f, BaseYaw, 0.f));
	ApplyLook();
}

void ASofraPlayerPawn::ApplyLook()
{
	if (AController* C = GetController())
	{
		C->SetControlRotation(FRotator(LookPitch, BaseYaw + LookYaw, 0.f));
	}
}

void ASofraPlayerPawn::OnLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	LookYaw = FMath::Clamp(LookYaw + Axis.X * LookSensitivity, -MaxYaw, MaxYaw);
	const float PitchDelta = Axis.Y * LookSensitivity * (bInvertY ? -1.f : 1.f);
	LookPitch = FMath::Clamp(LookPitch + PitchDelta, MinPitch, MaxPitch);
	ApplyLook();
}

void ASofraPlayerPawn::OnInteract(const FInputActionValue& Value)
{
	// Odak bos olsa da bildirilir: elde tutulan nesne (tuzluk, kadeh) bakis yonune gore kullanilir.
	if (ASofraDirector* D = GetDirector())
	{
		D->PlayerInteract(Focus.Get());
	}
}

ASofraDirector* ASofraPlayerPawn::GetDirector()
{
	if (!Director.IsValid())
	{
		Director = ASofraDirector::Get(this);
	}
	return Director.Get();
}

void ASofraPlayerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 1, 2, 3: servise atla (test ve sunum icin).
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		struct FJump { FKey Key; ESofraService Value; };
		const FJump Jumps[] = {
			{ EKeys::One, ESofraService::Bread },
			{ EKeys::Two, ESofraService::Soup },
			{ EKeys::Three, ESofraService::Masked },
			{ EKeys::Four, ESofraService::Salt },
			{ EKeys::Five, ESofraService::Goblet },
		};
		for (const FJump& Jump : Jumps)
		{
			if (PC->WasInputKeyJustPressed(Jump.Key))
			{
				if (ASofraDirector* D = GetDirector())
				{
					D->JumpToService(Jump.Value);
				}
			}
		}
	}

	// Neye baktigini bul: kol mesafesinde ince bir kure supurmesi.
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * Reach;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SofraFocus), false, this);
	FHitResult Hit;
	GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(4.f), Params);

	ASofraInteractable* NewFocus = Cast<ASofraInteractable>(Hit.GetActor());
	if (NewFocus != Focus.Get())
	{
		Focus = NewFocus;
		if (ASofraDirector* D = GetDirector())
		{
			D->ReportFocus(NewFocus);
		}
	}
}
