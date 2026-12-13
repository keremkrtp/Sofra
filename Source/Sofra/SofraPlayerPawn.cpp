#include "SofraPlayerPawn.h"
#include "SofraBodyAnimInstance.h"
#include "SofraCandle.h"
#include "SofraDirector.h"
#include "SofraGameMode.h"
#include "SofraInteractable.h"
#include "SofraPerf.h"
#include "SofraTypes.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "TextureResource.h"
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
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(85.f);

	// Kalkan birinci sahis el ve kol icin kisa menzilli, golgesiz sicak dolgu isigi (odayi aydinlatmaz).
	HandFillLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("HandFillLight"));
	HandFillLight->SetupAttachment(Camera);
	HandFillLight->SetRelativeLocation(FVector(14.f, 0.f, 8.f));
	HandFillLight->SetIntensityUnits(ELightUnits::Candelas);
	HandFillLight->SetIntensity(0.f);
	HandFillLight->SetAttenuationRadius(82.f);
	HandFillLight->SetSourceRadius(9.f);
	HandFillLight->SetLightColor(FLinearColor(1.f, 0.67f, 0.34f));
	HandFillLight->SetSpecularScale(0.55f);
	HandFillLight->SetCastShadows(false);
	HandFillLight->SetVisibility(false);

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
	HandMesh = MakePart(TEXT("HandMesh"), SphereMesh.Object, FVector::OneVector);
	ArmMesh = MakePart(TEXT("ArmMesh"), CylinderMesh.Object, FVector(0.052f, 0.052f, 0.4f));
	LeftHandMesh = MakePart(TEXT("LeftHandMesh"), SphereMesh.Object, FVector::OneVector);
	LeftArmMesh = MakePart(TEXT("LeftArmMesh"), CylinderMesh.Object, FVector(0.052f, 0.052f, 0.4f));
	HandMesh->SetVisibility(false, false);
	LeftHandMesh->SetVisibility(false, false);

	// Bilek pivotlari: manset olcegi kol uzasa da bozulmasin diye ayri sabit olcekli bilesen.
	auto MakeWrist = [this](const TCHAR* Name)
	{
		USceneComponent* Wrist = CreateDefaultSubobject<USceneComponent>(FName(Name));
		Wrist->SetupAttachment(Root);
		Wrist->SetUsingAbsoluteLocation(true);
		Wrist->SetUsingAbsoluteRotation(true);
		Wrist->SetUsingAbsoluteScale(true);
		return Wrist;
	};
	WristRight = MakeWrist(TEXT("WristRight"));
	WristLeft = MakeWrist(TEXT("WristLeft"));
	SpoonPivot = MakeWrist(TEXT("SpoonPivot"));
	SpoonMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SpoonMesh"));
	SpoonMesh->SetupAttachment(SpoonPivot);
	SpoonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpoonMesh->SetCastShadow(false);
	SpoonMesh->SetVisibility(false);

	// Kasik icindeki corba yuzeyi, parlama, dokulme damlalari, ince buhar ve ortudeki sicrama lekesi.
	SpoonSoupMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SpoonSoupMesh"));
	SpoonSoupMesh->SetupAttachment(SpoonPivot);
	SpoonSoupMesh->SetStaticMesh(CylinderMesh.Object);
	SpoonSoupMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpoonSoupMesh->SetCastShadow(false);
	SpoonSoupMesh->SetVisibility(false);

	SpoonSoupSheen = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SpoonSoupSheen"));
	SpoonSoupSheen->SetupAttachment(SpoonPivot);
	SpoonSoupSheen->SetStaticMesh(CylinderMesh.Object);
	SpoonSoupSheen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpoonSoupSheen->SetCastShadow(false);
	SpoonSoupSheen->SetVisibility(false);

	SpoonDripStream = MakePart(TEXT("SpoonDripStream"), CylinderMesh.Object, FVector(0.005f, 0.005f, 0.08f));
	SpoonDripStream->SetVisibility(false);
	for (int32 I = 0; I < 4; ++I)
	{
		UStaticMeshComponent* Drop = MakePart(*FString::Printf(TEXT("SpoonDripDrop_%d"), I), SphereMesh.Object, FVector(0.008f, 0.008f, 0.015f));
		Drop->SetVisibility(false);
		SpoonDripDrops.Add(Drop);
	}
	for (int32 I = 0; I < 5; ++I)
	{
		UStaticMeshComponent* Steam = MakePart(*FString::Printf(TEXT("SpoonSteam_%d"), I), SphereMesh.Object, FVector(0.002f, 0.002f, 0.012f));
		Steam->SetVisibility(false);
		SpoonSteamMotes.Add(Steam);
	}
	for (int32 I = 0; I < 10; ++I)
	{
		UStaticMeshComponent* Stain = MakePart(*FString::Printf(TEXT("SpillStain_%d"), I), CylinderMesh.Object, FVector(0.06f, 0.05f, 0.002f));
		Stain->SetVisibility(false);
		SpillStainParts.Add(Stain);
	}

	// Elde koparilmis ekmek parcasi ve dokulen kirintilar.
	BreadPivot = MakeWrist(TEXT("BreadPivot"));
	BreadPieceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BreadPieceMesh"));
	BreadPieceMesh->SetupAttachment(BreadPivot);
	BreadPieceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BreadPieceMesh->SetCastShadow(false);
	BreadPieceMesh->SetVisibility(false);

	BreadCrumbFace = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BreadCrumbFace"));
	BreadCrumbFace->SetupAttachment(BreadPivot);
	BreadCrumbFace->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BreadCrumbFace->SetCastShadow(false);
	BreadCrumbFace->SetVisibility(false);

	for (int32 I = 0; I < 5; ++I)
	{
		UStaticMeshComponent* Crumb = MakePart(*FString::Printf(TEXT("BreadCrumb_%d"), I), CubeMesh.Object, FVector(0.005f, 0.004f, 0.004f));
		Crumb->SetVisibility(false);
		BreadCrumbParts.Add(Crumb);
	}

	auto MakeChild = [this](USceneComponent* Parent, const FString& Name, UStaticMesh* MeshAsset, const FVector& Loc, const FRotator& Rot, const FVector& Scale)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(FName(*Name));
		Part->SetupAttachment(Parent);
		Part->SetStaticMesh(MeshAsset);
		Part->SetRelativeLocationAndRotation(Loc, Rot);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		return Part;
	};

	// Iki el ve kaftan yeni: misafirlerin kaftan rengi ve parmakli/basparmakli el bicimiyle uyumlu.
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const bool bLeft = Index == 1;
		const float Side = bLeft ? -1.f : 1.f;
		const TCHAR* Tag = bLeft ? TEXT("Left") : TEXT("Right");
		USceneComponent* Hand = bLeft ? LeftHandMesh.Get() : HandMesh.Get();
		USceneComponent* Wrist = bLeft ? WristLeft.Get() : WristRight.Get();

		// Kaftan yeni manseti (Wrist yerel +Z ele dogru, -Z omuza dogru; avuctan geride temiz bilek acikligi).
		SleeveParts.Add(MakeChild(Wrist, FString::Printf(TEXT("CuffFlare_%s"), Tag), ConeMesh.Object, FVector(0.f, 0.f, -9.0f), FRotator(180.f, 0.f, 0.f), FVector(0.058f, 0.058f, 0.14f)));
		SleeveParts.Add(MakeChild(Wrist, FString::Printf(TEXT("CuffBand_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, -3.5f), FRotator::ZeroRotator, FVector(0.058f, 0.058f, 0.050f)));
		CuffTrimParts.Add(MakeChild(Wrist, FString::Printf(TEXT("CuffTrim_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, -1.2f), FRotator::ZeroRotator, FVector(0.061f, 0.061f, 0.013f)));
		CuffInnerParts.Add(MakeChild(Wrist, FString::Printf(TEXT("CuffInner_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, -0.6f), FRotator::ZeroRotator, FVector(0.049f, 0.049f, 0.006f)));
		SkinParts.Add(MakeChild(Wrist, FString::Printf(TEXT("WristSkin_%s"), Tag), CylinderMesh.Object, FVector(0.f, 0.f, 2.0f), FRotator::ZeroRotator, FVector(0.027f, 0.023f, 0.056f)));

		// Yassi avuc, dort ayri parmak (iki bogumlu) ve ic tarafta basparmak: masa kenarina yatar.
		SkinParts.Add(MakeChild(Hand, FString::Printf(TEXT("HandPalm_%s"), Tag), SphereMesh.Object, FVector(0.2f, 0.f, -0.18f), FRotator(-2.f, 0.f, 0.f), FVector(0.074f, 0.056f, 0.013f)));
		const float FingerY[4] = { -1.85f, -0.62f, 0.62f, 1.78f };
		const float ProxLen[4] = { 0.040f, 0.045f, 0.041f, 0.033f };
		const float TipLen[4] = { 0.028f, 0.032f, 0.029f, 0.023f };
		const float BaseX[4] = { 2.05f, 2.30f, 2.15f, 1.80f };
		const float FingerYaw[4] = { -3.5f, -1.0f, 1.5f, 4.5f };
		for (int32 F = 0; F < 4; ++F)
		{
			const float Yaw = FingerYaw[F] * Side;
			const float Y = FingerY[F] * Side;
			SkinParts.Add(MakeChild(Hand, FString::Printf(TEXT("HandFingerProx_%s_%d"), Tag, F), SphereMesh.Object,
				FVector(BaseX[F] + ProxLen[F] * 22.f, Y, -0.28f), FRotator(-5.f, Yaw, 0.f), FVector(ProxLen[F], 0.0115f, 0.010f)));
			SkinParts.Add(MakeChild(Hand, FString::Printf(TEXT("HandFingerTip_%s_%d"), Tag, F), SphereMesh.Object,
				FVector(BaseX[F] + ProxLen[F] * 44.f + TipLen[F] * 18.f, Y + Yaw * 0.03f, -0.58f), FRotator(-11.f, Yaw, 0.f), FVector(TipLen[F], 0.010f, 0.0085f)));
		}
		SkinParts.Add(MakeChild(Hand, FString::Printf(TEXT("HandThumbProx_%s"), Tag), SphereMesh.Object, FVector(0.5f, -2.35f * Side, -0.28f), FRotator(-4.f, -26.f * Side, 0.f), FVector(0.036f, 0.0135f, 0.0105f)));
		SkinParts.Add(MakeChild(Hand, FString::Printf(TEXT("HandThumbTip_%s"), Tag), SphereMesh.Object, FVector(1.85f, -3.10f * Side, -0.46f), FRotator(-8.f, -18.f * Side, 0.f), FVector(0.028f, 0.0115f, 0.009f)));
	}
	PourStream = MakePart(TEXT("PourStream"), CylinderMesh.Object, FVector(0.022f, 0.022f, 0.8f));
	PourStream->SetVisibility(false);
	MorselMesh = MakePart(TEXT("MorselMesh"), SphereMesh.Object, FVector(0.055f, 0.048f, 0.04f));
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
	// Iki el (Kerem onayi): sol fare tusu sol el, sag fare tusu (ve E) sag el.
	// Sofra kurali sag elle yemek: icgudusuyle sol tiklayan oyuncuyu komsusu ilk seferde uyarir.
	MappingContext->MapKey(InteractAction, EKeys::RightMouseButton);
	MappingContext->MapKey(InteractAction, EKeys::E);
	InteractLeftAction = NewObject<UInputAction>(this, TEXT("IA_InteractLeft"));
	InteractLeftAction->ValueType = EInputActionValueType::Boolean;
	MappingContext->MapKey(InteractLeftAction, EKeys::LeftMouseButton);
}

void ASofraPlayerPawn::BeginPlay()
{
	Super::BeginPlay();
	// Misafir kaftan kumas ailesi: koyu bordo-kahve kumas, sicak manset seridi ve dogal ten rengi.
	const FLinearColor Cloth(0.052f, 0.015f, 0.016f);
	const FLinearColor CuffTrim(0.11f, 0.072f, 0.048f);
	const FLinearColor CuffInner(0.008f, 0.004f, 0.004f);
	const FLinearColor HandSkin(0.21f, 0.115f, 0.076f);
	SofraGraybox::Paint(HandMesh, HandSkin, 0.f, 0.86f);
	SofraGraybox::Paint(ArmMesh, Cloth, 0.f, 0.94f);
	SofraGraybox::Paint(LeftHandMesh, HandSkin, 0.f, 0.86f);
	SofraGraybox::Paint(LeftArmMesh, Cloth, 0.f, 0.94f);
	for (UStaticMeshComponent* Part : SleeveParts) { SofraGraybox::Paint(Part, Cloth, 0.f, 0.94f); }
	for (UStaticMeshComponent* Part : CuffTrimParts) { SofraGraybox::Paint(Part, CuffTrim, 0.f, 0.92f); }
	for (UStaticMeshComponent* Part : CuffInnerParts) { SofraGraybox::Paint(Part, CuffInner, 0.f, 1.f); }
	for (UStaticMeshComponent* Part : SkinParts) { SofraGraybox::Paint(Part, HandSkin, 0.f, 0.86f); }
	SofraGraybox::Paint(PourStream, FLinearColor(0.45f, 0.01f, 0.02f), 1.5f, 0.3f);
	// Gercek eller ve koyu kaftan kollari (Tripo). Model yoksa yukaridaki koddan kurulan el, manset ve ince kol kalir.
	const FLinearColor Skin(0.86f, 0.8f, 0.76f);
	bHandModels = SofraLimbs::SetupHand(HandMesh, true, Skin) && SofraLimbs::SetupHand(LeftHandMesh, false, Skin);
	const FLinearColor SleeveTint(1.4f, 1.25f, 1.6f);
	bSleeveModels = SofraLimbs::SetupSleeve(ArmMesh, false, SleeveTint) && SofraLimbs::SetupSleeve(LeftArmMesh, false, SleeveTint);
	if (bHandModels)
	{
		// Gercek modeller varken koddan kurulan parmak, bilek ve manset parcalari gorunmez (cift el, cift kol olmasin).
		HandMesh->SetVisibility(true, false);
		LeftHandMesh->SetVisibility(true, false);
		for (UStaticMeshComponent* Part : SleeveParts) { Part->SetVisibility(false, false); }
		for (UStaticMeshComponent* Part : CuffTrimParts) { Part->SetVisibility(false, false); }
		for (UStaticMeshComponent* Part : CuffInnerParts) { Part->SetVisibility(false, false); }
		for (UStaticMeshComponent* Part : SkinParts) { Part->SetVisibility(false, false); }
	}

	// Corba ve yahni servisinde eldeki kasik: SM_Kasik modeli (+Y cukur -> -90 yaw ile +X ileri, sap tutma ekseninde).
	SpoonMat = SofraModels::Fit(SpoonMesh, TEXT("Kasik"), SofraModels::EFit::Longest, 21.f, FRotator(0.f, -90.f, 0.f), FVector(4.2f, 0.f, 0.f), true);
	bHasSpoonModel = SpoonMat != nullptr;
	SpoonMesh->SetVisibility(false);
	bHasBreadPieceModel = SofraModels::Fit(BreadPieceMesh, TEXT("Ekmek"), SofraModels::EFit::Width, 9.2f, FRotator(-32.f, 38.f, -24.f), FVector::ZeroVector, true) != nullptr;
	if (bHasBreadPieceModel)
	{
		// Koparilmis dilim/parca orani: gercek SM_Ekmek dokusuyla asimetrik kaba koparilmis parca.
		const FVector BaseScale = BreadPieceMesh->GetRelativeScale3D();
		BreadPieceMesh->SetRelativeScale3D(FVector(BaseScale.X * 1.10f, BaseScale.Y * 0.72f, BaseScale.Z * 0.82f));
		if (UMaterialInstanceDynamic* LobeMat = SofraModels::Fit(BreadCrumbFace, TEXT("Ekmek"), SofraModels::EFit::Width, 5.8f, FRotator(48.f, -55.f, 22.f), FVector(-1.8f, 1.3f, -0.4f), true))
		{
			const FVector S2 = BreadCrumbFace->GetRelativeScale3D();
			BreadCrumbFace->SetRelativeScale3D(FVector(S2.X * 0.92f, S2.Y * 0.68f, S2.Z * 0.78f));
			LobeMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.22f, 1.12f, 0.92f));
			LobeMat->SetScalarParameterValue(TEXT("Emissive"), 0.03f);
		}
	}
	BreadPieceMesh->SetVisibility(false);
	BreadCrumbFace->SetVisibility(false);
	SetupHandVisuals();
	BuildSeatedBody();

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
	// Duraklatma ve menu tuslari: oyun duraklatilinca da okunur (bExecuteWhenPaused).
	if (PlayerInputComponent)
	{
		auto BindMenu = [this, PlayerInputComponent](FKey Key, void (ASofraPlayerPawn::*Func)(), bool bConsume)
		{
			FInputKeyBinding& Binding = PlayerInputComponent->BindKey(Key, IE_Pressed, this, Func);
			Binding.bExecuteWhenPaused = true;
			Binding.bConsumeInput = bConsume;
		};
		BindMenu(EKeys::Escape, &ASofraPlayerPawn::OnPauseToggle, true);
		BindMenu(EKeys::P, &ASofraPlayerPawn::OnPauseToggle, true);
		BindMenu(EKeys::W, &ASofraPlayerPawn::OnMenuUp, false);
		BindMenu(EKeys::Up, &ASofraPlayerPawn::OnMenuUp, false);
		BindMenu(EKeys::S, &ASofraPlayerPawn::OnMenuDown, false);
		BindMenu(EKeys::Down, &ASofraPlayerPawn::OnMenuDown, false);
		BindMenu(EKeys::A, &ASofraPlayerPawn::OnMenuLeft, false);
		BindMenu(EKeys::Left, &ASofraPlayerPawn::OnMenuLeft, false);
		BindMenu(EKeys::D, &ASofraPlayerPawn::OnMenuRight, false);
		BindMenu(EKeys::Right, &ASofraPlayerPawn::OnMenuRight, false);
		BindMenu(EKeys::Enter, &ASofraPlayerPawn::OnMenuSelect, false);
		BindMenu(EKeys::SpaceBar, &ASofraPlayerPawn::OnMenuSelect, false);
		BindMenu(EKeys::LeftMouseButton, &ASofraPlayerPawn::OnMenuClick, false);

		// Herhangi bir tus: acilis kartini gecer. Tusu tuketmez ki diger baglamalar calissin.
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
		if (ASofraDirector* D = GetDirector(); D && D->IsMenuOpen())
		{
			D->SyncMenuCursor();
		}
		else
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
		}
	}
	ApplyLook();
}

void ASofraPlayerPawn::SitAt(const FTransform& Seat)
{
	SetEyeContactPitchLimits(false);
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

void ASofraPlayerPawn::SetEyeContactPitchLimits(bool bWide)
{
	if (bWide)
	{
		if (!bEyePitchWide)
		{
			SavedMinPitch = MinPitch;
			SavedMaxPitch = MaxPitch;
			bEyePitchWide = true;
		}
		// Dikey goz temasi gecislerinde yukari ve asagi rahat kacis payi.
		MinPitch = FMath::Min(SavedMinPitch, -78.f);
		MaxPitch = FMath::Max(SavedMaxPitch, 65.f);
	}
	else if (bEyePitchWide)
	{
		MinPitch = SavedMinPitch;
		MaxPitch = SavedMaxPitch;
		bEyePitchWide = false;
		TargetPitch = FMath::Clamp(TargetPitch, MinPitch, MaxPitch);
		LookPitch = FMath::Clamp(LookPitch, MinPitch, MaxPitch);
		ApplyLook();
	}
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
	if (UGameplayStatics::IsGamePaused(this))
	{
		return;
	}
	if (const ASofraDirector* D = GetDirector(); D && D->IsMenuOpen())
	{
		return;
	}
	if (bTakenCamActive)
	{
		return;
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	if (bIntroCamActive)
	{
		const float Sens = LookSensitivity * MouseSpeedScale;
		const float PitchDelta = Axis.Y * Sens * (bInvertY ? -1.f : 1.f);
		IntroOffsetYaw = FMath::Clamp(IntroOffsetYaw + Axis.X * Sens, -25.f, 25.f);
		IntroOffsetPitch = FMath::Clamp(IntroOffsetPitch + PitchDelta, -25.f, 20.f);
		return;
	}
	if (ASofraDirector* D = GetDirector(); D && D->WantsSpoonMouse())
	{
		// Corba kasigi kalkarken fare yatay hareketi kasigi dengeler; bakis yerinde kalir.
		D->AddSpoonMouse(Axis.X * LookSensitivity * MouseSpeedScale);
		// Kadeh hizalamada dikey fare kadehi kaldirir/indirir (yukari arti).
		D->AddGobletMouse(Axis.Y * LookSensitivity * MouseSpeedScale * (bInvertY ? -1.f : 1.f));
		return;
	}
	if (FocusLeft > 0.f)
	{
		// Mum odagi: kilit acik degilse fare oynar oynamaz donus biter, oyuncu kendi bakar.
		if (bCandleFocusLocksMouse || bFocusLock)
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
	const float Sens = LookSensitivity * MouseSpeedScale;
	TargetYaw = FMath::Clamp(TargetYaw + Axis.X * Sens, -MaxYaw, MaxYaw);
	const float PitchDelta = Axis.Y * Sens * (bInvertY ? -1.f : 1.f);
	TargetPitch = FMath::Clamp(TargetPitch + PitchDelta, MinPitch, MaxPitch);
}

void ASofraPlayerPawn::OnInteract(const FInputActionValue& Value)
{
	if (UGameplayStatics::IsGamePaused(this))
	{
		return;
	}
	// Odak bos olsa da bildirilir: elde tutulan nesne (tuzluk, kadeh) bakis yonune gore kullanilir.
	if (ASofraDirector* D = GetDirector())
	{
		if (D->IsTitleScreen() || D->WasRecentlyUnpaused())
		{
			return;
		}
		// Acilis karti ekrandayken tik/E sadece karti gecer; masaya dokunmaz.
		if (D->IsIntro())
		{
			D->SkipIntro();
			return;
		}
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI sag tus basildi (sag el), odak=%s"), Focus.IsValid() ? *Focus->ItemId.ToString() : TEXT("yok")); }
		// Yemek basili tutarak yenir (yonetmen her karede bakar); diger nesneler tek tikla.
		D->SetHoldInput(true, false);
		D->PlayerInteract(Focus.Get());
	}
}

void ASofraPlayerPawn::OnInteractReleased(const FInputActionValue& Value)
{
	if (ASofraDirector* D = GetDirector())
	{
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI sag tus birakildi")); }
		D->SetHoldInput(false, false);
	}
}

void ASofraPlayerPawn::OnInteractLeft(const FInputActionValue& Value)
{
	if (UGameplayStatics::IsGamePaused(this))
	{
		return;
	}
	// Sol fare tusu: sol el. Ayni yol, el bilgisi yonetmene gider.
	if (ASofraDirector* D = GetDirector())
	{
		// Menuden donen tik masaya dokunmaz (sol tus menuyu de tiklar).
		if (D->IsTitleScreen() || D->WasRecentlyUnpaused())
		{
			return;
		}
		if (D->IsIntro())
		{
			D->SkipIntro();
			return;
		}
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI sol tus basildi (sol el), odak=%s"), Focus.IsValid() ? *Focus->ItemId.ToString() : TEXT("yok")); }
		D->SetHoldInput(true, true);
		D->PlayerInteract(Focus.Get());
	}
}

void ASofraPlayerPawn::OnInteractLeftReleased(const FInputActionValue& Value)
{
	if (ASofraDirector* D = GetDirector())
	{
		if (InputLogOn()) { UE_LOG(LogSofraInput, Log, TEXT("GIRDI sol tus birakildi")); }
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
	// Ekranin alt kenarina yakin ve uzanan elin tarafinda: ortadaki tabak ve nisangah kapanmaz.
	return Camera->GetComponentLocation() + Camera->GetForwardVector() * 32.f - Camera->GetUpVector() * 21.f + Camera->GetRightVector() * (bBiteLeft ? -13.f : 13.f);
}

void ASofraPlayerPawn::SetMorselColor(const FLinearColor& Color)
{
	SofraGraybox::Paint(MorselMesh, Color, 0.15f, 0.7f);
}

void ASofraPlayerPawn::OnAnyKey()
{
	if (UGameplayStatics::IsGamePaused(this))
	{
		return;
	}
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::P))
		{
			return;
		}
	}
	// Herhangi bir tus ya da fare tusu acilis kartini gecer.
	if (ASofraDirector* D = GetDirector())
	{
		D->SkipIntro();
	}
}

void ASofraPlayerPawn::OnPauseToggle()
{
	if (ASofraDirector* D = GetDirector())
	{
		D->TogglePause();
	}
}

void ASofraPlayerPawn::OnMenuUp()
{
	if (ASofraDirector* D = GetDirector(); D && D->IsMenuOpen())
	{
		D->PauseMenuMove(-1);
	}
}

void ASofraPlayerPawn::OnMenuDown()
{
	if (ASofraDirector* D = GetDirector(); D && D->IsMenuOpen())
	{
		D->PauseMenuMove(1);
	}
}

void ASofraPlayerPawn::OnMenuLeft()
{
	if (ASofraDirector* D = GetDirector(); D && D->IsMenuOpen())
	{
		D->PauseMenuAdjust(-1);
	}
}

void ASofraPlayerPawn::OnMenuRight()
{
	if (ASofraDirector* D = GetDirector(); D && D->IsMenuOpen())
	{
		D->PauseMenuAdjust(1);
	}
}

void ASofraPlayerPawn::OnMenuSelect()
{
	if (ASofraDirector* D = GetDirector(); D && D->IsMenuOpen())
	{
		D->PauseMenuSelect();
	}
}

void ASofraPlayerPawn::OnMenuClick()
{
	if (ASofraDirector* D = GetDirector(); D && D->IsMenuOpen())
	{
		if (const APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (ASofraHUD* HUD = Cast<ASofraHUD>(PC->GetHUD()))
			{
				HUD->HandleMenuClick(D);
			}
		}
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

void ASofraPlayerPawn::FocusOn(const FVector& WorldPoint, float Seconds, float TurnSeconds, bool bLong, bool bLock)
{
	SyncLook();
	FocusPoint = WorldPoint;
	FocusFromYaw = LookYaw;
	FocusFromPitch = LookPitch;
	FocusElapsed = 0.f;
	FocusTurn = FMath::Max(TurnSeconds, 0.05f);
	FocusLeft = FMath::Max(Seconds, FocusTurn);
	bFocusLock = bLock;
	if (CandleFocusMaxTime > 0.f && !bLong)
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
	if (bSuppressMotionBlur)
	{
		Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
		Camera->PostProcessSettings.MotionBlurAmount = 0.f;
		Camera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = (BlurWeight > 0.01f);
		Camera->PostProcessSettings.bOverride_DepthOfFieldFstop = (BlurWeight > 0.01f);
		Camera->PostProcessBlendWeight = 1.f;
	}
	else
	{
		Camera->PostProcessSettings.bOverride_MotionBlurAmount = false;
		Camera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
		Camera->PostProcessSettings.bOverride_DepthOfFieldFstop = true;
		Camera->PostProcessBlendWeight = BlurWeight;
	}

	// Ihlal aninda kisa keskin irkilme (kontrol acisini bozmadan yalniz yerel kamera sallantisi).
	if (PunishJoltLeft > 0.f)
	{
		PunishJoltLeft = FMath::Max(PunishJoltLeft - DeltaSeconds, 0.f);
		const float U = 1.f - (PunishJoltLeft / FMath::Max(PunishJoltDuration, 0.01f));
		const float Env = FMath::Sin(PI * FMath::Pow(FMath::Clamp(U, 0.f, 1.f), 0.45f)) * (1.f - U);
		Camera->SetRelativeLocation(FVector(-1.8f * Env, 0.f, -1.5f * Env));
		Camera->SetRelativeRotation(FRotator(-2.6f * Env, 0.f, -2.1f * Env));
	}
	else if (!Camera->GetRelativeLocation().IsNearlyZero())
	{
		// Yalniz konum sifirlanir: kamera kontrol acisini izledigi icin goreli donus her karede sifir degildir;
		// her karede donusu sifirlamak bileseni govde yonune cekip odak taramasini bozuyordu (tur 11 gerilemesi).
		Camera->SetRelativeLocation(FVector::ZeroVector);
		Camera->SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void ASofraPlayerPawn::TickHand(float DeltaSeconds)
{
	const FTransform Body = GetActorTransform();
	const FVector RestRight = Body.TransformPosition(HandRest);
	const FVector RestLeft = Body.TransformPosition(FVector(HandRest.X, -HandRest.Y, HandRest.Z));
	TickHandGestures(DeltaSeconds);
	// Hangi el is goruyor: tutan, lokma alan ya da uzanan el. Digeri masada bekler.
	bool bUseLeft = HeldActor.IsValid() ? bHeldLeft : (bBiteHand ? bBiteLeft : (ReachLeft > 0.f && bReachLeftHand));
	FVector Want = bUseLeft ? RestLeft : RestRight;
	float Speed = 9.f;
	const bool bTaskActive = bVisualPreview || HeldActor.IsValid() || bBiteHand || ReachLeft > 0.f;

	if (bVisualPreview)
	{
		ApplyVisualPreviewOverride(Want, bUseLeft, Speed);
	}
	else if (const AActor* Item = HeldActor.Get())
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
		// Lokma: yemege ve agza kendi yanindan yaklasir ki tabak, yemek ve ortadaki nisangah acik kalsin.
		const float SideSign = bUseLeft ? -1.f : 1.f;
		const FVector BodyRight = Body.GetUnitAxis(EAxis::Y);
		const FVector BodyForward = Body.GetUnitAxis(EAxis::X);
		Want = BitePoint + BodyRight * (SideSign * 10.5f) - BodyForward * 3.5f - Camera->GetUpVector() * 5.0f;
		Speed = 22.f;
	}
	else if (ReachLeft > 0.f)
	{
		ReachLeft -= DeltaSeconds;
		if (ReachLeft > ReachDuration * 0.4f)
		{
			const float SideSign = bUseLeft ? -1.f : 1.f;
			Want = ReachPoint + Body.GetUnitAxis(EAxis::Y) * (SideSign * 8.f) + FVector(0.f, 0.f, 1.5f);
			Speed = 24.f;
		}
	}

	if (!bHandPlaced)
	{
		bHandPlaced = true;
		HandLocation = RestRight;
		LeftHandLocation = RestLeft;
		TableSpoonMesh.Reset();
		if (GetWorld())
		{
			const FVector PlateSpot = Body.TransformPosition(FVector(73.f, 0.f, 0.f));
			float BestDistSq = FMath::Square(45.f);
			for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
			{
				if (!It->ActorHasTag(TEXT("Sofra.TableSpoon"))) { continue; }
				const float DistSq = FVector::DistSquared2D(It->GetActorLocation(), PlateSpot);
				if (DistSq < BestDistSq)
				{
					BestDistSq = DistSq;
					TableSpoonMesh = It->GetStaticMeshComponent();
				}
			}
		}
	}
	FVector WantRight = bUseLeft ? RestRight : Want;
	FVector WantLeft = bUseLeft ? Want : RestLeft;
	float SpeedRight = bUseLeft ? 9.f : Speed;
	float SpeedLeft = bUseLeft ? Speed : 9.f;
	float GestureOrientAlpha[2] = { 0.f, 0.f };
	FVector GestureFwd[2] = { Body.GetUnitAxis(EAxis::X), Body.GetUnitAxis(EAxis::X) };
	FVector GestureUp[2] = { FVector::UpVector, FVector::UpVector };
	bool bGestureSuppressSway[2] = { false, false };

	if (!bTaskActive)
	{
		const FVector BodyFwd = Body.GetUnitAxis(EAxis::X);
		const FVector BodyRight = Body.GetUnitAxis(EAxis::Y);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const bool bLeftSide = Side == 1;
			const float SideSign = bLeftSide ? -1.f : 1.f;
			FVector& SideWant = bLeftSide ? WantLeft : WantRight;
			float& SideSpeed = bLeftSide ? SpeedLeft : SpeedRight;

			if (HandGestureAlpha > 0.001f && HandGesture != ESofraGesture::None && HandGesture != ESofraGesture::Bow)
			{
				const bool bRaiseThis = (HandGesture == ESofraGesture::RaiseLeft && bLeftSide)
					|| (HandGesture == ESofraGesture::RaiseRight && !bLeftSide);
				if (bRaiseThis)
				{
					// El kadrajin kendi yaninda yukari kalkar, avuc ileri (yasliya) bakar; ortayi ve yan misafirleri kapatmaz.
					const FVector RaiseWorld = Body.TransformPosition(FVector(52.f, SideSign * 27.5f, -10.5f));
					SideWant = FMath::Lerp(SideWant, RaiseWorld, HandGestureAlpha);
					SideSpeed = 28.f;
					bGestureSuppressSway[Side] = true;
					GestureOrientAlpha[Side] = HandGestureAlpha;
					GestureFwd[Side] = (BodyFwd * 0.14f + FVector::UpVector * 0.99f).GetSafeNormal();
					FVector UpVec = (-BodyFwd * 0.92f + BodyRight * (SideSign * 0.36f));
					GestureUp[Side] = (UpVec - GestureFwd[Side] * FVector::DotProduct(UpVec, GestureFwd[Side])).GetSafeNormal();
				}
				else if (HandGesture == ESofraGesture::BothOnTable)
				{
					// Iki el tabagin iki yaninda ileri kayar, parmaklar duz ve acik masaya basar.
					const FVector FlatWorld = Body.TransformPosition(FVector(76.f, SideSign * 22.f, -42.5f));
					SideWant = FMath::Lerp(SideWant, FlatWorld, HandGestureAlpha);
					SideSpeed = 28.f;
					bGestureSuppressSway[Side] = true;
					GestureOrientAlpha[Side] = HandGestureAlpha;
					GestureFwd[Side] = (BodyFwd * 0.98f - BodyRight * (SideSign * 0.08f) - FVector::UpVector * 0.16f).GetSafeNormal();
					GestureUp[Side] = (FVector::UpVector - GestureFwd[Side] * FVector::DotProduct(FVector::UpVector, GestureFwd[Side])).GetSafeNormal();
				}
			}
			else if (HandTap[Side].bActive)
			{
				// Masa kenari parmak vurusu: kamera sabit, yalniz el kalkar, vurur ve kucuk bir sekme yapar.
				const FHandTapState& Tap = HandTap[Side];
				const float T = Tap.Elapsed;
				bGestureSuppressSway[Side] = true;
				SideSpeed = 54.f;
				if (Tap.bStrong)
				{
					float LiftCm = 0.f;
					float FwdX = 52.f;
					float PitchZ = -0.10f;
					if (T < 0.14f)
					{
						const float U = FMath::SmoothStep(0.f, 1.f, T / 0.14f);
						LiftCm = 21.0f * U;
						FwdX = FMath::Lerp(48.f, 52.f, U);
						PitchZ = FMath::Lerp(-0.15f, 0.36f, U);
					}
					else if (T < 0.20f)
					{
						const float U = (T - 0.14f) / 0.06f;
						LiftCm = 21.0f * (1.f - U * U);
						FwdX = FMath::Lerp(52.f, 56.f, U);
						PitchZ = FMath::Lerp(0.36f, -0.05f, U);
					}
					else
					{
						const float U = FMath::Clamp((T - 0.20f) / 0.14f, 0.f, 1.f);
						LiftCm = 3.8f * FMath::Sin(PI * U) * (1.f - 0.35f * U);
						FwdX = FMath::Lerp(56.f, HandRest.X, U);
						PitchZ = FMath::Lerp(-0.05f, -0.18f, U);
					}
					SideWant = Body.TransformPosition(FVector(FwdX, SideSign * 23.5f, -44.2f + LiftCm));
					GestureOrientAlpha[Side] = 1.f;
					GestureFwd[Side] = (BodyFwd * 0.94f - BodyRight * (SideSign * 0.06f) + FVector::UpVector * PitchZ).GetSafeNormal();
					GestureUp[Side] = (FVector::UpVector - GestureFwd[Side] * FVector::DotProduct(FVector::UpVector, GestureFwd[Side])).GetSafeNormal();
				}
				else
				{
					float LiftCm = 0.f;
					float FwdX = 50.f;
					float PitchZ = -0.26f;
					if (T < 0.09f)
					{
						const float U = FMath::SmoothStep(0.f, 1.f, T / 0.09f);
						LiftCm = 8.5f * U;
						FwdX = FMath::Lerp(46.f, 50.f, U);
						PitchZ = FMath::Lerp(-0.20f, -0.34f, U);
					}
					else if (T < 0.15f)
					{
						const float U = (T - 0.09f) / 0.06f;
						LiftCm = 8.5f * (1.f - U * U);
						FwdX = FMath::Lerp(50.f, 52.f, U);
						PitchZ = -0.34f;
					}
					else
					{
						const float U = FMath::Clamp((T - 0.15f) / 0.09f, 0.f, 1.f);
						LiftCm = 2.2f * FMath::Sin(PI * U);
						FwdX = FMath::Lerp(52.f, HandRest.X, U);
						PitchZ = FMath::Lerp(-0.32f, -0.20f, U);
					}
					SideWant = Body.TransformPosition(FVector(FwdX, SideSign * 25.5f, -44.0f + LiftCm));
					GestureOrientAlpha[Side] = 1.f;
					GestureFwd[Side] = (BodyFwd * 0.94f - BodyRight * (SideSign * 0.06f) + FVector::UpVector * PitchZ).GetSafeNormal();
					GestureUp[Side] = (FVector::UpVector - GestureFwd[Side] * FVector::DotProduct(FVector::UpVector, GestureFwd[Side])).GetSafeNormal();
				}
			}
		}
	}

	HandLocation = FMath::VInterpTo(HandLocation, WantRight, DeltaSeconds, SpeedRight);
	LeftHandLocation = FMath::VInterpTo(LeftHandLocation, WantLeft, DeltaSeconds, SpeedLeft);
	UpdateHandFillLight(DeltaSeconds, static_cast<float>(HandLocation.Z - RestRight.Z), static_cast<float>(LeftHandLocation.Z - RestLeft.Z));
	const FVector ActiveHand = bUseLeft ? LeftHandLocation : HandLocation;

	// Iki el, iki kol: sag el sag omuzdan, sol el sol omuzdan cikar.
	FRotator ActiveHandRot(0.f, BaseYaw, 0.f);
	const float Time = GetWorld()->GetTimeSeconds();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bLeftSide = Side == 1;
		const float SideSign = bLeftSide ? -1.f : 1.f;
		const bool bMoving = (HeldActor.IsValid() || bBiteHand || ReachLeft > 0.f || (bVisualPreview && VisualPreviewMode != 2)) && (bUseLeft == bLeftSide);
		FVector At = bLeftSide ? LeftHandLocation : HandLocation;
		UStaticMeshComponent* SideHand = bLeftSide ? LeftHandMesh.Get() : HandMesh.Get();
		UStaticMeshComponent* SideArm = bLeftSide ? LeftArmMesh.Get() : ArmMesh.Get();
		USceneComponent* SideWrist = bLeftSide ? WristLeft.Get() : WristRight.Get();

		const FVector Shoulder = Body.TransformPosition(FVector(ShoulderOffset.X, ShoulderOffset.Y * SideSign, ShoulderOffset.Z));
		if (bHandModels)
		{
			// Gercek el: bekleyen el masada nefesle hafifce inip kalkar; iki el ayni anda degil.
			if (!bMoving && !bGestureSuppressSway[Side])
			{
				At.Z += 0.45f * FMath::Sin(Time * 1.6f + Side * 1.9f);
				At.X += 0.25f * FMath::Sin(Time * 0.9f + Side * 2.7f);
			}
			// Parmaklar koldan devam eder ama yataya yakin; gevsek bilek: uclar hafif asagi.
			const FVector ToHand = At - Shoulder;
			FVector Forward = FVector(ToHand.X, ToHand.Y, ToHand.Z * 0.3f).GetSafeNormal();
			Forward = (Forward + FVector(0.f, 0.f, bMoving ? -0.38f : -0.22f)).GetSafeNormal();
			// Hizli giderken parmaklar geriden gelir (bilek one, uclar geride kalir).
			const FVector Velocity = (At - PrevHand[Side]) / FMath::Max(DeltaSeconds, 0.001f);
			PrevHand[Side] = At;
			const float Lag = FMath::Clamp(FVector::DotProduct(Velocity, Forward) / 500.f, -0.3f, 0.3f);
			Forward = (Forward + FVector(0.f, 0.f, Lag)).GetSafeNormal();
			// Avuc ice doner: bekleyen el az, uzanan daha cok, tutan el dik (kadehi yandan kavrar).
			const float WantRoll = bMoving ? (HeldActor.IsValid() ? 72.f : (bBiteHand ? 50.f : 38.f)) : 20.f;
			HandRoll[Side] = FMath::FInterpTo(HandRoll[Side], WantRoll, DeltaSeconds, 7.f);
			const bool bRightHand = !bLeftSide;
			FVector HandUpVec = SofraLimbs::HandUp(bRightHand, Forward, HandRoll[Side]);
			if (GestureOrientAlpha[Side] > 0.001f)
			{
				Forward = FMath::Lerp(Forward, GestureFwd[Side], GestureOrientAlpha[Side]).GetSafeNormal();
				HandUpVec = FMath::Lerp(HandUpVec, GestureUp[Side], GestureOrientAlpha[Side]);
				HandUpVec = (HandUpVec - Forward * FVector::DotProduct(HandUpVec, Forward)).GetSafeNormal();
			}
			const FTransform HandXf = SofraLimbs::HandTransform(bRightHand, At, Forward, HandUpVec, 19.f);
			SideHand->SetWorldTransform(HandXf);
			if (bUseLeft == bLeftSide)
			{
				// Kasik ve lokma bu cerceveyi izler: parmak yonu, yuvarlanma yok.
				const FRotator ForwardRot = Forward.Rotation();
				const float YawOff = FMath::Clamp(FMath::FindDeltaAngleDegrees(BaseYaw, ForwardRot.Yaw), -42.f, 42.f);
				ActiveHandRot = FRotator(FMath::Clamp(ForwardRot.Pitch * 0.45f, -18.f, 18.f), BaseYaw + YawOff, 0.f);
			}


			// Kol bilekte biter; manset bilegi biraz orter.
			const FVector ModelWrist = SofraLimbs::Wrist(bRightHand, HandXf) + Forward * 1.5f;
			if (bSleeveModels)
			{
				SideArm->SetWorldTransform(SofraLimbs::SleeveTransform(Shoulder, ModelWrist, 11.5f));
			}
			else
			{
				const FVector ToWrist = ModelWrist - Shoulder;
				SideArm->SetWorldLocationAndRotation(Shoulder + ToWrist * 0.5f, FRotationMatrix::MakeFromZ(ToWrist).Rotator());
				SideArm->SetWorldScale3D(FVector(0.075f, 0.075f, FMath::Max(ToWrist.Size(), 1.f) / 100.f));
			}
			continue;
		}

		// Model yoksa: koddan kurulan ince kaftan kolu, manset ve parmakli el.
		const FVector Delta = At - Shoulder;
		const float Dist = FMath::Max(Delta.Size(), 1.f);
		const FVector ArmDir = Delta / Dist;
		const FRotator ArmAlign = FRotationMatrix::MakeFromZ(ArmDir).Rotator();

		// El donusu: beklerken masada duz, uzanirken kol yonune ve hafif ice donuk.
		const FRotator ArmDirRot = ArmDir.Rotation();
		const float YawDelta = FMath::Clamp(FMath::FindDeltaAngleDegrees(BaseYaw, ArmDirRot.Yaw), -42.f, 42.f);
		const float HandYaw = bMoving ? (BaseYaw + YawDelta) : (BaseYaw - 12.f * SideSign);
		const float HandPitch = bMoving ? FMath::Clamp(ArmDirRot.Pitch * 0.45f, -18.f, 18.f) : -2.f;
		const float RollDeg = bMoving ? (-22.f * SideSign) : (-2.f * SideSign);
		const FRotator HandRot(HandPitch, HandYaw, RollDeg);
		SideHand->SetWorldLocationAndRotation(At, HandRot);
		if (bUseLeft == bLeftSide)
		{
			ActiveHandRot = HandRot;
		}

		// Manset bilekte sabit olcekli ve avucun gerisinde; ince kol yeni omuzdan manset tabanina uzanir.
		const FVector WristAt = At - ArmDir * 6.8f;
		SideWrist->SetWorldLocationAndRotation(WristAt, ArmAlign);
		const FVector SleeveEnd = At - ArmDir * 13.5f;
		const FVector SleeveDelta = SleeveEnd - Shoulder;
		const float SleeveLen = FMath::Max(SleeveDelta.Size(), 1.f);
		SideArm->SetWorldLocationAndRotation(Shoulder + SleeveDelta * 0.5f, FRotationMatrix::MakeFromZ(SleeveDelta).Rotator());
		SideArm->SetWorldScale3D(FVector(0.045f, 0.045f, SleeveLen / 100.f));
	}

	// Corba ve yahni servisinde elde SM_Kasik gorunur; egim, corba yuzeyi, damlama ve dokulme lekesi guncellenir.
	const ASofraDirector* ActiveDirector = GetDirector();
	const ESofraService ActiveService = ActiveDirector ? ActiveDirector->GetService() : ESofraService::Bread;
	UpdateSpoonAndMorselVisuals(DeltaSeconds, ActiveHand, ActiveHandRot, bUseLeft, ActiveDirector, static_cast<int32>(ActiveService));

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

	// 1-5: servise atla (test ve sunum icin). Acilis ekraninda ve menude calismaz.
	const ASofraDirector* MenuCheck = GetDirector();
	if (const APlayerController* PC = Cast<APlayerController>(GetController()); PC && (!MenuCheck || !MenuCheck->IsMenuOpen()))
	{
		// Ust sira rakamlar ve numpad (NumLock acikken). bJump=false: sadece acilis kartini gecer.
		struct FJump { FKey Key; ESofraService Value; bool bJump; };
		const FJump Jumps[] = {
			{ EKeys::One, ESofraService::Bread, true },
			{ EKeys::Two, ESofraService::Soup, true },
			{ EKeys::Three, ESofraService::Prayer, true },
			{ EKeys::Four, ESofraService::Masked, true },
			{ EKeys::Five, ESofraService::Rhythm, true },
			{ EKeys::Six, ESofraService::Salt, true },
			{ EKeys::Seven, ESofraService::Goblet, true },
			{ EKeys::NumPadOne, ESofraService::Bread, true },
			{ EKeys::NumPadTwo, ESofraService::Soup, true },
			{ EKeys::NumPadThree, ESofraService::Prayer, true },
			{ EKeys::NumPadFour, ESofraService::Masked, true },
			{ EKeys::NumPadFive, ESofraService::Rhythm, true },
			{ EKeys::NumPadSix, ESofraService::Salt, true },
			{ EKeys::NumPadSeven, ESofraService::Goblet, true },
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
		const APlayerController* LogPC = Cast<APlayerController>(GetController());
		const int32 State = (View->HasFocus() ? 1 : 0) | (View->HasMouseCapture() ? 2 : 0) | ((LogPC && LogPC->bShowMouseCursor) ? 4 : 0);
		if (State != LastState)
		{
			LastState = State;
			UE_LOG(LogSofraInput, Log, TEXT("GIRDI pencere: odak=%d fare yakalandi=%d imlec=%d"), State & 1, (State >> 1) & 1, (State >> 2) & 1);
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
	if (bTakenCamActive)
	{
		if (!bIntroHandsHidden)
		{
			TickHand(DeltaSeconds);
		}
		return;
	}
	if (bIntroCamActive)
	{
		TickIntroCamera(DeltaSeconds);
		if (!bIntroHandsHidden)
		{
			TickHand(DeltaSeconds);
		}
		return;
	}
	TickLook(DeltaSeconds);
	TickHand(DeltaSeconds);
	TickSeatedBody(DeltaSeconds);

	// Neye baktigini bul: kol mesafesinde ince bir kure supurmesi.
	const FVector Start = Camera->GetComponentLocation();
	// Yon kontrol acisindan: kamera bileseninin donusu yalniz goruntu aninda guncellenir.
	const FVector LookDir = GetController() ? GetController()->GetControlRotation().Vector() : Camera->GetForwardVector();
	const FVector End = Start + LookDir * Reach;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SofraFocus), false, this);
	FHitResult Hit;
	GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(4.f), Params);

	ASofraInteractable* NewFocus = Cast<ASofraInteractable>(Hit.GetActor());
	// Tani: taramanin vurdugu aktor/bilesen degistikce bir satir.
	if (InputLogOn())
	{
		static FString LastSweep;
		const FString Now = FString::Printf(TEXT("%s.%s basta-icinde=%d"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("yok"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("yok"), Hit.bStartPenetrating ? 1 : 0);
		if (Now != LastSweep) { LastSweep = Now; UE_LOG(LogSofraInput, Log, TEXT("GIRDI tarama: %s"), *Now); }
		static double LastGeo = 0.0;
		if (FPlatformTime::Seconds() - LastGeo > 2.0)
		{
			LastGeo = FPlatformTime::Seconds();
			TArray<FHitResult> All;
			GetWorld()->LineTraceMultiByChannel(All, Start, Start + LookDir * 400.f, ECC_Visibility);
			FString Names;
			for (const FHitResult& H : All) { Names += FString::Printf(TEXT("%s(%.0f) "), H.GetActor() ? *H.GetActor()->GetName() : TEXT("?"), H.Distance); }
			UE_LOG(LogSofraInput, Log, TEXT("GIRDI geo: bas %s ileri %s aktor %s reach %.0f isabet[%s]"), *Start.ToCompactString(), *LookDir.ToCompactString(), *GetActorLocation().ToCompactString(), Reach, *Names);
		}
	}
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

void ASofraPlayerPawn::SetupHandVisuals()
{
	// Birinci sahis kol ve el materyalleri: kalkan kolda manset ve parmaklar tamamen siyaha gomulmesin.
	if (UMaterialInstanceDynamic* MatR = ArmMesh ? Cast<UMaterialInstanceDynamic>(ArmMesh->GetMaterial(0)) : nullptr)
	{
		MatR->SetScalarParameterValue(TEXT("Emissive"), 0.025f);
	}
	if (UMaterialInstanceDynamic* MatL = LeftArmMesh ? Cast<UMaterialInstanceDynamic>(LeftArmMesh->GetMaterial(0)) : nullptr)
	{
		MatL->SetScalarParameterValue(TEXT("Emissive"), 0.025f);
	}
	// Kasik: koyu yenin onunde temiz secilsin diye acik oymali ahsap tonu.
	if (SpoonMat)
	{
		SpoonMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(2.55f, 2.05f, 1.42f));
		SpoonMat->SetScalarParameterValue(TEXT("Roughness"), 0.50f);
		SpoonMat->SetScalarParameterValue(TEXT("Emissive"), 0.06f);
	}
	// Corba yuzeyi, damlalar, ince buhar ve ortudeki dokulme lekesi materyalleri.
	const FLinearColor LentilSoup(0.56f, 0.155f, 0.020f);
	const FLinearColor LentilSheen(0.74f, 0.28f, 0.045f);
	const FLinearColor LentilDrip(0.64f, 0.18f, 0.022f);
	const FLinearColor LentilSoak(0.06f, 0.022f, 0.008f);
	const FLinearColor LentilStain(0.34f, 0.092f, 0.015f);
	SpoonSoupMat = SofraGraybox::Paint(SpoonSoupMesh, LentilSoup, 0.055f, 0.15f);
	SpoonSheenMat = SofraGraybox::Paint(SpoonSoupSheen, LentilSheen, 0.08f, 0.08f);
	SofraGraybox::Paint(SpoonDripStream, LentilDrip, 0.10f, 0.12f);
	for (UStaticMeshComponent* Drop : SpoonDripDrops)
	{
		SofraGraybox::Paint(Drop, LentilDrip, 0.12f, 0.12f);
	}
	for (UStaticMeshComponent* Steam : SpoonSteamMotes)
	{
		SofraGraybox::Paint(Steam, FLinearColor(0.85f, 0.78f, 0.68f), 0.55f, 0.95f);
	}
	for (int32 I = 0; I < SpillStainParts.Num(); ++I)
	{
		// Ilk iki parca ortuye emilen mat koyu islak halka, kalanlar ustteki parlak mercimek sicramalari.
		const bool bRing = I < 2;
		SofraGraybox::Paint(SpillStainParts[I], bRing ? LentilSoak : LentilStain, bRing ? 0.f : 0.022f, bRing ? 0.88f : 0.22f);
	}
	// Koparilmis ekmek parcasi ve dokulen kirintilar.
	for (int32 I = 0; I < BreadCrumbParts.Num(); ++I)
	{
		const bool bCrust = (I & 1) == 0;
		SofraGraybox::Paint(BreadCrumbParts[I], bCrust ? FLinearColor(0.50f, 0.30f, 0.12f) : FLinearColor(0.76f, 0.60f, 0.34f), 0.05f, 0.90f);
	}
	if (UMaterialInstanceDynamic* BreadMat = BreadPieceMesh ? Cast<UMaterialInstanceDynamic>(BreadPieceMesh->GetMaterial(0)) : nullptr)
	{
		BreadMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.06f, 0.96f, 0.84f));
		BreadMat->SetScalarParameterValue(TEXT("Emissive"), 0.03f);
	}
}

void ASofraPlayerPawn::SetVisualPreview(bool bEnable, int32 Mode, float Tilt, bool bLeftHand)
{
	bVisualPreview = bEnable;
	VisualPreviewMode = Mode;
	VisualPreviewTilt = Tilt;
	bVisualPreviewLeft = bLeftHand;
	if (bEnable && Mode == 2)
	{
		// Dokulmus kare onizlemesi: corba ortuye sicramis halde gorunsun.
		const FTransform Body = GetActorTransform();
		const FVector DropSpot = Body.TransformPosition(FVector(58.f, bLeftHand ? -13.f : 13.f, -35.f));
		TriggerSpillStain(DropSpot, Tilt >= 0.f ? 1.f : -1.f);
	}
	else if (!bEnable || Mode == 1)
	{
		SpillStainLeft = 0.f;
	}
}

void ASofraPlayerPawn::ApplyVisualPreviewOverride(FVector& InOutWant, bool& InOutUseLeft, float& InOutSpeed)
{
	InOutUseLeft = bVisualPreviewLeft;
	InOutSpeed = 60.f;
	const FTransform Body = GetActorTransform();
	const float SideSign = bVisualPreviewLeft ? -1.f : 1.f;
	if (VisualPreviewMode == 1)
	{
		// Kasik dengesi ortasi (SpoonP ~ 0.55): kaseden agza giden yayin tam ortasi.
		const FVector PlateSpot = Body.TransformPosition(FVector(73.f, 0.f, -38.f));
		const FVector Mouth = Camera->GetComponentLocation() + Camera->GetForwardVector() * 32.f - Camera->GetUpVector() * 21.f + Camera->GetRightVector() * (bVisualPreviewLeft ? -13.f : 13.f);
		const float A = FMath::SmoothStep(0.f, 1.f, 0.55f);
		const FVector SpoonPos = FMath::Lerp(PlateSpot + FVector(0.f, 0.f, 6.f), Mouth, A) + FVector(0.f, 0.f, 8.f * FMath::Sin(PI * A));
		const FVector BodyRight = Body.GetUnitAxis(EAxis::Y);
		const FVector BodyForward = Body.GetUnitAxis(EAxis::X);
		InOutWant = SpoonPos + BodyRight * (SideSign * 10.5f) - BodyForward * 3.5f - Camera->GetUpVector() * 5.0f;
	}
	else if (VisualPreviewMode == 2)
	{
		// Dokuldukten hemen sonra: el masaya inerken, kasik masada/bos.
		InOutWant = Body.TransformPosition(FVector(HandRest.X, HandRest.Y * SideSign, HandRest.Z));
	}
	else if (VisualPreviewMode == 3)
	{
		// Ekmek lokmasi agza giderken: el tabaktan agza giden yayin ortasinda, parmaklarda koparilmis ekmek.
		const FVector PlateSpot = Body.TransformPosition(FVector(73.f, 0.f, -38.f));
		const FVector Mouth = Camera->GetComponentLocation() + Camera->GetForwardVector() * 32.f - Camera->GetUpVector() * 21.f + Camera->GetRightVector() * (bVisualPreviewLeft ? -13.f : 13.f);
		const float A = FMath::SmoothStep(0.f, 1.f, 0.56f);
		const FVector BreadPos = FMath::Lerp(PlateSpot + FVector(0.f, 0.f, 4.f), Mouth, A) + FVector(0.f, 0.f, 6.f * FMath::Sin(PI * A));
		const FVector BodyRight = Body.GetUnitAxis(EAxis::Y);
		const FVector BodyForward = Body.GetUnitAxis(EAxis::X);
		InOutWant = BreadPos + BodyRight * (SideSign * 10.5f) - BodyForward * 3.5f - Camera->GetUpVector() * 5.0f;
	}
}

void ASofraPlayerPawn::TriggerSpillStain(const FVector& SpoonWorldPos, float TiltSign)
{
	// Dokulme lekesi: ortu ustunde (TableTop=75 + 0.36), kaseyi (merkez -152,0, r~11) kapatmadan gorunur yerde.
	const FTransform Body = GetActorTransform();
	FVector Local = Body.InverseTransformPosition(SpoonWorldPos);
	// Ortu sinirlari icinde (oyuncu gozune gore X ~ 54..88, Y ~ -22..22), tabak merkezinden (73, 0) disari it.
	Local.X = FMath::Clamp(Local.X, 55.f, 70.f);
	if (FMath::Abs(Local.Y) < 11.f)
	{
		Local.Y = (TiltSign >= 0.f ? 1.f : -1.f) * 14.5f;
	}
	Local.Y = FMath::Clamp(Local.Y, -21.f, 21.f);
	const FVector WorldSpot = Body.TransformPosition(Local);
	SpillStainCenter = FVector(WorldSpot.X, WorldSpot.Y, 75.38f);
	SpillStainLeft = 6.0f;
}

void ASofraPlayerPawn::UpdateSpoonAndMorselVisuals(float DeltaSeconds, const FVector& ActiveHand, const FRotator& ActiveHandRot, bool bUseLeft, const ASofraDirector* ActiveDirector, int32 ActiveServiceInt)
{
	const ESofraService ActiveService = static_cast<ESofraService>(ActiveServiceInt);

	// Yonetmendeki yedek kasigi gizle (cift ust uste binen kasik olmasin; oynanis mantigina dokunmaz).
	if (ActiveDirector)
	{
		if (!DirectorSpoonHidden.IsValid())
		{
			TArray<UStaticMeshComponent*> DirComps;
			ActiveDirector->GetComponents<UStaticMeshComponent>(DirComps);
			for (UStaticMeshComponent* Comp : DirComps)
			{
				if (Comp && Comp->GetFName() == TEXT("HandWorkSpoon"))
				{
					DirectorSpoonHidden = Comp;
					break;
				}
			}
		}
		if (UStaticMeshComponent* DupSpoon = DirectorSpoonHidden.Get())
		{
			DupSpoon->SetHiddenInGame(true);
			DupSpoon->SetVisibility(false);
		}
	}

	// Yonetmenin mevcut degiskenlerinden tek okuma: kasik aktifligi ve egimi.
	const bool bDirectorSpoonOn = ActiveDirector ? ActiveDirector->IsSpoonActive() : false;
	const float DirectorTilt = ActiveDirector ? ActiveDirector->GetSpoonTilt() : 0.f;
	const int32 DirectorBites = ActiveDirector ? ActiveDirector->GetBitesLeft() : -1;
	const float DirectorHurt = ActiveDirector ? ActiveDirector->GetHurt() : 0.f;

	// Gercek oynanista dokulme algilama: bSpoonOn aciktan kapaliya gecti, lokma azalmadi ve egim/kizarma yuksek.
	if (!bVisualPreview)
	{
		if (bPrevSpoonOn && !bDirectorSpoonOn)
		{
			const bool bNotEaten = (PrevSpoonBites < 0 || DirectorBites == PrevSpoonBites);
			const bool bSpillTilt = FMath::Abs(PrevSpoonTilt) > 0.78f || FMath::Abs(DirectorTilt) > 0.78f;
			const bool bSpillHurt = DirectorHurt > PrevSpoonHurt + 0.12f;
			if (bNotEaten && (bSpillTilt || bSpillHurt))
			{
				const float Sign = (FMath::Abs(DirectorTilt) > 0.05f ? DirectorTilt : PrevSpoonTilt) >= 0.f ? 1.f : -1.f;
				TriggerSpillStain(LastSpoonBowlWorld.IsNearlyZero() ? ActiveHand : LastSpoonBowlWorld, Sign);
			}
		}
		bPrevSpoonOn = bDirectorSpoonOn;
		PrevSpoonTilt = DirectorTilt;
		PrevSpoonBites = DirectorBites;
		PrevSpoonHurt = DirectorHurt;
	}

	const bool bPreviewSpoon = bVisualPreview && VisualPreviewMode == 1;
	const bool bPreviewSpilled = bVisualPreview && VisualPreviewMode == 2;
	const bool bPreviewBread = bVisualPreview && VisualPreviewMode == 3;
	const bool bIsStew = !bVisualPreview && ActiveService == ESofraService::Salt;
	const bool bUseSpoon = bHasSpoonModel && !bPreviewSpilled && !bPreviewBread && (bPreviewSpoon || (bBiteHand && (ActiveService == ESofraService::Soup || ActiveService == ESofraService::Salt)));
	const float Tilt = bPreviewSpoon ? VisualPreviewTilt : (bDirectorSpoonOn ? DirectorTilt : 0.f);
	const bool bShowSoup = bUseSpoon && (bPreviewSpoon || bDirectorSpoonOn || bBiteMorsel);

	SpoonMesh->SetVisibility(bUseSpoon);
	if (UStaticMeshComponent* LyingSpoon = TableSpoonMesh.Get())
	{
		LyingSpoon->SetVisibility(!bUseSpoon);
	}

	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (bUseSpoon)
	{
		const float ActiveSide = bUseLeft ? -1.f : 1.f;
		// Kasik sapindan kavranir; cukur one ve ortaya dogru doner ki kamera icine rahatca baksin.
		// Yatma kasiktan okunsun: egim 1.0 (dokulme) = 62 derece.
		const float RollDeg = FMath::Clamp(Tilt, -1.25f, 1.25f) * 62.f;
		const float SpoonYaw = BaseYaw - 32.f * ActiveSide;
		const FRotator SpoonRot(4.f, SpoonYaw, RollDeg);
		const FVector SpoonAt = ActiveHand + FRotator(0.f, BaseYaw, 0.f).RotateVector(FVector(2.8f, -2.5f * ActiveSide, 1.8f));
		SpoonPivot->SetWorldLocationAndRotation(SpoonAt, SpoonRot);

		// Yahni servisinde daha koyu et suyu, corbada sicak turuncu-kirmizi mercimek rengi.
		if (bSpoonSoupIsStew != bIsStew && SpoonSoupMat && SpoonSheenMat)
		{
			bSpoonSoupIsStew = bIsStew;
			SpoonSoupMat->SetVectorParameterValue(TEXT("Color"), bIsStew ? FLinearColor(0.20f, 0.07f, 0.022f) : FLinearColor(0.56f, 0.155f, 0.020f));
			SpoonSheenMat->SetVectorParameterValue(TEXT("Color"), bIsStew ? FLinearColor(0.32f, 0.13f, 0.045f) : FLinearColor(0.74f, 0.28f, 0.045f));
		}

		const FVector BowlCenter(10.6f, 0.f, 0.42f);
		LastSpoonBowlWorld = SpoonPivot->GetComponentTransform().TransformPosition(BowlCenter);

		SpoonSoupMesh->SetVisibility(bShowSoup);
		SpoonSoupSheen->SetVisibility(bShowSoup);
		if (bShowSoup)
		{
			// Corba yuzeyi duz sivi diski olarak egimle alcak kenara kayar ve yatay kalmaya calisarak dudaga tirmanir.
			const float ClampedTilt = FMath::Clamp(Tilt, -1.1f, 1.1f);
			const float AbsTilt = FMath::Abs(ClampedTilt);
			const float SlideY = ClampedTilt * 0.85f;
			const float LiftZ = AbsTilt * 0.42f;
			const FVector SoupLoc = BowlCenter + FVector(0.f, SlideY, LiftZ);
			const FRotator CounterRoll(0.f, 0.f, -RollDeg * 0.60f);
			SpoonSoupMesh->SetRelativeLocationAndRotation(SoupLoc, CounterRoll);
			SpoonSoupMesh->SetRelativeScale3D(FVector(0.056f, 0.037f * (1.f + AbsTilt * 0.08f), 0.0030f));

			SpoonSoupSheen->SetRelativeLocationAndRotation(SoupLoc + FVector(0.30f, SlideY * 0.30f, 0.16f), CounterRoll);
			SpoonSoupSheen->SetRelativeScale3D(FVector(0.023f, 0.014f, 0.0010f));
		}

		// Dokulme sinirina yakinken (|Tilt| >= 0.68) alcak kenardan ince corba akisi ve dusen damlalar.
		const float AbsTilt = FMath::Abs(Tilt);
		const float DripAlpha = (bShowSoup && !bIsStew) ? FMath::Clamp((AbsTilt - 0.68f) / 0.24f, 0.f, 1.f) : 0.f;
		const bool bShowDrip = DripAlpha > 0.02f;
		SpoonDripStream->SetVisibility(bShowDrip);
		if (bShowDrip)
		{
			const float TiltSign = Tilt >= 0.f ? 1.f : -1.f;
			const FVector RimLocal = BowlCenter + FVector(0.4f, TiltSign * 2.55f, 0.55f);
			const FVector RimWorld = SpoonPivot->GetComponentTransform().TransformPosition(RimLocal);
			const float StreamLen = FMath::Lerp(3.5f, 14.5f, DripAlpha);
			const float StreamRad = FMath::Lerp(0.0034f, 0.0060f, DripAlpha);
			SpoonDripStream->SetWorldLocationAndRotation(RimWorld - FVector(0.f, 0.f, StreamLen * 0.5f), FRotator::ZeroRotator);
			SpoonDripStream->SetWorldScale3D(FVector(StreamRad, StreamRad, StreamLen / 100.f));

			for (int32 I = 0; I < SpoonDripDrops.Num(); ++I)
			{
				UStaticMeshComponent* Drop = SpoonDripDrops[I];
				if (!Drop) { continue; }
				const float Phase = FMath::Frac(Time * 2.1f + I * 0.25f);
				const float FallZ = 3.0f + Phase * FMath::Lerp(11.f, 25.f, DripAlpha);
				const float WobbleX = FMath::Sin(Time * 9.f + I * 1.7f) * 0.35f;
				const float DropScale = FMath::Lerp(0.0065f, 0.0105f, DripAlpha) * (1.f - Phase * 0.25f);
				Drop->SetVisibility(true);
				Drop->SetWorldLocationAndRotation(RimWorld + FVector(WobbleX, TiltSign * Phase * 1.2f, -FallZ), FRotator::ZeroRotator);
				Drop->SetWorldScale3D(FVector(DropScale, DropScale, DropScale * 1.85f));
			}
		}
		else
		{
			for (UStaticMeshComponent* Drop : SpoonDripDrops)
			{
				if (Drop) { Drop->SetVisibility(false); }
			}
		}

		// Sicak corbadan yukselen cok ince sicak buhar cizgileri.
		const bool bShowSteam = bShowSoup && !bIsStew;
		for (int32 I = 0; I < SpoonSteamMotes.Num(); ++I)
		{
			UStaticMeshComponent* Steam = SpoonSteamMotes[I];
			if (!Steam) { continue; }
			Steam->SetVisibility(bShowSteam);
			if (bShowSteam)
			{
				const float Phase = FMath::Frac(Time * 0.55f + I * 0.2f);
				const float Angle = Time * 2.0f + I * 1.4f;
				const FVector Pos = LastSpoonBowlWorld + FVector(FMath::Sin(Angle) * (0.5f + Phase * 1.3f), FMath::Cos(Angle * 0.8f) * (0.5f + Phase * 1.1f), 2.2f + Phase * 9.5f);
				const float Fade = FMath::Sin(PI * Phase);
				const float S = 0.0016f * (0.4f + 0.6f * Fade);
				Steam->SetWorldLocationAndRotation(Pos, FRotator(FMath::Sin(Angle) * 14.f, 0.f, FMath::Cos(Angle) * 12.f));
				Steam->SetWorldScale3D(FVector(S, S, S * 6.5f));
			}
		}

		// Corba servisinde eski duz kure MorselMesh ve ekmek parcasi gizli.
		MorselMesh->SetVisibility(false);
		BreadPieceMesh->SetVisibility(false);
		BreadCrumbFace->SetVisibility(false);
		for (UStaticMeshComponent* Crumb : BreadCrumbParts) { if (Crumb) { Crumb->SetVisibility(false); } }
	}
	else
	{
		SpoonSoupMesh->SetVisibility(false);
		SpoonSoupSheen->SetVisibility(false);
		SpoonDripStream->SetVisibility(false);
		for (UStaticMeshComponent* Drop : SpoonDripDrops) { if (Drop) { Drop->SetVisibility(false); } }
		for (UStaticMeshComponent* Steam : SpoonSteamMotes) { if (Steam) { Steam->SetVisibility(false); } }

		const bool bShowBread = !bPreviewSpilled && (bPreviewBread || (bBiteMorsel && (ActiveService == ESofraService::Bread || ActiveService == ESofraService::Goblet)));
		if (bShowBread && bHasBreadPieceModel)
		{
			// Koparilmis ekmek parcasi parmaklarin ucunda gorunur, altindan birkac kirinti dokulur.
			MorselMesh->SetVisibility(false);
			const float ActiveSide = bUseLeft ? -1.f : 1.f;
			const FVector BreadAt = ActiveHand + ActiveHandRot.RotateVector(FVector(5.2f, -1.3f * ActiveSide, 2.0f));
			const FRotator BreadRot(ActiveHandRot.Pitch + 10.f, ActiveHandRot.Yaw - 18.f * ActiveSide, 14.f * ActiveSide);
			BreadPivot->SetWorldLocationAndRotation(BreadAt, BreadRot);
			BreadPieceMesh->SetVisibility(true);
			BreadCrumbFace->SetVisibility(true);

			for (int32 I = 0; I < BreadCrumbParts.Num(); ++I)
			{
				UStaticMeshComponent* Crumb = BreadCrumbParts[I];
				if (!Crumb) { continue; }
				const float Phase = FMath::Frac(Time * 1.45f + I * 0.20f);
				const FVector CrumbBase = BreadAt + FRotator(0.f, BaseYaw, 0.f).RotateVector(FVector(2.2f, -2.6f * ActiveSide, -0.8f));
				const float DriftX = FMath::Sin(Time * 2.8f + I * 2.1f) * (0.8f + Phase * 2.2f);
				const float DriftY = FMath::Cos(Time * 2.4f + I * 1.7f) * (1.0f + Phase * 2.4f) - ActiveSide * Phase * 2.8f;
				const float FallZ = 2.0f + Phase * 15.f;
				const float S = (0.0058f + 0.0022f * (I % 3)) * (1.f - Phase * 0.28f);
				Crumb->SetVisibility(true);
				Crumb->SetWorldLocationAndRotation(CrumbBase + FVector(DriftX, DriftY, -FallZ), FRotator(Time * 95.f + I * 40.f, Time * 70.f + I * 55.f, I * 30.f));
				Crumb->SetWorldScale3D(FVector(S * 1.35f, S * 0.95f, S * 0.72f));
			}
		}
		else
		{
			BreadPieceMesh->SetVisibility(false);
			BreadCrumbFace->SetVisibility(false);
			for (UStaticMeshComponent* Crumb : BreadCrumbParts) { if (Crumb) { Crumb->SetVisibility(false); } }

			// Eldeki lokma (et/kavurma servisi): parmaklarin ucunda, agza giderken gorunur.
			MorselMesh->SetVisibility(bBiteMorsel && !bPreviewSpilled);
			if (bBiteMorsel && !bPreviewSpilled)
			{
				MorselMesh->SetWorldScale3D(FVector(0.055f, 0.048f, 0.04f));
				const FVector FingerTip = ActiveHand + ActiveHandRot.RotateVector(FVector(4.6f, bUseLeft ? 0.6f : -0.6f, 1.2f));
				MorselMesh->SetWorldLocationAndRotation(FingerTip, ActiveHandRot);
			}
		}
	}

	// Ortudeki dokulme lekesi: dokulmeden sonra birkac saniye kalir ve yavasca kaybolur.
	if (SpillStainLeft > 0.f)
	{
		if (!bPreviewSpilled)
		{
			SpillStainLeft = FMath::Max(SpillStainLeft - DeltaSeconds, 0.f);
		}
		const float Fade = FMath::Clamp(SpillStainLeft / 1.5f, 0.f, 1.f);
		static const FVector2D StainOffsets[10] = {
			FVector2D(0.f, 0.f),
			FVector2D(1.8f, 1.4f),
			FVector2D(-0.4f, 0.2f),
			FVector2D(2.6f, 1.7f),
			FVector2D(-3.4f, 2.5f),
			FVector2D(2.9f, -3.5f),
			FVector2D(-4.6f, -1.6f),
			FVector2D(5.5f, -0.7f),
			FVector2D(-1.9f, 4.4f),
			FVector2D(4.2f, 3.3f),
		};
		static const FVector2D StainSizes[10] = {
			FVector2D(0.095f, 0.072f),
			FVector2D(0.068f, 0.044f),
			FVector2D(0.068f, 0.048f),
			FVector2D(0.042f, 0.025f),
			FVector2D(0.026f, 0.015f),
			FVector2D(0.024f, 0.013f),
			FVector2D(0.018f, 0.011f),
			FVector2D(0.016f, 0.009f),
			FVector2D(0.014f, 0.010f),
			FVector2D(0.012f, 0.008f),
		};
		static const float StainYaws[10] = { 18.f, -32.f, 22.f, -26.f, 48.f, -55.f, 12.f, -14.f, 70.f, 35.f };
		for (int32 I = 0; I < SpillStainParts.Num() && I < 10; ++I)
		{
			UStaticMeshComponent* Stain = SpillStainParts[I];
			if (!Stain) { continue; }
			Stain->SetVisibility(Fade > 0.02f);
			if (Fade > 0.02f)
			{
				const float LayerZ = (I < 2) ? 0.f : (0.06f + 0.015f * (I - 2));
				const FVector Pos = SpillStainCenter + FVector(StainOffsets[I].X, StainOffsets[I].Y, LayerZ);
				Stain->SetWorldLocationAndRotation(Pos, FRotator(0.f, StainYaws[I], 0.f));
				Stain->SetWorldScale3D(FVector(StainSizes[I].X * Fade, StainSizes[I].Y * Fade, 0.0018f));
			}
		}
	}
	else
	{
		for (UStaticMeshComponent* Stain : SpillStainParts)
		{
			if (Stain) { Stain->SetVisibility(false); }
		}
	}
}

void ASofraPlayerPawn::UpdateHandFillLight(float DeltaSeconds, float RightLiftCm, float LeftLiftCm)
{
	if (!HandFillLight)
	{
		return;
	}
	// Oda mumlarinin genel parlakligini izle (karanlik turda ya da tum mumlar sonunce el isigi da kisilsin).
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (World && (HandFillCandleCheck < 0.f || Now - HandFillCandleCheck > 0.15f))
	{
		HandFillCandleCheck = Now;
		int32 LitCount = 0;
		float SumRatio = 0.f;
		for (TActorIterator<ASofraCandle> It(World); It; ++It)
		{
			if (!It->IsLit()) { continue; }
			++LitCount;
			const float Ratio = It->Light ? (It->Light->Intensity / FMath::Max(It->BaseIntensity, 0.01f)) : 1.f;
			SumRatio += FMath::Clamp(Ratio, 0.f, 1.f);
		}
		HandFillCandleScale = LitCount > 0 ? FMath::Clamp(SumRatio / static_cast<float>(LitCount), 0.05f, 1.f) : 0.f;
	}

	// Hangi el masadan kalkmissa (kasik, ekmek, tuzluk, kadeh) dolgu isigi o yone hafifce kayip acilir.
	const float MaxLift = FMath::Max(RightLiftCm, LeftLiftCm);
	const bool bTaskActive = bBiteHand || HeldActor.IsValid() || ReachLeft > 0.f || (bVisualPreview && VisualPreviewMode != 2);
	const float LiftFactor = FMath::Clamp((MaxLift - 1.5f) / 10.f, 0.f, 1.f);
	const float TargetAlpha = FMath::Max(LiftFactor, bTaskActive ? 0.85f : 0.f);
	HandFillAlpha = FMath::FInterpTo(HandFillAlpha, TargetAlpha, DeltaSeconds, 10.f);

	float TargetSideY = 0.f;
	if (LeftLiftCm > RightLiftCm + 1.5f || (bTaskActive && ((HeldActor.IsValid() && bHeldLeft) || (bBiteHand && bBiteLeft) || (ReachLeft > 0.f && bReachLeftHand) || (bVisualPreview && bVisualPreviewLeft))))
	{
		TargetSideY = -8.f;
	}
	else if (RightLiftCm > LeftLiftCm + 1.5f || bTaskActive)
	{
		TargetSideY = 8.f;
	}
	HandFillSideY = FMath::FInterpTo(HandFillSideY, TargetSideY, DeltaSeconds, 10.f);

	const float Intensity = 1.25f * HandFillAlpha * HandFillCandleScale;
	HandFillLight->SetRelativeLocation(FVector(14.f, HandFillSideY, 7.f));
	HandFillLight->SetIntensity(Intensity);
	HandFillLight->SetVisibility(Intensity > 0.01f);
}

void ASofraPlayerPawn::SetIntroHandsHidden(bool bInHidden)
{
	if (bIntroHandsHidden == bInHidden)
	{
		return;
	}
	bIntroHandsHidden = bInHidden;
	for (USceneComponent* Comp : { static_cast<USceneComponent*>(HandMesh.Get()), static_cast<USceneComponent*>(ArmMesh.Get()),
		static_cast<USceneComponent*>(LeftHandMesh.Get()), static_cast<USceneComponent*>(LeftArmMesh.Get()),
		WristRight.Get(), WristLeft.Get(), SpoonPivot.Get(), BreadPivot.Get(),
		static_cast<USceneComponent*>(MorselMesh.Get()), static_cast<USceneComponent*>(PourStream.Get()) })
	{
		if (Comp)
		{
			Comp->SetHiddenInGame(bInHidden, true);
		}
	}
	if (bInHidden && HandFillLight)
	{
		HandFillAlpha = 0.f;
		HandFillLight->SetIntensity(0.f);
		HandFillLight->SetVisibility(false);
	}
	else if (!bInHidden)
	{
		// Oturma aninda eller masanin biraz altindan kalkip kenara yerlessin.
		const FTransform Body = GetActorTransform();
		const FVector RestRight = Body.TransformPosition(HandRest);
		const FVector RestLeft = Body.TransformPosition(FVector(HandRest.X, -HandRest.Y, HandRest.Z));
		bHandPlaced = true;
		HandLocation = RestRight + Body.TransformVector(FVector(-12.f, 0.f, -20.f));
		LeftHandLocation = RestLeft + Body.TransformVector(FVector(-12.f, 0.f, -20.f));
	}
}

void ASofraPlayerPawn::SetIntroCamera(const FVector& WorldPos, const FRotator& BaseRot, float FovDeg, float HandsAlpha, float OffsetDecay)
{
	if (!bIntroCamActive)
	{
		bIntroCamActive = true;
		IntroOffsetYaw = 0.f;
		IntroOffsetPitch = 0.f;
		FocusLeft = 0.f;
		FlinchLeft = 0.f;
		if (ASofraInteractable* Old = Focus.Get())
		{
			Old->SetHighlighted(false);
		}
		Focus.Reset();
	}
	IntroCamPos = WorldPos;
	IntroCamBaseRot = BaseRot;
	IntroCamFov = FMath::Clamp(FovDeg, 40.f, 95.f);
	IntroHandsAlpha = FMath::Clamp(HandsAlpha, 0.f, 1.f);
	IntroOffsetDecay = FMath::Max(OffsetDecay, 0.f);
	SetIntroHandsHidden(IntroHandsAlpha <= 0.01f);
	ApplySeatedBodyVisibility();
	TickIntroCamera(0.f);
}

void ASofraPlayerPawn::TickIntroCamera(float DeltaSeconds)
{
	if (!bIntroCamActive)
	{
		return;
	}
	if (IntroOffsetDecay > 0.f && DeltaSeconds > 0.f)
	{
		IntroOffsetYaw = FMath::FInterpTo(IntroOffsetYaw, 0.f, DeltaSeconds, IntroOffsetDecay);
		IntroOffsetPitch = FMath::FInterpTo(IntroOffsetPitch, 0.f, DeltaSeconds, IntroOffsetDecay);
	}
	SetActorLocation(IntroCamPos);
	BaseYaw = IntroCamBaseRot.Yaw;
	SetActorRotation(FRotator(0.f, BaseYaw, 0.f));
	if (Camera)
	{
		Camera->SetFieldOfView(IntroCamFov);
		Camera->PostProcessBlendWeight = 0.f;
	}
	LookYaw = IntroOffsetYaw;
	LookPitch = FMath::Clamp(IntroCamBaseRot.Pitch + IntroOffsetPitch, -75.f, 55.f);
	TargetYaw = LookYaw;
	TargetPitch = LookPitch;
	ApplyLook();
}

void ASofraPlayerPawn::ClearIntroCamera(const FTransform& Seat)
{
	bIntroCamActive = false;
	IntroOffsetYaw = 0.f;
	IntroOffsetPitch = 0.f;
	IntroOffsetDecay = 0.f;
	IntroHandsAlpha = 1.f;
	if (Camera)
	{
		Camera->SetFieldOfView(85.f);
	}
	SetIntroHandsHidden(false);
	ApplySeatedBodyVisibility();
	SitAt(Seat);
}

void ASofraPlayerPawn::PlayPunishJolt(float Duration)
{
	PunishJoltDuration = FMath::Clamp(Duration, 0.05f, 0.35f);
	PunishJoltLeft = PunishJoltDuration;
}

void ASofraPlayerPawn::SetMotionBlurSuppressed(bool bSuppress)
{
	bSuppressMotionBlur = bSuppress;
	if (!bSuppress && Camera)
	{
		Camera->PostProcessSettings.bOverride_MotionBlurAmount = false;
		Camera->PostProcessBlendWeight = BlurWeight;
	}
}

void ASofraPlayerPawn::SetTakenCamera(const FVector& WorldPos, const FRotator& WorldRot, float FovDeg, bool bHideHands)
{
	if (!bTakenCamActive)
	{
		bTakenCamActive = true;
		FocusLeft = 0.f;
		FlinchLeft = 0.f;
		PunishJoltLeft = 0.f;
		if (ASofraInteractable* Old = Focus.Get())
		{
			Old->SetHighlighted(false);
		}
		Focus.Reset();
	}
	TakenCamPos = WorldPos;
	TakenCamRot = WorldRot;
	TakenCamFov = FMath::Clamp(FovDeg, 50.f, 100.f);
	SetIntroHandsHidden(bHideHands);
	ApplySeatedBodyVisibility();

	SetActorLocation(TakenCamPos);
	BaseYaw = TakenCamRot.Yaw;
	SetActorRotation(FRotator(0.f, BaseYaw, 0.f));
	if (Camera)
	{
		Camera->SetFieldOfView(TakenCamFov);
		Camera->SetRelativeLocation(FVector::ZeroVector);
		Camera->SetRelativeRotation(FRotator(0.f, 0.f, TakenCamRot.Roll));
		Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
		Camera->PostProcessSettings.MotionBlurAmount = 0.f;
		Camera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = false;
		Camera->PostProcessSettings.bOverride_DepthOfFieldFstop = false;
		Camera->PostProcessBlendWeight = 1.f;
	}
	LookYaw = 0.f;
	LookPitch = FMath::Clamp(TakenCamRot.Pitch, -75.f, 65.f);
	TargetYaw = LookYaw;
	TargetPitch = LookPitch;
	ApplyLook();
}

void ASofraPlayerPawn::ClearTakenCamera(const FTransform& Seat)
{
	if (!bTakenCamActive)
	{
		return;
	}
	bTakenCamActive = false;
	bSuppressMotionBlur = false;
	if (Camera)
	{
		Camera->SetFieldOfView(85.f);
		Camera->SetRelativeLocation(FVector::ZeroVector);
		Camera->SetRelativeRotation(FRotator::ZeroRotator);
		Camera->PostProcessSettings.bOverride_MotionBlurAmount = false;
		Camera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
		Camera->PostProcessSettings.bOverride_DepthOfFieldFstop = true;
		Camera->PostProcessBlendWeight = 0.f;
	}
	SetIntroHandsHidden(false);
	ApplySeatedBodyVisibility();
	SitAt(Seat);
}

void ASofraPlayerPawn::PlayHandGesture(ESofraGesture G, float HoldSeconds)
{
	if (G == ESofraGesture::None)
	{
		HandGesture = ESofraGesture::None;
		HandGestureElapsed = 0.f;
		HandGestureHold = 0.f;
		HandGestureAlpha = 0.f;
		return;
	}
	if (G == ESofraGesture::Bow)
	{
		// Oyuncu basini asagi bakarak eger; el hareketi yok.
		return;
	}
	HandGesture = G;
	HandGestureHold = FMath::Max(HoldSeconds, 0.f);
	HandGestureElapsed = 0.f;
	HandTap[0].bActive = false;
	HandTap[1].bActive = false;
}

void ASofraPlayerPawn::PlayHandTap(bool bLeftHand, bool bStrong)
{
	const int32 Side = bLeftHand ? 1 : 0;
	HandTap[Side].bActive = true;
	HandTap[Side].bStrong = bStrong;
	HandTap[Side].bHitTriggered = false;
	HandTap[Side].Elapsed = 0.f;
	HandTap[Side].Duration = bStrong ? 0.34f : 0.24f;
}

void ASofraPlayerPawn::TriggerPlayerTapCandleFlicker(bool bLeftHand)
{
	if (!GetWorld())
	{
		return;
	}
	const FVector HandWorld = bLeftHand ? LeftHandLocation : HandLocation;
	ASofraCandle* Nearest = nullptr;
	float BestDistSq = FMath::Square(150.f);
	for (TActorIterator<ASofraCandle> It(GetWorld()); It; ++It)
	{
		ASofraCandle* Candle = *It;
		if (!Candle || !Candle->IsLit()) { continue; }
		const float DistSq = FVector::DistSquared2D(Candle->GetActorLocation(), HandWorld);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Nearest = Candle;
		}
	}
	if (Nearest)
	{
		if (ASofraCandle* Prev = PlayerTapCandle.Get(); Prev && Prev != Nearest)
		{
			Prev->SetDim(1.f);
		}
		Nearest->SetDim(0.75f);
		PlayerTapCandle = Nearest;
		PlayerTapCandleLeft = 0.20f;
	}
}

void ASofraPlayerPawn::TickHandGestures(float DeltaSeconds)
{
	constexpr float InSeconds = 0.25f;
	constexpr float OutSeconds = 0.30f;

	if (HandGesture != ESofraGesture::None)
	{
		HandGestureElapsed += DeltaSeconds;
		const float HoldEnd = InSeconds + HandGestureHold;
		const float Total = HoldEnd + OutSeconds;
		if (HandGestureElapsed < InSeconds)
		{
			HandGestureAlpha = FMath::SmoothStep(0.f, 1.f, HandGestureElapsed / InSeconds);
		}
		else if (HandGestureElapsed < HoldEnd)
		{
			HandGestureAlpha = 1.f;
		}
		else if (HandGestureElapsed < Total)
		{
			HandGestureAlpha = 1.f - FMath::SmoothStep(0.f, 1.f, (HandGestureElapsed - HoldEnd) / OutSeconds);
		}
		else
		{
			HandGesture = ESofraGesture::None;
			HandGestureAlpha = 0.f;
			HandGestureElapsed = 0.f;
		}
	}
	else
	{
		HandGestureAlpha = 0.f;
	}

	for (int32 Side = 0; Side < 2; ++Side)
	{
		FHandTapState& Tap = HandTap[Side];
		if (!Tap.bActive) { continue; }
		Tap.Elapsed += DeltaSeconds;
		if (Tap.bStrong && !Tap.bHitTriggered && Tap.Elapsed >= 0.17f)
		{
			Tap.bHitTriggered = true;
			TriggerPlayerTapCandleFlicker(Side == 1);
		}
		if (Tap.Elapsed >= Tap.Duration)
		{
			Tap.bActive = false;
			Tap.Elapsed = 0.f;
		}
	}

	if (PlayerTapCandleLeft > 0.f)
	{
		PlayerTapCandleLeft -= DeltaSeconds;
		if (PlayerTapCandleLeft <= 0.f)
		{
			if (ASofraCandle* Candle = PlayerTapCandle.Get())
			{
				Candle->SetDim(1.f);
			}
			PlayerTapCandle.Reset();
		}
	}
}

namespace
{
	constexpr float PlayerSleeveCuffUnits = 41.f;
	constexpr float PlayerUpperClipMin = 0.28f;

	/** Oyuncu kaftani ve eklem kapaklari icin koyu mavi-gri dokuma kumas dokusu (ice aktarilan yeni asset yok). */
	void EnsurePlayerRobeTextures(UTexture2D*& OutDiffuse, UTexture2D*& OutNormal)
	{
		static UTexture2D* CachedDiff = nullptr;
		static UTexture2D* CachedNorm = nullptr;
		if (CachedDiff && CachedNorm)
		{
			OutDiffuse = CachedDiff;
			OutNormal = CachedNorm;
			return;
		}
		constexpr int32 Size = 128;
		auto Hash = [](int32 X, int32 Y, int32 Seed) -> float
		{
			uint32 H = static_cast<uint32>(X * 374761393 + Y * 668265263 + Seed * 1442695041);
			H = (H ^ (H >> 13)) * 1274126177u;
			return static_cast<float>((H ^ (H >> 16)) & 0xFFFF) / 65535.f;
		};

		TArray<float> HeightMap;
		HeightMap.SetNum(Size * Size);

		CachedDiff = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		CachedNorm = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		if (!CachedDiff || !CachedNorm || !CachedDiff->GetPlatformData() || !CachedNorm->GetPlatformData())
		{
			CachedDiff = CachedNorm = nullptr;
			OutDiffuse = OutNormal = nullptr;
			return;
		}
		CachedDiff->AddToRoot();
		CachedNorm->AddToRoot();
		CachedDiff->SRGB = true;
		CachedNorm->SRGB = false;
		CachedDiff->AddressX = TA_Wrap;
		CachedDiff->AddressY = TA_Wrap;
		CachedNorm->AddressX = TA_Wrap;
		CachedNorm->AddressY = TA_Wrap;

		FTexture2DMipMap& DiffMip = CachedDiff->GetPlatformData()->Mips[0];
		uint8* DiffPx = static_cast<uint8*>(DiffMip.BulkData.Lock(LOCK_READ_WRITE));
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float U = static_cast<float>(X) / Size;
				const float V = static_cast<float>(Y) / Size;
				const float Fold = 0.5f + 0.5f * FMath::Sin(U * 2.f * PI * 3.f + 0.35f * FMath::Sin(V * 2.f * PI));
				const float Mottle = 0.5f + 0.5f * FMath::Sin(U * 2.f * PI * 2.f + V * 2.f * PI * 2.f) * FMath::Cos(V * 2.f * PI * 3.f);
				const float Weave = (((X + Y) & 1) == 0 ? 0.54f : 0.46f);
				const float Grain = Hash(X, Y, 19) - 0.5f;
				const float H = 0.50f + (Fold - 0.5f) * 0.24f + (Weave - 0.5f) * 0.16f + Grain * 0.14f;
				HeightMap[Y * Size + X] = H;

				// Soguk koyu arduvaz/mavi-gri yun kumas (Kol_Koyu yen dokusuyla ayni aile).
				const float Lum = FMath::Clamp(0.76f + (Fold - 0.5f) * 0.12f + (Mottle - 0.5f) * 0.08f + (Weave - 0.5f) * 0.06f + Grain * 0.08f, 0.56f, 0.94f);
				const uint8 R = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Lum * 0.78f * 255.f), 0, 255));
				const uint8 G = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Lum * 0.85f * 255.f), 0, 255));
				const uint8 B = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Lum * 0.98f * 255.f), 0, 255));
				uint8* P = DiffPx + (Y * Size + X) * 4;
				P[0] = B;
				P[1] = G;
				P[2] = R;
				P[3] = 255;
			}
		}
		DiffMip.BulkData.Unlock();
		CachedDiff->UpdateResource();

		FTexture2DMipMap& NormMip = CachedNorm->GetPlatformData()->Mips[0];
		uint8* NormPx = static_cast<uint8*>(NormMip.BulkData.Lock(LOCK_READ_WRITE));
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float HL = HeightMap[Y * Size + ((X - 1 + Size) % Size)];
				const float HR = HeightMap[Y * Size + ((X + 1) % Size)];
				const float HU = HeightMap[((Y - 1 + Size) % Size) * Size + X];
				const float HD = HeightMap[((Y + 1) % Size) * Size + X];
				FVector N((HL - HR) * 0.38f, (HU - HD) * 0.38f, 1.f);
				N.Normalize();
				uint8* P = NormPx + (Y * Size + X) * 4;
				P[0] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.Z * 0.5f + 0.5f) * 255.f), 0, 255));
				P[1] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.Y * 0.5f + 0.5f) * 255.f), 0, 255));
				P[2] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.X * 0.5f + 0.5f) * 255.f), 0, 255));
				P[3] = 255;
			}
		}
		NormMip.BulkData.Unlock();
		CachedNorm->UpdateResource();

		OutDiffuse = CachedDiff;
		OutNormal = CachedNorm;
	}

	bool PaintPlayerCloth(UStaticMeshComponent* Comp, const FLinearColor& Tint)
	{
		if (!Comp)
		{
			return false;
		}
		UMaterialInterface* PropMaster = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sofra/Materials/M_Sofra_Prop.M_Sofra_Prop"));
		UTexture2D* Diff = nullptr;
		UTexture2D* Norm = nullptr;
		EnsurePlayerRobeTextures(Diff, Norm);
		if (!PropMaster || !Diff || !Norm)
		{
			return false;
		}
		if (UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(0, PropMaster))
		{
			MID->SetTextureParameterValue(TEXT("BaseTex"), Diff);
			MID->SetTextureParameterValue(TEXT("NormalTex"), Norm);
			MID->SetVectorParameterValue(TEXT("Tint"), Tint);
			MID->SetScalarParameterValue(TEXT("Emissive"), 0.003f);
			MID->SetScalarParameterValue(TEXT("Roughness"), 0.88f);
			MID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
			return true;
		}
		return false;
	}
}

void ASofraPlayerPawn::BuildSeatedBody()
{
	if (bSeatedBodyReady || !Root)
	{
		return;
	}

	const TCHAR* MeshPkg = TEXT("/Game/Sofra/Characters/Anim/SK_Misafir_Govde");
	const TCHAR* IdlePkg = TEXT("/Game/Sofra/Characters/Anim/A_Sit_Idle_Table");
	USkeletalMesh* SkelMesh = FPackageName::DoesPackageExist(MeshPkg)
		? LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Sofra/Characters/Anim/SK_Misafir_Govde.SK_Misafir_Govde"))
		: nullptr;
	SeatedBodyAnim = FPackageName::DoesPackageExist(IdlePkg)
		? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Sofra/Characters/Anim/A_Sit_Idle_Table.A_Sit_Idle_Table"))
		: nullptr;
	if (!SkelMesh || !SeatedBodyAnim || SofraPerf::NoSkel())
	{
		UE_LOG(LogSofraInput, Log, TEXT("Oyuncu govdesi: iskelet yok veya kapali, atlandi."));
		return;
	}

	// Misafirlerin 65 kemikli oturan kaftan govdesi: kafasiz, kolsuz (birinci sahis kollar baglanir), golgesiz.
	SeatedBody = NewObject<USkeletalMeshComponent>(this, TEXT("PlayerSeatedBody"));
	SeatedBody->SetupAttachment(Root);
	SeatedBody->SetSkeletalMeshAsset(SkelMesh);
	SeatedBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SeatedBody->SetCastShadow(false);
	SeatedBody->SetBoundsScale(4.0f);
	SeatedBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// Root goz hizasinda (-225, 0, 118), sandalye (-228, 0, 0). Omurga kameranin yeterince gerisinde ve altinda kalir (-14, -116.5),
	// yerel +Y (ileri) 1.48x ile dizler masa altina uzanir, yerel X 0.88x ile sandalye kenari uyluk yaninda gorunur.
	SeatedBody->SetRelativeLocation(FVector(-14.0f, 0.f, -116.5f));
	SeatedBody->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	SeatedBody->SetRelativeScale3D(FVector(0.88f, 1.48f, 0.94f));
	SeatedBody->RegisterComponent();
	AddInstanceComponent(SeatedBody);

	// Oyuncunun mevcut mavi-gri yenleriyle (Kol_Koyu) birebir koyu arduvaz-mavi kumas dokusu ve rengi.
	UTexture2D* RobeDiff = nullptr;
	UTexture2D* RobeNorm = nullptr;
	EnsurePlayerRobeTextures(RobeDiff, RobeNorm);
	const FLinearColor PlayerClothTint(0.030f, 0.032f, 0.044f);
	if (UMaterialInstanceDynamic* SkelMat = SeatedBody->CreateDynamicMaterialInstance(0))
	{
		if (RobeDiff) { SkelMat->SetTextureParameterValue(TEXT("BaseTex"), RobeDiff); }
		if (RobeNorm) { SkelMat->SetTextureParameterValue(TEXT("NormalTex"), RobeNorm); }
		SkelMat->SetVectorParameterValue(TEXT("Tint"), PlayerClothTint);
		SkelMat->SetScalarParameterValue(TEXT("Roughness"), 0.88f);
		SkelMat->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		SkelMat->SetScalarParameterValue(TEXT("Emissive"), 0.003f);
	}

	SeatedBody->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	SeatedBody->SetAnimInstanceClass(USofraBodyAnimInstance::StaticClass());
	SeatedBody->InitAnim(true);
	if (USofraBodyAnimInstance* AnimInst = Cast<USofraBodyAnimInstance>(SeatedBody->GetAnimInstance()))
	{
		AnimInst->Configure(SeatedBodyAnim, SeatedBodyAnim, 4.f, 0.f);
		AnimInst->SetBlendState(0.f, 0.35f, 0.35f);
		AnimInst->SetBaseSpinePitch(0.f, 0.f);
		AnimInst->SetHideHead(true);
		AnimInst->SetArmHide(false, 1.f);
		AnimInst->SetArmHide(true, 1.f);
	}
	SeatedBody->TickAnimation(0.016f, false);
	SeatedBody->RefreshBoneTransforms();

	// Ust kol, dirsek ve omuz kapaklari: SM_Kol_Koyu kivrimli kol geometrisi, govdeyle ayni mavi-gri kumas.
	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* SleeveMesh = SofraModels::Find(TEXT("Kol_Koyu"));
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* Tag = (Side == 1) ? TEXT("Left") : TEXT("Right");
		auto MakeBodyPart = [this](const FString& Name)
		{
			UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, FName(*Name));
			Part->SetupAttachment(Root);
			Part->SetUsingAbsoluteLocation(true);
			Part->SetUsingAbsoluteRotation(true);
			Part->SetUsingAbsoluteScale(true);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCastShadow(false);
			Part->RegisterComponent();
			AddInstanceComponent(Part);
			return Part;
		};

		UpperArmMesh[Side] = MakeBodyPart(FString::Printf(TEXT("PlayerUpperArm_%s"), Tag));
		if (SleeveMesh)
		{
			UpperArmMesh[Side]->SetStaticMesh(SleeveMesh);
			if (!PaintPlayerCloth(UpperArmMesh[Side], PlayerClothTint))
			{
				SofraGraybox::Paint(UpperArmMesh[Side], FLinearColor(0.014f, 0.018f, 0.030f), 0.f, 0.93f);
			}
		}

		ElbowCapMesh[Side] = MakeBodyPart(FString::Printf(TEXT("PlayerElbowCap_%s"), Tag));
		if (SphereMesh)
		{
			ElbowCapMesh[Side]->SetStaticMesh(SphereMesh);
			if (!PaintPlayerCloth(ElbowCapMesh[Side], PlayerClothTint))
			{
				SofraGraybox::Paint(ElbowCapMesh[Side], FLinearColor(0.014f, 0.018f, 0.030f), 0.f, 0.93f);
			}
		}

		ShoulderCapMesh[Side] = MakeBodyPart(FString::Printf(TEXT("PlayerShoulderCap_%s"), Tag));
		if (SphereMesh)
		{
			ShoulderCapMesh[Side]->SetStaticMesh(SphereMesh);
			if (!PaintPlayerCloth(ShoulderCapMesh[Side], PlayerClothTint))
			{
				SofraGraybox::Paint(ShoulderCapMesh[Side], FLinearColor(0.014f, 0.018f, 0.030f), 0.f, 0.93f);
			}
		}
	}

	bSeatedBodyReady = true;
	ApplySeatedBodyVisibility();
	UE_LOG(LogSofraInput, Log, TEXT("Oyuncu govdesi: kuruldu (kemik=%d)"), SeatedBody->GetNumBones());
}

void ASofraPlayerPawn::SetSeatedBodyVisible(bool bVisible)
{
	bSeatedBodyVisible = bVisible;
	ApplySeatedBodyVisibility();
}

void ASofraPlayerPawn::ApplySeatedBodyVisibility()
{
	if (!bSeatedBodyReady)
	{
		return;
	}
	const bool bShow = bSeatedBodyVisible && !bIntroCamActive && !bTakenCamActive;
	if (SeatedBody)
	{
		SeatedBody->SetHiddenInGame(!bShow, true);
		SeatedBody->SetVisibility(bShow, true);
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (UStaticMeshComponent* Comp : { UpperArmMesh[Side].Get(), ElbowCapMesh[Side].Get(), ShoulderCapMesh[Side].Get() })
		{
			if (Comp)
			{
				Comp->SetHiddenInGame(!bShow, true);
				Comp->SetVisibility(bShow, true);
			}
		}
	}
}

void ASofraPlayerPawn::TickSeatedBody(float DeltaSeconds)
{
	if (!bSeatedBodyReady || !bSleeveModels || !bHandModels)
	{
		return;
	}
	if (!bSeatedBodyVisible || bIntroCamActive || bTakenCamActive)
	{
		return;
	}

	const FTransform Body = GetActorTransform();
	const FVector BodyFwd = Body.GetUnitAxis(EAxis::X);
	const FVector BodyRight = Body.GetUnitAxis(EAxis::Y);
	const FVector BodyUp = Body.GetUnitAxis(EAxis::Z);

	// Iki kemikli kol IK: gercek omuz -> dirsek -> mevcut bilek; eller kopuk durmaz, govdeye girmez.
	constexpr float UpperLen = 30.5f;
	constexpr float ForearmLen = 30.5f;
	constexpr float MaxLen = UpperLen + ForearmLen;

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bLeftSide = (Side == 1);
		const float SideSign = bLeftSide ? -1.f : 1.f;
		UStaticMeshComponent* SideArm = bLeftSide ? LeftArmMesh.Get() : ArmMesh.Get();
		if (!SideArm || !UpperArmMesh[Side] || !ElbowCapMesh[Side] || !ShoulderCapMesh[Side])
		{
			continue;
		}

		// TickHand'in yerlestirdigi bilek noktasi (SleeveTransform pivoti bilektedir).
		const FVector WristWorld = SideArm->GetComponentLocation();
		const FVector ShoulderLocal(-14.0f, SideSign * 17.5f, -26.5f);
		const FVector ShoulderWorld = Body.TransformPosition(ShoulderLocal);

		const FVector Delta = WristWorld - ShoulderWorld;
		const float Dist = FMath::Max(static_cast<float>(Delta.Size()), 1.f);
		const FVector Dir = Delta / Dist;
		const float Stretch = Dist > MaxLen * 0.98f ? (Dist / (MaxLen * 0.98f)) : 1.f;
		const float L1 = UpperLen * Stretch;
		const float L2 = ForearmLen * Stretch;
		const float ClampedDist = FMath::Clamp(Dist, FMath::Abs(L1 - L2) + 0.5f, L1 + L2);
		const float Along = (L1 * L1 + ClampedDist * ClampedDist - L2 * L2) / (2.f * ClampedDist);
		const float Bend = FMath::Sqrt(FMath::Max(L1 * L1 - Along * Along, 0.f));

		const FVector PoleHint = (BodyFwd * -0.18f + BodyRight * (SideSign * 0.52f) - BodyUp * 0.83f).GetSafeNormal();
		FVector PoleDir = PoleHint - Dir * FVector::DotProduct(PoleHint, Dir);
		if (!PoleDir.Normalize())
		{
			PoleDir = (BodyRight * SideSign - BodyUp).GetSafeNormal();
		}

		FVector ElbowWorld = ShoulderWorld + Dir * Along + PoleDir * Bend;
		// Dirsek govdeye/kaburgaya girmesin: yan tarafta en az 20 cm aciklik koru.
		FVector ElbowLocal = Body.InverseTransformPosition(ElbowWorld);
		if (SideSign * ElbowLocal.Y < 20.f)
		{
			ElbowLocal.Y = SideSign * 20.f;
			ElbowWorld = Body.TransformPosition(ElbowLocal);
		}

		const FVector UpperDir = (ElbowWorld - ShoulderWorld).GetSafeNormal();
		const FVector ForearmDir = (WristWorld - ElbowWorld).GetSafeNormal();
		const FVector ShoulderStart = ShoulderWorld - UpperDir * 5.0f;
		const FVector UpperEnd = ElbowWorld + UpperDir * 3.5f;
		const FVector ForearmStart = ElbowWorld - ForearmDir * 2.5f;

		// Mevcut mansetli on kol (ArmMesh / LeftArmMesh) dirsekten bilege uzanir.
		SideArm->SetWorldTransform(SofraLimbs::SleeveTransform(ForearmStart, WristWorld, 11.5f));
		// Ust kol: duzgun kivrimli Z=0 ucu dirsekte on kolun kesik ucunu sarar, Z=100 ucu omuz icine gomulur.
		UpperArmMesh[Side]->SetWorldTransform(SofraLimbs::SleeveTransform(ShoulderStart, UpperEnd, 9.8f));
		// Dirsek kumasi eklem kapagi: iki kolun bulustugu yeri iceriden kapatir.
		const FVector ElbowAxis = (UpperDir + ForearmDir).GetSafeNormal();
		const FRotator ElbowRot = ElbowAxis.IsNearlyZero() ? FRotator::ZeroRotator : FRotationMatrix::MakeFromZ(ElbowAxis).Rotator();
		ElbowCapMesh[Side]->SetWorldLocationAndRotation(ElbowWorld, ElbowRot);
		ElbowCapMesh[Side]->SetWorldScale3D(FVector(0.082f, 0.082f, 0.130f));
		ShoulderCapMesh[Side]->SetWorldLocationAndRotation(Body.TransformPosition(ShoulderLocal + FVector(-1.5f, -SideSign * 1.0f, 0.5f)), Body.Rotator());
		ShoulderCapMesh[Side]->SetWorldScale3D(FVector(0.13f, 0.10f, 0.15f));
	}
}
