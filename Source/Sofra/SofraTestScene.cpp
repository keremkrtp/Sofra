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

	template <typename T>
	T* SpawnDeferred(UWorld* World, const FVector& Location, float Yaw = 0.f)
	{
		return World->SpawnActorDeferred<T>(T::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Location));
	}

	void PlaceSetting(UWorld* World, const FVector2D& At, bool bWithBread)
	{
		// Tabak ve (oyuncu disindakiler icin) sabit ekmek.
		Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(At.X, At.Y, TableTop + 0.75f), FVector(0.3f, 0.3f, 0.015f), FLinearColor(0.55f, 0.53f, 0.48f), 0.4f);
		if (bWithBread)
		{
			// Etiketli nesneler sadece kendi servisinde gorunur (yonetmen acip kapatir).
			Box(World, FVector(At.X, At.Y, TableTop + 5.f), FVector(0.17f, 0.12f, 0.07f), FLinearColor(0.45f, 0.27f, 0.1f))->Tags.Add(TEXT("Service.Bread"));
			// Corba kasesi tuz servisinde de masada kalir: tuzluk corbanin ustunde sallanir.
			AStaticMeshActor* Bowl = Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(At.X, At.Y, TableTop + 4.5f), FVector(0.18f, 0.18f, 0.06f), FLinearColor(0.55f, 0.22f, 0.05f), 0.4f);
			Bowl->Tags.Add(TEXT("Service.Soup"));
			Bowl->Tags.Add(TEXT("Service.Salt"));
		}
	}

	const FVector GobletScale(0.075f, 0.075f, 0.14f);
	const FLinearColor GobletColor(0.5f, 0.36f, 0.1f);

	/** Misafir kadehi: yonetmen en yakin misafire baglar, kadeh servisinde kaldirip doktururur. */
	void PlaceGoblet(UWorld* World, const FVector2D& At)
	{
		Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(At.X, At.Y, TableTop + 7.f), GobletScale, GobletColor, 0.3f)->Tags.Add(TEXT("Service.Goblet"));
	}

	void PlaceGuest(UWorld* World, const FVector2D& At, float Yaw, bool bElder)
	{
		ASofraGuest* Guest = SpawnDeferred<ASofraGuest>(World, FVector(At.X, At.Y, 0.f), Yaw);
		Guest->bElder = bElder;
		Guest->FinishSpawning(FTransform(FRotator(0.f, Yaw, 0.f), FVector(At.X, At.Y, 0.f)));
	}

	void PlaceCandle(UWorld* World, const FVector2D& At, bool bLife, float Intensity, float Height = 0.f, bool bShadows = false)
	{
		const FVector Location(At.X, At.Y, TableTop + Height);
		if (Height > 0.f)
		{
			// Samdan ayagi.
			Shape(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(At.X, At.Y, TableTop + Height * 0.5f), FVector(0.03f, 0.03f, Height / 100.f), FLinearColor(0.25f, 0.18f, 0.06f), 0.35f);
		}
		ASofraCandle* Candle = SpawnDeferred<ASofraCandle>(World, Location);
		Candle->bLifeCandle = bLife;
		Candle->BaseIntensity = Intensity;
		Candle->bCastShadows = bShadows;
		Candle->FinishSpawning(FTransform(Location));
	}
}

void SofraTestScene::Build(UWorld* World)
{
	if (!World)
	{
		return;
	}

	const FLinearColor Stone(0.06f, 0.055f, 0.05f);
	const FLinearColor Wood(0.11f, 0.06f, 0.03f);

	// Oda: 14 x 11 m, tavan 3.2 m.
	Box(World, FVector(0.f, 0.f, -5.f), FVector(14.f, 11.f, 0.1f), Stone);
	Box(World, FVector(0.f, 0.f, 325.f), FVector(14.f, 11.f, 0.1f), Stone);
	Box(World, FVector(700.f, 0.f, 160.f), FVector(0.2f, 11.f, 3.3f), Stone);
	Box(World, FVector(-700.f, 0.f, 160.f), FVector(0.2f, 11.f, 3.3f), Stone);
	Box(World, FVector(0.f, 550.f, 160.f), FVector(14.f, 0.2f, 3.3f), Stone);
	Box(World, FVector(0.f, -550.f, 160.f), FVector(14.f, 0.2f, 3.3f), Stone);

	// Masa: X boyunca uzun. Oyuncu -X ucunda, yasli +X ucunda.
	Box(World, FVector(0.f, 0.f, TableTop - 3.f), FVector(3.7f, 1.3f, 0.06f), Wood);
	for (const float X : { -165.f, 165.f })
	{
		for (const float Y : { -50.f, 50.f })
		{
			Box(World, FVector(X, Y, (TableTop - 6.f) * 0.5f), FVector(0.1f, 0.1f, (TableTop - 6.f) / 100.f), Wood);
		}
	}

	// Misafirler: iki yanda ucer kisi, karsida yasli.
	for (const float X : { -95.f, 5.f, 105.f })
	{
		PlaceGuest(World, FVector2D(X, 108.f), -90.f, false);
		PlaceSetting(World, FVector2D(X, 42.f), true);
		PlaceGoblet(World, FVector2D(X + 24.f, 40.f));
		PlaceGuest(World, FVector2D(X, -108.f), 90.f, false);
		PlaceSetting(World, FVector2D(X, -42.f), true);
		PlaceGoblet(World, FVector2D(X - 24.f, -40.f));
	}
	PlaceGuest(World, FVector2D(228.f, 0.f), 180.f, true);
	PlaceSetting(World, FVector2D(158.f, 0.f), true);
	PlaceGoblet(World, FVector2D(168.f, -24.f));

	// Can: yaslinin onunde, sol elinin altinda. Yonetmen etiketinden bulur; yasli onu eliyle calar.
	Shape(World, TEXT("/Engine/BasicShapes/Cone.Cone"), FVector(150.f, 30.f, TableTop + 7.f), FVector(0.12f, 0.12f, 0.14f), FLinearColor(0.8f, 0.6f, 0.15f), 0.3f)->Tags.Add(TEXT("Sofra.Bell"));

	// Oyuncunun yeri: altinda koyu kirmizi bir ortu, "senin tabagin bu" diye.
	Box(World, FVector(-150.f, 0.f, TableTop + 0.15f), FVector(0.52f, 0.66f, 0.003f), FLinearColor(0.3f, 0.03f, 0.05f));

	// Oyuncunun tabagi ve dokunulabilir ekmek.
	PlaceSetting(World, FVector2D(-152.f, 0.f), false);
	{
		const FVector Location(-152.f, 0.f, TableTop + 5.f);
		ASofraInteractable* Bread = SpawnDeferred<ASofraInteractable>(World, Location);
		Bread->ItemId = TEXT("Bread");
		Bread->Action = ESofraAction::Eat;
		Bread->FinishSpawning(FTransform(Location));
		Bread->SetActorScale3D(FVector(0.2f, 0.14f, 0.08f));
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
	}

	// Kapi (yaslinin arkasindaki duvarda, yana kacik) ve maskelinin yolu.
	Box(World, FVector(688.f, 330.f, 110.f), FVector(0.1f, 1.1f, 2.2f), FLinearColor(0.05f, 0.025f, 0.012f));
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
}
