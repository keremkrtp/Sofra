#include "SofraGameMode.h"
#include "SofraBench.h"
#include "SofraCandle.h"
#include "SofraDirector.h"
#include "SofraGuest.h"
#include "SofraInteractable.h"
#include "SofraMasked.h"
#include "SofraPlayerPawn.h"
#include "SofraTypes.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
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

	/** Oyuncu tabagi altindaki dokuma ortu: koyu sarap/asi rengi, belirgin dokuma ve serit kenar, parlamaz. */
	void BuildPlayerPlacemat(UWorld* World)
	{
		constexpr int32 Size = 256;
		auto Hash = [](int32 X, int32 Y, int32 Seed) -> float
		{
			uint32 H = static_cast<uint32>(X * 374761393 + Y * 668265263 + Seed * 1442695041);
			H = (H ^ (H >> 13)) * 1274126177u;
			return static_cast<float>((H ^ (H >> 16)) & 0xFFFF) / 65535.f;
		};

		static UTexture2D* ClothDiff = nullptr;
		static UTexture2D* ClothNorm = nullptr;
		if (!ClothDiff || !ClothNorm)
		{
			TArray<float> HeightMap;
			HeightMap.SetNum(Size * Size);
			ClothDiff = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
			ClothNorm = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
			if (ClothDiff && ClothNorm && ClothDiff->GetPlatformData() && ClothNorm->GetPlatformData())
			{
				ClothDiff->AddToRoot();
				ClothNorm->AddToRoot();
				ClothDiff->SRGB = true;
				ClothNorm->SRGB = false;
				ClothDiff->AddressX = TA_Clamp;
				ClothDiff->AddressY = TA_Clamp;
				ClothNorm->AddressX = TA_Clamp;
				ClothNorm->AddressY = TA_Clamp;

				FTexture2DMipMap& DiffMip = ClothDiff->GetPlatformData()->Mips[0];
				uint8* DiffPx = static_cast<uint8*>(DiffMip.BulkData.Lock(LOCK_READ_WRITE));
				for (int32 Y = 0; Y < Size; ++Y)
				{
					const float V = static_cast<float>(Y) / (Size - 1);
					const float DistV = FMath::Min(V, 1.f - V);
					for (int32 X = 0; X < Size; ++X)
					{
						const float U = static_cast<float>(X) / (Size - 1);
						const float DistU = FMath::Min(U, 1.f - U);
						const float Edge = FMath::Min(DistU, DistV);

						// Ince keten/yun dokumasi (yumusak iplik oruntusu + hafif iplik ton farki, kaba kareleme yok).
						const bool bWarpTop = (((X) + (Y)) & 1) == 0;
						const float ThreadMod = bWarpTop
							? (0.98f + (Hash(X, 0, 11) - 0.5f) * 0.07f)
							: (0.93f + (Hash(0, Y, 23) - 0.5f) * 0.07f);
						const float Slub = (Hash(X / 4, Y, 41) - 0.5f) * 0.05f + (Hash(X, Y / 4, 67) - 0.5f) * 0.04f;
						const float Grain = (Hash(X, Y, 7) - 0.5f) * 0.05f;

						// Koyu, soluk sarap-bordo zemin (sRGB); mum altinda asla parlak kirmiziya patlamaz.
						FVector Col(0.31f, 0.135f, 0.125f);
						float H = bWarpTop ? 0.55f : 0.45f;

						// Ince boyuna dokuma cizgileri (kumas hissi).
						if (FMath::Abs(FMath::Sin(V * PI * 14.f)) > 0.975f && DistU > 0.11f && DistV > 0.15f)
						{
							Col = FVector(0.25f, 0.11f, 0.10f);
						}

						// Kilim/sofra bezi kenar seridi ve baklava motifi (soluk asi sarisi ve koyu kahve).
						const bool bOuterHem = Edge < 0.032f;
						const bool bOchreBand1 = (Edge >= 0.042f && Edge < 0.064f);
						const bool bDarkLine = (Edge >= 0.064f && Edge < 0.078f);
						const bool bMotifBand = (DistV >= 0.088f && DistV < 0.145f && DistU > 0.085f);
						const bool bInnerLine = (Edge >= 0.152f && Edge < 0.162f);

						if (bOuterHem)
						{
							Col = FVector(0.16f, 0.105f, 0.085f);
							H += 0.15f;
						}
						else if (bOchreBand1 || bInnerLine)
						{
							Col = FVector(0.46f, 0.35f, 0.21f);
							H += 0.12f;
						}
						else if (bDarkLine)
						{
							Col = FVector(0.14f, 0.085f, 0.075f);
						}
						else if (bMotifBand)
						{
							// Tekrarlayan kucuk dokuma baklava motifi.
							const float CellU = FMath::Frac(U * 14.f) * 2.f - 1.f;
							const float CellV = ((DistV - 0.088f) / 0.057f) * 2.f - 1.f;
							const float Diamond = FMath::Abs(CellU) + FMath::Abs(CellV);
							if (Diamond < 0.68f && Diamond > 0.32f)
							{
								Col = FVector(0.48f, 0.37f, 0.22f);
								H += 0.14f;
							}
							else if (Diamond <= 0.32f)
							{
								Col = FVector(0.19f, 0.10f, 0.085f);
							}
						}

						// Kenarlara dogru hafif eskitme/golge.
						const float Vign = 0.88f + 0.12f * FMath::Clamp(Edge * 8.f, 0.f, 1.f);
						Col = Col * (ThreadMod + Slub + Grain) * Vign;
						HeightMap[Y * Size + X] = FMath::Clamp(H + Slub * 1.5f + Grain, 0.f, 1.f);

						uint8* P = DiffPx + (Y * Size + X) * 4;
						P[0] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Col.Z * 255.f), 0, 255));
						P[1] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Col.Y * 255.f), 0, 255));
						P[2] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Col.X * 255.f), 0, 255));
						P[3] = 255;
					}
				}
				DiffMip.BulkData.Unlock();
				ClothDiff->UpdateResource();

				FTexture2DMipMap& NormMip = ClothNorm->GetPlatformData()->Mips[0];
				uint8* NormPx = static_cast<uint8*>(NormMip.BulkData.Lock(LOCK_READ_WRITE));
				for (int32 Y = 0; Y < Size; ++Y)
				{
					for (int32 X = 0; X < Size; ++X)
					{
						const float HL = HeightMap[Y * Size + FMath::Max(X - 1, 0)];
						const float HR = HeightMap[Y * Size + FMath::Min(X + 1, Size - 1)];
						const float HU = HeightMap[FMath::Max(Y - 1, 0) * Size + X];
						const float HD = HeightMap[FMath::Min(Y + 1, Size - 1) * Size + X];
						FVector N((HL - HR) * 0.55f, (HU - HD) * 0.55f, 1.f);
						N.Normalize();
						uint8* P = NormPx + (Y * Size + X) * 4;
						P[0] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.Z * 0.5f + 0.5f) * 255.f), 0, 255));
						P[1] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.Y * 0.5f + 0.5f) * 255.f), 0, 255));
						P[2] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.X * 0.5f + 0.5f) * 255.f), 0, 255));
						P[3] = 255;
					}
				}
				NormMip.BulkData.Unlock();
				ClothNorm->UpdateResource();
			}
		}

		// Kucuk ve derli toplu dikdortgen ortu (42 x 54 cm), tabagin tam altinda.
		const FVector Center(-152.f, 0.f, TableTop + 0.14f);
		AStaticMeshActor* Cloth = Box(World, Center, FVector(0.42f, 0.54f, 0.0026f), FLinearColor(0.055f, 0.018f, 0.015f));
		UStaticMeshComponent* Comp = Cloth->GetStaticMeshComponent();
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);

		UMaterialInterface* PropMaster = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sofra/Materials/M_Sofra_Prop.M_Sofra_Prop"));
		if (PropMaster && ClothDiff && ClothNorm)
		{
			if (UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(0, PropMaster))
			{
				MID->SetTextureParameterValue(TEXT("BaseTex"), ClothDiff);
				MID->SetTextureParameterValue(TEXT("NormalTex"), ClothNorm);
				// Mum dibinde parlamasin diye koyu ve mat tutulur.
				MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.44f, 0.40f, 0.36f, 1.f));
				MID->SetScalarParameterValue(TEXT("Emissive"), 0.f);
				MID->SetScalarParameterValue(TEXT("Roughness"), 0.96f);
				MID->SetScalarParameterValue(TEXT("Metallic"), 0.f);
			}
		}

		// Iki yan kenarda kisa dokuma puskuiller (tek orneklenmis bilesen, golgesiz, carpismasiz).
		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (CubeMesh)
		{
			UInstancedStaticMeshComponent* Fringe = NewObject<UInstancedStaticMeshComponent>(Cloth, TEXT("PlacematFringe"));
			Fringe->SetMobility(EComponentMobility::Movable);
			Fringe->SetStaticMesh(CubeMesh);
			Fringe->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Fringe->SetCastShadow(false);
			Fringe->SetupAttachment(Cloth->GetRootComponent());
			Fringe->SetUsingAbsoluteLocation(true);
			Fringe->SetUsingAbsoluteRotation(true);
			Fringe->SetUsingAbsoluteScale(true);
			Fringe->RegisterComponent();
			Cloth->AddInstanceComponent(Fringe);
			SofraGraybox::Paint(Fringe, FLinearColor(0.055f, 0.038f, 0.022f), 0.f, 0.96f);

			constexpr int32 CountPerSide = 21;
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				for (int32 I = 0; I < CountPerSide; ++I)
				{
					const float Frac = static_cast<float>(I) / (CountPerSide - 1);
					const float X = -171.5f + Frac * 39.f;
					const float Len = 1.9f + 0.45f * FMath::Sin(I * 2.3f + Side);
					const float Y = Side * (27.f + Len * 0.5f);
					const float Yaw = Side * FMath::Sin(I * 1.9f) * 5.f;
					Fringe->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), FVector(X, Y, TableTop + 0.08f), FVector(0.0036f, Len / 100.f, 0.0012f)), true);
				}
			}
		}
	}

	/** Mum isiginda masa ustunde yavasca suzulen cok soluk toz zerreleri (tek draw call, nisangah bolgesinden uzak). */
	void StartDustMotes(UWorld* World)
	{
		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!World || !CubeMesh)
		{
			return;
		}
		AStaticMeshActor* Host = World->SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator);
		Host->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Host->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Host->GetStaticMeshComponent()->SetVisibility(false, false);

		UInstancedStaticMeshComponent* Motes = NewObject<UInstancedStaticMeshComponent>(Host, TEXT("DustMotes"));
		Motes->SetMobility(EComponentMobility::Movable);
		Motes->SetStaticMesh(CubeMesh);
		Motes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Motes->SetCastShadow(false);
		Motes->SetupAttachment(Host->GetRootComponent());
		Motes->RegisterComponent();
		Host->AddInstanceComponent(Motes);

		// Cok soluk, isiksiz/golgesiz sicak kehribar zerrecik (taban koyu, yalniz hafif kendinden isima).
		SofraGraybox::Paint(Motes, FLinearColor(0.025f, 0.018f, 0.010f), 28.f, 1.f);

		struct FMote
		{
			FVector Base;
			float Phase;
			float Speed;
			float Size;
			float DriftAmp;
		};
		const TSharedRef<TArray<FMote>> List = MakeShared<TArray<FMote>>();
		constexpr int32 Count = 42;
		FRandomStream Rng(4242);
		for (int32 I = 0; I < Count; ++I)
		{
			FMote M;
			// Oyuncu gozunden en az ~110 cm ileride ve masa ustundeki mum isigi bolgesinde.
			float X = Rng.FRandRange(-115.f, 165.f);
			float Y = Rng.FRandRange(-82.f, 82.f);
			float Z = Rng.FRandRange(108.f, 205.f);
			// Nisangah eksenini (goz hizasi orta koridor) acik tut.
			if (Z < 142.f && FMath::Abs(Y) < 24.f)
			{
				Y = (Y >= 0.f ? 26.f : -26.f) + Rng.FRandRange(0.f, 36.f) * (Y >= 0.f ? 1.f : -1.f);
			}
			M.Base = FVector(X, Y, Z);
			M.Phase = Rng.FRandRange(0.f, 2.f * PI);
			M.Speed = Rng.FRandRange(0.22f, 0.48f);
			M.Size = Rng.FRandRange(0.0038f, 0.0062f);
			M.DriftAmp = Rng.FRandRange(4.f, 10.f);
			List->Add(M);
			Motes->AddInstance(FTransform(FRotator::ZeroRotator, M.Base, FVector(M.Size)));
		}

		const TWeakObjectPtr<UInstancedStaticMeshComponent> WeakMotes(Motes);
		const TSharedRef<float> LightLevel = MakeShared<float>(1.f);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World, WeakMotes, List, LightLevel]()
		{
			UInstancedStaticMeshComponent* Comp = WeakMotes.Get();
			if (!Comp)
			{
				return;
			}
			int32 Lit = 0;
			int32 Total = 0;
			for (TActorIterator<ASofraCandle> It(World); It; ++It)
			{
				++Total;
				if (It->IsLit()) { ++Lit; }
			}
			const float Want = Total > 0 ? float(Lit) / float(Total) : 1.f;
			*LightLevel = FMath::FInterpTo(*LightLevel, Want, 0.05f, 3.f);
			const float T = World->GetTimeSeconds();
			for (int32 I = 0; I < List->Num(); ++I)
			{
				const FMote& M = (*List)[I];
				const float Angle = T * M.Speed + M.Phase;
				// Cok yavas yanal suzulme ve sicak havayla hafif yukari dongu.
				const float Lift = FMath::Fmod(T * 1.4f + M.Phase * 6.f, 32.f) - 16.f;
				const FVector Pos(
					M.Base.X + FMath::Sin(Angle * 0.7f) * M.DriftAmp,
					M.Base.Y + FMath::Cos(Angle) * M.DriftAmp,
					M.Base.Z + Lift);
				const float Twinkle = 0.65f + 0.35f * FMath::Sin(T * 1.2f + M.Phase * 2.f);
				const float EdgeFade = 0.35f + 0.65f * (1.f - FMath::Clamp(FMath::Abs(Lift) / 16.f, 0.f, 1.f));
				const float S = M.Size * Twinkle * EdgeFade * (*LightLevel);
				Comp->UpdateInstanceTransform(I, FTransform(FRotator(T * 12.f + M.Phase * 30.f, T * 9.f, 0.f), Pos, FVector(S)), false, false, true);
			}
			Comp->MarkRenderStateDirty();
		}), 0.05f, true);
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
	// ---------------------------------------------------------------------------------------------
	// Oda: duvar, zemin, tavan dokulari (Art/Room -> /Game/Sofra/Room, Scripts/import_models.py).
	// Dokular dunya konumuna gore doser (M_Sofra_Tile): kutu ne kadar buyuk olursa olsun esnemez.
	// ---------------------------------------------------------------------------------------------

	/** Hacimsel sis mum alevlerinin etrafinda hale yapar; laptopta yavas kalirsa false. */
	const bool bVolumetricFog = true;

	UMaterialInterface* RoomMaterial(const TCHAR* Name)
	{
		const FString Package = FString::Printf(TEXT("/Game/Sofra/Room/MI_%s"), Name);
		if (!FPackageName::DoesPackageExist(Package)) { return nullptr; }
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s.MI_%s"), *Package, Name));
	}

	/**
	 * Dokulu oda yuzeyi. U ve V dokunun dunyadaki yatay ve dikey eksenleri (V asagi bakar), TileCm bir doku
	 * tekrarinin boyu. Doku yoksa eski duz renkli kutu kalir.
	 */
	AStaticMeshActor* Surface(UWorld* World, const FVector& Location, const FVector& Scale, const FLinearColor& Fallback,
		const TCHAR* Material, const FVector& U, const FVector& V, float TileCm, const FLinearColor& Tint)
	{
		AStaticMeshActor* Actor = Box(World, Location, Scale, Fallback);
		UMaterialInterface* Base = RoomMaterial(Material);
		if (UMaterialInstanceDynamic* MID = Base ? Actor->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0, Base) : nullptr)
		{
			MID->SetVectorParameterValue(TEXT("AxisU"), FLinearColor(float(U.X), float(U.Y), float(U.Z), 0.f));
			MID->SetVectorParameterValue(TEXT("AxisV"), FLinearColor(float(V.X), float(V.Y), float(V.Z), 0.f));
			MID->SetScalarParameterValue(TEXT("TileCm"), TileCm);
			MID->SetVectorParameterValue(TEXT("Tint"), Tint);
		}
		return Actor;
	}

	// ---------------------------------------------------------------------------------------------
	// Duvar mumluklari: pirinc aplik, mum ve sicak nokta isik (golgesiz). Masadaki mumlari izler:
	// her mum sondukce bir aplik soner, hepsi sonunce (yanma) oda tamamen kararir. Maskeli gelip
	// masadaki mumlari kistiginda aplikler de kisilir.
	// ---------------------------------------------------------------------------------------------

	struct FSconce
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		TWeakObjectPtr<UStaticMeshComponent> Flame;
		TWeakObjectPtr<UMaterialInstanceDynamic> FlameMaterial;
		FVector FlameScale = FVector::OneVector;
		/** Yanan masa mumu orani bunun altina inince aplik soner. */
		float Threshold = 0.f;
		float Seed = 0.f;
		float Level = 1.f;
	};

	const float SconceIntensity = 6.f;
	const FLinearColor SconceColor(1.f, 0.6f, 0.28f);

	/** WallPoint duvarin ic yuzunde, aplik ortasinin olacagi yer; Yaw odaya bakan yon. */
	void PlaceSconce(UWorld* World, const FVector& WallPoint, float Yaw, float Threshold, TArray<FSconce>& Out)
	{
		const FRotator Rotation(0.f, Yaw, 0.f);
		const FVector Forward = Rotation.Vector();
		const float Height = 44.f;
		FVector FlameAt;
		// Tek tek disa aktarilan Tripo modellerinin (Mumluk, Raf, Sandik) onu yerel +Y: odaya bakan yone 90 derece eksik dondurulur.
		if (AStaticMeshActor* Model3D = Model(World, TEXT("Mumluk"), WallPoint, EFit::Height, Height, FRotator(0.f, Yaw - 90.f, 0.f), false, true))
		{
			// Arka plaka duvara yaslansin diye derinliginin (yerel Y) yarisi kadar one alinir.
			const FVector Size = Model3D->GetStaticMeshComponent()->GetStaticMesh()->GetBoundingBox().GetSize() * Model3D->GetActorScale3D().X;
			Model3D->AddActorWorldOffset(Forward * Size.Y * 0.5f);
			Tune(Model3D, FLinearColor(0.8f, 0.75f, 0.7f));
			// Mum kolun ucunda ve modelin en ust noktasinda: alev fitilin hemen ustune.
			FlameAt = WallPoint + Forward * Size.Y * 0.8f + FVector(0.f, 0.f, Size.Z * 0.5f + 1.5f);
		}
		else
		{
			// Graybox: pirinc plaka ve mum.
			const FLinearColor Brass(0.45f, 0.32f, 0.1f);
			Shape(World, TEXT("/Engine/BasicShapes/Cube.Cube"), WallPoint + Forward * 1.f, Rotation.RotateVector(FVector(0.02f, 0.14f, 0.3f)).GetAbs(), Brass, 0.35f);
			Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), WallPoint + Forward * 12.f + FVector(0.f, 0.f, 6.f), FVector(0.04f, 0.04f, 0.14f), FLinearColor(0.75f, 0.68f, 0.5f));
			FlameAt = WallPoint + Forward * 12.f + FVector(0.f, 0.f, 15.f);
		}

		FSconce Sconce;
		Sconce.Threshold = Threshold;
		Sconce.Seed = FMath::FRandRange(0.f, 100.f);
		Sconce.FlameScale = FVector(0.02f, 0.02f, 0.038f);
		AStaticMeshActor* Flame = Shape(World, TEXT("/Engine/BasicShapes/Sphere.Sphere"), FlameAt, Sconce.FlameScale, FLinearColor(1.f, 0.55f, 0.15f));
		UStaticMeshComponent* FlameComp = Flame->GetStaticMeshComponent();
		FlameComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FlameComp->SetCastShadow(false);
		Sconce.Flame = FlameComp;
		Sconce.FlameMaterial = SofraGraybox::Paint(FlameComp, FLinearColor(1.f, 0.55f, 0.15f), 40.f);

		APointLight* LightActor = World->SpawnActor<APointLight>(FlameAt + Forward * 6.f + FVector(0.f, 0.f, 3.f), FRotator::ZeroRotator);
		UPointLightComponent* Light = LightActor->PointLightComponent;
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(SconceIntensity);
		Light->SetAttenuationRadius(520.f);
		Light->SetSourceRadius(2.f);
		Light->SetLightColor(SconceColor);
		Light->SetCastShadows(false);
		Sconce.Light = Light;
		Out.Add(Sconce);
	}

	void StartSconces(UWorld* World, const TArray<FSconce>& Items)
	{
		const TSharedRef<TArray<FSconce>> Sconces = MakeShared<TArray<FSconce>>(Items);
		const TSharedRef<float> Gloom = MakeShared<float>(1.f);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World, Sconces, Gloom]()
		{
			const float Step = 0.05f;
			int32 Lit = 0;
			int32 Total = 0;
			float Sum = 0.f;
			for (TActorIterator<ASofraCandle> It(World); It; ++It)
			{
				++Total;
				if (!It->IsLit()) { continue; }
				++Lit;
				// Mumun o anki isigi / taban isigi: maskeli yaklasinca kisilir (titreme de icinde).
				Sum += It->Light ? It->Light->Intensity / FMath::Max(It->BaseIntensity, 0.01f) : 1.f;
			}
			const float Ratio = Total > 0 ? float(Lit) / float(Total) : 1.f;
			const float WantGloom = Lit > 0 ? FMath::Clamp(Sum / float(Lit), 0.1f, 1.f) : 1.f;
			*Gloom = FMath::FInterpTo(*Gloom, WantGloom, Step, 3.f);
			const float T = World->GetTimeSeconds();
			for (FSconce& Sconce : *Sconces)
			{
				const float Want = Ratio >= Sconce.Threshold ? 1.f : 0.f;
				// Sonerken hizli, yanarken yavas (fitil tutusur gibi).
				Sconce.Level = FMath::FInterpConstantTo(Sconce.Level, Want, Step, Want > Sconce.Level ? 1.2f : 4.f);
				const float Flicker = 1.f + 0.07f * FMath::Sin(T * 13.f + Sconce.Seed) + 0.04f * FMath::Sin(T * 23.7f + Sconce.Seed * 2.f);
				if (Sconce.Light.IsValid())
				{
					Sconce.Light->SetIntensity(SconceIntensity * Sconce.Level * *Gloom * Flicker);
					Sconce.Light->SetVisibility(Sconce.Level > 0.01f);
				}
				if (Sconce.Flame.IsValid())
				{
					Sconce.Flame->SetVisibility(Sconce.Level > 0.02f);
					Sconce.Flame->SetRelativeScale3D(Sconce.FlameScale * FVector(1.f, 1.f, Flicker) * FMath::Max(Sconce.Level, 0.05f));
				}
				if (Sconce.FlameMaterial.IsValid())
				{
					Sconce.FlameMaterial->SetScalarParameterValue(TEXT("Emissive"), 40.f * Sconce.Level * FMath::Max(*Gloom, 0.3f));
				}
			}
		}), 0.05f, true);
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
			{ TEXT("m13_oda.png"), FVector(-640.f, -420.f, 260.f), FVector(300.f, 150.f, 60.f) },
			{ TEXT("m14_raf_mumluk.png"), FVector(-25.f, 150.f, 160.f), FVector(-25.f, 545.f, 160.f) },
			{ TEXT("m15_sandik.png"), FVector(-25.f, -180.f, 140.f), FVector(-25.f, -540.f, 60.f) },
			{ TEXT("m16_kapi_duvari.png"), FVector(250.f, -60.f, 170.f), FVector(690.f, 0.f, 170.f) },
			{ TEXT("m17_kilim_tavan.png"), FVector(-420.f, 0.f, 230.f), FVector(100.f, 0.f, 0.f) },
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

	static struct FLogCategorySofraAnimShot : public FLogCategory<ELogVerbosity::Log, ELogVerbosity::All>
	{
		FLogCategorySofraAnimShot() : FLogCategory(TEXT("LogSofra")) {}
	} LogSofraAnimShot;

	/**
	 * -SofraAnimShot: kimse oynamazken Maskeli'yi sandalyelerin arkasindan yurutur ve yan kameradan
	 * 0.25 sn arayla a01..a10 karelerini alir; ardindan iki oturan misafiri onden 3 sn boyunca a11..a16
	 * kareleriyle goruntuleyip cikar.
	 */
	void StartAnimShots(UWorld* World)
	{
		ACameraActor* Camera = World->SpawnActor<ACameraActor>(FVector(20.f, 485.f, 108.f), FRotator::ZeroRotator);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(78.f);

		// t=8.0 sn: golgelendirici ve acilis kararmasi oturduktan sonra Maskeli yurumeye baslar, yan kamera kurulur.
		const float WalkStart = 8.0f;
		{
			FTimerHandle StartHandle;
			World->GetTimerManager().SetTimer(StartHandle, FTimerDelegate::CreateWeakLambda(Camera, [World, Camera]()
			{
				const FVector CamFrom(20.f, 485.f, 108.f);
				const FVector CamAt(20.f, 195.f, 102.f);
				Camera->SetActorLocationAndRotation(CamFrom, (CamAt - CamFrom).Rotation());
				if (APlayerController* PC = World->GetFirstPlayerController()) { PC->SetViewTarget(Camera); }
				for (TActorIterator<ASofraMasked> It(World); It; ++It)
				{
					It->BeginWalk();
				}
			}), WalkStart, false);
		}

		// Maskeli (640,330)->(330,195) yolunu ~2.0 sn'de gecer; t=WalkStart+2.65 sn'den itibaren sandalyelerin
		// arkasinda (Y=195) duz yururken ardisik 0.25 sn arayla 10 kare (a01..a10) alinir.
		const float FirstWalkShot = WalkStart + 2.65f;
		const TSharedRef<int32> WalkShotIdx = MakeShared<int32>(0);
		const TSharedRef<FTimerHandle> WalkSeqHandle = MakeShared<FTimerHandle>();
		{
			FTimerHandle StartSeqHandle;
			World->GetTimerManager().SetTimer(StartSeqHandle, FTimerDelegate::CreateWeakLambda(Camera, [World, Camera, WalkShotIdx, WalkSeqHandle]()
			{
				World->GetTimerManager().SetTimer(*WalkSeqHandle, FTimerDelegate::CreateWeakLambda(Camera, [World, WalkShotIdx, WalkSeqHandle]()
				{
					const int32 Index = *WalkShotIdx;
					if (Index >= 10)
					{
						World->GetTimerManager().ClearTimer(*WalkSeqHandle);
						return;
					}
					for (TActorIterator<ASofraMasked> It(World); It; ++It)
					{
						const FVector Loc = It->GetActorLocation();
						UE_LOG(LogSofraAnimShot, Log, TEXT("AnimShot a%02d: Maskeli=(%.1f, %.1f, %.1f) Moving=%d"), Index + 1, Loc.X, Loc.Y, Loc.Z, It->IsMoving() ? 1 : 0);
					}
					const FString Name = FString::Printf(TEXT("a%02d.png"), Index + 1);
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / Name, false, false);
					*WalkShotIdx = Index + 1;
				}), 0.25f, true, 0.f);
			}), FirstWalkShot, false);
		}

		// t=FirstWalkShot+2.90 sn: kamerayi iki oturan misafirin (-95,108) ve (5,108) onune al, Maskeli'yi basa sar.
		const float GuestCamTime = FirstWalkShot + 2.90f;
		{
			FTimerHandle CamHandle;
			World->GetTimerManager().SetTimer(CamHandle, FTimerDelegate::CreateWeakLambda(Camera, [World, Camera]()
			{
				for (TActorIterator<ASofraMasked> It(World); It; ++It)
				{
					It->ResetWalk();
				}
				Camera->GetCameraComponent()->SetFieldOfView(86.f);
				const FVector CamFrom(-45.f, 12.f, 124.f);
				const FVector CamAt(-45.f, 108.f, 94.f);
				Camera->SetActorLocationAndRotation(CamFrom, (CamAt - CamFrom).Rotation());
				if (APlayerController* PC = World->GetFirstPlayerController()) { PC->SetViewTarget(Camera); }
			}), GuestCamTime, false);
		}

		// a11..a13: iki misafir oturus halinde (idle); ardindan biri basini eger, digeri yer (a14..a16), toplam 3.0 sn.
		const float FirstGuestShot = GuestCamTime + 0.70f;
		{
			FTimerHandle PoseHandle;
			World->GetTimerManager().SetTimer(PoseHandle, FTimerDelegate::CreateWeakLambda(Camera, [World]()
			{
				for (TActorIterator<ASofraGuest> It(World); It; ++It)
				{
					const FVector Loc = It->GetActorLocation();
					if (Loc.Y > 50.f && FMath::Abs(Loc.X - 5.f) < 25.f)
					{
						It->SetBowing(true);
					}
					else if (Loc.Y > 50.f && FMath::Abs(Loc.X + 95.f) < 25.f)
					{
						It->SetEatStyle(ESofraEatStyle::Bread);
						It->SetEating(true);
					}
				}
			}), FirstGuestShot + 1.45f, false);
		}

		for (int32 Index = 0; Index < 6; ++Index)
		{
			FTimerHandle ShotHandle;
			World->GetTimerManager().SetTimer(ShotHandle, FTimerDelegate::CreateWeakLambda(Camera, [Index]()
			{
				const FString Name = FString::Printf(TEXT("a%02d.png"), 11 + Index);
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / Name, false, false);
			}), FirstGuestShot + Index * 0.60f, false);
		}

		// a17..a20: Maskeli oturan misafirin (105,108) arkasinda durur; 0, 20, 35 ileri ve 35+15 yana egilme (onden gorunum).
		const float LeanCamTime = FirstGuestShot + 3.60f;
		{
			FTimerHandle LeanSetupHandle;
			World->GetTimerManager().SetTimer(LeanSetupHandle, FTimerDelegate::CreateWeakLambda(Camera, [World, Camera]()
			{
				Camera->GetCameraComponent()->SetFieldOfView(72.f);
				const FVector CamFrom(118.f, -30.f, 152.f);
				const FVector CamAt(105.f, 145.f, 136.f);
				Camera->SetActorLocationAndRotation(CamFrom, (CamAt - CamFrom).Rotation());
				if (APlayerController* PC = World->GetFirstPlayerController()) { PC->SetViewTarget(Camera); }
				for (TActorIterator<ASofraMasked> It(World); It; ++It)
				{
					It->ResetWalk();
					It->SetActorHiddenInGame(false);
					It->SetLit(true);
					It->SetActorLocationAndRotation(FVector(105.f, 168.f, 0.f), FRotator(0.f, -90.f, 0.f));
					It->SetBodyLean(0.f, 0.f);
				}
			}), LeanCamTime, false);
		}

		struct FLeanCase { float Fwd; float Side; const TCHAR* File; };
		static const FLeanCase LeanCases[4] = {
			{  0.f,  0.f, TEXT("a17.png") },
			{ 20.f,  0.f, TEXT("a18.png") },
			{ 35.f,  0.f, TEXT("a19.png") },
			{ 35.f, 15.f, TEXT("a20.png") },
		};
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float ApplyAt = LeanCamTime + Index * 0.85f;
			const float ShotAt = ApplyAt + 0.70f;
			const float Fwd = LeanCases[Index].Fwd;
			const float Side = LeanCases[Index].Side;
			const TCHAR* FileName = LeanCases[Index].File;
			if (Index > 0)
			{
				FTimerHandle ApplyHandle;
				World->GetTimerManager().SetTimer(ApplyHandle, FTimerDelegate::CreateWeakLambda(Camera, [World, Fwd, Side]()
				{
					for (TActorIterator<ASofraMasked> It(World); It; ++It)
					{
						It->SetBodyLean(Fwd, Side);
					}
				}), ApplyAt, false);
			}
			FTimerHandle LeanShotHandle;
			World->GetTimerManager().SetTimer(LeanShotHandle, FTimerDelegate::CreateWeakLambda(Camera, [Fwd, Side, FileName]()
			{
				UE_LOG(LogSofraAnimShot, Log, TEXT("AnimShot %s: Lean=(%.0f, %.0f)"), FileName, Fwd, Side);
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FileName, false, false);
			}), ShotAt, false);
		}

		FTimerHandle ExitHandle;
		World->GetTimerManager().SetTimer(ExitHandle, FTimerDelegate::CreateWeakLambda(Camera, []()
		{
			FPlatformMisc::RequestExit(false);
		}), LeanCamTime + 3.60f, false);
	}

	/**
	 * -SofraSpoonShot: birinci sahis kasik gorunumu (s1 duz, s2 sola egik, s3 saga egik,
	 * s4 dokulmek uzere, s5 dokuldu) ve sol el kontrol karesini Saved/Shots altina kaydedip cikar.
	 */
	void StartSpoonShots(UWorld* World)
	{
		struct FSpoonCase { const TCHAR* File; int32 Mode; float Tilt; bool bLeft; };
		static const FSpoonCase Cases[] = {
			{ TEXT("s1.png"), 1,  0.00f, false },
			{ TEXT("s2.png"), 1, -0.52f, false },
			{ TEXT("s3.png"), 1,  0.52f, false },
			{ TEXT("s4.png"), 1,  0.94f, false },
			{ TEXT("s5.png"), 2,  0.94f, false },
			{ TEXT("s6_sol_el.png"), 1, -0.35f, true },
		};
		const int32 Count = UE_ARRAY_COUNT(Cases);

		// t=5.0 sn: corba servisine gec, kamerayi oyuncunun kasesine dogru eg.
		const float SetupTime = 5.0f;
		{
			FTimerHandle SetupHandle;
			World->GetTimerManager().SetTimer(SetupHandle, FTimerDelegate::CreateWeakLambda(World, [World]()
			{
				if (ASofraDirector* Dir = ASofraDirector::Get(World))
				{
					Dir->JumpToService(ESofraService::Soup);
					Dir->SetFlag(TEXT("BellRung"));
					Dir->SetFlag(TEXT("ElderDrank"));
				}
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					PC->SetControlRotation(FRotator(-28.f, 0.f, 0.f));
				}
			}), SetupTime, false);
		}

		// Baslik karti (~1.5 sn) bittikten sonra her kare icin onizlemeyi kur ve goruntule.
		const float FirstCaseTime = 7.4f;
		const float StepSec = 1.15f;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float ApplyAt = FirstCaseTime + Index * StepSec;
			const float ShotAt = ApplyAt + 0.65f;
			const FSpoonCase Case = Cases[Index];
			{
				FTimerHandle ApplyHandle;
				World->GetTimerManager().SetTimer(ApplyHandle, FTimerDelegate::CreateWeakLambda(World, [World, Case]()
				{
					if (APlayerController* PC = World->GetFirstPlayerController())
					{
						PC->SetControlRotation(FRotator(-28.f, 0.f, 0.f));
						if (ASofraPlayerPawn* Pawn = Cast<ASofraPlayerPawn>(PC->GetPawn()))
						{
							Pawn->SetVisualPreview(true, Case.Mode, Case.Tilt, Case.bLeft);
						}
					}
				}), ApplyAt, false);
			}
			{
				FTimerHandle ShotHandle;
				World->GetTimerManager().SetTimer(ShotHandle, FTimerDelegate::CreateWeakLambda(World, [Case]()
				{
					UE_LOG(LogSofraAnimShot, Log, TEXT("SpoonShot %s: mode=%d tilt=%.2f left=%d"), Case.File, Case.Mode, Case.Tilt, Case.bLeft ? 1 : 0);
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / Case.File, false, false);
				}), ShotAt, false);
			}
		}

		// Ekmek servisinde elde koparilmis ekmek ve kirintilar (b1_ekmek_elde.png) + yakin misafirlerde ekmek.
		const float BreadSetupAt = FirstCaseTime + Count * StepSec;
		{
			FTimerHandle BreadSetupHandle;
			World->GetTimerManager().SetTimer(BreadSetupHandle, FTimerDelegate::CreateWeakLambda(World, [World]()
			{
				if (ASofraDirector* Dir = ASofraDirector::Get(World))
				{
					Dir->JumpToService(ESofraService::Bread);
					Dir->SetFlag(TEXT("BellRung"));
				}
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					PC->SetControlRotation(FRotator(-26.f, 0.f, 0.f));
					if (ASofraPlayerPawn* Pawn = Cast<ASofraPlayerPawn>(PC->GetPawn()))
					{
						Pawn->SetVisualPreview(true, 3, 0.f, false);
					}
				}
				for (TActorIterator<ASofraGuest> It(World); It; ++It)
				{
					It->SetEatStyle(ESofraEatStyle::Bread);
					It->SetEating(true);
					It->RestartEat(3.2f);
				}
			}), BreadSetupAt, false);
		}
		{
			FTimerHandle BreadShotHandle;
			World->GetTimerManager().SetTimer(BreadShotHandle, FTimerDelegate::CreateWeakLambda(World, [World]()
			{
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					PC->SetControlRotation(FRotator(-26.f, 0.f, 0.f));
				}
				UE_LOG(LogSofraAnimShot, Log, TEXT("SpoonShot b1_ekmek_elde.png: mode=3"));
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / TEXT("b1_ekmek_elde.png"), false, false);
			}), BreadSetupAt + 2.35f, false);
		}

		// Tuzluk (h1_tuzluk_elde.png) ve sarapli kadeh (h2_kadeh_elde.png) elde okunurluk kontrol kareleri.
		const float SaltSetupAt = BreadSetupAt + 2.8f;
		{
			FTimerHandle SaltSetupHandle;
			World->GetTimerManager().SetTimer(SaltSetupHandle, FTimerDelegate::CreateWeakLambda(World, [World]()
			{
				if (ASofraDirector* Dir = ASofraDirector::Get(World))
				{
					Dir->JumpToService(ESofraService::Salt);
					Dir->SetFlag(TEXT("BellRung"));
					Dir->SetFlag(TEXT("ElderDrank"));
				}
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					PC->SetControlRotation(FRotator(-22.f, 0.f, 0.f));
					if (ASofraPlayerPawn* Pawn = Cast<ASofraPlayerPawn>(PC->GetPawn()))
					{
						Pawn->SetVisualPreview(false, 0, 0.f, false);
						for (TActorIterator<ASofraInteractable> It(World); It; ++It)
						{
							if (It->ItemId == TEXT("Salt"))
							{
								const FVector HoldPos = Pawn->GetActorTransform().TransformPosition(FVector(42.f, 16.f, -20.f));
								It->SetActorLocationAndRotation(HoldPos, FRotator::ZeroRotator);
								Pawn->SetHeldLeft(false);
								Pawn->SetHeldActor(*It);
								break;
							}
						}
					}
				}
			}), SaltSetupAt, false);
		}
		{
			FTimerHandle SaltShotHandle;
			World->GetTimerManager().SetTimer(SaltShotHandle, FTimerDelegate::CreateWeakLambda(World, [World]()
			{
				if (APlayerController* PC = World->GetFirstPlayerController()) { PC->SetControlRotation(FRotator(-22.f, 0.f, 0.f)); }
				UE_LOG(LogSofraAnimShot, Log, TEXT("SpoonShot h1_tuzluk_elde.png"));
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / TEXT("h1_tuzluk_elde.png"), false, false);
			}), SaltSetupAt + 2.2f, false);
		}

		const float GobletSetupAt = SaltSetupAt + 2.6f;
		{
			FTimerHandle GobletSetupHandle;
			World->GetTimerManager().SetTimer(GobletSetupHandle, FTimerDelegate::CreateWeakLambda(World, [World]()
			{
				if (ASofraDirector* Dir = ASofraDirector::Get(World))
				{
					Dir->JumpToService(ESofraService::Goblet);
					Dir->SetFlag(TEXT("BellRung"));
					Dir->SetFlag(TEXT("ElderDrank"));
				}
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					PC->SetControlRotation(FRotator(-24.f, 0.f, 0.f));
					if (ASofraPlayerPawn* Pawn = Cast<ASofraPlayerPawn>(PC->GetPawn()))
					{
						for (TActorIterator<ASofraInteractable> It(World); It; ++It)
						{
							if (It->ItemId == TEXT("Goblet"))
							{
								const FVector HoldPos = Pawn->GetActorTransform().TransformPosition(FVector(42.f, 15.f, -22.f));
								It->SetActorLocationAndRotation(HoldPos, FRotator::ZeroRotator);
								Pawn->SetHeldLeft(false);
								Pawn->SetHeldActor(*It);
								break;
							}
						}
					}
				}
			}), GobletSetupAt, false);
		}
		{
			FTimerHandle GobletShotHandle;
			World->GetTimerManager().SetTimer(GobletShotHandle, FTimerDelegate::CreateWeakLambda(World, [World]()
			{
				if (APlayerController* PC = World->GetFirstPlayerController()) { PC->SetControlRotation(FRotator(-24.f, 0.f, 0.f)); }
				UE_LOG(LogSofraAnimShot, Log, TEXT("SpoonShot h2_kadeh_elde.png"));
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / TEXT("h2_kadeh_elde.png"), false, false);
			}), GobletSetupAt + 2.2f, false);
		}

		FTimerHandle ExitHandle;
		World->GetTimerManager().SetTimer(ExitHandle, FTimerDelegate::CreateWeakLambda(World, []()
		{
			FPlatformMisc::RequestExit(false);
		}), GobletSetupAt + 2.8f, false);
	}
}

void SofraTestScene::Build(UWorld* World)
{
	if (!World)
	{
		return;
	}

	SofraModels::LogLoaded();

	const FLinearColor Stone(0.06f, 0.055f, 0.05f);
	const FLinearColor Wood(0.11f, 0.06f, 0.03f);
	TArray<TPair<TWeakObjectPtr<UMaterialInstanceDynamic>, float>> WallGlow;

	// Oda: 14 x 11 m, tavan 3.2 m. Isli kirec sivali tas duvar, koyu ceviz tahta zemin, ahsap tavan ve kirisler.
	// Renk carpanlari dokulari mum isigina gore karartir (pozlama sabit: oda karanlik kalmali).
	const FVector AxisX(1.f, 0.f, 0.f);
	const FVector AxisY(0.f, 1.f, 0.f);
	const FVector Down(0.f, 0.f, -1.f);
	const FLinearColor WallTint(0.3f, 0.28f, 0.26f);
	const FLinearColor FloorTint(1.f, 0.95f, 0.9f);
	const FLinearColor CeilingTint(0.9f, 0.85f, 0.8f);
	Surface(World, FVector(0.f, 0.f, -5.f), FVector(14.f, 11.f, 0.1f), Stone, TEXT("Zemin"), AxisX, AxisY, 160.f, FloorTint);
	Surface(World, FVector(0.f, 0.f, 325.f), FVector(14.f, 11.f, 0.1f), Stone, TEXT("Tavan"), AxisX, AxisY, 220.f, CeilingTint);
	Surface(World, FVector(700.f, 0.f, 160.f), FVector(0.2f, 11.f, 3.3f), Stone, TEXT("Duvar"), AxisY, Down, 260.f, WallTint);
	Surface(World, FVector(-700.f, 0.f, 160.f), FVector(0.2f, 11.f, 3.3f), Stone, TEXT("Duvar"), AxisY, Down, 260.f, WallTint);
	Surface(World, FVector(0.f, 550.f, 160.f), FVector(14.f, 0.2f, 3.3f), Stone, TEXT("Duvar"), AxisX, Down, 260.f, WallTint);
	Surface(World, FVector(0.f, -550.f, 160.f), FVector(14.f, 0.2f, 3.3f), Stone, TEXT("Duvar"), AxisX, Down, 260.f, WallTint);
	// Tavan kirisleri: Y boyunca, iki metrede bir.
	for (float X = -600.f; X <= 600.f; X += 200.f)
	{
		Surface(World, FVector(X, 0.f, 307.f), FVector(0.24f, 10.96f, 0.26f), Wood, TEXT("Tavan"), AxisY, Down, 140.f, CeilingTint * 0.7f);
	}
	// Yer kilimi: masanin altinda, sandalyeler de ustunde kalir.
	if (UMaterialInterface* Rug = RoomMaterial(TEXT("YerKilimi")))
	{
		AStaticMeshActor* RugActor = Shape(World, TEXT("/Engine/BasicShapes/Plane.Plane"), FVector(0.f, 0.f, 0.4f), FVector(5.2f, 2.9f, 1.f), Wood);
		RugActor->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (UMaterialInstanceDynamic* MID = RugActor->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0, Rug))
		{
			MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.62f, 0.56f, 0.52f));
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

	// Oyuncunun yeri: altinda koyu dokuma ortu, "senin tabagin bu" diye.
	BuildPlayerPlacemat(World);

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
	// Orta cizgi bos: oyuncunun gozunden yaslinin yuzune, ellerine, tabagina ve kadehine giden koridor acik kalsin.
	// Samdanlar capraz, misafir tabak/kadehleri arasindaki bosluklarda.
	PlaceCandle(World, FVector2D(-40.f, 38.f), false, 16.f, 22.f, true);
	PlaceCandle(World, FVector2D(60.f, -38.f), false, 16.f, 22.f, true);
	PlaceCandle(World, FVector2D(138.f, -46.f), false, 12.f, 14.f);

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
		if (UMaterialInstanceDynamic* SaltMat = Cast<UMaterialInstanceDynamic>(Salt->Visual->GetMaterial(0)))
		{
			// Tuzluk elde tutulurken koyu kaftan yeninden rahatca ayrilsin.
			SaltMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.48f, 1.44f, 1.38f));
			SaltMat->SetScalarParameterValue(TEXT("Roughness"), 0.42f);
		}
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
		if (UMaterialInstanceDynamic* GobletMat = Cast<UMaterialInstanceDynamic>(Goblet->Visual->GetMaterial(0)))
		{
			// Pirinc kadeh elde koyu yenin onunde temiz okunsun.
			GobletMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.38f, 1.26f, 1.04f));
		}
		// Kadeh icinde parlak koyu yakut sarap yuzeyi (Taban -7 cm, agiz +10 cm -> yuzey +7.6 cm).
		const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
		AddDishPart(Goblet, Goblet->Mesh, Cyl, FVector(0.f, 0.f, 7.6f), FVector(7.8f, 7.8f, 0.42f), FLinearColor(0.32f, 0.012f, 0.022f), 0.06f, Goblet);
		AddDishPart(Goblet, Goblet->Mesh, Cyl, FVector(0.6f, -0.5f, 7.85f), FVector(2.8f, 2.2f, 0.16f), FLinearColor(0.62f, 0.035f, 0.055f), 0.04f, Goblet);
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
	// Yan duvarlar: sagda asili bakir raf, solda ceyiz sandigi. Onleri yerel +Y (bkz. PlaceSconce).
	{
		AStaticMeshActor* Shelf = Model(World, TEXT("Raf"), FVector(-25.f, 522.f, 150.f), EFit::Longest, 120.f, FRotator(0.f, 180.f, 0.f), false, true);
		WallGlow.Emplace(Tune(Shelf, FLinearColor(0.8f, 0.75f, 0.7f), 0.35f), 0.35f);
		AStaticMeshActor* Chest = Model(World, TEXT("Sandik"), FVector(-25.f, -508.f, 0.f), EFit::Longest, 110.f, FRotator::ZeroRotator, true);
		if (!Chest) { Chest = Box(World, FVector(-25.f, -508.f, 30.f), FVector(1.1f, 0.5f, 0.6f), Wood); }
		WallGlow.Emplace(Tune(Chest, FLinearColor(0.7f, 0.64f, 0.6f), 0.3f), 0.3f);
	}
	StartWallGlow(World, WallGlow);

	// Duvar mumluklari. Esik: masadaki mumlarin kaci yanarken sonecegi (1 = hepsi). Ilk sonenler oyuncunun
	// yanindakiler; kapi duvarindaki ikisi en son, yanma aninda soner.
	{
		TArray<FSconce> Sconces;
		const float Z = 185.f;
		PlaceSconce(World, FVector(690.f, -320.f, Z), 180.f, 0.2f, Sconces);
		PlaceSconce(World, FVector(690.f, 190.f, Z), 180.f, 0.2f, Sconces);
		PlaceSconce(World, FVector(-250.f, 540.f, Z), -90.f, 0.95f, Sconces);
		PlaceSconce(World, FVector(-250.f, -540.f, Z), 90.f, 0.8f, Sconces);
		PlaceSconce(World, FVector(200.f, 540.f, Z), -90.f, 0.6f, Sconces);
		PlaceSconce(World, FVector(200.f, -540.f, Z), 90.f, 0.6f, Sconces);
		StartSconces(World, Sconces);
	}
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

	// Is ve toz: odanin dibi karanliga karissin, alevlerin etrafinda hafif hale olsun.
	{
		AExponentialHeightFog* FogActor = World->SpawnActor<AExponentialHeightFog>(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator);
		UExponentialHeightFogComponent* Fog = FogActor->GetComponent();
		Fog->SetFogDensity(0.03f);
		Fog->SetFogHeightFalloff(0.05f);
		Fog->SetFogInscatteringColor(FLinearColor(0.012f, 0.009f, 0.007f));
		Fog->SetFogMaxOpacity(0.9f);
		Fog->SetStartDistance(150.f);
		Fog->SetVolumetricFog(bVolumetricFog);
		Fog->SetVolumetricFogScatteringDistribution(0.55f);
		Fog->SetVolumetricFogAlbedo(FColor(150, 135, 120));
		Fog->SetVolumetricFogExtinctionScale(0.8f);
		Fog->SetVolumetricFogDistance(1600.f);
	}

	// Pozlamayi sabitle: mum sondugunde ekran gercekten kararsin. Ustune eski bir resim gibi: kenar karartma,
	// grenli film, sicak ve biraz soluk renk, alevlerde parlama.
	{
		APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
		Volume->bUnbound = true;
		FPostProcessSettings& PP = Volume->Settings;
		PP.bOverride_AutoExposureMinBrightness = true;
		PP.bOverride_AutoExposureMaxBrightness = true;
		PP.AutoExposureMinBrightness = 3.5f;
		PP.AutoExposureMaxBrightness = 3.5f;
		PP.bOverride_VignetteIntensity = true;
		PP.VignetteIntensity = 0.65f;
		PP.bOverride_FilmGrainIntensity = true;
		PP.FilmGrainIntensity = 0.2f;
		PP.bOverride_BloomIntensity = true;
		PP.BloomIntensity = 0.9f;
		PP.bOverride_SceneFringeIntensity = true;
		PP.SceneFringeIntensity = 0.3f;
		PP.bOverride_ColorSaturation = true;
		PP.ColorSaturation = FVector4(0.86f, 0.86f, 0.86f, 1.f);
		PP.bOverride_ColorContrast = true;
		PP.ColorContrast = FVector4(1.08f, 1.08f, 1.08f, 1.f);
		PP.bOverride_ColorGain = true;
		PP.ColorGain = FVector4(1.05f, 1.f, 0.92f, 1.f);
		PP.bOverride_ColorGammaShadows = true;
		PP.ColorGammaShadows = FVector4(0.98f, 0.98f, 1.03f, 1.f);
		PP.bOverride_AmbientOcclusionIntensity = true;
		PP.AmbientOcclusionIntensity = 0.65f;
		PP.bOverride_AmbientOcclusionRadius = true;
		PP.AmbientOcclusionRadius = 90.f;
	}

	// Masa ustunde mum isiginda suzulen cok soluk toz zerreleri.
	StartDustMotes(World);

	World->SpawnActor<ASofraDirector>(FVector::ZeroVector, FRotator::ZeroRotator);

	if (FParse::Param(FCommandLine::Get(), TEXT("SofraModelShots")))
	{
		StartModelShots(World);
	}
	else if (FParse::Param(FCommandLine::Get(), TEXT("SofraAnimShot")))
	{
		StartAnimShots(World);
	}
	else if (FParse::Param(FCommandLine::Get(), TEXT("SofraSpoonShot")))
	{
		StartSpoonShots(World);
	}
	else if (FParse::Param(FCommandLine::Get(), TEXT("SofraBench")))
	{
		World->SpawnActor<ASofraBench>();
	}
}
