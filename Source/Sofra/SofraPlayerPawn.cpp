#include "SofraPlayerPawn.h"
#include "SofraDirector.h"
#include "SofraInteractable.h"
#include "SofraTypes.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const float ReachDuration = 0.42f;

	// Yonetmenle ayni ada ("LogSofra") yazar; ayri kimlik, unity derlemede cakismasin diye.
	static struct FLogCategorySofraInput : public FLogCategory<ELogVerbosity::Log, ELogVerbosity::All>
	{
		FLogCategorySofraInput() : FLogCategory(TEXT("LogSofra")) {}
	} LogSofraInput;

	// -SofraInputLog: gercek girdi testi icin tus/odak olaylari loga yazilir.
	bool InputLogOn()
	{
		static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("SofraInputLog"));
		return bOn;
	}
}

ASofraPlayerPawn::ASofraPlayerPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(85.f);

	// El ve kol dunya konumuyla surulur (TickHand); carpismasiz ve golgesiz.
	auto MakePart = [this](const TCHAR* Name, UStaticMesh* MeshAsset, const FVector& Scale)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
		Part->SetupAttachment(Root);
		Part->SetStaticMesh(MeshAsset);
		Part->SetUsingAbsoluteLocation(true);
		Part->SetUsingAbsoluteRotation(true);
		Part->SetUsingAbsoluteScale(true);
		Part->SetWorldScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		return Part;
	};
	HandMesh = MakePart(TEXT("HandMesh"), SphereMesh.Object, FVector(0.14f, 0.11f, 0.07f));
	ArmMesh = MakePart(TEXT("ArmMesh"), CylinderMesh.Object, FVector(0.075f, 0.075f, 0.5f));
	LeftHandMesh = MakePart(TEXT("LeftHandMesh"), SphereMesh.Object, FVector(0.14f, 0.11f, 0.07f));
	LeftArmMesh = MakePart(TEXT("LeftArmMesh"), CylinderMesh.Object, FVector(0.075f, 0.075f, 0.5f));
	PourStream = MakePart(TEXT("PourStream"), CylinderMesh.Object, FVector(0.022f, 0.022f, 0.8f));
	PourStream->SetVisibility(false);
	MorselMesh = MakePart(TEXT("MorselMesh"), SphereMesh.Object, FVector(0.07f, 0.06f, 0.05f));
	MorselMesh->SetVisibility(false);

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
	// Iki el: sol tus (ve E) sag el, sag tus sol el.
	InteractLeftAction = NewObject<UInputAction>(this, TEXT("IA_InteractLeft"));
	InteractLeftAction->ValueType = EInputActionValueType::Boolean;
	MappingContext->MapKey(InteractLeftAction, EKeys::RightMouseButton);
}

void ASofraPlayerPawn::BeginPlay()
{
	Super::BeginPlay();
	// El: ten rengi, kol: koyu kumas.
	SofraGraybox::Paint(HandMesh, FLinearColor(0.78f, 0.6f, 0.46f), 0.05f, 0.6f);
	SofraGraybox::Paint(ArmMesh, FLinearColor(0.1f, 0.08f, 0.12f));
	SofraGraybox::Paint(LeftHandMesh, FLinearColor(0.78f, 0.6f, 0.46f), 0.05f, 0.6f);
	SofraGraybox::Paint(LeftArmMesh, FLinearColor(0.1f, 0.08f, 0.12f));
	SofraGraybox::Paint(PourStream, FLinearColor(0.45f, 0.01f, 0.02f), 1.5f, 0.3f);

	// Muma odakta alan derinligi: ayarlar hazir, agirligi odakla birlikte acilir.
	Camera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
	Camera->PostProcessSettings.bOverride_DepthOfFieldFstop = true;
	Camera->PostProcessSettings.DepthOfFieldFstop = CandleFocusFstop;
	Camera->PostProcessBlendWeight = 0.f;
}

void ASofraPlayerPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	EnsureInputAssets();

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ASofraPlayerPawn::OnLook);
		Input->BindAction(InteractAction, ETriggerEvent::Started, this, &ASofraPlayerPawn::OnInteract);
		// Basili tutma: tus birakilinca lokma yarida kesilir.
		Input->BindAction(InteractAction, ETriggerEvent::Completed, this, &ASofraPlayerPawn::OnInteractReleased);
		Input->BindAction(InteractAction, ETriggerEvent::Canceled, this, &ASofraPlayerPawn::OnInteractReleased);
		Input->BindAction(InteractLeftAction, ETriggerEvent::Started, this, &ASofraPlayerPawn::OnInteractLeft);
		Input->BindAction(InteractLeftAction, ETriggerEvent::Completed, this, &ASofraPlayerPawn::OnInteractLeftReleased);
		Input->BindAction(InteractLeftAction, ETriggerEvent::Canceled, this, &ASofraPlayerPawn::OnInteractLeftReleased);
	}
	// Herhangi bir tus: acilis kartini gecer. Tusu tuketmez ki diger baglamalar calissin.
	if (PlayerInputComponent)
	{
		FInputKeyBinding& AnyKeyBinding = PlayerInputComponent->BindKey(EKeys::AnyKey, IE_Pressed, this, &ASofraPlayerPawn::OnAnyKey);
		AnyKeyBinding.bConsumeInput = false;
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
	TargetYaw = LookYaw;
	TargetPitch = LookPitch;
	FocusLeft = 0.f;
	SetActorRotation(FRotator(0.f, BaseYaw, 0.f));
	ApplyLook();
	bHandPlaced = false;
}

void ASofraPlayerPawn::ApplyLook()
{
	if (AController* C = GetController())
	{
		AppliedRotation = FRotator(LookPitch, BaseYaw + LookYaw, 0.f);
		bLookApplied = true;
		C->SetControlRotation(AppliedRotation);
	}
}

void ASofraPlayerPawn::SyncLook()
{
	// Bakis disaridan (test, baska kod) degistirilmis olabilir: ic degerleri ona esitle.
	if (const AController* C = GetController())
	{
		const FRotator Rotation = C->GetControlRotation();
		LookYaw = FMath::Clamp(FMath::FindDeltaAngleDegrees(BaseYaw, Rotation.Yaw), -MaxYaw, MaxYaw);
		LookPitch = FMath::Clamp(FRotator::NormalizeAxis(Rotation.Pitch), MinPitch, MaxPitch);
		TargetYaw = LookYaw;
		TargetPitch = LookPitch;
	}
}

void ASofraPlayerPawn::OnLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (FocusLeft > 0.f)
	{
		// Mum odagi: kilit acik degilse fare oynar oynamaz donus biter, oyuncu kendi bakar.
		if (bCandleFocusLocksMouse)
		{
			return;
		}
		if (!Axis.IsNearlyZero())
		{
			FocusLeft = 0.f;
			TargetYaw = LookYaw;
			TargetPitch = LookPitch;
		}
	}
	// Fare hedefi cevirir; yumusatma kapaliysa (LookSmoothing 0) kamera ayni karede oraya gecer.
	TargetYaw = FMath::Clamp(TargetYaw + Axis.X * LookSensitivity, -MaxYaw, MaxYaw);
	const float PitchDelta = Axis.Y * LookSensitivity * (bInvertY ? -1.f : 1.f);
	TargetPitch = FMath::Clamp(TargetPitch + PitchDelta, MinPitch, MaxPitch);
}

void ASofraPlayerPawn::OnInteract(const FInputActionValue& Value)
{
	// Odak bos olsa da bildirilir: elde tutulan nesne (tuzluk, kadeh) bakis yonune gore kullanilir.
	if (ASofraDirector* D = GetDirector())
	{
		// Acilis karti ekrandayken tik/E sadece karti gecer; masaya dokunmaz.
		if (D->IsIntro())
		{
			D->SkipIntro();
			return;
		}
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI sol tus basildi (sag el), odak=%s"), Focus.IsValid() ? *Focus->ItemId.ToString() : TEXT("yok")); }
		// Yemek basili tutarak yenir (yonetmen her karede bakar); diger nesneler tek tikla.
		D->SetHoldInput(true, false);
		D->PlayerInteract(Focus.Get());
	}
}

void ASofraPlayerPawn::OnInteractReleased(const FInputActionValue& Value)
{
	if (ASofraDirector* D = GetDirector())
	{
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI sol tus birakildi")); }
		D->SetHoldInput(false, false);
	}
}

void ASofraPlayerPawn::OnInteractLeft(const FInputActionValue& Value)
{
	// Sag fare tusu: sol el. Ayni yol, el bilgisi yonetmene gider.
	if (ASofraDirector* D = GetDirector())
	{
		if (D->IsIntro())
		{
			D->SkipIntro();
			return;
		}
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI sag tus basildi (sol el), odak=%s"), Focus.IsValid() ? *Focus->ItemId.ToString() : TEXT("yok")); }
		D->SetHoldInput(true, true);
		D->PlayerInteract(Focus.Get());
	}
}

void ASofraPlayerPawn::OnInteractLeftReleased(const FInputActionValue& Value)
{
	if (ASofraDirector* D = GetDirector())
	{
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI sag tus birakildi")); }
		D->SetHoldInput(false, true);
	}
}

void ASofraPlayerPawn::SetBiteHand(bool bLeft, bool bActive, const FVector& WorldPoint, bool bMorsel)
{
	bBiteHand = bActive;
	bBiteLeft = bLeft;
	bBiteMorsel = bActive && bMorsel;
	BitePoint = WorldPoint;
}

FVector ASofraPlayerPawn::GetMouthPoint() const
{
	// Ekranin alt ortasi: lokma gozun onunden gecip kaybolur.
	// Uzanan elin tarafina kayik: hangi elin yedigi okunur, ekranin ortasi kapanmaz.
	return Camera->GetComponentLocation() + Camera->GetForwardVector() * 30.f - Camera->GetUpVector() * 17.f + Camera->GetRightVector() * (bBiteLeft ? -9.f : 9.f);
}

void ASofraPlayerPawn::SetMorselColor(const FLinearColor& Color)
{
	SofraGraybox::Paint(MorselMesh, Color, 0.15f, 0.7f);
}

void ASofraPlayerPawn::OnAnyKey()
{
	// Herhangi bir tus ya da fare tusu acilis kartini gecer.
	if (ASofraDirector* D = GetDirector())
	{
		D->SkipIntro();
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

void ASofraPlayerPawn::ReachTo(const FVector& WorldPoint, bool bLeft)
{
	bReachLeftHand = bLeft;
	ReachPoint = WorldPoint;
	ReachLeft = ReachDuration;
}

void ASofraPlayerPawn::SetHeldActor(AActor* Actor, float ReleaseAfter)
{
	HeldActor = Actor;
	HeldRelease = ReleaseAfter;
	if (!Actor)
	{
		PourLeft = 0.f;
	}
}

void ASofraPlayerPawn::StartPour(float Seconds)
{
	PourLeft = Seconds;
	PourTotal = Seconds;
}

void ASofraPlayerPawn::FlinchTo(float Yaw, float Pitch)
{
	SyncLook();
	FlinchYaw = FMath::Clamp(Yaw, -MaxYaw, MaxYaw);
	FlinchPitch = FMath::Clamp(Pitch, MinPitch, MaxPitch);
	FlinchLeft = 0.45f;
}

void ASofraPlayerPawn::FocusOn(const FVector& WorldPoint, float Seconds, float TurnSeconds)
{
	SyncLook();
	FocusPoint = WorldPoint;
	FocusFromYaw = LookYaw;
	FocusFromPitch = LookPitch;
	FocusElapsed = 0.f;
	FocusTurn = FMath::Max(TurnSeconds, 0.05f);
	FocusLeft = FMath::Max(Seconds, FocusTurn);
	if (CandleFocusMaxTime > 0.f)
	{
		// Donus kisa tutulur: bakis muma gider ama oyuncuyu orada tutmaz.
		FocusTurn = FMath::Min(FocusTurn, CandleFocusMaxTime);
		FocusLeft = FMath::Min(FocusLeft, CandleFocusMaxTime);
	}
	FlinchLeft = 0.f;
}

void ASofraPlayerPawn::TickLook(float DeltaSeconds)
{
	const AController* C = GetController();
	if (!C)
	{
		return;
	}

	// Baska kod (otomatik test) kamerayi kendisi cevirdiyse ona uy: odak ve yumusatma onu ezmesin.
	if (bLookApplied && !C->GetControlRotation().Equals(AppliedRotation, 0.05f))
	{
		SyncLook();
		FocusLeft = 0.f;
		FlinchLeft = 0.f;
	}

	if (FocusLeft > 0.f)
	{
		// Nereye bakiyor olursa olsun muma doner, sonra orada kalir.
		FocusLeft -= DeltaSeconds;
		FocusElapsed += DeltaSeconds;
		const FVector Eye = Camera->GetComponentLocation();
		const FRotator ToPoint = (FocusPoint - Eye).Rotation();
		const float ToYaw = FMath::Clamp(FMath::FindDeltaAngleDegrees(BaseYaw, ToPoint.Yaw), -MaxYaw, MaxYaw);
		const float ToPitch = FMath::Clamp(FRotator::NormalizeAxis(ToPoint.Pitch), MinPitch, MaxPitch);
		const float Alpha = FMath::SmoothStep(0.f, 1.f, FocusElapsed / FocusTurn);
		LookYaw = FMath::Lerp(FocusFromYaw, ToYaw, Alpha);
		LookPitch = FMath::Lerp(FocusFromPitch, ToPitch, Alpha);
		TargetYaw = LookYaw;
		TargetPitch = LookPitch;
		Camera->PostProcessSettings.DepthOfFieldFocalDistance = FMath::Max(static_cast<float>(FVector::Dist(Eye, FocusPoint)), 10.f);
	}
	else if (FlinchLeft > 0.f)
	{
		FlinchLeft -= DeltaSeconds;
		LookYaw = FMath::FInterpTo(LookYaw, FlinchYaw, DeltaSeconds, 9.f);
		LookPitch = FMath::FInterpTo(LookPitch, FlinchPitch, DeltaSeconds, 9.f);
		TargetYaw = LookYaw;
		TargetPitch = LookPitch;
	}
	else
	{
		// Varsayilan: fare dogrudan cevirir. LookSmoothing > 0 ise yumusak takip, MaxTurnRate > 0 ise hiz siniri.
		const float MaxStep = MaxTurnRate > 0.f ? MaxTurnRate * DeltaSeconds : 100000.f;
		const float WantYaw = LookSmoothing > 0.f ? FMath::FInterpTo(LookYaw, TargetYaw, DeltaSeconds, LookSmoothing) : TargetYaw;
		const float WantPitch = LookSmoothing > 0.f ? FMath::FInterpTo(LookPitch, TargetPitch, DeltaSeconds, LookSmoothing) : TargetPitch;
		LookYaw += FMath::Clamp(WantYaw - LookYaw, -MaxStep, MaxStep);
		LookPitch += FMath::Clamp(WantPitch - LookPitch, -MaxStep, MaxStep);
	}
	ApplyLook();

	// Odakta mum net, arkasi bulanik; odak bitince yavasca kaybolur.
	const float BlurTarget = (bCandleFocusBlur && FocusLeft > 0.f) ? 1.f : 0.f;
	BlurWeight = FMath::FInterpConstantTo(BlurWeight, BlurTarget, DeltaSeconds, 2.5f);
	Camera->PostProcessSettings.DepthOfFieldFstop = CandleFocusFstop;
	Camera->PostProcessBlendWeight = BlurWeight;
}

void ASofraPlayerPawn::TickHand(float DeltaSeconds)
{
	const FTransform Body = GetActorTransform();
	const FVector RestRight = Body.TransformPosition(HandRest);
	const FVector RestLeft = Body.TransformPosition(FVector(HandRest.X, -HandRest.Y, HandRest.Z));
	// Hangi el is goruyor: tutan, lokma alan ya da uzanan el. Digeri masada bekler.
	const bool bUseLeft = HeldActor.IsValid() ? bHeldLeft : (bBiteHand ? bBiteLeft : (ReachLeft > 0.f && bReachLeftHand));
	FVector Want = bUseLeft ? RestLeft : RestRight;
	float Speed = 9.f;

	if (const AActor* Item = HeldActor.Get())
	{
		// Nesnenin hemen altindan, dis yanindan kavrar.
		Want = Item->GetActorLocation() + Camera->GetRightVector() * (bUseLeft ? -5.f : 5.f) - Camera->GetUpVector() * 5.f - Camera->GetForwardVector() * 2.f;
		Speed = 30.f;
		if (HeldRelease > 0.f)
		{
			HeldRelease -= DeltaSeconds;
			if (HeldRelease <= 0.f)
			{
				HeldActor.Reset();
				PourLeft = 0.f;
			}
		}
	}
	else if (bBiteHand)
	{
		// Lokma: yonetmenin verdigi noktayi yakindan izler.
		Want = BitePoint;
		Speed = 22.f;
	}
	else if (ReachLeft > 0.f)
	{
		ReachLeft -= DeltaSeconds;
		if (ReachLeft > ReachDuration * 0.4f)
		{
			Want = ReachPoint + FVector(0.f, bUseLeft ? -3.f : 3.f, 3.f);
			Speed = 24.f;
		}
	}

	if (!bHandPlaced)
	{
		bHandPlaced = true;
		HandLocation = RestRight;
		LeftHandLocation = RestLeft;
	}
	HandLocation = FMath::VInterpTo(HandLocation, bUseLeft ? RestRight : Want, DeltaSeconds, bUseLeft ? 9.f : Speed);
	LeftHandLocation = FMath::VInterpTo(LeftHandLocation, bUseLeft ? Want : RestLeft, DeltaSeconds, bUseLeft ? Speed : 9.f);
	const FVector ActiveHand = bUseLeft ? LeftHandLocation : HandLocation;

	// Iki el, iki kol: sag el sag omuzdan, sol el sol omuzdan cikar.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bLeftSide = Side == 1;
		const FVector At = bLeftSide ? LeftHandLocation : HandLocation;
		UStaticMeshComponent* SideHand = bLeftSide ? LeftHandMesh.Get() : HandMesh.Get();
		UStaticMeshComponent* SideArm = bLeftSide ? LeftArmMesh.Get() : ArmMesh.Get();
		SideHand->SetWorldLocationAndRotation(At, FRotator(0.f, BaseYaw, 0.f));
		const FVector Shoulder = Body.TransformPosition(FVector(ShoulderOffset.X, bLeftSide ? -ShoulderOffset.Y : ShoulderOffset.Y, ShoulderOffset.Z));
		const FVector Delta = At - Shoulder;
		SideArm->SetWorldLocationAndRotation(Shoulder + Delta * 0.5f, FRotationMatrix::MakeFromZ(Delta).Rotator());
		SideArm->SetWorldScale3D(FVector(0.075f, 0.075f, FMath::Max(Delta.Size(), 1.f) / 100.f));
	}

	// Eldeki lokma: parmaklarin ucunda, agza giderken gorunur.
	MorselMesh->SetVisibility(bBiteMorsel);
	if (bBiteMorsel)
	{
		MorselMesh->SetWorldLocationAndRotation(ActiveHand + FVector(0.f, 0.f, 5.f) + Camera->GetForwardVector() * 4.f, FRotator(0.f, BaseYaw, 0.f));
	}

	// Sarap: kadeh egildikten biraz sonra akmaya baslar.
	bool bStream = false;
	if (PourLeft > 0.f)
	{
		PourLeft -= DeltaSeconds;
		const AActor* Item = HeldActor.Get();
		if (Item && PourTotal - PourLeft > 0.3f)
		{
			bStream = true;
			const FVector Top = Item->GetActorLocation() + Item->GetActorUpVector() * 8.f;
			const float Height = FMath::Max(Top.Z - (GetActorLocation().Z - 118.f), 10.f);
			PourStream->SetWorldLocation(Top - FVector(0.f, 0.f, Height * 0.5f));
			PourStream->SetWorldScale3D(FVector(0.022f, 0.022f, Height / 100.f));
		}
	}
	PourStream->SetVisibility(bStream);
}

void ASofraPlayerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 1-5: servise atla (test ve sunum icin).
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		// Ust sira rakamlar ve numpad (NumLock acikken). bJump=false: sadece acilis kartini gecer.
		struct FJump { FKey Key; ESofraService Value; bool bJump; };
		const FJump Jumps[] = {
			{ EKeys::One, ESofraService::Bread, true },
			{ EKeys::Two, ESofraService::Soup, true },
			{ EKeys::Three, ESofraService::Masked, true },
			{ EKeys::Four, ESofraService::Salt, true },
			{ EKeys::Five, ESofraService::Goblet, true },
			{ EKeys::NumPadOne, ESofraService::Bread, true },
			{ EKeys::NumPadTwo, ESofraService::Soup, true },
			{ EKeys::NumPadThree, ESofraService::Masked, true },
			{ EKeys::NumPadFour, ESofraService::Salt, true },
			{ EKeys::NumPadFive, ESofraService::Goblet, true },
			{ EKeys::SpaceBar, ESofraService::Bread, false },
			{ EKeys::Enter, ESofraService::Bread, false },
		};
		for (const FJump& Jump : Jumps)
		{
			if (PC->WasInputKeyJustPressed(Jump.Key))
			{
				if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI klavye tusu: %s"), *Jump.Key.ToString()); }
				if (ASofraDirector* D = GetDirector())
				{
					if (Jump.bJump) { D->JumpToService(Jump.Value); }
					else { D->SkipIntro(); }
				}
			}
		}
	}

	if (InputLogOn() && GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		// Pencere odagi ve fare yakalama durumu degistikce loga yazilir (alt-tab sonrasi girdi geri geliyor mu).
		static int32 LastState = -1;
		const FViewport* View = GEngine->GameViewport->Viewport;
		const int32 State = (View->HasFocus() ? 1 : 0) | (View->HasMouseCapture() ? 2 : 0);
		if (State != LastState)
		{
			LastState = State;
			UE_LOG(LogSofraInput, Log, TEXT("GIRDI pencere: odak=%d fare yakalandi=%d"), State & 1, (State >> 1) & 1);
		}
		// Bakis degistikce (en cok saniyede iki kez) yazilir: fare hareketi oyuna ulasiyor mu.
		static float LastYaw = 0.f, LastPitch = 0.f, LastLookLog = -10.f;
		const float Now = GetWorld()->GetRealTimeSeconds();
		if (Now - LastLookLog > 0.5f && (FMath::Abs(LookYaw - LastYaw) > 0.5f || FMath::Abs(LookPitch - LastPitch) > 0.5f))
		{
			LastYaw = LookYaw; LastPitch = LookPitch; LastLookLog = Now;
			UE_LOG(LogSofraInput, Log, TEXT("GIRDI bakis: yaw %.1f pitch %.1f"), LookYaw, LookPitch);
		}
	}
	TickLook(DeltaSeconds);
	TickHand(DeltaSeconds);

	// Neye baktigini bul: kol mesafesinde ince bir kure supurmesi.
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * Reach;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SofraFocus), false, this);
	FHitResult Hit;
	GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(4.f), Params);

	ASofraInteractable* NewFocus = Cast<ASofraInteractable>(Hit.GetActor());
	if (NewFocus != Focus.Get())
	{
		// Bakilan nesne parlar: neye tiklanabildigi gorunsun.
		if (ASofraInteractable* Old = Focus.Get())
		{
			Old->SetHighlighted(false);
		}
		if (NewFocus)
		{
			NewFocus->SetHighlighted(true);
		}
		Focus = NewFocus;
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI odak: %s (bakis yaw %.1f pitch %.1f)"), NewFocus ? *NewFocus->ItemId.ToString() : TEXT("yok"), LookYaw, LookPitch); }
		if (ASofraDirector* D = GetDirector())
		{
			D->ReportFocus(NewFocus);
		}
	}
}
