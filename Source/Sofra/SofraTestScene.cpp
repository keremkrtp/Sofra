#include "SofraGameMode.h"
#include "SofraCandle.h"
#include "SofraDirector.h"
#include "SofraGuest.h"
#include "SofraInteractable.h"
#include "SofraMasked.h"
#include "SofraTypes.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace
{
	const float TableTop = 75.f;

	AStaticMeshActor* Shape(UWorld* World, const TCHAR* MeshPath, const FVector& Location, const FVector& Scale, const FLinearColor& Color, float Roughness = 0.85f)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
		UStaticMeshComponent* Comp = Actor->GetStaticMeshComponent();
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, MeshPath));
		Actor->SetActorScale3D(Scale);
		SofraGraybox::Paint(Comp, Color, 0.f, Roughness);
		return Actor;
	}

	AStaticMeshActor* Box(UWorld* World, const FVector& Location, const FVector& Scale, const FLinearColor& Color)
	{
		return Shape(World, TEXT("/Engine/BasicShapes/Cube.Cube"), Location, Scale, Color);
	}

	using SofraModels::EFit;

	/**
	 * Tripo modelini taban ortasi Base'e gelecek sekilde koyar (bCenter ise merkezi). Olcek modelin sinirlarindan
	 * hesaplanir. Model yoksa nullptr doner; cagiran graybox sekle duser. Carpismasi yok: bakis izini kesmesin.
	 */
	AStaticMeshActor* Model(UWorld* World, const TCHAR* Name, const FVector& Base, EFit Mode, float TargetCm, const FRotator& Rotation = FRotator::ZeroRotator, bool bShadow = false, bool bCenter = false)
	{
		UStaticMesh* Mesh = SofraModels::Find(Name);
		float Scale = 1.f;
		FVector Offset = FVector::ZeroVector;
		if (!SofraModels::Solve(Mesh, Mode, TargetCm, Rotation, Scale, Offset, bCenter))
		{
			return nullptr;
		}
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Base + Offset, Rotation);
		UStaticMeshComponent* Comp = Actor->GetStaticMeshComponent();
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Mesh);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(bShadow);
		Actor->SetActorScale3D(FVector(Scale));
		return Actor;
	}

	/**
	 * Model gibi, ama aktorun orijini Origin'de kalir (yonetmen el hedeflerini aktor konumundan hesaplar);
	 * model alt bilesendir ve tabani Origin'e gore BaseZ yuksekligine oturur.
	 */
	AStaticMeshActor* ModelOn(UWorld* World, const TCHAR* Name, const FVector& Origin, float BaseZ, EFit Mode, float TargetCm, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		if (!SofraModels::Find(Name))
		{
			return nullptr;
		}
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Origin, FRotator::ZeroRotator);
		Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Actor, TEXT("Model"));
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetupAttachment(Actor->GetRootComponent());
		Comp->RegisterComponent();
		Actor->AddInstanceComponent(Comp);
		SofraModels::Fit(Comp, Name, Mode, TargetCm, Rotation, FVector(0.f, 0.f, BaseZ));
		return Actor;
	}

	/**
	 * Modeli verilen kutuya esnetir (esit olmayan olcek): LocalSize modelin kendi eksenlerinde hedef olcu (cm).
	 * Taban ortasi Base'e oturur. Masa icin: sahnenin dizilisi graybox masanin olculerine bagli.
	 */
	AStaticMeshActor* ModelStretch(UWorld* World, const TCHAR* Name, const FVector& Base, float Yaw, const FVector& LocalSize, bool bShadow)
	{
		UStaticMesh* Mesh = SofraModels::Find(Name);
		if (!Mesh)
		{
			return nullptr;
		}
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Scale = LocalSize / Bounds.GetSize().ComponentMax(FVector(KINDA_SMALL_NUMBER));
		const FRotator Rotation(0.f, Yaw, 0.f);
		const FVector Anchor(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Base - Rotation.RotateVector(Anchor * Scale), Rotation);
		UStaticMeshComponent* Comp = Actor->GetStaticMeshComponent();
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Mesh);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(bShadow);
		Actor->SetActorScale3D(Scale);
		return Actor;
	}

	// Gercek olculer (cm): docs/MODELLER.md. Ekmek ve kase tabaga sigsin diye biraz kucuk.
	const float PlateSize = 26.f;
	const float PlateTop = 1.6f;
	const float BreadSize = 21.f;
	const float BowlSize = 20.f;
	const float SpoonSize = 20.f;
	const float GobletHeight = 17.f;

	template <typename T>
	T* SpawnDeferred(UWorld* World, const FVector& Location, float Yaw = 0.f)
	{
		return World->SpawnActorDeferred<T>(T::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Location));
	}

	/** Yemek tabagi/kasesi icin temel sekil alt parcasi: ebeveynin olcegiyle (lokma yendikce) birlikte kuculur. */
	void AddDishPart(AActor* Owner, USceneComponent* Parent, const TCHAR* MeshPath, const FVector& CmOffset, const FVector& CmSize, const FLinearColor& Color, float Roughness, ASofraInteractable* HighlightOwner = nullptr)
	{
		if (!Owner || !Parent)
		{
			return;
		}
		const FVector ParentScale = Parent->GetComponentScale().ComponentMax(FVector(KINDA_SMALL_NUMBER));
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, MeshPath));
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->SetupAttachment(Parent);
		Part->SetRelativeLocation(CmOffset / ParentScale);
		Part->SetRelativeScale3D((CmSize / 100.f) / ParentScale);
		Part->RegisterComponent();
		Owner->AddInstanceComponent(Part);
		UMaterialInstanceDynamic* MID = SofraGraybox::Paint(Part, Color, 0.f, Roughness);
		if (HighlightOwner)
		{
			HighlightOwner->AddHighlightMaterial(MID);
		}
	}

	/** Ucuncu servis yemegi: tereyagli pilav tepecigi, ustunde kavurma parcalari ve kozlenmis sebze/ot garnituru. */
	void BuildMeatDish(AActor* Owner, USceneComponent* Parent, ASofraInteractable* HighlightOwner = nullptr)
	{
		const TCHAR* Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
		const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
		// Pilav tepecigi (tabak yuzeyi merkezden 3 cm asagida).
		AddDishPart(Owner, Parent, Sphere, FVector(0.f, 0.f, -1.2f), FVector(14.5f, 13.5f, 4.4f), FLinearColor(0.56f, 0.48f, 0.32f), 0.88f, HighlightOwner);
		AddDishPart(Owner, Parent, Sphere, FVector(2.2f, 1.8f, -1.5f), FVector(9.2f, 8.4f, 3.6f), FLinearColor(0.51f, 0.43f, 0.28f), 0.88f, HighlightOwner);
		// Kavurma / kizarmis et parcalari.
		AddDishPart(Owner, Parent, Sphere, FVector(1.5f, -1.2f, 0.55f), FVector(5.8f, 4.4f, 3.1f), FLinearColor(0.14f, 0.042f, 0.018f), 0.46f, HighlightOwner);
		AddDishPart(Owner, Parent, Sphere, FVector(-1.8f, 1.3f, 0.65f), FVector(5.4f, 4.7f, 3.0f), FLinearColor(0.11f, 0.032f, 0.014f), 0.44f, HighlightOwner);
		AddDishPart(Owner, Parent, Sphere, FVector(-2.2f, -1.7f, 0.05f), FVector(4.6f, 3.8f, 2.6f), FLinearColor(0.18f, 0.056f, 0.024f), 0.48f, HighlightOwner);
		// Kozlenmis biber, domates ve maydanoz garnituru.
		AddDishPart(Owner, Parent, Cube, FVector(0.1f, 0.2f, 1.65f), FVector(2.8f, 1.4f, 0.8f), FLinearColor(0.05f, 0.11f, 0.025f), 0.72f, HighlightOwner);
		AddDishPart(Owner, Parent, Cube, FVector(3.4f, 1.5f, -0.35f), FVector(2.6f, 2.0f, 1.4f), FLinearColor(0.28f, 0.045f, 0.018f), 0.58f, HighlightOwner);
		AddDishPart(Owner, Parent, Cube, FVector(-0.7f, -3.3f, -0.45f), FVector(3.0f, 1.6f, 1.3f), FLinearColor(0.065f, 0.13f, 0.028f), 0.65f, HighlightOwner);
	}

	/** Ikinci servis (corba): kasenin icinde sicak mercimek corbasi yuzeyi. */
	void BuildSoupFill(AActor* Owner, USceneComponent* Parent, float SurfaceCmZ, ASofraInteractable* HighlightOwner = nullptr)
	{
		const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
		AddDishPart(Owner, Parent, Cyl, FVector(0.f, 0.f, SurfaceCmZ), FVector(14.2f, 14.2f, 0.8f), FLinearColor(0.32f, 0.14f, 0.03f), 0.26f, HighlightOwner);
		AddDishPart(Owner, Parent, Cyl, FVector(0.6f, -0.4f, SurfaceCmZ + 0.35f), FVector(4.2f, 3.6f, 0.3f), FLinearColor(0.44f, 0.16f, 0.025f), 0.22f, HighlightOwner);
	}

	/** Dorduncu servis (yahni): kasenin icinde koyu et suyu, et ve sebze parcalari. */
	void BuildStewFill(AActor* Owner, USceneComponent* Parent, float SurfaceCmZ, ASofraInteractable* HighlightOwner = nullptr)
	{
		const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
		const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
		AddDishPart(Owner, Parent, Cyl, FVector(0.f, 0.f, SurfaceCmZ), FVector(14.2f, 14.2f, 0.9f), FLinearColor(0.16f, 0.055f, 0.022f), 0.28f, HighlightOwner);
		AddDishPart(Owner, Parent, Cube, FVector(1.8f, 1.2f, SurfaceCmZ + 0.65f), FVector(3.2f, 2.6f, 1.7f), FLinearColor(0.11f, 0.032f, 0.015f), 0.50f, HighlightOwner);
		AddDishPart(Owner, Parent, Cube, FVector(-2.0f, -0.8f, SurfaceCmZ + 0.7f), FVector(2.9f, 2.8f, 1.6f), FLinearColor(0.13f, 0.04f, 0.018f), 0.50f, HighlightOwner);
		AddDishPart(Owner, Parent, Cube, FVector(0.2f, -2.4f, SurfaceCmZ + 0.55f), FVector(2.4f, 2.2f, 1.4f), FLinearColor(0.36f, 0.20f, 0.045f), 0.55f, HighlightOwner);
		AddDishPart(Owner, Parent, Cube, FVector(-1.2f, 2.5f, SurfaceCmZ + 0.5f), FVector(2.0f, 1.8f, 1.2f), FLinearColor(0.06f, 0.12f, 0.03f), 0.68f, HighlightOwner);
	}

	AStaticMeshActor* EmptyDishActor(UWorld* World, const FVector& Location, FName ServiceTag)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
		UStaticMeshComponent* RootComp = Actor->GetStaticMeshComponent();
		RootComp->SetMobility(EComponentMobility::Movable);
		RootComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RootComp->SetVisibility(false, false);
		Actor->Tags.Add(ServiceTag);
		return Actor;
	}

	/** Facing: tabagin sahibinin baktigi yon (birim vektor). Kasik sahibinin soluna, sapi ona dogru konur. */
	void PlaceSetting(UWorld* World, const FVector2D& At, bool bWithBread, const FVector2D& Facing)
	{
		// Tabak ve (oyuncu disindakiler icin) sabit ekmek.
		if (!Model(World, TEXT("Tabak"), FVector(At.X, At.Y, TableTop), EFit::Width, PlateSize))
		{
			Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(At.X, At.Y, TableTop + 0.75f), FVector(0.3f, 0.3f, 0.015f), FLinearColor(0.55f, 0.53f, 0.48f), 0.4f);
		}
		// Kasik corbayla gelir, tuz servisinde de kalir. Modelin cukuru +Y ucunda.
		const FVector2D Left(Facing.Y, -Facing.X);
		const FVector2D SpoonAt = At + Left * 17.5f;
		const float SpoonYaw = FMath::RadiansToDegrees(FMath::Atan2(Facing.Y, Facing.X)) - 90.f;
		if (AStaticMeshActor* Spoon = Model(World, TEXT("Kasik"), FVector(SpoonAt.X, SpoonAt.Y, TableTop), EFit::Longest, SpoonSize, FRotator(0.f, SpoonYaw, 0.f)))
		{
			Spoon->Tags.Add(TEXT("Service.Soup"));
			Spoon->Tags.Add(TEXT("Service.Salt"));
			Spoon->Tags.Add(TEXT("Sofra.TableSpoon"));
		}
		if (bWithBread)
		{
			// Etiketli nesneler sadece kendi servisinde gorunur (yonetmen acip kapatir).
			AStaticMeshActor* Bread = Model(World, TEXT("Ekmek"), FVector(At.X, At.Y, TableTop + PlateTop), EFit::Width, BreadSize, FRotator(0.f, At.X * 7.f, 0.f));
			if (!Bread) { Bread = Box(World, FVector(At.X, At.Y, TableTop + 5.f), FVector(0.17f, 0.12f, 0.07f), FLinearColor(0.45f, 0.27f, 0.1f)); }
			Bread->Tags.Add(TEXT("Service.Bread"));
			// Son servis (kadeh) de ekmekle kapanir; ucuncu serviste tabakta pilav ustu kavurma olur.
			Bread->Tags.Add(TEXT("Service.Goblet"));
			AStaticMeshActor* Meat = EmptyDishActor(World, FVector(At.X, At.Y, TableTop + PlateTop + 3.f), TEXT("Service.Masked"));
			BuildMeatDish(Meat, Meat->GetStaticMeshComponent());
			// Corba kasesi tuz servisinde de masada kalir: corba ve yahni ic dolgulari ayri etiketlenir.
			AStaticMeshActor* Bowl = Model(World, TEXT("Kase"), FVector(At.X, At.Y, TableTop + PlateTop), EFit::Width, BowlSize);
			if (!Bowl) { Bowl = Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(At.X, At.Y, TableTop + 4.5f), FVector(0.18f, 0.18f, 0.06f), FLinearColor(0.55f, 0.22f, 0.05f), 0.4f); }
			Bowl->Tags.Add(TEXT("Service.Soup"));
			Bowl->Tags.Add(TEXT("Service.Salt"));
			AStaticMeshActor* SoupFill = EmptyDishActor(World, FVector(At.X, At.Y, TableTop + PlateTop), TEXT("Service.Soup"));
			BuildSoupFill(SoupFill, SoupFill->GetStaticMeshComponent(), 6.0f);
			AStaticMeshActor* StewFill = EmptyDishActor(World, FVector(At.X, At.Y, TableTop + PlateTop), TEXT("Service.Salt"));
			BuildStewFill(StewFill, StewFill->GetStaticMeshComponent(), 6.0f);
		}
	}

	const FVector GobletScale(0.075f, 0.075f, 0.14f);
	const FLinearColor GobletColor(0.5f, 0.36f, 0.1f);

	/** Misafir kadehi: yonetmen en yakin misafire baglar, kadeh servisinde kaldirip doktururur. */
	void PlaceGoblet(UWorld* World, const FVector2D& At)
	{
		// Orijin eski yerinde (kadehin ortasi): misafirin eli buna gore uzanir.
		AStaticMeshActor* Goblet = ModelOn(World, TEXT("Kadeh"), FVector(At.X, At.Y, TableTop + 7.f), -7.f, EFit::Height, GobletHeight);
		if (!Goblet) { Goblet = Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(At.X, At.Y, TableTop + 7.f), GobletScale, GobletColor, 0.3f); }
		Goblet->Tags.Add(TEXT("Service.Goblet"));
	}

	/** Modelin materyal ornegi: mum isiginda cok parlak ya da karanlik kalanlara renk carpani ve kendinden isima. */
	UMaterialInstanceDynamic* Tune(AStaticMeshActor* Actor, const FLinearColor& Tint, float Emissive = 0.f)
	{
		UStaticMeshComponent* Comp = Actor ? Actor->GetStaticMeshComponent() : nullptr;
		UMaterialInstanceDynamic* Material = Comp ? Comp->CreateDynamicMaterialInstance(0) : nullptr;
		if (Material)
		{
			Material->SetVectorParameterValue(TEXT("Tint"), Tint);
			Material->SetScalarParameterValue(TEXT("Emissive"), Emissive);
		}
		return Material;
	}

	/**
	 * Duvar susleri mumlardan uzak (5 m) oldugu icin hafifce kendinden isir; bu isima yanan mum oranini izler:
	 * mumlar sonunce duvar da kararir (yoksa karanlikta parlayan tablo gibi kalir).
	 */
	void StartWallGlow(UWorld* World, const TArray<TPair<TWeakObjectPtr<UMaterialInstanceDynamic>, float>>& Items)
	{
		const TSharedRef<float> Level = MakeShared<float>(1.f);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World, Items, Level]()
		{
			int32 Lit = 0;
			int32 Total = 0;
			for (TActorIterator<ASofraCandle> It(World); It; ++It)
			{
				++Total;
				if (It->IsLit()) { ++Lit; }
			}
			const float Want = Total > 0 ? float(Lit) / float(Total) : 1.f;
			*Level = FMath::FInterpTo(*Level, Want, 0.1f, Want < *Level ? 5.f : 3.f);
			for (const TPair<TWeakObjectPtr<UMaterialInstanceDynamic>, float>& Item : Items)
			{
				if (Item.Key.IsValid()) { Item.Key->SetScalarParameterValue(TEXT("Emissive"), Item.Value * *Level); }
			}
		}), 0.1f, true);
	}

	/** Sandalye: oturanin 12 cm gerisinde, arkaligi govdenin arkasinda gorunsun. Modelin onu +X. */
	void PlaceChair(UWorld* World, const FVector2D& At, float Yaw)
	{
		const FVector Back = FRotator(0.f, Yaw, 0.f).Vector() * -12.f;
		Model(World, TEXT("Sandalye"), FVector(At.X, At.Y, 0.f) + Back, EFit::Height, 95.f, FRotator(0.f, Yaw, 0.f));
	}

	void PlaceGuest(UWorld* World, const FVector2D& At, float Yaw, bool bElder)
	{
		PlaceChair(World, At, Yaw);
		ASofraGuest* Guest = SpawnDeferred<ASofraGuest>(World, FVector(At.X, At.Y, 0.f), Yaw);
		Guest->bElder = bElder;
		Guest->FinishSpawning(FTransform(FRotator(0.f, Yaw, 0.f), FVector(At.X, At.Y, 0.f)));
	}

	void PlaceCandle(UWorld* World, const FVector2D& At, bool bLife, float Intensity, float Height = 0.f, bool bShadows = false)
	{
		const FVector Location(At.X, At.Y, TableTop + Height);
		ASofraCandle* Candle = SpawnDeferred<ASofraCandle>(World, Location);
		Candle->bLifeCandle = bLife;
		Candle->BaseIntensity = Intensity;
		Candle->bCastShadows = bShadows;
		Candle->StandHeight = Height;
		Candle->FinishSpawning(FTransform(Location));
		if (Height > 0.f && !Candle->HasModel())
		{
			// Samdan ayagi.
			Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(At.X, At.Y, TableTop + Height * 0.5f), FVector(0.03f, 0.03f, Height / 100.f), FLinearColor(0.25f, 0.18f, 0.06f), 0.35f);
		}
	}
}

namespace
{
	/**
	 * -SofraModelShots: modelleri yakindan goruntuler (Saved/Shots/m*.png) ve cikar. Yalniz otomatik kontrol icin;
	 * oyunu oynamaz. Kamera bir adimda tasinir, goruntu sonraki adimda istenir (ayni karede ikisi olmaz).
	 */
	void StartModelShots(UWorld* World)
	{
		struct FShot { const TCHAR* Name; FVector From; FVector At; };
		static const FShot Shots[] = {
			{ TEXT("m1_misafir.png"), FVector(-15.f, 5.f, 128.f), FVector(5.f, 108.f, 112.f) },
			{ TEXT("m2_yasli.png"), FVector(100.f, 12.f, 132.f), FVector(228.f, 0.f, 124.f) },
			{ TEXT("m3_sandalye.png"), FVector(-150.f, 280.f, 120.f), FVector(-95.f, 108.f, 60.f) },
			{ TEXT("m4_duvar.png"), FVector(360.f, 70.f, 150.f), FVector(690.f, 70.f, 140.f) },
			{ TEXT("m5_maskeli.png"), FVector(120.f, 40.f, 150.f), FVector(120.f, 240.f, 130.f) },
			{ TEXT("m6_sofra.png"), FVector(5.f, -30.f, 175.f), FVector(5.f, 25.f, 75.f) },
			{ TEXT("m7_oyuncu.png"), FVector(-225.f, 0.f, 118.f), FVector(-150.f, 0.f, 75.f) },
			{ TEXT("m8_karsi.png"), FVector(-225.f, 0.f, 118.f), FVector(228.f, 40.f, 125.f) },
			{ TEXT("m9_yan_misafir.png"), FVector(-225.f, 0.f, 118.f), FVector(-95.f, 108.f, 95.f) },
			{ TEXT("m10_yan_alt.png"), FVector(-225.f, 0.f, 118.f), FVector(-95.f, -108.f, 40.f) },
			{ TEXT("m11_misafir_profil.png"), FVector(-150.f, 215.f, 125.f), FVector(-95.f, 108.f, 95.f) },
			{ TEXT("m12_misafir_on.png"), FVector(5.f, 30.f, 118.f), FVector(5.f, 108.f, 108.f) },
		};
		const int32 Count = UE_ARRAY_COUNT(Shots);
		ACameraActor* Camera = World->SpawnActor<ACameraActor>(FVector(0.f, 0.f, 150.f), FRotator::ZeroRotator);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(70.f);
		for (int32 Index = 0; Index <= Count; ++Index)
		{
			FTimerHandle MoveHandle;
			World->GetTimerManager().SetTimer(MoveHandle, FTimerDelegate::CreateWeakLambda(Camera, [World, Camera, Index, Count]()
			{
				if (Index >= Count) { FPlatformMisc::RequestExit(false); return; }
				for (TActorIterator<ASofraMasked> It(World); It; ++It)
				{
					// Maskeli servis disinda gizli: goruntu icin mumlarin yanina, masaya donuk konur.
					It->SetActorHiddenInGame(false);
					It->SetActorLocationAndRotation(FVector(120.f, 240.f, 0.f), FRotator(0.f, -90.f, 0.f));
				}
				Camera->SetActorLocationAndRotation(Shots[Index].From, (Shots[Index].At - Shots[Index].From).Rotation());
				if (APlayerController* PC = World->GetFirstPlayerController()) { PC->SetViewTarget(Camera); }
			}), 14.f + Index * 2.f, false);
			if (Index < Count)
			{
				FTimerHandle ShotHandle;
				World->GetTimerManager().SetTimer(ShotHandle, FTimerDelegate::CreateWeakLambda(Camera, [Index]()
				{
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / Shots[Index].Name, false, false);
				}), 15.4f + Index * 2.f, false);
			}
		}
	}
}

void SofraTestScene::Build(UWorld* World)
{
	if (!World)
	{
		return;
	}

	SofraModels::LogLoaded();

	const FLinearColor Plaster(0.072f, 0.048f, 0.028f);
	const FLinearColor CeilingTone(0.048f, 0.032f, 0.019f);
	const FLinearColor FloorBase(0.020f, 0.011f, 0.006f);
	const FLinearColor Timber(0.042f, 0.021f, 0.010f);
	const FLinearColor DarkTimber(0.026f, 0.013f, 0.006f);
	const FLinearColor Wood(0.11f, 0.06f, 0.03f);
	TArray<TPair<TWeakObjectPtr<UMaterialInstanceDynamic>, float>> WallGlow;

	// Oda elemanlari: carpismasiz, golgesiz; uzaktaki yuzeyler mum oranina bagli cok hafif bir sicak yansima alir.
	auto RoomPart = [&](const FVector& Location, const FVector& Scale, const FLinearColor& Color, float Roughness, float Glow = 0.f)
	{
		AStaticMeshActor* Actor = Shape(World, TEXT("/Engine/BasicShapes/Cube.Cube"), Location, Scale, Color, Roughness);
		UStaticMeshComponent* Comp = Actor->GetStaticMeshComponent();
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		if (Glow > 0.f)
		{
			if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(0)))
			{
				MID->SetScalarParameterValue(TEXT("Emissive"), Glow);
				WallGlow.Emplace(MID, Glow);
			}
		}
		return Actor;
	};

	// Oda: 14 x 11 m, tavan 3.2 m. Koyu ahsap zemin, siva duvarlar ve tavan.
	RoomPart(FVector(0.f, 0.f, -5.4f), FVector(14.f, 11.f, 0.1f), FloorBase, 0.90f);
	for (int32 Plank = -4; Plank <= 4; ++Plank)
	{
		const FLinearColor PlankTone = (Plank & 1) ? FLinearColor(0.036f, 0.020f, 0.011f) : FLinearColor(0.027f, 0.014f, 0.008f);
		RoomPart(FVector(0.f, Plank * 90.f, -0.5f), FVector(13.6f, 0.86f, 0.01f), PlankTone, 0.86f);
	}
	RoomPart(FVector(0.f, 0.f, 325.f), FVector(14.f, 11.f, 0.1f), CeilingTone, 0.96f, 0.72f);
	RoomPart(FVector(700.f, 0.f, 160.f), FVector(0.2f, 11.f, 3.3f), Plaster, 0.96f, 0.88f);
	RoomPart(FVector(-700.f, 0.f, 160.f), FVector(0.2f, 11.f, 3.3f), Plaster, 0.96f, 0.58f);
	RoomPart(FVector(0.f, 550.f, 160.f), FVector(14.f, 0.2f, 3.3f), Plaster, 0.96f, 0.78f);
	RoomPart(FVector(0.f, -550.f, 160.f), FVector(14.f, 0.2f, 3.3f), Plaster, 0.96f, 0.78f);

	// Tavan ahsap kirisleri (kapi, maskelinin yolu ve oyuncu kamerasinin ustunde).
	RoomPart(FVector(0.f, 0.f, 312.f), FVector(13.8f, 0.20f, 0.16f), DarkTimber, 0.90f, 0.50f);
	for (const float BeamX : { -100.f, 120.f, 340.f, 540.f })
	{
		RoomPart(FVector(BeamX, 0.f, 304.f), FVector(0.24f, 10.8f, 0.28f), Timber, 0.90f, 0.58f);
	}

	// Karsi ve yan duvarlarda alt ahsap lambri, pervaz ve dikey dikmeler (kapi alani Y=250..410 acik).
	RoomPart(FVector(687.f, -145.f, 42.f), FVector(0.06f, 7.9f, 0.84f), DarkTimber, 0.90f, 0.50f);
	RoomPart(FVector(685.f, -145.f, 85.f), FVector(0.10f, 7.9f, 0.05f), Timber, 0.88f, 0.65f);
	RoomPart(FVector(687.f, 475.f, 42.f), FVector(0.06f, 1.3f, 0.84f), DarkTimber, 0.90f, 0.50f);
	RoomPart(FVector(685.f, 475.f, 85.f), FVector(0.10f, 1.3f, 0.05f), Timber, 0.88f, 0.65f);
	for (const float PostY : { -350.f, -110.f, 130.f })
	{
		RoomPart(FVector(684.f, PostY, 160.f), FVector(0.14f, 0.16f, 3.2f), Timber, 0.90f, 0.62f);
	}
	for (const float WallY : { -537.f, 537.f })
	{
		const float Inward = WallY > 0.f ? -2.f : 2.f;
		RoomPart(FVector(0.f, WallY, 42.f), FVector(13.8f, 0.06f, 0.84f), DarkTimber, 0.90f, 0.48f);
		RoomPart(FVector(0.f, WallY + Inward, 85.f), FVector(13.8f, 0.10f, 0.05f), Timber, 0.88f, 0.62f);
		for (const float PostX : { -320.f, 0.f, 320.f })
		{
			RoomPart(FVector(PostX, WallY + Inward, 160.f), FVector(0.16f, 0.14f, 3.2f), Timber, 0.90f, 0.58f);
		}
	}

	// Masa: X boyunca uzun. Oyuncu -X ucunda, yasli +X ucunda.
	// Model Y boyunca uzun gelir: 90 derece dondurulur ve graybox masanin olcusune (370 x 130 x 75) esnetilir.
	AStaticMeshActor* TableModel = ModelStretch(World, TEXT("Masa"), FVector::ZeroVector, 90.f, FVector(130.f, 370.f, TableTop), true);
	const bool bTableModel = TableModel != nullptr;
	// Acik renk tahta mumlarin dibinde patliyor: koyulastir.
	Tune(TableModel, FLinearColor(0.5f, 0.44f, 0.4f));
	if (!bTableModel) { Box(World, FVector(0.f, 0.f, TableTop - 3.f), FVector(3.7f, 1.3f, 0.06f), Wood); }
	for (const float X : { -165.f, 165.f })
	{
		for (const float Y : { -50.f, 50.f })
		{
			if (!bTableModel) { Box(World, FVector(X, Y, (TableTop - 6.f) * 0.5f), FVector(0.1f, 0.1f, (TableTop - 6.f) / 100.f), Wood); }
		}
	}

	// Misafirler: iki yanda ucer kisi, karsida yasli.
	for (const float X : { -95.f, 5.f, 105.f })
	{
		PlaceGuest(World, FVector2D(X, 108.f), -90.f, false);
		PlaceSetting(World, FVector2D(X, 42.f), true, FVector2D(0.f, -1.f));
		PlaceGoblet(World, FVector2D(X + 24.f, 40.f));
		PlaceGuest(World, FVector2D(X, -108.f), 90.f, false);
		PlaceSetting(World, FVector2D(X, -42.f), true, FVector2D(0.f, 1.f));
		PlaceGoblet(World, FVector2D(X - 24.f, -40.f));
	}
	PlaceGuest(World, FVector2D(228.f, 0.f), 180.f, true);
	PlaceSetting(World, FVector2D(158.f, 0.f), true, FVector2D(-1.f, 0.f));
	PlaceGoblet(World, FVector2D(168.f, -24.f));

	// Can: yaslinin onunde, sol elinin altinda. Yonetmen etiketinden bulur; yasli onu eliyle calar.
	{
		const FVector BellAt(150.f, 30.f, TableTop + 7.f);
		AStaticMeshActor* Bell = ModelOn(World, TEXT("Can"), BellAt, -7.f, EFit::Height, 18.f);
		if (!Bell) { Bell = Shape(World, TEXT("/Engine/BasicShapes/Cone.Cone"), BellAt, FVector(0.12f, 0.12f, 0.14f), FLinearColor(0.8f, 0.6f, 0.15f), 0.3f); }
		Bell->Tags.Add(TEXT("Sofra.Bell"));
	}

	// Oyuncunun yeri: altinda koyu kirmizi bir ortu, "senin tabagin bu" diye.
	Box(World, FVector(-150.f, 0.f, TableTop + 0.15f), FVector(0.52f, 0.66f, 0.003f), FLinearColor(0.3f, 0.03f, 0.05f));

	// Oyuncunun tabagi ve dokunulabilir ekmek.
	PlaceSetting(World, FVector2D(-152.f, 0.f), false, FVector2D(1.f, 0.f));
	{
		const FVector Location(-152.f, 0.f, TableTop + 5.f);
		ASofraInteractable* Bread = SpawnDeferred<ASofraInteractable>(World, Location);
		Bread->ItemId = TEXT("Bread");
		Bread->Action = ESofraAction::Eat;
		Bread->FinishSpawning(FTransform(Location));
		Bread->SetActorScale3D(FVector(0.2f, 0.14f, 0.08f));
		if (SofraModels::Find(TEXT("Ekmek")))
		{
			// Tiklama hacmi modelin tamamini kaplasin; merkez ayni kalir.
			Bread->SetActorScale3D(FVector(0.21f, 0.21f, 0.08f));
			Bread->UseModel(TEXT("Ekmek"), EFit::Width, BreadSize, TableTop + PlateTop - Location.Z);
		}
	}

	// Uc can mumu oyuncunun onunde, ortam mumlari masanin ortasinda.
	for (const float Y : { -30.f, 0.f, 30.f })
	{
		PlaceCandle(World, FVector2D(-112.f, Y), true, 9.f);
	}
	// Golgeyi sadece iki yuksek samdan atar: alti golgeli isik laptopta pahaliydi.
	PlaceCandle(World, FVector2D(-40.f, 0.f), false, 16.f, 22.f, true);
	PlaceCandle(World, FVector2D(60.f, 0.f), false, 16.f, 22.f, true);
	PlaceCandle(World, FVector2D(125.f, -28.f), false, 12.f, 14.f);

	// Corba kasesi: ikinci serviste ekmegin yerinde durur.
	{
		const FVector Location(-152.f, 0.f, TableTop + 4.5f);
		ASofraInteractable* Soup = SpawnDeferred<ASofraInteractable>(World, Location);
		Soup->ItemId = TEXT("Soup");
		Soup->Action = ESofraAction::Drink;
		Soup->Service = ESofraService::Soup;
		Soup->GrayboxColor = FLinearColor(0.55f, 0.22f, 0.05f);
		Soup->Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Soup->FinishSpawning(FTransform(Location));
		Soup->SetActorScale3D(FVector(0.2f, 0.2f, 0.06f));
		Soup->UseModel(TEXT("Kase"), EFit::Width, BowlSize, TableTop + PlateTop - Location.Z);
		BuildSoupFill(Soup, Soup->Mesh, TableTop + PlateTop + 6.0f - Location.Z, Soup);
	}

	// Sonraki servislerin yemekleri (oyuncunun tabagi): 3 pilav+kavurma, 4 yahni kasesi, 5 son lokmalar (ekmek).
	{
		const FVector Location(-152.f, 0.f, TableTop + PlateTop + 3.f);
		ASofraInteractable* Meat = SpawnDeferred<ASofraInteractable>(World, Location);
		Meat->ItemId = TEXT("Meat");
		Meat->Action = ESofraAction::Eat;
		Meat->Service = ESofraService::Masked;
		Meat->GrayboxColor = FLinearColor(0.22f, 0.07f, 0.03f);
		Meat->Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		Meat->FinishSpawning(FTransform(Location));
		Meat->SetActorScale3D(FVector(0.18f, 0.13f, 0.07f));
		Meat->Mesh->SetVisibility(false, false);
		BuildMeatDish(Meat, Meat->Mesh, Meat);
	}
	{
		const FVector Location(-152.f, 0.f, TableTop + 4.5f);
		ASofraInteractable* Stew = SpawnDeferred<ASofraInteractable>(World, Location);
		Stew->ItemId = TEXT("Stew");
		Stew->Action = ESofraAction::Eat;
		Stew->Service = ESofraService::Salt;
		Stew->GrayboxColor = FLinearColor(0.32f, 0.14f, 0.04f);
		Stew->Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Stew->FinishSpawning(FTransform(Location));
		Stew->SetActorScale3D(FVector(0.2f, 0.2f, 0.06f));
		Stew->UseModel(TEXT("Kase"), EFit::Width, BowlSize, TableTop + PlateTop - Location.Z);
		BuildStewFill(Stew, Stew->Mesh, TableTop + PlateTop + 6.0f - Location.Z, Stew);
	}
	{
		const FVector Location(-152.f, 0.f, TableTop + 5.f);
		ASofraInteractable* Last = SpawnDeferred<ASofraInteractable>(World, Location);
		Last->ItemId = TEXT("LastBread");
		Last->Action = ESofraAction::Eat;
		Last->Service = ESofraService::Goblet;
		Last->FinishSpawning(FTransform(Location));
		Last->SetActorScale3D(FVector(0.2f, 0.14f, 0.08f));
		if (SofraModels::Find(TEXT("Ekmek")))
		{
			Last->SetActorScale3D(FVector(0.21f, 0.21f, 0.08f));
			Last->UseModel(TEXT("Ekmek"), EFit::Width, BreadSize, TableTop + PlateTop - Location.Z);
		}
	}

	// Tuzluk: dorduncu serviste masayi dolasir (yonetmen yerlestirir), oyuncu alip sagina gecirir.
	{
		// Kup ve soguk beyaz: sonmus can mumlariyla (silindir) karismasin.
		const FVector Location(-95.f, 0.f, TableTop + 4.5f);
		ASofraInteractable* Salt = SpawnDeferred<ASofraInteractable>(World, Location);
		Salt->ItemId = TEXT("Salt");
		Salt->Action = ESofraAction::Pass;
		Salt->Service = ESofraService::Salt;
		Salt->bCarry = true;
		Salt->GrayboxColor = FLinearColor(0.75f, 0.85f, 1.f);
		Salt->FinishSpawning(FTransform(Location));
		Salt->SetActorScale3D(FVector(0.085f, 0.085f, 0.09f));
		Salt->UseModel(TEXT("Tuzluk"), EFit::Height, 10.f, TableTop - Location.Z);
	}

	// Oyuncunun kadehi: besinci serviste alinir, icilmez, yere dokulur.
	{
		const FVector Location(-150.f, 30.f, TableTop + 7.f);
		ASofraInteractable* Goblet = SpawnDeferred<ASofraInteractable>(World, Location);
		Goblet->ItemId = TEXT("Goblet");
		Goblet->Action = ESofraAction::Drink;
		Goblet->Service = ESofraService::Goblet;
		Goblet->bCarry = true;
		Goblet->GrayboxColor = GobletColor;
		Goblet->Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Goblet->FinishSpawning(FTransform(Location));
		Goblet->SetActorScale3D(GobletScale);
		Goblet->UseModel(TEXT("Kadeh"), EFit::Height, GobletHeight, TableTop - Location.Z);
	}

	// Kapi (yaslinin arkasindaki duvarda, yana kacik) ve maskelinin yolu.
	// Modellerin on yuzu +X'e bakar: +X duvarindakiler odaya donsun diye 180 derece cevrilir.
	const FRotator FaceRoom(0.f, 180.f, 0.f);
	// Duvar mumlardan uzak (5 m): golge atan isik eklemek yerine modeller hafifce kendinden isir.
	AStaticMeshActor* Door = Model(World, TEXT("Kapi"), FVector(681.f, 330.f, 0.f), EFit::Height, 230.f, FaceRoom);
	WallGlow.Emplace(Tune(Door, FLinearColor::White, 0.8f), 0.8f);
	if (!Door)
	{
		Box(World, FVector(688.f, 330.f, 110.f), FVector(0.1f, 1.1f, 2.2f), FLinearColor(0.05f, 0.025f, 0.012f));
	}
	// Duvar susleri: yaslinin arkasinda kilim ve sini, yan duvarlarda ikinci kilim ve sini.
	WallGlow.Emplace(Tune(Model(World, TEXT("Kilim"), FVector(686.f, 0.f, 172.f), EFit::Height, 170.f, FaceRoom, false, true), FLinearColor::White, 0.9f), 0.9f);
	WallGlow.Emplace(Tune(Model(World, TEXT("Sini"), FVector(684.f, -175.f, 180.f), EFit::Longest, 60.f, FaceRoom, false, true), FLinearColor::White, 1.f), 1.f);
	WallGlow.Emplace(Tune(Model(World, TEXT("Kilim"), FVector(430.f, -534.f, 168.f), EFit::Height, 165.f, FRotator(0.f, 90.f, 0.f), false, true), FLinearColor::White, 1.1f), 1.1f);
	WallGlow.Emplace(Tune(Model(World, TEXT("Sini"), FVector(430.f, 532.f, 172.f), EFit::Longest, 62.f, FRotator(0.f, -90.f, 0.f), false, true), FLinearColor::White, 1.1f), 1.1f);
	StartWallGlow(World, WallGlow);
	// Oyuncunun sandalyesi (goz hizasi -225'te; arkalik gozun altinda ve gerisinde kalir).
	PlaceChair(World, FVector2D(-228.f, 0.f), 0.f);
	{
		ASofraMasked* Masked = SpawnDeferred<ASofraMasked>(World, FVector::ZeroVector);
		Masked->Path = {
			FVector(640.f, 330.f, 0.f),   // kapi
			FVector(330.f, 195.f, 0.f),   // misafirlerin hemen arkasindan
			FVector(-290.f, 195.f, 0.f),
			FVector(-305.f, -26.f, 0.f),  // oyuncunun ensesinde, sol omzunun arkasi: eli buradan masaya uzanir
			FVector(-290.f, -195.f, 0.f),
			FVector(330.f, -195.f, 0.f),
			FVector(400.f, 0.f, 0.f),     // yaslinin arkasi
			FVector(640.f, 330.f, 0.f),   // cikis
		};
		Masked->PauseAt = { 3 };
		Masked->ReachAt = 3;
		Masked->FinishSpawning(FTransform::Identity);
	}

	// Cok los, soguk bir dolgu isigi: siluetler tamamen kaybolmasin.
	{
		APointLight* Fill = World->SpawnActor<APointLight>(FVector(0.f, 0.f, 290.f), FRotator::ZeroRotator);
		UPointLightComponent* Light = Fill->PointLightComponent;
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(1.2f);
		Light->SetAttenuationRadius(1600.f);
		Light->SetLightColor(FLinearColor(0.45f, 0.55f, 1.f));
		Light->SetCastShadows(false);
	}

	// Pozlamayi sabitle: mum sondugunde ekran gercekten kararsin.
	{
		APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
		Volume->bUnbound = true;
		Volume->Settings.bOverride_AutoExposureMinBrightness = true;
		Volume->Settings.bOverride_AutoExposureMaxBrightness = true;
		Volume->Settings.AutoExposureMinBrightness = 3.5f;
		Volume->Settings.AutoExposureMaxBrightness = 3.5f;
	}

	World->SpawnActor<ASofraDirector>(FVector::ZeroVector, FRotator::ZeroRotator);

	if (FParse::Param(FCommandLine::Get(), TEXT("SofraModelShots")))
	{
		StartModelShots(World);
	}
}
