#include "SofraDirector.h"
#include "SofraCandle.h"
#include "SofraGameMode.h"
#include "SofraGuest.h"
#include "SofraInteractable.h"
#include "SofraMasked.h"
#include "SofraPlayerPawn.h"
#include "AudioDevice.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "EngineUtils.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogSofra, Log, All);

namespace
{
	const FName Flag_BellRung(TEXT("BellRung"));
	const FName Flag_ElderDrank(TEXT("ElderDrank"));
	const FName Item_Bread(TEXT("Bread"));
	const FName Item_Soup(TEXT("Soup"));
	const FName Rule_RaisedHead(TEXT("RaisedHead"));
	// Maskeli ensedeyken omzundan egilen yuzle goz goze gelmek.
	const FName Rule_EyeContact(TEXT("EyeContact"));
	const FName Flag_Bowed(TEXT("Bowed"));
	const FName Tag_Bell(TEXT("Sofra.Bell"));
	const FName Flag_SoupDemo(TEXT("SoupDemo"));
	const FName Tag_Bread(TEXT("Service.Bread"));
	const FName Tag_Soup(TEXT("Service.Soup"));
	const FName Tag_Masked(TEXT("Service.Masked"));
	const FName Tag_Salt(TEXT("Service.Salt"));
	const FName Tag_Goblet(TEXT("Service.Goblet"));
	const FName Flag_SaltOffered(TEXT("SaltOffered"));
	const FName Flag_ToastPoured(TEXT("ToastPoured"));
	const FName Item_Salt(TEXT("Salt"));
	const FName Item_Goblet(TEXT("Goblet"));
	const FName Rule_SaltWrongWay(TEXT("SaltPassedLeft"));
	const FName Rule_SaltRefused(TEXT("SaltRefused"));
	const FName Rule_SaltDropped(TEXT("SaltDropped"));
	const FName Rule_SaltTwice(TEXT("SaltTwice"));
	const FName Rule_RaisedAbove(TEXT("RaisedAbove"));
	const FName Rule_Drank(TEXT("DrankFromGoblet"));
	const FName Rule_DidNotPour(TEXT("DidNotPour"));
	const FName Rule_BeforeBell(TEXT("NoEatingBeforeBell"));
	const FName Rule_ElderFirst(TEXT("ElderDrinksFirst"));
	const FName Rule_LeftFood(TEXT("LeftFood"));
	const FName Flag_ToastRung(TEXT("ToastRung"));
	const FName Rule_WrongHand(TEXT("WrongHand"));
	// El isleri: ekmekte sirasiz alma/kacirma, corbada dokme ya da kasigi iki kez dusurme.
	const FName Rule_OutOfTurn(TEXT("OutOfTurn"));
	const FName Rule_Spill(TEXT("SpilledSoup"));

	// Kisa govde + bas donusu hedefe (PlayGlance): "herkes ona doner" anlarinda ve soguk isaretlerde.
	void GlanceToward(ASofraGuest* Guest, const AActor* Target)
	{
		if (!Guest || !Target) { return; }
		const FVector To = Target->GetActorLocation() - Guest->GetActorLocation();
		Guest->PlayGlance(FVector::DotProduct(To, Guest->GetActorRightVector()) > 0.f);
	}
	const FName Rule_MovedWhileMasked(TEXT("MovedWhileMasked"));

	FName ServiceTag(ESofraService Service)
	{
		switch (Service)
		{
		case ESofraService::Bread: return Tag_Bread;
		case ESofraService::Soup: return Tag_Soup;
		case ESofraService::Masked: return Tag_Masked;
		case ESofraService::Salt: return Tag_Salt;
		case ESofraService::Goblet: return Tag_Goblet;
		default: return NAME_None;
		}
	}

	bool IsServiceProp(const AActor* Actor)
	{
		for (const FName Tag : { Tag_Bread, Tag_Soup, Tag_Masked, Tag_Salt, Tag_Goblet })
		{
			if (Actor->ActorHasTag(Tag)) { return true; }
		}
		return false;
	}

	const TCHAR* ServiceName(ESofraService Service)
	{
		switch (Service)
		{
		case ESofraService::Bread: return TEXT("ekmek");
		case ESofraService::Soup: return TEXT("corba");
		case ESofraService::Masked: return TEXT("maskeli");
		case ESofraService::Salt: return TEXT("tuz");
		case ESofraService::Goblet: return TEXT("kadeh");
		case ESofraService::Prayer: return TEXT("dua");
		case ESofraService::Rhythm: return TEXT("ritim");
		default: return TEXT("bitti");
		}
	}

	const TCHAR* QualityName(int32 Level)
	{
		switch (Level)
		{
		case 0: return TEXT("dusuk");
		case 2: return TEXT("yuksek");
		default: return TEXT("orta");
		}
	}

	bool ParseQualityArg(const FString& Raw, int32& OutLevel)
	{
		const FString Val = Raw.TrimStartAndEnd().ToLower();
		if (Val == TEXT("dusuk") || Val == TEXT("low") || Val == TEXT("0"))
		{
			OutLevel = 0;
			return true;
		}
		if (Val == TEXT("orta") || Val == TEXT("medium") || Val == TEXT("med") || Val == TEXT("1"))
		{
			OutLevel = 1;
			return true;
		}
		if (Val == TEXT("yuksek") || Val == TEXT("high") || Val == TEXT("2") || Val == TEXT("3"))
		{
			OutLevel = 2;
			return true;
		}
		return false;
	}

	USoundBase* LoadPlaceholderSound(const TCHAR* AssetName)
	{
		const FString Package = FString::Printf(TEXT("/Game/Sofra/Audio/Placeholder/%s"), AssetName);
		if (!FPackageName::DoesPackageExist(Package))
		{
			return nullptr;
		}
		return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, AssetName));
	}

	// Sescinin gercek sesleri (Content/Sofra/Audio, koda yeni baglananlar).
	USoundBase* LoadRealSound(const TCHAR* AssetName)
	{
		const FString Package = FString::Printf(TEXT("/Game/Sofra/Audio/%s"), AssetName);
		if (!FPackageName::DoesPackageExist(Package))
		{
			return nullptr;
		}
		return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, AssetName));
	}
}

ASofraDirector::ASofraDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	SeatTransform = FTransform(FRotator::ZeroRotator, FVector(-225.f, 0.f, 118.f));

	// Bayraklar her servisin basinda sifirlanir; kurallar hepsinde gecerlidir.
	// Servis 1: can calmadan yemege dokunulmaz.
	FSofraRule EatRule;
	EatRule.Id = TEXT("NoEatingBeforeBell");
	EatRule.Action = ESofraAction::Eat;
	EatRule.InactiveWhenFlag = Flag_BellRung;
	Rules.Add(EatRule);

	FSofraRule DrinkRule;
	DrinkRule.Id = TEXT("NoDrinkingBeforeBell");
	DrinkRule.Action = ESofraAction::Drink;
	// Kadehe ancak can iki kez calinca (kadeh kaldirma) dokunulur.
	DrinkRule.InactiveWhenFlag = FName(TEXT("ToastRung"));
	Rules.Add(DrinkRule);

	// Servis 2: yasli ilk kasigi almadan corba icilmez (can calmis olsa bile).
	FSofraRule ElderRule;
	ElderRule.Id = TEXT("ElderDrinksFirst");
	ElderRule.Action = ESofraAction::Drink;
	ElderRule.Target = Item_Soup;
	ElderRule.InactiveWhenFlag = Flag_ElderDrank;
	Rules.Add(ElderRule);

	// Servis 3 (maskeliye bakilmaz) bakis acisiyla olculur: TickMasked.

	// Servis 4: tuzluk ancak sana uzatilinca alinir. Sola vermek ve bekletmek: UseHeld, DutyTimeout.
	FSofraRule SaltRule;
	SaltRule.Id = TEXT("TakeOnlyWhenOffered");
	SaltRule.Action = ESofraAction::Pass;
	SaltRule.Target = Item_Salt;
	SaltRule.InactiveWhenFlag = Flag_SaltOffered;
	Rules.Add(SaltRule);

	// Servis 5: kadehe can calmadan dokunulmaz (NoDrinkingBeforeBell). Icmek ve dokmemek: UseHeld, DutyTimeout.
}

ASofraDirector* ASofraDirector::Get(const UObject* WorldContext)
{
	if (const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr)
	{
		for (TActorIterator<ASofraDirector> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

void ASofraDirector::BeginPlay()
{
	Super::BeginPlay();

	for (TActorIterator<ASofraGuest> It(GetWorld()); It; ++It)
	{
		Guests.Add(*It);
	}
	for (TActorIterator<ASofraCandle> It(GetWorld()); It; ++It)
	{
		Candles.Add(*It);
	}
	for (TActorIterator<ASofraInteractable> It(GetWorld()); It; ++It)
	{
		Interactables.Add(*It);
	}
	for (TActorIterator<ASofraMasked> It(GetWorld()); It; ++It)
	{
		Masked = *It;
		break;
	}
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (IsServiceProp(*It))
		{
			ServiceProps.Add(*It);
		}
		if (It->ActorHasTag(Tag_Bell))
		{
			BellActor = *It;
		}
	}
	for (ASofraInteractable* Item : Interactables)
	{
		Home.Add(Item, Item->GetActorTransform());
	}
	for (AActor* Prop : ServiceProps)
	{
		Home.Add(Prop, Prop->GetActorTransform());
	}
	BuildSeating();

	// Can mumlari soldan saga sirayla sonsun.
	Candles.Sort([](const ASofraCandle& A, const ASofraCandle& B)
	{
		return A.GetActorLocation().Y < B.GetActorLocation().Y;
	});

	if (!MusicLoop) { MusicLoop = LoadPlaceholderSound(TEXT("S_Music_Loop")); }
	if (!BellSound) { BellSound = LoadPlaceholderSound(TEXT("S_Bell")); }
	if (!SnuffSound) { SnuffSound = LoadPlaceholderSound(TEXT("S_Snuff")); }
	if (!FootstepSound) { FootstepSound = LoadPlaceholderSound(TEXT("S_Footstep")); }
	// Serhat'in gercek sesleri once; yoksa gecici.
	if (!HeartbeatSound) { HeartbeatSound = LoadRealSound(TEXT("S_Heartbeat_Loop")); }
	const bool bRealHeart = HeartbeatSound != nullptr;
	if (!HeartbeatSound) { HeartbeatSound = LoadPlaceholderSound(TEXT("S_Heartbeat_Loop")); }
	if (!WrongSound) { WrongSound = LoadPlaceholderSound(TEXT("S_Wrong")); }
	if (!RightSound) { RightSound = LoadPlaceholderSound(TEXT("S_Right")); }
	if (!BreathSound) { BreathSound = LoadRealSound(TEXT("S_Breath")); }
	const bool bRealBreath = BreathSound != nullptr;
	if (!BreathSound) { BreathSound = LoadPlaceholderSound(TEXT("S_Breath")); }
	UE_LOG(LogSofra, Log, TEXT("Sesler: kalp=%s, nefes=%s"), bRealHeart ? TEXT("gercek") : TEXT("gecici"), bRealBreath ? TEXT("gercek") : TEXT("gecici"));
	if (!DoorSound) { DoorSound = LoadRealSound(TEXT("S_Door_Open")); }
	if (!DoorSound) { DoorSound = LoadPlaceholderSound(TEXT("S_Door")); }
	if (!AmbienceLoop) { AmbienceLoop = LoadRealSound(TEXT("S_Room_Ambience_Loop")); }
	if (!BiteSound) { BiteSound = LoadPlaceholderSound(TEXT("S_Bite")); }

	// Ayak sesi maskelinin oldugu yerden gelir: yaklastikca yukselir, saga sola kayar.
	StepAttenuation = NewObject<USoundAttenuation>(this);
	StepAttenuation->Attenuation.bAttenuate = true;
	StepAttenuation->Attenuation.bSpatialize = true;
	StepAttenuation->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	StepAttenuation->Attenuation.AttenuationShapeExtents = FVector(140.f);
	StepAttenuation->Attenuation.FalloffDistance = 1500.f;

	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SitAt(PlayerSeat ? PlayerSeat->GetActorTransform() : SeatTransform);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SofraPauseShot")) || FParse::Param(FCommandLine::Get(), TEXT("SofraTitleShot")))
	{
		// Duraklatma ve acilis testleri her kosuda varsayilan ayarlarla baslasin.
		UGameplayStatics::DeleteGameInSlot(SettingsSlotName(), 0);
	}
	LoadSettings();
	ApplySettings();
	ApplyBrightness();
	if (Masked)
	{
		// Maskelinin eli oyuncunun tabaginin soluna konar.
		Masked->HandTarget = SaltOfferSpot + GetSeat().GetRotation().GetForwardVector() * 4.f - FVector(0.f, 0.f, 1.5f);
	}

	UE_LOG(LogSofra, Log, TEXT("Sofra kuruldu: %d misafir, %d mum (%d can), %d nesne, maskeli=%s"), Guests.Num(), Candles.Num(), GetCandlesLeft(), Interactables.Num(), Masked ? TEXT("var") : TEXT("yok"));
	// Sure kaniti: gecici sesler ~1-4 sn idi; gercek WAV'lar farkli uzunlukta.
	auto Dur = [](const USoundBase* Sound) { return Sound ? Sound->GetDuration() : -1.f; };
	UE_LOG(LogSofra, Log, TEXT("Ses sureleri: muzik=%.1f can=%.1f mum=%.1f adim=%.1f hata=%.1f kapi=%s %.1f ortam=%s %.1f"), Dur(MusicLoop), Dur(BellSound), Dur(SnuffSound), Dur(FootstepSound), Dur(WrongSound), *GetNameSafe(DoorSound), Dur(DoorSound), *GetNameSafe(AmbienceLoop), Dur(AmbienceLoop));
	UE_LOG(LogSofra, Log, TEXT("Sesler: muzik=%s can=%s mum=%s adim=%s kalp=%s hata=%s dogru=%s nefes=%s lokma=%s; servis nesnesi=%d, can=%s"), *GetNameSafe(MusicLoop), *GetNameSafe(BellSound), *GetNameSafe(SnuffSound), *GetNameSafe(FootstepSound), *GetNameSafe(HeartbeatSound), *GetNameSafe(WrongSound), *GetNameSafe(RightSound), *GetNameSafe(BreathSound), *GetNameSafe(BiteSound), ServiceProps.Num(), BellActor.IsValid() ? TEXT("var") : TEXT("yok"));

	const bool bShotTest = FParse::Param(FCommandLine::Get(), TEXT("SofraShot"));
	const bool bFlowTest = FParse::Param(FCommandLine::Get(), TEXT("SofraFlow"));
	const bool bPauseShotTest = FParse::Param(FCommandLine::Get(), TEXT("SofraPauseShot"));
	const bool bTitleShotTest = FParse::Param(FCommandLine::Get(), TEXT("SofraTitleShot"));
	const bool bModelShotsTest = FParse::Param(FCommandLine::Get(), TEXT("SofraModelShots"));
	const bool bAnimShotTest = FParse::Param(FCommandLine::Get(), TEXT("SofraAnimShot"));
	const bool bSpoonShotTest = FParse::Param(FCommandLine::Get(), TEXT("SofraSpoonShot"));
	const bool bIntroShotCmd = FParse::Param(FCommandLine::Get(), TEXT("SofraIntroShot"));
	const bool bIntroSkipCmd = FParse::Param(FCommandLine::Get(), TEXT("SofraIntroSkip"));
	const bool bEndMirrorShotCmd = FParse::Param(FCommandLine::Get(), TEXT("SofraEndMirrorShot"));
	const bool bBreakerShotCmd = FParse::Param(FCommandLine::Get(), TEXT("SofraBreakerShot"));
	const bool bEyeShotCmd = FParse::Param(FCommandLine::Get(), TEXT("SofraEyeShot"));
	const bool bPunishShotCmd = FParse::Param(FCommandLine::Get(), TEXT("SofraPunishShot"));
	const bool bGestureShotCmd = FParse::Param(FCommandLine::Get(), TEXT("SofraGestureShot"));
	const bool bBodyShotCmd = FParse::Param(FCommandLine::Get(), TEXT("SofraBodyShot"));
	bInputLog = FParse::Param(FCommandLine::Get(), TEXT("SofraInputLog"));
	const bool bNoAutoPause = FApp::IsUnattended()
		|| FParse::Param(FCommandLine::Get(), TEXT("unattended"))
		|| FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"))
		|| bShotTest || bFlowTest || bPauseShotTest || bTitleShotTest || bModelShotsTest || bAnimShotTest || bSpoonShotTest || bIntroShotCmd || bIntroSkipCmd || bEndMirrorShotCmd || bBreakerShotCmd || bEyeShotCmd || bPunishShotCmd || bGestureShotCmd || bBodyShotCmd;
	if (!bNoAutoPause && FSlateApplication::IsInitialized())
	{
		AppActivationHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(this, &ASofraDirector::OnAppActivationChanged);
	}
	if (bShotTest || bAnimShotTest || bSpoonShotTest || bPunishShotCmd || bGestureShotCmd || bBodyShotCmd || FParse::Param(FCommandLine::Get(), TEXT("SofraBench")))
	{
		// Test boyunca can calmasin ki ihlal ve yanma denenebilsin.
		BellTime = 600.f;
		BellDelayMin = BellDelayMax = 600.f;
		if (bSpoonShotTest || bBodyShotCmd) { SoupBellTime = SoupDemoTime = ElderTime = 600.f; }
	}
	// Rastgele gecikmeler: test kosularinda sabit tohum (deterministik).
	Rng.Initialize((bShotTest || bFlowTest || bPauseShotTest || bTitleShotTest || bAnimShotTest || bSpoonShotTest || bIntroShotCmd || bIntroSkipCmd || bEndMirrorShotCmd || bBreakerShotCmd || bEyeShotCmd || bPunishShotCmd || bGestureShotCmd || bBodyShotCmd) ? 1234 : static_cast<int32>(FPlatformTime::Cycles64() & 0x7fffffff));
	if (bFlowTest && !FParse::Param(FCommandLine::Get(), TEXT("SofraFull")))
	{
		// Akis testi servis surelerini kisaltir (kurallar ayni yoldan isler). -SofraFull: gercek sureler.
		MealScale = 0.6f;
	}

	// -SofraService=2 gibi bir arguman dogrudan o servisten baslatir (1 ekmek, 2 corba, 3 maskeli, 4 tuz, 5 kadeh).
	Service = StartingService;
	int32 ServiceIndex = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("SofraService="), ServiceIndex))
	{
		Service = ServiceByNumber(ServiceIndex);
	}

	bIsAutoRun = FApp::IsUnattended()
		|| FParse::Param(FCommandLine::Get(), TEXT("unattended"))
		|| FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"))
		|| bShotTest || bFlowTest || bPauseShotTest || bModelShotsTest || bAnimShotTest || bSpoonShotTest || bIntroShotCmd || bIntroSkipCmd || bEndMirrorShotCmd || bBreakerShotCmd || bEyeShotCmd || bPunishShotCmd || bGestureShotCmd || bBodyShotCmd
		|| FParse::Param(FCommandLine::Get(), TEXT("SofraFull"))
		|| (bInputLog && !FParse::Param(FCommandLine::Get(), TEXT("SofraTitle"))) || ServiceIndex > 0;

	if (bTitleShotTest || !bIsAutoRun)
	{
		// Acilis ekrani: gercek sahne arkada (misafirler egik, mumlar yanik, servis baslamamis).
		EnterTitleScreen();
		if (bTitleShotTest)
		{
			TitleShotStep = 1;
			TitleShotRealTime = GetWorld()->GetRealTimeSeconds();
		}
		return;
	}
	if (bIntroShotCmd || bIntroSkipCmd)
	{
		bIntroShotTest = true;
		bIntroSkipTest = bIntroSkipCmd;
		IntroTestWait = 1.6f;
		bIntro = true;
		StartService(true);
		Fade = 1.f;
		FadeTarget = 1.f;
		return;
	}
	if (bEndMirrorShotCmd)
	{
		bEndMirrorShotTest = true;
		EndMirrorTestWait = 1.6f;
		bIntro = true;
		StartService(true);
		Fade = 1.f;
		FadeTarget = 1.f;
		return;
	}
	if (bBreakerShotCmd)
	{
		bBreakerShotTest = true;
		BreakerTestWait = 1.0f;
		BreakerTestExitClock = -1.f;
		bIntro = true;
		StartService(true);
		Fade = 0.f;
		FadeTarget = 0.f;
		return;
	}
	if (bEyeShotCmd)
	{
		bEyeShotTest = true;
		EyeShotWait = 1.0f;
		EyeShotMask = 0;
		EyeShotEscapeAt = -1.f;
		EyeShotEscapeSeg = -1;
		EyeShotExitClock = -1.f;
		bIntro = true;
		Service = ESofraService::Masked;
		StartService(true);
		Fade = 0.f;
		FadeTarget = 0.f;
		return;
	}
	if (bPunishShotCmd)
	{
		bPunishShotTest = true;
		PunishShotStage = 0;
		PunishShotClock = 0.f;
		PunishShotMask = 0;
		bIntro = true;
		Service = ESofraService::Bread;
		StartService(true);
		Fade = 0.f;
		FadeTarget = 0.f;
		return;
	}
	if (bGestureShotCmd)
	{
		bGestureShotTest = true;
		GestureShotStage = 0;
		GestureShotClock = 0.f;
		GestureShotMask = 0;
		bGestureShotFired = false;
		bIntro = true;
		Service = ESofraService::Bread;
		StartService(true);
		Fade = 0.f;
		FadeTarget = 0.f;
		return;
	}
	if (bBodyShotCmd)
	{
		bBodyShotTest = true;
		BodyShotStage = 0;
		BodyShotClock = 0.f;
		BodyShotMask = 0;
		bBodyShotFired = false;
		bIntro = true;
		Service = ESofraService::Bread;
		StartService(true);
		Fade = 0.f;
		FadeTarget = 0.f;
		return;
	}

	// Acilis karti: sahne arkada hazir bekler, kart gecince servis bastan baslar.
	// Testlerde ve -SofraService ile baslatilan kosularda atlanir; tam akis testinde kisa tutulur.
	const float Intro = (bShotTest || bPauseShotTest || bAnimShotTest || bSpoonShotTest || ServiceIndex > 0) ? 0.f : (bFlowTest ? 2.f : IntroTime);
	// Kart acikken servis yalniz hazirlanir (EndIntro gercekten baslatir).
	bIntro = Intro > 0.f;
	// -SofraService akis testi asagida atlama yoluyla (JumpToService) baslar: servis iki kez baslamasin.
	if (!(bFlowTest && ServiceIndex > 0)) { StartService(true); }
	if (Intro > 0.f)
	{
		IntroStart = GetWorld()->GetTimeSeconds();
		ShowCard(TEXT("acilis"), TEXT("SOFRA"), TEXT("Davetlisin. Kimse sana kurallar\u0131 s\u00F6ylemeyecek. Onlara bak."), Intro);
		GetWorldTimerManager().SetTimer(IntroTimer, this, &ASofraDirector::EndIntro, Intro, false);
	}

	if (bShotTest)
	{
		RunShotTest();
	}
	else if (bPauseShotTest)
	{
		PauseShotStep = 1;
		PauseShotRealTime = GetWorld()->GetRealTimeSeconds();
	}
	else if (bFlowTest)
	{
		// Tuzdan ya da kadehten baslatilan testte can tam oldugu icin once bilerek yanlis yapilir.
		bTestWrong = Service >= ESofraService::Salt;
		TestStep = Service == ESofraService::Goblet ? 23 : (Service == ESofraService::Salt ? 15 : (Service == ESofraService::Masked ? 10 : (Service == ESofraService::Soup ? 3 : 0)));
		// Dua'dan baslayan test maskeliden, ritimden baslayan tuzdan devam eder.
		if (Service == ESofraService::Prayer) { TestStep = 10; bDuaTestAll = true; }
		else if (Service == ESofraService::Rhythm) { TestStep = 15; bRitTestAll = true; }
		bTestAlt = Service == ESofraService::Soup;
		bTestFail = ServiceIndex == 3;
		// -SofraEyeStare: Maskeli ensedeyken bilerek yuze bakilir (EyeContact ihlali); yalanci ornegi alinmaz (can yetsin).
		bEyeTestStare = FParse::Param(FCommandLine::Get(), TEXT("SofraEyeStare"));
		if (bEyeTestStare) { TestLiarCopy = 1; }
		bTestSwapWrong = ServiceIndex == 4;
		bTestRefuse = ServiceIndex == 5;
		TestStepTime = GetWorld()->GetTimeSeconds();
		FString HumanArg;
		if (FParse::Value(FCommandLine::Get(), TEXT("SofraHuman="), HumanArg))
		{
			const TCHAR* Modes[] = { TEXT("acemi"), TEXT("pasif"), TEXT("spam"), TEXT("acemi_corba"), TEXT("durgun"), TEXT("halka_ekmek"), TEXT("halka_corba"), TEXT("acemi_tuz"), TEXT("acemi_kadeh"), TEXT("pasif_tuz"), TEXT("pasif_kadeh"), TEXT("acemi_dua"), TEXT("pasif_dua"), TEXT("spam_dua"), TEXT("acemi_ritim"), TEXT("pasif_ritim"), TEXT("spam_ritim") };
			for (int32 M = 0; M < 17; ++M) { if (HumanArg == Modes[M]) { HumanMode = M + 1; } }
			UE_LOG(LogSofra, Log, TEXT("INSAN TESTI basladi: %s (mod %d)"), *HumanArg, HumanMode);
		}
		// -SofraService ile baslatilan test, 1-5 tuslarinin cagirdigi atlama yolunu kullanir (baslik karti cikar).
		if (ServiceIndex > 0) { JumpToService(Service); }
		GetWorldTimerManager().SetTimer(TestTimer, this, &ASofraDirector::TickFlowTest, 0.1f, true);
	}
}

void ASofraDirector::Tick(float DeltaSeconds)
{
	// FPS: bu servisin ortalamasi ve en dusuk 0.5 sn'lik dilimi ('FPS: <servis> ort=.. min=..' servis sonunda).
	{
		const double Dt = FApp::GetDeltaTime();
		if (Dt > 0.0 && Dt < 1.0)
		{
			FpsTime += Dt; ++FpsFrames; FpsBucketT += Dt; ++FpsBucketN;
			if (FpsBucketT >= 0.5) { const float F = FpsBucketN / FpsBucketT; FpsMin = FpsMin <= 0.f ? F : FMath::Min(FpsMin, F); FpsBucketT = 0.0; FpsBucketN = 0; }
		}
	}
	Super::Tick(DeltaSeconds);
	if (PauseShotStep > 0)
	{
		TickPauseShotTest();
	}
	if (TitleShotStep > 0)
	{
		TickTitleShotTest();
	}
	if (bTitleScreen)
	{
		TitleTime += DeltaSeconds;
		if (ACameraActor* Cam = TitleCamera.Get())
		{
			// Masa ustunde iki yana cok yavas gezinen kamera.
			const float DriftY = FMath::Sin(TitleTime * 0.16f) * 34.f;
			const float DriftZ = FMath::Cos(TitleTime * 0.11f) * 3.f;
			const FVector CamLoc(-210.f, DriftY, 148.f + DriftZ);
			const FVector LookAt(95.f, DriftY * 0.25f, 96.f);
			Cam->SetActorLocationAndRotation(CamLoc, (LookAt - CamLoc).Rotation());
		}
		Fade = FMath::FInterpConstantTo(Fade, FadeTarget, DeltaSeconds, 2.f);
		if (bTitleStarting && Fade >= 0.99f)
		{
			FinishTitleToGame();
		}
		return;
	}
	if (bPaused || UGameplayStatics::IsGamePaused(this))
	{
		return;
	}
	if (bIntroShotTest)
	{
		TickIntroShotTest(DeltaSeconds);
	}
	if (bEndMirrorShotTest)
	{
		TickEndMirrorShotTest(DeltaSeconds);
	}
	if (bBreakerShotTest)
	{
		TickBreakerShotTest(DeltaSeconds);
	}
	if (bEyeShotTest)
	{
		TickEyeShotTest(DeltaSeconds);
	}
	if (bPunishShotTest)
	{
		TickPunishShotTest(DeltaSeconds);
	}
	if (bGestureShotTest)
	{
		TickGestureShotTest(DeltaSeconds);
		return;
	}
	if (bBodyShotTest)
	{
		TickBodyShotTest(DeltaSeconds);
		return;
	}
	if (bIntroScene)
	{
		TickIntroScene(DeltaSeconds);
		return;
	}
	TickMoves(DeltaSeconds);
	TickHands();
	TickMeal(DeltaSeconds);
	if (Service == ESofraService::Prayer && !bIntro) { TickDua(DeltaSeconds); }
	if (Service == ESofraService::Rhythm && !bIntro) { TickRitim(DeltaSeconds); }

	// Ekran geri bildirimi (HUD cizer): ihlal boyunca kenarlar kizarik kalir, sonra soner.
	Hurt = bInViolation ? FMath::Max(Hurt - DeltaSeconds * 0.9f, 0.45f) : FMath::Max(Hurt - DeltaSeconds * 0.8f, 0.f);
	if (!bRaid || bFailed || bServiceDone)
	{
		DreadTarget = 0.f;
	}
	TickFinal(DeltaSeconds);
	Dread = FMath::FInterpTo(Dread, DreadTarget, DeltaSeconds, 2.5f);
	// Servis biterken ekran kararir, yenisi baslayinca acilir.
	if (bServiceDone && GetWorldTimerManager().IsTimerActive(AdvanceTimer) && GetWorldTimerManager().GetTimerRemaining(AdvanceTimer) < 0.6f)
	{
		FadeTarget = 1.f;
	}
	// Kart: yarim saniye once ekran kararir, kart boyunca siyah kalir, bitince acilir
	// (yanma ve kapanis kartindan sonra yeni servis baslayana kadar siyah kalir).
	const float CardNow = GetWorld()->GetTimeSeconds();
	const bool bCardSoon = CardNow < CardUntil && CardNow >= CardFrom - 0.5f;
	const bool bCardOn = bCardSoon && CardNow >= CardFrom;
	if (bCardSoon)
	{
		FadeTarget = 1.f;
		bCardHeld = true;
	}
	else if (bCardHeld)
	{
		bCardHeld = false;
		FadeTarget = (bFailed || Service == ESofraService::Done) ? 1.f : 0.f;
	}
	CardAlpha = FMath::FInterpConstantTo(CardAlpha, bCardOn ? 1.f : 0.f, DeltaSeconds, bCardOn ? 4.f : 5.f);
	Fade = FMath::FInterpConstantTo(Fade, FadeTarget, DeltaSeconds, 2.f);
	TickPunishBeat(DeltaSeconds);
	TickTakenBeat(DeltaSeconds);

	// Ilk servis kontrol satiri: acilis karti bitip sahne acilinca ~7 sn yavasca belirir ve soner.
	if ((Service != ESofraService::Bread && !(Service == ESofraService::Soup && bSoupHintShown)) || bIntro || bFailed)
	{
		bControlsHintActive = false;
		ControlsHintAlpha = 0.f;
	}
	else
	{
		if (!bControlsHintShown && !bControlsHintActive && Fade < 0.5f)
		{
			bControlsHintShown = true;
			bControlsHintActive = true;
			ControlsHintElapsed = 0.f;
		}
		if (bControlsHintActive)
		{
			ControlsHintElapsed += DeltaSeconds;
			constexpr float HintTotal = 7.f;
			constexpr float FadeInSec = 0.8f;
			constexpr float FadeOutSec = 1.2f;
			if (ControlsHintElapsed >= HintTotal)
			{
				bControlsHintActive = false;
				ControlsHintAlpha = 0.f;
			}
			else if (ControlsHintElapsed < FadeInSec)
			{
				ControlsHintAlpha = ControlsHintElapsed / FadeInSec;
			}
			else if (ControlsHintElapsed > HintTotal - FadeOutSec)
			{
				ControlsHintAlpha = (HintTotal - ControlsHintElapsed) / FadeOutSec;
			}
			else
			{
				ControlsHintAlpha = 1.f;
			}
		}
	}

	// Elde tutulan nesne bakisin sag altinda durur.
	if (ASofraInteractable* Item = Held.Get())
	{
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FRotator View = Camera->GetCameraRotation();
			const FRotationMatrix Axes(View);
			// Sol eldeyse sol altta.
			const FVector Want = Camera->GetCameraLocation() + Axes.GetUnitAxis(EAxis::X) * 42.f + Axes.GetUnitAxis(EAxis::Y) * (bHeldLeft ? -15.f : 15.f) - Axes.GetUnitAxis(EAxis::Z) * 13.f;
			Item->SetActorLocationAndRotation(FMath::VInterpTo(Item->GetActorLocation(), Want, DeltaSeconds, 18.f), FRotator(0.f, View.Yaw, 0.f));
		}
	}

	if (bRaid)
	{
		TickMasked(DeltaSeconds);
	}
	// Baskinin mum kismasindan sonra: karanlik turda butun mumlar kisik kalir.
	TickDark(DeltaSeconds);
}

int32 ASofraDirector::GetCandlesLeft() const
{
	int32 Count = 0;
	for (const ASofraCandle* Candle : Candles)
	{
		if (Candle && Candle->bLifeCandle && Candle->IsLit())
		{
			++Count;
		}
	}
	return Count;
}

void ASofraDirector::SetFlag(FName Flag)
{
	Flags.Add(Flag);
}

ASofraGuest* ASofraDirector::FindElder() const
{
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest->bElder)
		{
			return Guest;
		}
	}
	return nullptr;
}

ASofraInteractable* ASofraDirector::FindItem(FName ItemId) const
{
	for (ASofraInteractable* Item : Interactables)
	{
		if (Item && Item->ItemId == ItemId)
		{
			return Item;
		}
	}
	return nullptr;
}

// ---------------------------------------------------------------- servis akisi

void ASofraDirector::StartService(bool bRelight)
{
	bFailed = false;
	bInViolation = false;
	bServiceDone = false;
	bHandWarned = false;
	bEyeWarned = false;
	TeachPhase = 0;
	LookTime = 0.f;
	Flags.Reset();
	WarningGuest.Reset();

	FTimerManager& Timers = GetWorldTimerManager();
	for (FTimerHandle* Handle : { &BellTimer, &CandleTimer, &StareTimer, &WarningTimer, &FailTimer, &ElderTimer, &FollowTimer, &AdvanceTimer, &MaskedTimer, &DemoTimer, &SeqTimer, &DutyTimer, &HintTimer, &BellHandTimer, &MealTimer, &HandDemoTimer, &LiarTimer })
	{
		Timers.ClearTimer(*Handle);
	}
	bQuietClose = false;
	bRaid = false;
	bRaidPending = false;
	EyePhase = 0;
	EyeDemoPhase = 0;
	if (ASofraPlayerPawn* Pawn = GetPawn()) { Pawn->SetEyeContactPitchLimits(false); }
	if (Masked) { Masked->ShowCloseFace(false); }
	FinishTake();
	if (Service == ESofraService::Bread) { RestoreTaken(); Marked.Reset(); LiarInService.Reset(); bEyeFirstEventDone = false; }
	Timers.ClearTimer(LiarTimer);
	if (ASofraGuest* Old = Liar.Get()) { Old->SetEatLeft(false); }
	Liar.Reset();
	LiarPhase = 0;
	LiarCaughtAt = 0.f;
	// Karanlik tur: her servis basinda sifirlanir (yanip bastan baslayan servis 5'te yeniden gelir).
	if (DarkPhase != 0) { ResetCandleDim(); }
	DarkPhase = 0;
	DarkClock = 0.f;
	DarkLevel = 1.f;
	bDarkDone = false;
	bDarkRaid = false;
	// Final durumu: maske gizli, muzik eski sesinde.
	CleanupEndingMirror();
	bEndMirrorDone = false;
	FinalPhase = 0;
	MaskOn = 0.f;
	bCredits = false;
	bFinalLooking = false;
	if (AActor* OldMask = FinalMask.Get()) { OldMask->SetActorHiddenInGame(true); }
	if (MusicComponent) { MusicComponent->SetVolumeMultiplier(1.f); }
	// Her servis (ve yanip bastan baslayan servis) sag elle baslar.
	bLiarMark = true;
	bEatLeftNow = false;
	SwapsLeft = 0;
	SwapAt = -100.f;
	if (Service == ESofraService::Bread) { bSwapTaught = false; }
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetEatLeft(false); }
	}
	bDutyDone = false;
	bHeldLeft = false;
	HandDemoGuest.Reset();
	HandDemoCaughtAt = 0.f;
	LastRule = NAME_None;
	DemoGuest.Reset();
	HintGuests.Reset();
	SaltGiver.Reset();
	SaltTaker.Reset();
	bSaltOffering = false;
	bGobletHands = false;
	MaskedStrikes = 0;
	bBreathPlayed = false;
	Hurt = 0.f;
	DreadTarget = 0.f;
	EndPunishBeat();
	CleanupTakenBeat();
	// Her servis karanliktan acilir: yeni bir sey basladigi anlasilsin.
	Fade = 1.f;
	FadeTarget = 0.f;
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetHeldActor(nullptr);
		Pawn->SetSeatedBodyVisible(true);
	}

	// Yerken elde ne olacagi: ekmekte lokma, corbada ve tuzda kasik.
	ESofraEatStyle EatStyle = ESofraEatStyle::None;
	if (Service == ESofraService::Bread || Service == ESofraService::Masked || Service == ESofraService::Goblet) { EatStyle = ESofraEatStyle::Bread; }
	else if (Service == ESofraService::Soup || Service == ESofraService::Salt) { EatStyle = ESofraEatStyle::Spoon; }
	StopHeartbeat();
	ResetProps();

	// Can mumlari sadece bastan baslarken yanar; ortam mumlari her serviste.
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle && (bRelight || !Candle->bLifeCandle)) { Candle->Relight(); }
	}
	ResetCandleDim();
	ApplyServiceProps();
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			Guest->SetStaring(false);
			Guest->SetEating(false);
			Guest->SetBowing(false);
			Guest->SetWatchTarget(nullptr);
			Guest->SetFrozen(false);
			Guest->SetPouring(false);
			Guest->ReleaseHands();
			Guest->SetEatStyle(EatStyle);
		}
	}
	// Masada sadece bu servisin nesneleri durur.
	for (ASofraInteractable* Item : Interactables)
	{
		if (!Item) { continue; }
		if (Item->Service == Service) { Item->Restore(); }
		else { Item->Consume(); }
	}
	if (Masked)
	{
		Masked->ResetWalk();
	}
	StartMeal();

	SetMusicPitch(1.f);
	StartMusic();
	if (bIntro)
	{
		// Acilis karti arkasinda: sahne kurulur ama servis (can, kart, sayaclar) kart gecince baslar.
		UE_LOG(LogSofra, Log, TEXT("Servis hazirlandi (acilis karti arkasinda): %s"), ServiceName(Service));
		return;
	}

	// Servis basligi: yeni bir servisin basladigi (ve 1-5 ile atlandigi) gorunsun.
	// Numara oynanis sirasindan (ritim kapaliysa kayar); adlar enum sirasinda.
	static const TCHAR* Names[] = { TEXT("EKMEK"), TEXT("\u00C7ORBA"), TEXT("M\u0130SAF\u0130R"), TEXT("TUZ"), TEXT("KADEH"), TEXT("DUA"), TEXT("R\u0130T\u0130M") };
	static const TCHAR* Numerals[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI"), TEXT("VII") };
	const int32 TitleIndex = static_cast<int32>(Service);
	const int32 Num = PlayNumber(Service);
	if (TitleIndex >= 0 && TitleIndex < UE_ARRAY_COUNT(Names) && Num >= 1 && Num <= UE_ARRAY_COUNT(Numerals))
	{
		ShowCard(ServiceName(Service), FString::Printf(TEXT("%s   %s"), Numerals[Num - 1], Names[TitleIndex]), FString(), TitleCardTime);
	}

	switch (Service)
	{
	case ESofraService::Bread:
		// Can her serviste degisken bir sure sonra calar: ezberlenmez, beklenir.
		Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, BellDelayNow(), false);
		break;
	case ESofraService::Soup:
		Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, SoupBellTime, false);
		Timers.SetTimer(DemoTimer, this, &ASofraDirector::SoupDemoReach, SoupDemoTime, false);
		Timers.SetTimer(ElderTimer, this, &ASofraDirector::ElderBegins, ElderTime, false);
		break;
	case ESofraService::Masked:
		// Yemek servisi: can, yasli, sonra yemek surerken Maskeli gelir (ElderBegins -> MaskedOmen).
		Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, BellDelayNow(), false);
		break;
	case ESofraService::Salt:
	{
		// Tuzluk oyuncunun sagindaki misafirden baslar, masayi hep ayni yone dolasip soldan oyuncuya gelir.
		ASofraInteractable* Salt = FindItem(Item_Salt);
		SaltIndex = 0;
		SaltRound = 0;
		SaltShakes = 0;
		if (!Salt || Seating.Num() == 0)
		{
			UE_LOG(LogSofra, Warning, TEXT("Haritada tuzluk ya da misafir yok: servis atlaniyor."));
			CompleteService();
			break;
		}
		Salt->SetActorLocation(GuestTableSpot(Seating[0].Get()));
		// Yemek servisi: can, yasli, sonra yemek surerken tuzluk dolasir (ElderBegins -> SaltHop).
		Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, BellDelayNow(), false);
		break;
	}
	case ESofraService::Prayer:
		StartDua();
		break;
	case ESofraService::Rhythm:
		StartRitim();
		break;
	case ESofraService::Goblet:
		if (!FindItem(Item_Goblet))
		{
			UE_LOG(LogSofra, Warning, TEXT("Haritada kadeh yok: servis atlaniyor."));
			CompleteService();
			break;
		}
		// Yemek servisi: can, yasli, sonra ortasinda can iki kez calar ve kadehler kalkar (ElderBegins -> ToastBell).
		Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, BellDelayNow(), false);
		break;
	default:
		// Final: maske sahnesi (TickFinal); sonunda yemek bastan baslar.
		StartFinal();
		break;
	}

	UE_LOG(LogSofra, Log, TEXT("Servis basladi: %s (kalan can: %d)"), ServiceName(Service), GetCandlesLeft());
	// FPS olcumu bu servisin (son denemenin) basindan baslar; menu/acilis suresi karismaz.
	FpsTime = FpsBucketT = 0.0; FpsFrames = FpsBucketN = 0; FpsMin = 0.f;
}

void ASofraDirector::RestartAfterFail()
{
	StartService(true);
}

void ASofraDirector::RestartMeal()
{
	Service = ESofraService::Bread;
	StartService(true);
}

void ASofraDirector::ShowCard(const TCHAR* Tag, const FString& Title, const FString& Sub, float Seconds, float Delay)
{
	CardTitle = Title;
	CardSub = Sub;
	CardFrom = GetWorld()->GetTimeSeconds() + Delay;
	CardUntil = CardFrom + Seconds;
	CardAlpha = 0.f;
	UE_LOG(LogSofra, Log, TEXT("Kart: %s (%.1f sn)"), Tag, Seconds);
}

void ASofraDirector::EndIntro()
{
	if (!bIntro)
	{
		return;
	}
	bIntro = false;
	GetWorldTimerManager().ClearTimer(IntroTimer);
	// Kart boyunca sayaclar islemis olabilir: servis temiz bastan baslar.
	StartService(true);
}

void ASofraDirector::EndCredits()
{
	if (!bCredits)
	{
		return;
	}
	bCredits = false;
	CleanupEndingMirror();
	FinalPhase = 0;
	MaskOn = 0.f;
	CardUntil = -1.f;
	CardAlpha = 0.f;
	SyncMenuCursor();
	if (bIsAutoRun)
	{
		UE_LOG(LogSofra, Log, TEXT("Final: bitti, oyun basa sariyor."));
		RestartMeal();
	}
	else
	{
		UE_LOG(LogSofra, Log, TEXT("Final: bitti, acilis ekranina donuluyor."));
		EnterTitleScreen();
	}
}

void ASofraDirector::SkipIntro()
{
	// Duraklatma acikken ya da yeni kapandiginda ayni tus karti gecirmesin.
	if (bPaused || GetWorld()->GetRealTimeSeconds() - UnpausedRealTime < 0.2f)
	{
		return;
	}
	if (bIntroScene)
	{
		RequestSkipIntroScene();
		return;
	}
	if (bTakenBeatActive)
	{
		RequestSkipTakenBeat();
		return;
	}
	// Acilista basili kalan tus ya da odak tiklamasi karti hemen gecirmesin.
	if (bIntro && GetWorld()->GetTimeSeconds() - IntroStart > 0.5f)
	{
		UE_LOG(LogSofra, Log, TEXT("Acilis karti tusla gecildi."));
		EndIntro();
	}
	else if (bCredits && GetWorld()->GetTimeSeconds() - CreditsStart > 0.5f)
	{
		UE_LOG(LogSofra, Log, TEXT("Jenerik tusla gecildi."));
		EndCredits();
	}
}

FString ASofraDirector::SettingsSlotName() const
{
	// Otomatik menu testlerinde kullanicinin kayitli ayarini bozmamak icin ayri test yuvasi kullanilir.
	const TCHAR* Cmd = FCommandLine::Get();
	return (FParse::Param(Cmd, TEXT("SofraPauseShot")) || FParse::Param(Cmd, TEXT("SofraTitleShot"))) ? TEXT("SofraSettings_Test") : TEXT("SofraSettings");
}

void ASofraDirector::LoadSettings()
{
	const FString Slot = SettingsSlotName();
	if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		if (const USofraSettingsSave* Saved = Cast<USofraSettingsSave>(UGameplayStatics::LoadGameFromSlot(Slot, 0)))
		{
			MouseSpeedTenths = FMath::Clamp(Saved->MouseSpeedTenths, 3, 25);
			VolumePercent = FMath::Clamp((Saved->VolumePercent / 10) * 10, 0, 100);
			bInvertYSetting = Saved->bInvertY;
			QualityLevel = FMath::Clamp(Saved->QualityLevel, 0, 2);
			SavedQualityLevel = QualityLevel;
			bShowFpsSetting = Saved->bShowFps;
			BrightnessStep = FMath::Clamp(Saved->BrightnessStep, 0, BrightnessMaxStep);
			SavedBrightnessStep = BrightnessStep;
			UE_LOG(LogSofra, Log, TEXT("Ayar: yuklendi (fare hizi=%.1f, ses=%d, y ekseni=%s, goruntu=%s, fps=%s)"),
				GetMouseSpeed(), VolumePercent, bInvertYSetting ? TEXT("ters") : TEXT("normal"),
				QualityName(QualityLevel), bShowFpsSetting ? TEXT("acik") : TEXT("kapali"));
		}
	}

	// Komut satirinda goruntu kalitesi verildiyse bu kosuda kayitli degerin ustune gecer.
	const TCHAR* CmdLine = FCommandLine::Get();
	FString ArgVal;
	// -SofraParlaklik=<0..1>: yalniz bu calistirma; kayitli ayar degismez (sunum baslaticisi, kare testleri).
	float CmdBright = 0.f;
	if (FParse::Value(CmdLine, TEXT("SofraParlaklik="), CmdBright))
	{
		BrightnessStep = FMath::Clamp(FMath::RoundToInt32(CmdBright * BrightnessMaxStep), 0, BrightnessMaxStep);
		bBrightnessFromCmdLine = true;
	}
	int32 CmdQuality = 1;
	if ((FParse::Value(CmdLine, TEXT("SofraQuality="), ArgVal)
		|| FParse::Value(CmdLine, TEXT("Goruntu="), ArgVal)
		|| FParse::Value(CmdLine, TEXT("Quality="), ArgVal))
		&& ParseQualityArg(ArgVal, CmdQuality))
	{
		QualityLevel = CmdQuality;
		bQualityFromCmdLine = true;
		UE_LOG(LogSofra, Log, TEXT("Ayar: goruntu=%s (komut satiri)"), QualityName(QualityLevel));
	}
	else if (FParse::Value(CmdLine, TEXT("ExecCmds="), ArgVal, false) && ArgVal.Contains(TEXT("scalability")))
	{
		// -ExecCmds="scalability N": oyunun kendi ayari (Console onceligi) motorun scalability'sini eziyordu;
		// N oyunun goruntu adimina cevrilir ki ikisi tutarli olsun (0 Dusuk, 1 Orta, 2+ Yuksek).
		const int32 At = ArgVal.Find(TEXT("scalability"));
		const FString Rest = ArgVal.Mid(At + 11).TrimStart();
		const int32 N = Rest.Len() > 0 && FChar::IsDigit(Rest[0]) ? Rest[0] - TEXT('0') : -1;
		if (N >= 0)
		{
			QualityLevel = FMath::Clamp(N, 0, 2);
			bQualityFromCmdLine = true;
			UE_LOG(LogSofra, Log, TEXT("Ayar: goruntu=%s (komut satiri scalability %d)"), QualityName(QualityLevel), N);
		}
	}
	else if (IConsoleVariable* ShadowVar = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ShadowQuality")))
	{
		if ((ShadowVar->GetFlags() & ECVF_SetByMask) == ECVF_SetByCommandline)
		{
			const int32 V = ShadowVar->GetInt();
			QualityLevel = V <= 1 ? 0 : (V >= 3 ? 2 : 1);
			bQualityFromCmdLine = true;
			bQualityFromCVarCmdLine = true;
			UE_LOG(LogSofra, Log, TEXT("Ayar: goruntu=%s (komut satiri cvar)"), QualityName(QualityLevel));
		}
	}
}

void ASofraDirector::SaveSettings() const
{
	if (USofraSettingsSave* Save = Cast<USofraSettingsSave>(UGameplayStatics::CreateSaveGameObject(USofraSettingsSave::StaticClass())))
	{
		Save->MouseSpeedTenths = MouseSpeedTenths;
		Save->VolumePercent = VolumePercent;
		Save->bInvertY = bInvertYSetting;
		Save->QualityLevel = bQualityFromCmdLine ? SavedQualityLevel : QualityLevel;
		Save->bShowFps = bShowFpsSetting;
		Save->BrightnessStep = bBrightnessFromCmdLine ? SavedBrightnessStep : BrightnessStep;
		UGameplayStatics::SaveGameToSlot(Save, SettingsSlotName(), 0);
	}
}

void ASofraDirector::ApplyBrightness()
{
	// Pozlama yerine ColorGain.W (parlaklik carpani = EV): goz uyumu yumusatmasina takilmaz.
	// Varsayilan adimda ilk deger birebir geri yazilir. Bilinen eksik: duraklatmada sahne degismiyor, Devam ile gelir.
	if (!BrightnessVolume.IsValid())
	{
		for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It)
		{
			if (It->bUnbound)
			{
				BrightnessVolume = *It;
				BrightnessBaseGain = It->Settings.ColorGain;
				bBrightnessOverrideBase = It->Settings.bOverride_ColorGain;
				break;
			}
		}
	}
	if (APostProcessVolume* Volume = BrightnessVolume.Get())
	{
		FVector4 Gain = BrightnessBaseGain;
		const bool bDefault = BrightnessStep == BrightnessDefaultStep;
		if (!bDefault)
		{
			Gain.W = BrightnessBaseGain.W * FMath::Pow(2.f, GetBrightnessEV());
		}
		Volume->Settings.bOverride_ColorGain = bDefault ? bBrightnessOverrideBase : true;
		Volume->Settings.ColorGain = Gain;
	}
	UE_LOG(LogSofra, Log, TEXT("Ayar: parlaklik=%.2f (EV %+.2f)%s%s"), GetBrightness01(), GetBrightnessEV(),
		bBrightnessFromCmdLine ? TEXT(" (komut satiri)") : TEXT(""), BrightnessVolume.IsValid() ? TEXT("") : TEXT(" [hacim yok]"));
}

void ASofraDirector::ApplyQualitySettings()
{
	const int32 Level = FMath::Clamp(QualityLevel, 0, 2);
	const int32 SgLevel = Level + 1;
	// Ekran yuzdesi: laptopun 2880x1800 ekraninda Dusuk 1440x900, Orta ~1930x1200 ciz (TSR buyutur).
	const float ScreenPct = Level == 0 ? 50.f : (Level == 2 ? 100.f : 67.f);

	static const TCHAR* const SgVars[] = {
		TEXT("sg.ShadowQuality"),
		TEXT("sg.GlobalIlluminationQuality"),
		TEXT("sg.ReflectionQuality"),
		TEXT("sg.PostProcessQuality"),
		TEXT("sg.EffectsQuality"),
		TEXT("sg.TextureQuality"),
		TEXT("sg.ViewDistanceQuality")
	};
	for (const TCHAR* VarName : SgVars)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(VarName))
		{
			Var->Set(SgLevel, ECVF_SetByConsole);
		}
	}
	if (IConsoleVariable* PctVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		PctVar->Set(ScreenPct, ECVF_SetByConsole);
	}
	// Dusuk/Orta: oturan misafirlerin golgesi onbellekte (yalniz belirgin harekette yenilenir; SofraPerf.cpp).
	// Olcum (-SofraBench): her kare yenilenen misafir golgeleri sanal golge haritasini her kare gecersiz kiliyordu.
	if (IConsoleVariable* SkelVar = IConsoleManager::Get().FindConsoleVariable(TEXT("sofra.SkelShadow")))
	{
		SkelVar->Set(Level < 2 ? 2 : 1, ECVF_SetByConsole);
	}
	UE_LOG(LogSofra, Log, TEXT("Ayar: kalite uygulandi (goruntu=%s, sg=%d, ekran yuzdesi=%.0f, misafir golge onbellegi=%s)"),
		QualityName(Level), SgLevel, ScreenPct, Level < 2 ? TEXT("acik") : TEXT("kapali"));
}

void ASofraDirector::ApplySettings()
{
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetMouseSpeedScale(GetMouseSpeed());
		Pawn->bInvertY = bInvertYSetting;
	}
	if (UWorld* World = GetWorld())
	{
		if (FAudioDeviceHandle AudioDevice = World->GetAudioDevice())
		{
			AudioDevice->SetTransientPrimaryVolume(VolumePercent / 100.f);
		}
	}
	// Kalite yalniz DEGISINCE uygulanir (fare hizi/ses kaydirici her adimda butun goruntu ayarini yeniden kurmasin).
	if (!bQualityFromCVarCmdLine && AppliedQualityLevel != QualityLevel)
	{
		ApplyQualitySettings();
		AppliedQualityLevel = QualityLevel;
	}
}

void ASofraDirector::SetPaused(bool bNewPaused)
{
	if (bPaused == bNewPaused)
	{
		return;
	}
	bPaused = bNewPaused;
	bPauseSettings = false;
	if (bPaused)
	{
		PauseSelection = 0;
		bHoldInput[0] = bHoldInput[1] = false;
		bPausedMusic = MusicComponent && MusicComponent->IsPlaying();
		if (bPausedMusic) { MusicComponent->SetPaused(true); }
		bPausedHeart = HeartComponent && HeartComponent->IsPlaying();
		if (bPausedHeart) { HeartComponent->SetPaused(true); }
		UGameplayStatics::SetGamePaused(this, true);
		SyncMenuCursor();
		UE_LOG(LogSofra, Log, TEXT("Duraklat: acildi"));
	}
	else
	{
		UnpausedRealTime = GetWorld()->GetRealTimeSeconds();
		UGameplayStatics::SetGamePaused(this, false);
		if (bPausedMusic && MusicComponent) { MusicComponent->SetPaused(false); }
		if (bPausedHeart && HeartComponent) { HeartComponent->SetPaused(false); }
		bPausedMusic = false;
		bPausedHeart = false;
		SyncMenuCursor();
		UE_LOG(LogSofra, Log, TEXT("Duraklat: kapandi"));
	}
}

void ASofraDirector::EnterTitleScreen()
{
	if (bPaused)
	{
		SetPaused(false);
	}
	bTitleScreen = true;
	bTitleSettings = false;
	bTitleStarting = false;
	TitleSelection = 0;
	TitleTime = 0.f;
	bIntro = false;
	bCredits = false;
	bFailed = false;
	bInViolation = false;
	bServiceDone = false;
	bRaid = false;
	bRaidPending = false;
	FinalPhase = 0;
	MaskOn = 0.f;
	Hurt = 0.f;
	Dread = 0.f;
	DreadTarget = 0.f;
	Fade = 1.f;
	FadeTarget = 0.f;
	CardAlpha = 0.f;
	CardUntil = -1.f;
	bCardHeld = false;
	bControlsHintActive = false;
	ControlsHintAlpha = 0.f;
	bHoldInput[0] = bHoldInput[1] = false;
	Service = ESofraService::Bread;

	FTimerManager& Timers = GetWorldTimerManager();
	for (FTimerHandle* Handle : { &BellTimer, &CandleTimer, &StareTimer, &WarningTimer, &FailTimer, &ElderTimer, &FollowTimer, &AdvanceTimer, &MaskedTimer, &DemoTimer, &SeqTimer, &DutyTimer, &HintTimer, &BellHandTimer, &MealTimer, &HandDemoTimer, &LiarTimer, &IntroTimer })
	{
		Timers.ClearTimer(*Handle);
	}
	CleanupIntroScene();
	CleanupEndingMirror();
	FinishTake();
	RestoreTaken();
	Marked.Reset();
	LiarInService.Reset();
	bSwapTaught = false;
	StopMusic();
	StopHeartbeat();
	ResetProps();

	if (AActor* OldMask = FinalMask.Get()) { OldMask->SetActorHiddenInGame(true); }
	if (Masked) { Masked->ResetWalk(); }

	for (ASofraCandle* Candle : Candles)
	{
		if (Candle) { Candle->Relight(); }
	}
	ResetCandleDim();
	ApplyServiceProps();
	for (ASofraInteractable* Item : Interactables)
	{
		if (!Item) { continue; }
		if (Item->Service == ESofraService::Bread) { Item->Restore(); }
		else { Item->Consume(); }
	}
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			Guest->SetStaring(false);
			Guest->SetEating(false);
			Guest->SetBowing(true);
			Guest->SetWatchTarget(nullptr);
			Guest->SetFrozen(false);
			Guest->SetPouring(false);
			Guest->ReleaseHands();
			Guest->SetEatStyle(ESofraEatStyle::None);
		}
	}

	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetHeldActor(nullptr);
		Pawn->SitAt(PlayerSeat ? PlayerSeat->GetActorTransform() : SeatTransform);
		Pawn->SetActorHiddenInGame(true);
	}
	if (!TitleCamera.IsValid() && GetWorld())
	{
		ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(FVector(-210.f, 0.f, 148.f), FRotator(-10.f, 0.f, 0.f));
		if (Cam && Cam->GetCameraComponent())
		{
			Cam->GetCameraComponent()->bConstrainAspectRatio = false;
			Cam->GetCameraComponent()->SetFieldOfView(76.f);
		}
		TitleCamera = Cam;
	}
	if (ACameraActor* Cam = TitleCamera.Get())
	{
		const FVector CamLoc(-210.f, 0.f, 148.f);
		Cam->SetActorLocationAndRotation(CamLoc, (FVector(95.f, 0.f, 96.f) - CamLoc).Rotation());
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			PC->SetViewTarget(Cam);
		}
	}
	SyncMenuCursor();
	UE_LOG(LogSofra, Log, TEXT("Acilis ekrani: acildi"));
}

void ASofraDirector::SyncMenuCursor()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC)
	{
		return;
	}
	const bool bShowCursor = bPaused || (bTitleScreen && !bTitleStarting) || bCredits;
	if (bShowCursor)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
		PC->CurrentMouseCursor = EMouseCursor::Default;
	}
	else
	{
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
		PC->FlushPressedKeys();
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
	}
}

void ASofraDirector::SetMenuSelection(int32 NewSelection)
{
	if (bTitleScreen)
	{
		if (bTitleStarting) { return; }
		const int32 RowCount = bTitleSettings ? 7 : 3;
		if (NewSelection >= 0 && NewSelection < RowCount)
		{
			TitleSelection = NewSelection;
		}
		return;
	}
	if (bPaused && NewSelection >= 0 && NewSelection < (bPauseSettings ? 7 : 4))
	{
		PauseSelection = NewSelection;
	}
}

// Ayarlar paneli satir sirasi (Alp'in tasarimi): 0 ses, 1 fare, 2 grafik, 3 y ekseni, 4 fps, 5 parlaklik, 6 geri.
// AdjustSetting dizini: 0 fare, 1 ses, 2 y ekseni, 3 goruntu, 4 fps, 5 parlaklik.
static int32 SettingForRow(int32 Row)
{
	static const int32 Map[6] = { 1, 0, 3, 2, 4, 5 };
	return (Row >= 0 && Row < 6) ? Map[Row] : -1;
}

void ASofraDirector::SettingsRowAdjust(int32 Row, int32 Delta)
{
	const int32 Setting = SettingForRow(Row);
	if (Setting >= 0 && Delta != 0)
	{
		AdjustSetting(Setting, Delta, false);
	}
}

bool ASofraDirector::SettingsRowSelect(int32 Row)
{
	if (Row == 6)
	{
		UE_LOG(LogSofra, Log, TEXT("Ayarlar: geri"));
		return true;
	}
	// Enter: Grafik dongusel ilerler, Y ekseni ve FPS degisir; kaydiricilarda bir sey yapmaz (A/D ile).
	if (Row == 2) { AdjustSetting(3, 1, true); }
	else if (Row == 3 || Row == 4) { AdjustSetting(SettingForRow(Row), 1, false); }
	return false;
}

void ASofraDirector::SetSettingsRowValue(int32 Row, int32 Value)
{
	if (!IsSettingsOpen())
	{
		return;
	}
	if (Row == 0 && FMath::Clamp(FMath::RoundToInt32(Value / 10.f) * 10, 0, 100) != VolumePercent)
	{
		VolumePercent = FMath::Clamp(FMath::RoundToInt32(Value / 10.f) * 10, 0, 100);
		ApplySettings();
		SaveSettings();
		UE_LOG(LogSofra, Log, TEXT("Ayar: ses=%d"), VolumePercent);
	}
	else if (Row == 1 && FMath::Clamp(Value, 3, 25) != MouseSpeedTenths)
	{
		MouseSpeedTenths = FMath::Clamp(Value, 3, 25);
		ApplySettings();
		SaveSettings();
		UE_LOG(LogSofra, Log, TEXT("Ayar: fare hizi=%.1f"), GetMouseSpeed());
	}
	else if (Row == 2 && Value >= 0 && Value <= 2 && Value != QualityLevel)
	{
		// Dongusel ilerleme ayni yoldan gecsin (komut satiri bayraklari, kayit, log).
		QualityLevel = (Value + 2) % 3;
		AdjustSetting(3, 1, true);
	}
	else if (Row == 3 && (Value != 0) != bInvertYSetting)
	{
		AdjustSetting(2, 1, false);
	}
	else if (Row == 4 && (Value != 0) != bShowFpsSetting)
	{
		AdjustSetting(4, 1, false);
	}
	else if (Row == 5 && FMath::Clamp(Value, 0, BrightnessMaxStep) != BrightnessStep)
	{
		BrightnessStep = FMath::Clamp(Value, 0, BrightnessMaxStep);
		bBrightnessFromCmdLine = false;
		ApplyBrightness();
		SaveSettings();
	}
}

float ASofraDirector::GetCreditsAlpha() const
{
	if (!bCredits || !GetWorld())
	{
		return 0.f;
	}
	// Jenerik karti ile birlikte belirir; kart sonra solsa da ekran 'Ana menu' secilene kadar kalir.
	return FMath::Max(CardAlpha, FMath::Clamp((GetWorld()->GetTimeSeconds() - CreditsStart) / 0.8f, 0.f, 1.f));
}

bool ASofraDirector::WasRecentlyUnpaused() const
{
	return GetWorld() && (GetWorld()->GetRealTimeSeconds() - UnpausedRealTime < 0.2f);
}

void ASofraDirector::FinishTitleToGame()
{
	bTitleScreen = false;
	bTitleSettings = false;
	bTitleStarting = false;
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetActorHiddenInGame(false);
		Pawn->SitAt(PlayerSeat ? PlayerSeat->GetActorTransform() : SeatTransform);
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			PC->SetViewTarget(Pawn);
		}
	}
	SyncMenuCursor();
	Service = ESofraService::Bread;
	if (!bIsAutoRun)
	{
		if (!bIntroScenePlayed)
		{
			StartIntroScene();
		}
		else
		{
			bIntro = false;
			StartService(true);
		}
		return;
	}
	bIntro = true;
	StartService(true);
	IntroStart = GetWorld()->GetTimeSeconds();
	ShowCard(TEXT("acilis"), TEXT("SOFRA"), TEXT("Davetlisin. Kimse sana kurallar\u0131 s\u00F6ylemeyecek. Onlara bak."), IntroTime);
	GetWorldTimerManager().SetTimer(IntroTimer, this, &ASofraDirector::EndIntro, IntroTime, false);
}

void ASofraDirector::AdjustSetting(int32 SettingIndex, int32 Delta, bool bCycleQuality)
{
	if (SettingIndex == 0)
	{
		MouseSpeedTenths = FMath::Clamp(MouseSpeedTenths + (Delta > 0 ? 1 : -1), 3, 25);
		ApplySettings();
		SaveSettings();
		UE_LOG(LogSofra, Log, TEXT("Ayar: fare hizi=%.1f"), GetMouseSpeed());
	}
	else if (SettingIndex == 1)
	{
		VolumePercent = FMath::Clamp(VolumePercent + (Delta > 0 ? 10 : -10), 0, 100);
		ApplySettings();
		SaveSettings();
		UE_LOG(LogSofra, Log, TEXT("Ayar: ses=%d"), VolumePercent);
	}
	else if (SettingIndex == 2)
	{
		bInvertYSetting = !bInvertYSetting;
		ApplySettings();
		SaveSettings();
		UE_LOG(LogSofra, Log, TEXT("Ayar: y ekseni=%s"), bInvertYSetting ? TEXT("ters") : TEXT("normal"));
	}
	else if (SettingIndex == 3)
	{
		QualityLevel = bCycleQuality ? ((QualityLevel + 1) % 3) : FMath::Clamp(QualityLevel + (Delta > 0 ? 1 : -1), 0, 2);
		SavedQualityLevel = QualityLevel;
		bQualityFromCmdLine = false;
		bQualityFromCVarCmdLine = false;
		ApplyQualitySettings();
		AppliedQualityLevel = QualityLevel;
		SaveSettings();
		UE_LOG(LogSofra, Log, TEXT("Ayar: goruntu=%s"), QualityName(QualityLevel));
	}
	else if (SettingIndex == 4)
	{
		bShowFpsSetting = !bShowFpsSetting;
		SaveSettings();
		UE_LOG(LogSofra, Log, TEXT("Ayar: fps=%s"), bShowFpsSetting ? TEXT("acik") : TEXT("kapali"));
	}
	else if (SettingIndex == 5)
	{
		BrightnessStep = FMath::Clamp(BrightnessStep + (Delta > 0 ? 1 : -1), 0, BrightnessMaxStep);
		bBrightnessFromCmdLine = false;
		ApplyBrightness();
		SaveSettings();
	}
}

void ASofraDirector::TogglePause()
{
	if (bTitleScreen)
	{
		if (bTitleSettings && !bTitleStarting)
		{
			UE_LOG(LogSofra, Log, TEXT("Ayarlar: geri"));
			bTitleSettings = false;
			TitleSelection = 1;
		}
		return;
	}
	// Duraklatmadan acilan ayarlar: ESC once duraklatma paneline doner.
	if (bPaused && bPauseSettings)
	{
		UE_LOG(LogSofra, Log, TEXT("Ayarlar: geri"));
		bPauseSettings = false;
		PauseSelection = 1;
		return;
	}
	SetPaused(!bPaused);
}

void ASofraDirector::PauseMenuMove(int32 Delta)
{
	if (Delta == 0)
	{
		return;
	}
	if (bTitleScreen)
	{
		if (bTitleStarting) { return; }
		const int32 RowCount = bTitleSettings ? 7 : 3;
		TitleSelection = (TitleSelection + (Delta % RowCount) + RowCount) % RowCount;
		return;
	}
	if (!bPaused)
	{
		return;
	}
	const int32 RowCount = bPauseSettings ? 7 : 4;
	PauseSelection = (PauseSelection + (Delta % RowCount) + RowCount) % RowCount;
}

void ASofraDirector::PauseMenuAdjust(int32 Delta)
{
	if (Delta == 0)
	{
		return;
	}
	if (bTitleScreen)
	{
		if (bTitleSettings && !bTitleStarting)
		{
			SettingsRowAdjust(TitleSelection, Delta);
		}
		return;
	}
	if (bPaused && bPauseSettings)
	{
		SettingsRowAdjust(PauseSelection, Delta);
	}
}

void ASofraDirector::PauseMenuSelect()
{
	// Oyun sonu ekrani: tek dugme 'Ana menu' (acilis ekranina doner).
	if (bCredits && !bTitleScreen && !bPaused)
	{
		if (GetWorld()->GetTimeSeconds() - CreditsStart > 0.5f)
		{
			UE_LOG(LogSofra, Log, TEXT("Oyun sonu: ana menu"));
			EndCredits();
		}
		return;
	}
	if (bTitleScreen)
	{
		// Onceki ekrandan (oyun sonu, duraklatma) gelen ayni tus/tik baslatmasin.
		if (bTitleStarting || TitleTime < 0.3f) { return; }
		if (!bTitleSettings)
		{
			if (TitleSelection == 0)
			{
				bTitleStarting = true;
				FadeTarget = 1.f;
				SyncMenuCursor();
				UE_LOG(LogSofra, Log, TEXT("Acilis ekrani: basla"));
			}
			else if (TitleSelection == 1)
			{
				UE_LOG(LogSofra, Log, TEXT("Ayarlar: acildi (acilis)"));
				bTitleSettings = true;
				TitleSelection = 0;
			}
			else if (TitleSelection == 2)
			{
				UE_LOG(LogSofra, Log, TEXT("Acilis ekrani: cikis"));
				UKismetSystemLibrary::QuitGame(this, UGameplayStatics::GetPlayerController(this, 0), EQuitPreference::Quit, false);
			}
		}
		else if (SettingsRowSelect(TitleSelection))
		{
			bTitleSettings = false;
			TitleSelection = 1;
		}
		return;
	}
	if (!bPaused)
	{
		return;
	}
	if (bPauseSettings)
	{
		if (SettingsRowSelect(PauseSelection))
		{
			bPauseSettings = false;
			PauseSelection = 1;
		}
		return;
	}
	// Duraklatma paneli: 0 Devam et, 1 Ayarlar, 2 Bastan basla, 3 Ana menu (oyundan cikis acilis ekraninda).
	switch (PauseSelection)
	{
	case 0:
		SetPaused(false);
		break;
	case 1:
		UE_LOG(LogSofra, Log, TEXT("Ayarlar: acildi (duraklatma)"));
		bPauseSettings = true;
		PauseSelection = 0;
		break;
	case 2:
		RestartFromOpening();
		break;
	case 3:
		UE_LOG(LogSofra, Log, TEXT("Duraklat: ana menu"));
		EnterTitleScreen();
		break;
	default:
		break;
	}
}

void ASofraDirector::RestartFromOpening()
{
	SetPaused(false);
	CleanupIntroScene();
	bIntroScenePlayed = true;
	bIntro = false;
	GetWorldTimerManager().ClearTimer(IntroTimer);
	FinishTake();
	RestoreTaken();
	Marked.Reset();
	LiarInService.Reset();
	bSwapTaught = false;
	Service = ESofraService::Bread;
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SitAt(PlayerSeat ? PlayerSeat->GetActorTransform() : SeatTransform);
	}
	if (!bIsAutoRun)
	{
		StartService(true);
		UE_LOG(LogSofra, Log, TEXT("Duraklat: bastan baslandi"));
		return;
	}
	bIntro = true;
	StartService(true);
	IntroStart = GetWorld()->GetTimeSeconds();
	ShowCard(TEXT("acilis"), TEXT("SOFRA"), TEXT("Davetlisin. Kimse sana kurallar\u0131 s\u00F6ylemeyecek. Onlara bak."), IntroTime);
	GetWorldTimerManager().SetTimer(IntroTimer, this, &ASofraDirector::EndIntro, IntroTime, false);
	UE_LOG(LogSofra, Log, TEXT("Duraklat: bastan baslandi"));
}

void ASofraDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AppActivationHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(AppActivationHandle);
		AppActivationHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ASofraDirector::OnAppActivationChanged(const bool bIsActive)
{
	// Alt-tab ile pencere odagi gidince otomatik duraklat; acilis ekraninda duraklatma acilmaz.
	if (!bIsActive && !bPaused && !bTitleScreen)
	{
		UE_LOG(LogSofra, Log, TEXT("Duraklat: pencere odagi kaybedildi"));
		SetPaused(true);
	}
}

void ASofraDirector::JumpToService(ESofraService NewService)
{
	CleanupIntroScene();
	bIntroScenePlayed = true;
	bIntro = false;
	GetWorldTimerManager().ClearTimer(IntroTimer);
	UE_LOG(LogSofra, Log, TEXT("Servise atlandi: %s"), ServiceName(NewService));
	Service = NewService;
	FinishTake();
	RestoreTaken();
	StartService(true);
}

namespace
{
	// Oynanis sirasi (enum sirasi eski dizilerle uyumlu kalsin diye ayri tutulur).
	const ESofraService GPlayOrder[] = { ESofraService::Bread, ESofraService::Soup, ESofraService::Prayer, ESofraService::Masked,
		ESofraService::Rhythm, ESofraService::Salt, ESofraService::Goblet, ESofraService::Done };
}

ESofraService ASofraDirector::ServiceByNumber(int32 Number) const
{
	int32 K = 0;
	for (ESofraService S : GPlayOrder)
	{
		if (S == ESofraService::Done || (S == ESofraService::Rhythm && !bRhythmOn)) { continue; }
		if (++K == Number) { return S; }
	}
	return ESofraService::Bread;
}

ESofraService ASofraDirector::NextInPlay(ESofraService S) const
{
	for (int32 I = 0; I < UE_ARRAY_COUNT(GPlayOrder) - 1; ++I)
	{
		if (GPlayOrder[I] != S) { continue; }
		ESofraService N = GPlayOrder[I + 1];
		if (N == ESofraService::Rhythm && !bRhythmOn) { N = GPlayOrder[I + 2]; }
		return N;
	}
	return ESofraService::Done;
}

int32 ASofraDirector::PlayNumber(ESofraService S) const
{
	int32 K = 0;
	for (ESofraService O : GPlayOrder)
	{
		if (O == ESofraService::Rhythm && !bRhythmOn) { continue; }
		++K;
		if (O == S) { return K; }
	}
	return 0;
}


namespace
{
	const FName Rule_WrongGesture(TEXT("WrongGesture"));
	const FName Rule_MissedGesture(TEXT("MissedGesture"));
	const FName Rule_MimickedMasked(TEXT("MimickedMasked"));
	const FName Rule_OffBeat(TEXT("OffBeat"));
	const FName Rule_WrongHandBeat(TEXT("WrongHandBeat"));
	const FName Rule_BrokeSilence(TEXT("BrokeSilence"));
	const TCHAR* DuaMoveName(uint8 M)
	{
		return M == 1 ? TEXT("sol") : (M == 2 ? TEXT("sag") : (M == 3 ? TEXT("iki el") : TEXT("bas")));
	}
	// Ayna: oyuncunun SOL'u ekranin solu = Yasli'nin (karsida) anatomik SAG'i.
	ESofraGesture DuaGesture(uint8 M, bool bFacing)
	{
		if (M == 1) { return bFacing ? ESofraGesture::RaiseRight : ESofraGesture::RaiseLeft; }
		if (M == 2) { return bFacing ? ESofraGesture::RaiseLeft : ESofraGesture::RaiseRight; }
		return M == 3 ? ESofraGesture::BothOnTable : ESofraGesture::Bow;
	}
}

void ASofraDirector::StartDua()
{
	// Prototip 1 sayilari: once izle (yasli + maskeli), sonra 7 dizi / 15 hareket, pencere 1.6 -> 0.95 sn.
	DuaMoves.Reset();
	auto Add = [this](uint8 Move, bool bMasked, bool bWatch, float At, float P)
	{
		FDuaMove M; M.Move = Move; M.bMasked = bMasked; M.bWatch = bWatch; M.At = At; M.P = P;
		DuaMoves.Add(M);
	};
	const float T0 = 2.2f; // baslik karti
	Add(1, false, true, T0 + 0.8f, 1.6f);
	Add(2, true, true, T0 + 3.0f, 1.6f);
	static const TCHAR* Rounds[] = { TEXT("E"), TEXT("EE"), TEXT("EM"), TEXT("EEE"), TEXT("M"), TEXT("EEM"), TEXT("EME") };
	int32 Tot = 0;
	for (const TCHAR* Rd : Rounds) { Tot += FCString::Strlen(Rd); }
	float T = T0 + 5.8f;
	int32 N = 0;
	uint8 Last = 0;
	for (const TCHAR* Rd : Rounds)
	{
		for (const TCHAR* Ch = Rd; *Ch; ++Ch)
		{
			uint8 Move = 0;
			do { Move = static_cast<uint8>(Rng.RandRange(1, 4)); } while (Move == Last);
			Last = Move;
			const float P = FMath::Lerp(1.6f, 0.95f, static_cast<float>(N) / FMath::Max(Tot - 1, 1));
			Add(Move, *Ch == TEXT('M'), false, T, P);
			T += P;
			++N;
		}
		T += 1.2f;
	}
	DuaEndAt = T + 0.3f;
	DuaTotal = Tot;
	DuaJudged = DuaOk = 0;
	DuaClock = 0.f;
	bDuaOn = true;
	bDuaWarned = false;
	bDuaMaskShown = false;
	bDuaPrev[0] = bDuaPrev[1] = false;
	DuaPressAt = -1.f;
	DuaRingFor = -1;
	DuaTestDone = 0;
	UE_LOG(LogSofra, Log, TEXT("Dua: basladi (%d hareket, %.1f sn)."), Tot, DuaEndAt);
}

FVector ASofraDirector::DuaRingAt(uint8 Move, bool bCenter)
{
	// Ilk hareketlerde halka kaldirilacak elin ustunde; sonra tabagin ustunde (oyuncu Yasli'ya bakmak zorunda).
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
	const FTransform Seat = GetSeat();
	const FVector Fwd = Seat.GetRotation().GetForwardVector();
	const FVector Right = Seat.GetRotation().GetRightVector();
	const FVector Eye = Camera ? Camera->GetCameraLocation() : Seat.GetLocation() + FVector(0.f, 0.f, 120.f);
	// Tur 13: halka can mumlarinin UST tarafinda, Yasli'nin koyu govdesinde (masadaki parlak isikta kayboluyordu).
	// Bas egme: oyuncunun tabagi (ekranin alt-ortasi; egilince ortaya gelir). Ilk el hareketleri: Yasli'nin
	// kaldirdigi elin ustu (ayna: oyuncunun sol eli = ekranin solu). Diger her sey: Yasli'nin gogsu.
	const ASofraGuest* Elder = FindElder();
	if (Move == 4) { return FVector(Eye.X, Eye.Y, 0.f) + Fwd * 54.f + FVector(0.f, 0.f, 80.f); }
	if (!Elder) { return FVector(Eye.X, Eye.Y, 0.f) + Fwd * 88.f + FVector(0.f, 0.f, 84.f); }
	const FVector Head = Elder->GetHeadLocation();
	if (bCenter || Move == 3) { return Head - FVector(0.f, 0.f, 30.f); }
	return Head + FVector(0.f, 0.f, 14.f) + Right * (Move == 1 ? -26.f : 26.f);
}

void ASofraDirector::DuaVisual(int32 Index, bool bLeader)
{
	const FDuaMove& M = DuaMoves[Index];
	ASofraGuest* Elder = FindElder();
	if (bLeader)
	{
		if (M.bMasked)
		{
			if (Masked) { Masked->PlayGesture(DuaGesture(M.Move, true), 0.9f); }
		}
		else if (Elder) { Elder->PlayGesture(DuaGesture(M.Move, true), 0.9f); }
		return;
	}
	// Misafirler yalniz Yasli'yi taklit eder (Maskeli'de donuk kalir).
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != Elder) { Guest->PlayGesture(DuaGesture(M.Move, false), 0.7f); }
	}
}

void ASofraDirector::DuaFault(FName Rule, const TCHAR* Why)
{
	const FVector At = DuaRingAt(3, true);
	bool& bWarned = Service == ESofraService::Rhythm ? (Rule == FName(TEXT("WrongHandBeat")) ? bRitWarnedHand : bRitWarned) : bDuaWarned;
	if (bWarned)
	{
		UE_LOG(LogSofra, Log, TEXT("Bolum hatasi: %s (%s)."), *Rule.ToString(), Why);
		TriggerViolation(Rule);
		return;
	}
	// Ilk hata bedava: komsu eliyle oyuncunun elini bastirir, herkes bir an bakar.
	bWarned = true;
	ResolveRing(3, &At);
	Hurt = FMath::Max(Hurt, 0.4f);
	if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.6f, 1.35f); }
	if (ASofraGuest* Near = Seating.Num() > 0 ? Seating[0].Get() : nullptr)
	{
		Near->PlayNudge();
		Near->SetWatchTarget(UGameplayStatics::GetPlayerPawn(this, 0), 1.4f, 0.f);
	}
	UE_LOG(LogSofra, Log, TEXT("Uyari: %s (can gitmedi): %s; komsu elini bastirdi."), *Rule.ToString(), Why);
}

void ASofraDirector::DuaAct(uint8 Move, float AtClock)
{
	if (ASofraPlayerPawn* Pawn = GetPawn()) { if (Move != 4) { Pawn->PlayHandGesture(DuaGesture(Move, false), 0.6f); } }
	for (int32 I = 0; I < DuaMoves.Num(); ++I)
	{
		FDuaMove& M = DuaMoves[I];
		if (M.bWatch || M.bDone || AtClock < M.At || AtClock >= M.At + M.P + 0.25f) { continue; }
		M.bDone = true;
		++DuaJudged;
		const FVector At = DuaRingAt(M.bMasked ? 3 : M.Move, DuaJudged > 2 || M.bMasked);
		if (M.bMasked)
		{
			UE_LOG(LogSofra, Log, TEXT("Dua: taklit etti (Maskeli %s yapti, oyuncu %s)."), DuaMoveName(M.Move), DuaMoveName(Move));
			DuaFault(Rule_MimickedMasked, TEXT("Maskeli'yi taklit etti"));
		}
		else if (Move == M.Move)
		{
			++DuaOk;
			ResolveRing(1, &At);
			UE_LOG(LogSofra, Log, TEXT("Dua: dogru (%s, %.2f sn)."), DuaMoveName(Move), AtClock - M.At);
		}
		else
		{
			UE_LOG(LogSofra, Log, TEXT("Dua: yanlis (beklenen %s, oyuncu %s)."), DuaMoveName(M.Move), DuaMoveName(Move));
			DuaFault(Rule_WrongGesture, TEXT("yanlis hareket"));
		}
		return;
	}
	// Pencere disinda: gri halka, ceza yok.
	PopRing(DuaRingAt(Move, false), false);
}

void ASofraDirector::TickDua(float DeltaSeconds)
{
	if (!bDuaOn || bFailed || bServiceDone) { return; }
	// Ihlal ve ceza vurusu sirasinda zaman durur (ikinci haksiz hata yazilmaz).
	if (bInViolation || bPunishBeatActive) { bDuaPrev[0] = bHoldInput[0]; bDuaPrev[1] = bHoldInput[1]; DuaPressAt = -1.f; return; }
	DuaClock += DeltaSeconds;
	const float T = DuaClock;
	ASofraGuest* Elder = FindElder();
	// Maskeli hareketi: Yasli bas egik, misafirler donuk, Maskeli arkada.
	bool bWantMask = false;
	for (const FDuaMove& M : DuaMoves) { if (M.bMasked && T >= M.At - 0.8f && T < M.At + M.P + 0.3f) { bWantMask = true; } }
	if (bWantMask != bDuaMaskShown)
	{
		bDuaMaskShown = bWantMask;
		if (Masked) { Masked->SetBehindElder(bWantMask, Elder); }
		if (Elder) { Elder->SetBowing(bWantMask); }
		for (ASofraGuest* Guest : Guests) { if (Guest && Guest != Elder) { Guest->SetFrozen(bWantMask); } }
	}
	for (int32 I = 0; I < DuaMoves.Num(); ++I)
	{
		FDuaMove& M = DuaMoves[I];
		if (M.State == 0 && T >= M.At)
		{
			M.State = 1;
			DuaVisual(I, true);
			if (!M.bWatch)
			{
				const int32 K = DuaMoves.IndexOfByPredicate([](const FDuaMove& X) { return !X.bWatch; });
				UE_LOG(LogSofra, Log, TEXT("Dua: hareket %d/%d (kim=%s, hareket=%s, pencere=%.2f sn)"), I - K + 1, DuaTotal, M.bMasked ? TEXT("maskeli") : TEXT("yasli"), DuaMoveName(M.Move), M.P);
			}
			// Halka: once izle ve ilk iki harekette elin ustunde, sonra ortada.
			const int32 Order = DuaMoves.IndexOfByPredicate([](const FDuaMove& X) { return !X.bWatch; });
			const bool bCenter = M.bMasked || (I - Order) >= 2;
			ShowTimingRing(DuaRingAt(M.bMasked ? 3 : M.Move, bCenter), M.P);
			DuaRingFor = I;
			DuaPitchTop = -90.f;
		}
		if (M.State == 1 && !M.bMasked && T >= M.At + 0.4f * M.P) { M.State = 2; DuaVisual(I, false); }
		if (M.bWatch && !M.bDone && T > M.At + M.P) { M.bDone = true; if (DuaRingFor == I) { ResolveRing(M.bMasked ? 1 : 3); } }
		if (!M.bWatch && !M.bDone && T > M.At + M.P + 0.25f)
		{
			M.bDone = true;
			++DuaJudged;
			if (M.bMasked)
			{
				++DuaOk;
				const FVector At = DuaRingAt(3, true);
				ResolveRing(1, &At);
				UE_LOG(LogSofra, Log, TEXT("Dua: dogru (Maskeli'de kipirdamadi)."));
			}
			else
			{
				UE_LOG(LogSofra, Log, TEXT("Dua: kacti (%s)."), DuaMoveName(M.Move));
				DuaFault(Rule_MissedGesture, TEXT("hareketi kacirdi"));
				if (bInViolation) { return; }
			}
		}
	}
	// Girdi: sol tik = sol el, sag tik = sag el, 0.22 sn icinde ikisi = iki el; bakisi asagi cekmek = bas egme.
	const bool bL = bHoldInput[1];
	const bool bR = bHoldInput[0];
	const bool bLDown = bL && !bDuaPrev[1];
	const bool bRDown = bR && !bDuaPrev[0];
	bDuaPrev[0] = bR; bDuaPrev[1] = bL;
	if (bLDown || bRDown)
	{
		if (DuaPressAt >= 0.f && T - DuaPressAt <= 0.22f && ((DuaPressMove == 1 && bRDown) || (DuaPressMove == 2 && bLDown)))
		{
			const float At = DuaPressAt;
			DuaPressAt = -1.f;
			DuaAct(3, At);
		}
		else if (bLDown && bRDown) { DuaAct(3, T); }
		else if (DuaPressAt < 0.f) { DuaPressAt = T; DuaPressMove = bLDown ? 1 : 2; }
	}
	if (DuaPressAt >= 0.f && T - DuaPressAt > 0.22f) { const float At = DuaPressAt; DuaPressAt = -1.f; DuaAct(DuaPressMove, At); }
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		const float Pitch = PC->GetControlRotation().GetNormalized().Pitch;
		DuaPitchTop = FMath::Max(DuaPitchTop, Pitch);
		// Acik bir bas egme penceresi var mi (Yasli'nin; Maskeli'ninki taklit edilmez).
		float BowAt = -1.f;
		for (const FDuaMove& M : DuaMoves) { if (!M.bWatch && !M.bMasked && !M.bDone && M.Move == 4 && T >= M.At && T < M.At + M.P + 0.25f) { BowAt = M.At; } }
		// Bas egme penceresinde ~9 derece inis yeter (yavas insan hareketi dahil); baska zaman 14 derece
		// (el hareketinde istemeden kayan fare yanlis hareket sayilmasin).
		const float Need = BowAt >= 0.f ? 9.f : 14.f;
		if (DuaPitchTop - Pitch > Need) { DuaPitchTop = Pitch; DuaAct(4, T); }
		else if (BowAt >= 0.f && Pitch <= -25.f && T >= BowAt + 0.3f)
		{
			// Zaten tabagina bakan oyuncunun basi egiktir: ek hareket istenmez.
			UE_LOG(LogSofra, Log, TEXT("Dua: bas zaten egik (pitch %.0f), kabul."), Pitch);
			DuaPitchTop = Pitch;
			DuaAct(4, T);
		}
	}
	if (T >= DuaEndAt)
	{
		bDuaOn = false;
		if (Masked) { Masked->SetBehindElder(false); }
		PlateDoneAt = GetWorld()->GetTimeSeconds();
		UE_LOG(LogSofra, Log, TEXT("Dua: bitti (%d/%d dogru)."), DuaOk, DuaTotal);
		// Son hareketten sonra kapanis 0.3 sn: bos bekleme yok.
		UE_LOG(LogSofra, Log, TEXT("Servis suresi: dua %.1f sn, oyuncu bitirdikten sonra bekleme: 0.3 sn (son hareketten kapanisa 0.3 sn)."), GetWorld()->GetTimeSeconds() - ServiceStartTime);
		CompleteService();
	}
}

void ASofraDirector::StartRitim()
{
	// Prototip 2: izleme (bir olcu + bir sessiz olcu), sonra 16 olcu; tempo 120 -> 150, 8. olcuden kalip tak-TAK-tak, 3 sessiz olcu.
	RitBars.Reset();
	RitBeats.Reset();
	float T = 2.2f + 1.0f;
	for (int32 I = 0; I < 2; ++I)
	{
		FRitBar Bar; Bar.T = T; Bar.B = 0.5f; Bar.bWatch = true; Bar.bSilent = I == 1;
		RitBars.Add(Bar);
		T += 4.f * Bar.B;
	}
	for (int32 I = 0; I < 16; ++I)
	{
		FRitBar Bar; Bar.T = T; Bar.B = FMath::Lerp(0.5f, 60.f / 128.f, I / 15.f);
		// Kalip degisiminin ilk iki olcusu (8, 9) cezasiz: yanlis el / kacan vurus can goturmez.
		Bar.bAlt = I >= 8; Bar.bSilent = I == 4 || I == 11 || I == 14; Bar.bGrace = I == 0 || I == 8 || I == 9;
		RitBars.Add(Bar);
		T += 4.f * Bar.B;
	}
	RitEndAt = T + 0.3f;
	RitTotal = 0;
	for (int32 BI = 0; BI < RitBars.Num(); ++BI)
	{
		const FRitBar& Bar = RitBars[BI];
		for (int32 J = 0; J < 3; ++J)
		{
			FRitBeat Beat; Beat.T = Bar.T + J * Bar.B; Beat.Bar = BI;
			Beat.bStrong = Bar.bAlt ? J == 1 : J == 2;
			RitBeats.Add(Beat);
			if (!Bar.bWatch && !Bar.bSilent) { ++RitTotal; }
		}
	}
	RitClock = 0.f;
	RitHits = 0;
	bRitOn = true;
	bRitWarned = false;
	bRitWarnedHand = false;
	bRitHandUp = false;
	bRitPrev[0] = bRitPrev[1] = false;
	RitTestNext = 0;
	RitShotMask = 0;
	RitTestRelease = -1.f;
	UE_LOG(LogSofra, Log, TEXT("Ritim: basladi (16 olcu, %d vurus, %.1f sn)."), RitTotal, RitEndAt);
}

// Tur 15: sabit asimetrik vurus penceresi.
static constexpr float RitEarly = 0.12f;
static constexpr float RitLate = 0.34f;

void ASofraDirector::RitHand(bool bLeft)
{
	// Sol tik = sol el = zayif; sag tik = sag el = guclu.
	if (ASofraPlayerPawn* Pawn = GetPawn()) { Pawn->PlayHandTap(bLeft, !bLeft); }
	if (FootstepSound) { UGameplayStatics::PlaySound2D(this, FootstepSound, bLeft ? 0.3f : 0.5f, bLeft ? 1.15f : 0.8f); }
	const float T = RitClock;
	const FVector At = DuaRingAt(3, true);
	const float Tol = RitLate;
	FRitBeat* Best = nullptr;
	for (FRitBeat& Beat : RitBeats)
	{
		// Asimetrik sabit pencere: erken 0.12, gec 0.34 sn (insan tepki gecikmesi); tempoyla daralmaz.
		if (Beat.bHit || Beat.bGone || (T - Beat.T) > RitLate || (Beat.T - T) > RitEarly || RitBars[Beat.Bar].bSilent || RitBars[Beat.Bar].bWatch) { continue; }
		if (!Best || FMath::Abs(Beat.T - T) < FMath::Abs(Best->T - T)) { Best = &Beat; }
	}
	int32 BI = -1;
	for (int32 I = RitBars.Num() - 1; I >= 0; --I) { if (T + RitEarly >= RitBars[I].T) { BI = I; break; } }
	if (!Best && (BI < 0 || RitBars[BI].bWatch)) { PopRing(At, false); return; }
	FRitBar& Bar = RitBars[Best ? Best->Bar : BI];
	if (!Best && Bar.bSilent)
	{
		if (!Bar.bBad) { Bar.bBad = true; UE_LOG(LogSofra, Log, TEXT("Ritim: sessiz olcude vurdu (olcu %d)."), BI - 1); DuaFault(Rule_BrokeSilence, TEXT("Yasli susturdu ama vurdu")); }
		else { PopRing(At, false); }
		return;
	}
	if (!Best)
	{
		// Tani: en yakin vurus ve durumu.
		float Near = 99.f; int32 NI = -1;
		for (int32 I = 0; I < RitBeats.Num(); ++I) { if (FMath::Abs(RitBeats[I].T - T) < FMath::Abs(Near)) { Near = T - RitBeats[I].T; NI = I; } }
		UE_LOG(LogSofra, Log, TEXT("Ritim: bos vurus (en yakin vurus %d sapma %+.2f, vuruldu=%d gecti=%d, tol %.2f)."), NI, Near, NI >= 0 && RitBeats[NI].bHit ? 1 : 0, NI >= 0 && RitBeats[NI].bGone ? 1 : 0, Tol);
		PopRing(At, false); return;
	}
	Best->bHit = true;
	FRitBar& HB = RitBars[Best->Bar];
	const bool bOk = Best->bStrong == !bLeft;
	if (bOk)
	{
		++RitHits;
		ResolveRing(1, &At);
		UE_LOG(LogSofra, Log, TEXT("Ritim: vurus sapma %+.2f sn (%s)."), T - Best->T, Best->bStrong ? TEXT("guclu, sag") : TEXT("zayif, sol"));
	}
	else if (HB.bGrace || HB.bBad) { PopRing(At, false); }
	else
	{
		HB.bBad = true;
		UE_LOG(LogSofra, Log, TEXT("Ritim: yanlis el (%s vurusa %s el)."), Best->bStrong ? TEXT("guclu") : TEXT("zayif"), bLeft ? TEXT("sol") : TEXT("sag"));
		DuaFault(Rule_WrongHandBeat, TEXT("yanlis elle vurdu"));
	}
}

void ASofraDirector::TickRitim(float DeltaSeconds)
{
	if (!bRitOn || bFailed || bServiceDone) { return; }
	if (bInViolation || bPunishBeatActive) { bRitPrev[0] = bHoldInput[0]; bRitPrev[1] = bHoldInput[1]; return; }
	RitClock += DeltaSeconds;
	const float T = RitClock;
	ASofraGuest* Elder = FindElder();
	// Yasli'nin sus eli: sessiz olcuden 0.6 sn once kalkar, olcu bitmeden iner.
	bool bUp = false;
	for (const FRitBar& Bar : RitBars) { if (Bar.bSilent && T > Bar.T - 0.6f && T < Bar.T + 4.f * Bar.B - 0.15f) { bUp = true; } }
	if (bUp != bRitHandUp && Elder) { bRitHandUp = bUp; Elder->SetSilenceHand(bUp); }
	for (int32 BI = 0; BI < RitBars.Num(); ++BI)
	{
		FRitBar& Bar = RitBars[BI];
		if (!Bar.bLogged && T >= Bar.T)
		{
			Bar.bLogged = true;
			UE_LOG(LogSofra, Log, TEXT("Ritim: olcu %d/16 (kalip=%s, tempo=%.0f vurus/dk, sessiz=%s%s)"), Bar.bWatch ? 0 : BI - 1,
				Bar.bAlt ? TEXT("tak-TAK-tak") : TEXT("tak-tak-TAK"), 60.f / Bar.B, Bar.bSilent ? TEXT("evet") : TEXT("hayir"), Bar.bWatch ? TEXT(", izle") : TEXT(""));
		}
	}
	for (FRitBeat& Beat : RitBeats)
	{
		const FRitBar& Bar = RitBars[Beat.Bar];
		// Misafir eli vurustan 0.19 sn once kalkar (jest suresi); Yasli ayna (zayif = ekranda sol = anatomik sag).
		if (!Beat.bCued && T >= Beat.T - 0.19f)
		{
			Beat.bCued = true;
			if (!Bar.bSilent)
			{
				for (ASofraGuest* Guest : Guests)
				{
					if (!Guest) { continue; }
					if (Guest == Elder) { if (!bRitHandUp) { Guest->PlayTableTap(Beat.bStrong, Beat.bStrong); } }
					else { Guest->PlayTableTap(!Beat.bStrong, Beat.bStrong); }
				}
			}
		}
		if (!Beat.bSnd && T >= Beat.T)
		{
			Beat.bSnd = true;
			if (!Bar.bSilent && FootstepSound) { UGameplayStatics::PlaySound2D(this, FootstepSound, Beat.bStrong ? 0.55f : 0.3f, Beat.bStrong ? 0.75f : 1.1f); }
		}
		// Halka 'simdi' der: bir vurus araligi once acilir, vurus aninda kapanir (sessiz olcude de).
		// Onceki vurusun hosgorusu bitince acilir ki onceki vurus bu halkayi kapatmasin.
		if (!Bar.bWatch && !Beat.bRing && T >= Beat.T - Bar.B + 0.14f)
		{
			Beat.bRing = true;
			if (!Beat.bHit) { ShowTimingRing(DuaRingAt(3, true), Bar.B - 0.14f); }
		}
		if (!Beat.bHit && !Beat.bGone && T > Beat.T + RitLate)
		{
			Beat.bGone = true;
			FRitBar& MB = RitBars[Beat.Bar];
			if (!MB.bWatch && !MB.bSilent && ++MB.Miss >= 2 && !MB.bGrace && !MB.bBad)
			{
				MB.bBad = true;
				UE_LOG(LogSofra, Log, TEXT("Ritim: ritimden dustu (olcu %d, 2 vurus kacti)."), Beat.Bar - 1);
				DuaFault(Rule_OffBeat, TEXT("ritimden dustu"));
				if (bInViolation) { return; }
			}
		}
	}
	const bool bL = bHoldInput[1];
	const bool bR = bHoldInput[0];
	if (bL && !bRitPrev[1]) { RitHand(true); }
	if (bR && !bRitPrev[0]) { RitHand(false); }
	bRitPrev[0] = bR; bRitPrev[1] = bL;
	if (T >= RitEndAt)
	{
		bRitOn = false;
		if (Elder && bRitHandUp) { Elder->SetSilenceHand(false); bRitHandUp = false; }
		ResolveRing(3);
		PlateDoneAt = GetWorld()->GetTimeSeconds();
		UE_LOG(LogSofra, Log, TEXT("Ritim: bitti (%d/%d vurus)."), RitHits, RitTotal);
		UE_LOG(LogSofra, Log, TEXT("Servis suresi: ritim %.1f sn, oyuncu bitirdikten sonra bekleme: 0.3 sn (son vurustan kapanisa 0.3 sn)."), GetWorld()->GetTimeSeconds() - ServiceStartTime);
		CompleteService();
	}
}

void ASofraDirector::TickFlowRitim()
{
	// Akis oyuncusu: Yasli'ya bakar, dogru elle zamaninda vurur. Ilk sessiz olcude bilerek vurur (bedava uyari).
	// Ritim'den baslayan testte ayrica bir yanlis el ve bir olcu kacirma (can gider, sonra mumlar yakilir).
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ASofraGuest* Elder = FindElder();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (bRitTestAll && !bRitOn && bServiceDone && RitTestNext >= 0)
	{
		RitTestNext = -1;
		for (ASofraCandle* Candle : Candles) { if (Candle && Candle->bLifeCandle) { Candle->Relight(); } }
		UE_LOG(LogSofra, Log, TEXT("TEST ritim bitti: %d/%d vurus, can mumlari test icin yeniden yakildi."), RitHits, RitTotal);
	}
	if (!PC || !Elder || !Camera || !bRitOn || bInViolation) { SetHoldInput(false, false); SetHoldInput(false, true); return; }
	const float T = RitClock;
	PC->SetControlRotation((Elder->GetHeadLocation() - Camera->GetCameraLocation()).Rotation() + FRotator(-14.f, 0.f, 0.f));
	if (RitTestRelease >= 0.f && T >= RitTestRelease) { SetHoldInput(false, false); SetHoldInput(false, true); RitTestRelease = -1.f; }
	auto Shot = [this](int32 Bit, const TCHAR* Name) { if (!(RitShotMask & Bit)) { RitShotMask |= Bit; TestShot(Name); } };
	if (RitBars.Num() > 1 && T > RitBars[0].T + 0.5f * RitBars[0].B + 0.02f) { Shot(1, TEXT("ritim_1_izle.png")); }
	if (RitBars.Num() > 6 && T > RitBars[6].T + 0.5f) { Shot(8, TEXT("ritim_4_sus.png")); }
	if (bRitWarned) { Shot(16, TEXT("ritim_5_hata.png")); }
	while (RitTestNext >= 0 && RitTestNext < RitBeats.Num() && RitBeats[RitTestNext].T < T - 0.08f)
	{
		UE_LOG(LogSofra, Log, TEXT("TEST ritim: vurus gecti (%.2f sn gec)."), T - RitBeats[RitTestNext].T);
		++RitTestNext;
	}
	if (RitTestNext < 0 || RitTestNext >= RitBeats.Num() || RitTestRelease >= 0.f) { return; }
	const FRitBeat& Beat = RitBeats[RitTestNext];
	if (T < Beat.T - 0.05f) { return; }
	const FRitBar& Bar = RitBars[Beat.Bar];
	const int32 N = Beat.Bar - 1;
	++RitTestNext;
	if (Bar.bWatch) { return; }
	bool bLeft = !Beat.bStrong;
	if (Bar.bSilent)
	{
		if (N != 5) { return; }
		UE_LOG(LogSofra, Log, TEXT("TEST ritim: bilerek sessiz olcude vuruyor."));
	}
	else if (bRitTestAll && N == 3 && Beat.bStrong) { bLeft = true; UE_LOG(LogSofra, Log, TEXT("TEST ritim: bilerek yanlis el.")); }
	else if (bRitTestAll && N == 7) { return; }
	SetHoldInput(true, bLeft);
	RitTestRelease = T + 0.06f;
	if (!Beat.bStrong && N >= 1) { Shot(2, TEXT("ritim_2_zayif.png")); }
	if (Beat.bStrong && N >= 1) { Shot(4, TEXT("ritim_3_guclu.png")); }
}

void ASofraDirector::CompleteService()
{
	// Yanma sonrasi (bFailed) servis tamamlanmaz: yanan servis bastan oynanir, bir sonrakine gecilmez.
	if (bServiceDone || bFailed)
	{
		return;
	}
	bServiceDone = true;
	StopWarning();
	EndHint();
	// Dogru: yumusak ses, misafirler oyuncuya donup basiyla onaylar. Tabak dolu kalktiysa sessiz kapanir.
	if (RightSound && !bQuietClose)
	{
		UGameplayStatics::PlaySound2D(this, RightSound, 0.8f);
	}
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && !bQuietClose) { Guest->Nod(); }
	}
	UE_LOG(LogSofra, Log, TEXT("Servis tamam: %s (onay)"), ServiceName(Service));
	if (FpsTime > 0.0) { UE_LOG(LogSofra, Log, TEXT("FPS: %s ort=%.1f min=%.1f (%.0f sn)"), ServiceName(Service), FpsFrames / FpsTime, FpsMin, FpsTime); }
	FpsTime = FpsBucketT = 0.0; FpsFrames = FpsBucketN = 0; FpsMin = 0.f;
	GetWorldTimerManager().SetTimer(AdvanceTimer, this, &ASofraDirector::AdvanceService, AdvanceDelay, false);
}

void ASofraDirector::AdvanceService()
{
	// Yalniz tamamlanmis servisten ilerlenir; arada yanip bastan baslamissa (StartService bServiceDone'u sifirlar)
	// geciken cagri yok sayilir (Kerem'in logu: yanmadan sonra 'tuz' ardindan hemen 'kadeh').
	if (!bServiceDone || bFailed)
	{
		UE_LOG(LogSofra, Warning, TEXT("Servis ilerletme yok sayildi (%s tamamlanmadi)."), ServiceName(Service));
		return;
	}
	if (Service != ESofraService::Done)
	{
		Service = NextInPlay(Service);
	}
	// Mumlar servisler arasinda yenilenmez: can butun yemek boyunca ayni.
	StartService(false);
}

void ASofraDirector::RingBell()
{
	SetFlag(Flag_BellRung);
	if (BellSound)
	{
		UGameplayStatics::PlaySound2D(this, BellSound);
	}
	EndHint();
	// Yasli cani sol eliyle sallar.
	ASofraGuest* Ringer = FindElder();
	if (Ringer && BellActor.IsValid())
	{
		Ringer->SetHandWorld(false, BellActor->GetActorLocation() + FVector(0.f, 0.f, 12.f), 12.f, 3.5f);
		GetWorldTimerManager().SetTimer(BellHandTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (ASofraGuest* Elder = FindElder()) { Elder->ReleaseHand(false); }
		}), 1.6f, false);
	}

	// Kurallar birikir: corbadan itibaren candan sonra yasli beklenir.
	const bool bWaitElder = Service >= ESofraService::Soup;
	if (Service > ESofraService::Soup)
	{
		float ElderDelay = ElderDelayNow();
		// Yalanci misafir (servis 3-4, servis basina bir kez): yaslidan 1,5-2,5 sn ONCE baslar; ondan 1 sn once kapiya bakar.
		if ((Service == ESofraService::Masked || Service == ESofraService::Salt) && !LiarInService.Contains(static_cast<int32>(Service)))
		{
			const float Lead = Rng.FRandRange(1.5f, 2.5f);
			ElderDelay = FMath::Max(ElderDelay, Lead + 1.3f);
			GetWorldTimerManager().SetTimer(LiarTimer, this, &ASofraDirector::LiarOmen, ElderDelay - Lead - 1.f, false);
		}
		GetWorldTimerManager().SetTimer(ElderTimer, this, &ASofraDirector::ElderBegins, ElderDelay, false);
	}

	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		if (bWaitElder)
		{
			// Kimse baslamaz: herkes yasliya doner ve bekler.
			if (Guest != Elder) { Guest->SetWatchTarget(Elder); }
		}
		else
		{
			Guest->SetEating(true);
		}
	}
	if (!bWaitElder)
	{
		// Yasli beklenirken can calsa da yemek hala yasak: yandaki bakmaya devam etsin.
		StopWarning();
	}
	UE_LOG(LogSofra, Log, TEXT("Can caldi (%s, servis basindan %.1f sn sonra)."), ServiceName(Service), GetWorld()->GetTimeSeconds() - ServiceStartTime);
}

void ASofraDirector::ElderBegins()
{
	SetFlag(Flag_ElderDrank);
	UE_LOG(LogSofra, Log, TEXT("Yasli basladi (%s)."), ServiceName(Service));
	if (ASofraGuest* Elder = FindElder())
	{
		Elder->ReleaseHands();
		Elder->RestartEat(2.6f);
		Elder->SetEating(true);
	}
	StopWarning();
	EndHint();
	GetWorldTimerManager().SetTimer(FollowTimer, this, &ASofraDirector::GuestsFollowElder, 0.3f, false);
	// Servisin ozel olayi yemek surerken gelir.
	if (Service == ESofraService::Masked)
	{
		GetWorldTimerManager().SetTimer(MaskedTimer, this, &ASofraDirector::MaskedOmen, MaskedMealDelay, false);
	}
	else if (Service == ESofraService::Salt)
	{
		GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::SaltHop, SaltMealDelay, false);
	}
	else if (Service == ESofraService::Goblet)
	{
		GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::ToastBell, ToastMealDelay, false);
	}
	// Cift can: servis 4'te bir, servis 5'te iki kez yeme eli degisir. Servis 5'te ilki kadeh canindan once gelir.
	// Servis 5 kisa kalsin diye tek degisim (kadeh canindan once).
	SwapsLeft = Service == ESofraService::Salt ? 1 : (Service == ESofraService::Goblet ? 1 : 0);
	NextSwapClock = MealClock + (Service == ESofraService::Goblet ? Rng.FRandRange(2.5f, 4.5f) : MealLengthNow() * Rng.FRandRange(0.25f, 0.45f));
	// Servis 5'te (kadeh) ayri baskin yok: Maskeli karanlik turun icinde gelir (servis 60-75 sn kalsin diye).
	if (Service == ESofraService::Salt || (Service == ESofraService::Goblet && !Masked))
	{
		// Maskeli artik haber vermeden, yemek surerken rastgele bir anda yeniden gelir.
		const float RaidDelay = Rng.FRandRange(RaidDelayMin, RaidDelayMax) * MealScale;
		bRaidPending = true;
		GetWorldTimerManager().SetTimer(MaskedTimer, this, &ASofraDirector::RaidOmen, RaidDelay, false);
		UE_LOG(LogSofra, Log, TEXT("Baskin %.1f sn sonra (%s)."), RaidDelay, ServiceName(Service));
	}
	else if (Service == ESofraService::Soup && HandDemoDelay > 0.f)
	{
		// El kurali burada ogretilir: biri sol eliyle uzanir ve yakalanir.
		GetWorldTimerManager().SetTimer(HandDemoTimer, this, &ASofraDirector::HandDemoReach, HandDemoDelay, false);
	}
	UE_LOG(LogSofra, Log, TEXT("Yasli ilk lokmayi aldi (%s, servis basindan %.1f sn sonra): artik yenebilir."), ServiceName(Service), GetWorld()->GetTimeSeconds() - ServiceStartTime);
}

void ASofraDirector::GuestsFollowElder()
{
	for (ASofraGuest* Guest : Guests)
	{
		// Hep "ilk kipirdayan" yalanci olmasin: herkes yaslidan sonra kendi gecikmesiyle (toplam 0,3-1,2 sn) baslar.
		if (!Guest || Guest == Liar.Get()) { continue; }
		FTimerHandle Handle;
		TWeakObjectPtr<ASofraGuest> Weak = Guest;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Weak]()
		{
			ASofraGuest* Follower = Weak.Get();
			if (!Follower || !HasFlag(Flag_ElderDrank) || bRaid || bFailed || bServiceDone) { return; }
			// Yalanci yakalanmisken herkes ona bakmayi surdurur (LiarEnd geri alir).
			if (LiarPhase != 3) { Follower->SetWatchTarget(nullptr); }
			Follower->SetBowing(false);
			Follower->SetFrozen(false);
			Follower->SetEating(true);
		}), Rng.FRandRange(0.01f, 0.9f), false);
	}
}

// Yalanci misafir: kurali bilerek, dogru andan once bozar. LiarQuiet sn kimse karismaz (ornek alan oyuncu
// kendi ihlalini yer); sonra sert ses, herkes ona doner, eli geri ceker. Sonraki baskinda Maskeli onu goturur.

void ASofraDirector::LiarOmen()
{
	if (bFailed || bServiceDone || bInViolation || bRaid || HasFlag(Flag_ElderDrank))
	{
		return;
	}
	// Oyuncunun gorebilecegi biri (karsi-yan): iki komsu ve yasli olmaz.
	TArray<ASofraGuest*> Pool;
	ASofraGuest* Elder = FindElder();
	for (int32 Index = 1; Index < Seating.Num() - 1; ++Index)
	{
		ASofraGuest* Guest = Seating[Index].Get();
		if (Guest && Guest != Elder && !Guest->IsHidden()) { Pool.Add(Guest); }
	}
	if (Pool.Num() == 0)
	{
		return;
	}
	ASofraGuest* Pick = Marked.IsValid() && Pool.Contains(Marked.Get()) ? Marked.Get() : Pool[Rng.RandRange(0, Pool.Num() - 1)];
	Liar = Pick;
	LiarPhase = 1;
	// Belli belirsiz isaret: herkes yasliya bakarken o kapiya bakar.
	Pick->SetWatchTarget(Masked, 3.f, 140.f);
	GetWorldTimerManager().SetTimer(LiarTimer, this, &ASofraDirector::LiarBreaks, 1.f, false);
	UE_LOG(LogSofra, Log, TEXT("Yalanci isareti: %s kapiya bakti."), *Pick->GetName());
}

void ASofraDirector::LiarBreaks()
{
	ASofraGuest* Guest = Liar.Get();
	if (!Guest || bFailed || bServiceDone)
	{
		LiarPhase = 0;
		Liar.Reset();
		return;
	}
	if (Service == ESofraService::Goblet)
	{
		// Baskinda: Maskeli icerideyken basini kaldirir ve yemeye uzanir. Cezasi Maskeli'nin kendisi (TickTake).
		if (!bRaid || Victim.Get() != Guest) { LiarPhase = 0; Liar.Reset(); return; }
		LiarPhase = 2;
		LiarRule = Rule_MovedWhileMasked;
		TakePhase = FMath::Max(TakePhase, 1);
		Guest->SetBowing(false);
		Guest->SetWatchTarget(Masked, 9.f);
		Guest->RestartEat(1.6f);
		Guest->SetEating(true);
	}
	else
	{
		if (bRaid || HasFlag(Flag_ElderDrank)) { RestoreWatch(Guest); LiarPhase = 0; Liar.Reset(); return; }
		LiarPhase = 2;
		// Servis 3: yasli baslamadan yer. Servis 4: ustelik yanlis (sol) elle.
		LiarRule = Service == ESofraService::Salt ? Rule_WrongHand : Rule_ElderFirst;
		Guest->SetWatchTarget(nullptr);
		Guest->SetEatLeft(Service == ESofraService::Salt);
		Guest->RestartEat(2.4f);
		Guest->SetEating(true);
		GetWorldTimerManager().SetTimer(LiarTimer, this, &ASofraDirector::LiarCaught, LiarQuiet, false);
	}
	LiarInService.Add(static_cast<int32>(Service));
	UE_LOG(LogSofra, Log, TEXT("Yalanci: %s %s"), *Guest->GetName(), *LiarRule.ToString());
}

void ASofraDirector::LiarCaught()
{
	ASofraGuest* Offender = Liar.Get();
	if (!Offender || bFailed || bServiceDone)
	{
		LiarPhase = 0;
		return;
	}
	if (bInViolation || bRaid)
	{
		// Oyuncunun kendi ihlali ya da baskin surerken beklenir.
		GetWorldTimerManager().SetTimer(LiarTimer, this, &ASofraDirector::LiarCaught, 0.6f, false);
		return;
	}
	LiarPhase = 3;
	if (bLiarMark) { Marked = Offender; }
	// Ceza dili ayni: sert ses, herkes ona doner, yasli eliyle gosterir; o oldugu gibi donar.
	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != Offender) { Guest->SetWatchTarget(Offender, 16.f); GlanceToward(Guest, Offender); }
	}
	Offender->SetFrozen(true);
	if (Elder) { Elder->SetHandWorld(false, Offender->GetActorLocation() + FVector(0.f, 0.f, 110.f), 9.f); }
	if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.7f, 0.9f); }
	LiarCaughtAt = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().SetTimer(LiarTimer, this, &ASofraDirector::LiarEnd, 2.2f, false);
	if (bLiarMark) { UE_LOG(LogSofra, Log, TEXT("Yalanci yakalandi (%s): herkes ona dondu; siradaki baskinda goturulecek."), *Offender->GetName()); }
	else { UE_LOG(LogSofra, Log, TEXT("El degisimi: %s eski eliyle surdurdu, azarlandi."), *Offender->GetName()); }
}

void ASofraDirector::LiarEnd()
{
	// Elini geri ceker, basi onde bekler (Maskeli gelene kadar); digerleri isine doner.
	if (ASofraGuest* Offender = Liar.Get())
	{
		Offender->SetFrozen(false);
		Offender->SetEatLeft(bEatLeftNow);
		if (bLiarMark)
		{
			Offender->SetEating(false);
			Offender->ReleaseHands();
			Offender->SetBowing(true);
		}
	}
	const bool bScoldOnly = !bLiarMark;
	bLiarMark = true;
	if (ASofraGuest* Elder = FindElder()) { Elder->ReleaseHand(false); }
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != WarningGuest.Get() && (bScoldOnly || Guest != Liar.Get())) { RestoreWatch(Guest); }
	}
	Liar.Reset();
	LiarPhase = 0;
	LiarCaughtAt = 0.f;
}

// Corbada kurali once bir misafir bozar: oyuncu ne olacagini baskasinin basina gelirken gorur.

// Cift can: yemek surerken can hizli iki kez calar, yeme eli degisir (sag <-> sol). Kadeh de obur ele gecer.
// Yasli hemen, digerleri 0,5-1 sn icinde obur eliyle surdurur. Oyuncuya SwapGrace sn musamaha.

bool ASofraDirector::CanSwapNow() const
{
	if (SwapsLeft <= 0 || bFailed || bServiceDone || bInViolation || bRaid || bElderFinished || bIntro)
	{
		return false;
	}
	if (!HasFlag(Flag_ElderDrank) || LiarPhase != 0 || Held.IsValid() || bSaltOffering || bGobletHands || BitesLeft < 2)
	{
		return false;
	}
	const bool bSecondOfGoblet = Service == ESofraService::Goblet && SwapsLeft == 1;
	// Servis 5'in ikincisi kadeh dokuldukten ve karanlik tur bittikten sonra gelir.
	if (bSecondOfGoblet && (!bDutyDone || !bDarkDone))
	{
		return false;
	}
	if (GetWorld()->GetTimeSeconds() - SwapAt < 6.f)
	{
		return false;
	}
	// Vakti gelince; oyuncu hizli yiyorsa tabakta iki lokma kalinca.
	return MealClock >= NextSwapClock || (BitesLeft <= 2 && !bSecondOfGoblet);
}

void ASofraDirector::DoubleBell()
{
	bEatLeftNow = !bEatLeftNow;
	// El degisti: degisimden sonraki ilk yanlis el yeniden uyari (can gitmez).
	bHandWarned = false;
	SwapAt = GetWorld()->GetTimeSeconds();
	--SwapsLeft;
	NextSwapClock = 1.e9f;
	if (BellSound)
	{
		// Kadeh canindan ayirt edilsin: daha ince ve cok daha hizli iki vurus.
		UGameplayStatics::PlaySound2D(this, BellSound, 1.f, 1.35f);
		FTimerHandle Second;
		GetWorldTimerManager().SetTimer(Second, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			UGameplayStatics::PlaySound2D(this, BellSound, 1.f, 1.35f);
		}), 0.17f, false);
	}
	ASofraGuest* Elder = FindElder();
	// Ogretici (ilk cift can ve servis 4): gorunen bir misafir eski eliyle surdurur, azarlanir.
	ASofraGuest* Offender = nullptr;
	if (!bSwapTaught || Service == ESofraService::Salt)
	{
		TArray<ASofraGuest*> Pool;
		for (int32 Index = 1; Index < Seating.Num() - 1; ++Index)
		{
			ASofraGuest* Guest = Seating[Index].Get();
			if (Guest && Guest != Elder && Guest != Marked.Get() && !Guest->IsHidden()) { Pool.Add(Guest); }
		}
		if (Pool.Num() > 0) { Offender = Pool[Rng.RandRange(0, Pool.Num() - 1)]; }
	}
	bSwapTaught = true;
	const bool bLeft = bEatLeftNow;
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest || Guest == Offender) { continue; }
		FTimerHandle Handle;
		TWeakObjectPtr<ASofraGuest> Weak = Guest;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Weak, bLeft]()
		{
			if (ASofraGuest* Follower = Weak.Get()) { if (bEatLeftNow == bLeft && !bFailed) { Follower->SetEatLeft(bLeft); } }
		}), Guest == Elder ? 0.3f : Rng.FRandRange(0.5f, 1.f), false);
	}
	if (Offender)
	{
		Liar = Offender;
		LiarPhase = 2;
		LiarRule = Rule_WrongHand;
		bLiarMark = false;
		GetWorldTimerManager().SetTimer(LiarTimer, this, &ASofraDirector::LiarCaught, SwapGrace + 0.3f, false);
	}
	UE_LOG(LogSofra, Log, TEXT("Cift can: yeme eli = %s (kalan %d, eski elle surduren: %s)"), bEatLeftNow ? TEXT("sol") : TEXT("sag"), SwapsLeft, *GetNameSafe(Offender));
}

// Final: yemek bitti. Herkes oyuncuya doner, yasli bir misafir maskesini masanin ustunden oyuncunun tabagina iter.
// Oyuncu maskeye bakip tusu basili tutarsa maske yuze gelir; almazsa Maskeli gelir ve sahne bastan baslar.

void ASofraDirector::FinalSet(int32 Phase)
{
	FinalPhase = Phase;
	FinalTime = 0.f;
}

void ASofraDirector::StartFinal()
{
	FinalSet(1);
	FinalHold = 0.f;
	MaskOn = 0.f;
	bFinalLooking = false;
	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		// Eller masaya iner, baslar oyuncuya doner.
		if (Guest) { Guest->SetEating(false); Guest->ReleaseHands(); Guest->SetBowing(false); Guest->SetStaring(true); }
	}
	// Muzik kisilir.
	if (MusicComponent) { MusicComponent->SetVolumeMultiplier(0.22f); }
	// Maske yaslinin onunden oyuncunun tabagina kayar. Tabak: son servisin yemeginin yeri.
	FinalFrom = GuestTableSpot(Elder) - (Elder ? Elder->GetActorRightVector() * 22.f : FVector::ZeroVector);
	FinalTo = SaltOfferSpot + GetSeat().GetRotation().GetRightVector() * 32.f - GetSeat().GetRotation().GetForwardVector() * 22.f;
	for (ASofraInteractable* Item : Interactables)
	{
		const FTransform* HomeTransform = Item && Item->Service == ESofraService::Goblet && !Item->bCarry ? Home.Find(Item) : nullptr;
		if (HomeTransform) { FinalTo = FVector(HomeTransform->GetLocation().X, HomeTransform->GetLocation().Y, FinalTo.Z); break; }
	}
	FinalFrom.Z = FinalTo.Z = SaltOfferSpot.Z + 3.f;
	AActor* Mask = FinalMask.Get();
	if (!Mask)
	{
		Mask = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity);
		USceneComponent* Root = NewObject<USceneComponent>(Mask, TEXT("Root"));
		Mask->SetRootComponent(Root);
		Root->RegisterComponent();
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Mask, TEXT("Mask"));
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->RegisterComponent();
		// Yuzu yukari bakar; model yuklenemezse duz kutu.
		if (!SofraModels::Fit(Mesh, TEXT("Maske_Misafir"), SofraModels::EFit::Longest, 24.f, FRotator(90.f, 0.f, 0.f), FVector::ZeroVector, true))
		{
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetWorldScale3D(FVector(0.2f, 0.16f, 0.03f));
			UE_LOG(LogSofra, Warning, TEXT("Final: maske modeli yuklenemedi, duz kutu kullaniliyor."));
		}
		// Mumlar maskenin arkasinda kalir: oyuncuya bakan yuzu secilsin diye ustunde kisik, golgesiz bir isik.
		UPointLightComponent* Glow = NewObject<UPointLightComponent>(Mask, TEXT("Glow"));
		Glow->SetupAttachment(Root);
		Glow->SetMobility(EComponentMobility::Movable);
		Glow->SetRelativeLocation(FVector(22.f, 0.f, 26.f));
		Glow->SetIntensityUnits(ELightUnits::Candelas);
		Glow->SetIntensity(2.2f);
		Glow->SetAttenuationRadius(75.f);
		Glow->SetLightColor(FLinearColor(1.f, 0.78f, 0.52f));
		Glow->SetCastShadows(false);
		Glow->RegisterComponent();
		UE_LOG(LogSofra, Log, TEXT("Final maskesi: yuz yonu (%s), ust yonu (%s)"), *Mesh->GetForwardVector().ToCompactString(), *Mesh->GetUpVector().ToCompactString());
		FinalMask = Mask;
	}
	Mask->SetActorHiddenInGame(false);
	Mask->SetActorLocationAndRotation(FinalFrom, FRotator(0.f, GetSeat().Rotator().Yaw + 180.f, 0.f));
	UE_LOG(LogSofra, Log, TEXT("Final: herkes oyuncuya dondu, yasli maskeyi itiyor (%d misafir kaldi)."), Guests.Num());
}

void ASofraDirector::TickFinal(float DeltaSeconds)
{
	if (FinalPhase == 0 || Service != ESofraService::Done || bIntro)
	{
		MaskOn = 0.f;
		return;
	}
	FinalTime += DeltaSeconds;
	AActor* Mask = FinalMask.Get();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	ASofraGuest* Elder = FindElder();
	if (FinalPhase == 1)
	{
		// 1,2 sn bakis, sonra 2,5 sn kayar. Yaslinin eli maskeyi iter, sonra geri cekilir.
		const float Alpha = FMath::Clamp((FinalTime - 1.2f) / 2.5f, 0.f, 1.f);
		const FVector At = FMath::Lerp(FinalFrom, FinalTo, FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.2f));
		if (Mask) { Mask->SetActorLocation(At); }
		if (Elder)
		{
			if (Alpha < 0.3f) { Elder->SetHandWorld(false, At + FVector(0.f, 0.f, 3.f), 10.f); }
			else { Elder->ReleaseHand(false); }
		}
		if (Alpha >= 1.f)
		{
			FinalSet(2);
			UE_LOG(LogSofra, Log, TEXT("Final: maske tabakta, %.0f sn bekleniyor."), FinalWait);
		}
		return;
	}
	if (FinalPhase == 2 && Camera)
	{
		const FVector Eye = Camera->GetCameraLocation();
		const FVector Fwd = Camera->GetCameraRotation().Vector();
		// Kaldirilmamis maskeye (tabaga) bakiliyor mu: 13 derece.
		bFinalLooking = FVector::DotProduct(Fwd, (FinalTo - Eye).GetSafeNormal()) > 0.974f;
		const bool bDown = bHoldInput[0] || bHoldInput[1];
		// Basili tutuldukca maske yuze yukselir; birakilirsa tabaga iner.
		const bool bLift = bDown && (bFinalLooking || FinalHold > 0.f);
		FinalHold = FMath::Clamp(FinalHold + (bLift ? DeltaSeconds : -2.f * DeltaSeconds), 0.f, FinalHoldNeed);
		const float Lift = FMath::InterpEaseIn(0.f, 1.f, FinalHold / FinalHoldNeed, 2.f);
		if (Mask) { Mask->SetActorLocation(FMath::Lerp(FinalTo, Eye + Fwd * 16.f - FVector(0.f, 0.f, 2.f), Lift)); }
		MaskOn = Lift * 0.55f;
		if (FinalHold >= FinalHoldNeed)
		{
			FinalSet(3);
			bFinalLooking = false;
			if (Mask) { Mask->SetActorHiddenInGame(true); }
			if (RightSound) { UGameplayStatics::PlaySound2D(this, RightSound, 0.8f, 0.7f); }
			UE_LOG(LogSofra, Log, TEXT("Final: maske takildi"));
		}
		else if (FinalTime >= FinalWait && FinalHold <= 0.f)
		{
			FinalSet(4);
			bFinalLooking = false;
			if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.7f, 0.8f); }
			if (Masked)
			{
				Masked->ResetWalk();
				Masked->WalkSpeed = RaidWalkSpeed;
				Masked->PauseSeconds = RaidNeckPause;
				Masked->SetLit(true);
				Masked->BeginWalk();
				StepTime = 0.f;
				StartHeartbeat();
			}
			UE_LOG(LogSofra, Log, TEXT("Final: reddedildi"));
		}
		return;
	}
	TickFinalEnd(DeltaSeconds);
}

// Karanlik tur: mumlar neredeyse soner, sofra siluet kalir. Kurallar gecerli. Karanlikta bir baskin olur:
// oyuncu onu ayak sesinden, kalp atisindan ve egilen misafirlerin siluetinden anlar. Isik donunce bir sandalye daha bos.
void ASofraDirector::TickDark(float DeltaSeconds)
{
	if (DarkPhase == 0) { return; }
	DarkClock += DeltaSeconds;
	const float Now = GetWorld()->GetTimeSeconds();
	float TableDim = 1.f;
	if (DarkPhase == 1)
	{
		// Haberci: ruzgar girmis gibi alevler 1,5 sn titrer.
		TableDim = 0.62f + 0.3f * FMath::Sin(Now * 23.f) * FMath::Sin(Now * 9.1f);
		if (DarkClock >= 1.5f)
		{
			DarkPhase = 2;
			DarkClock = 0.f;
			bDarkRaid = false;
			if (SnuffSound) { UGameplayStatics::PlaySound2D(this, SnuffSound, 1.f, 0.8f); }
			UE_LOG(LogSofra, Log, TEXT("Karanlik tur basladi: mumlar kisildi (isik %%%.0f), en az %.0f sn."), DarkLight * 100.f, DarkMin);
		}
	}
	else if (DarkPhase == 2)
	{
		DarkLevel = FMath::FInterpConstantTo(DarkLevel, DarkLight, DeltaSeconds, 2.4f);
		TableDim = DarkLevel;
		if (!bDarkRaid && DarkClock >= DarkRaidAfter && !bRaid && !bInViolation && !bFailed && !bServiceDone)
		{
			// Bu baskinda da bir misafir goturulur (servisin ilk baskinindan ayri sayilir, bkz. PickVictim).
			bDarkRaid = true;
			UE_LOG(LogSofra, Log, TEXT("Karanlik tur: baskin (karanlik basladiktan %.1f sn sonra)."), DarkClock);
			RaidOmen();
		}
		if (bDarkRaid && !bRaid && !GetWorldTimerManager().IsTimerActive(MaskedTimer) && DarkClock >= DarkMin)
		{
			DarkPhase = 3;
			DarkClock = 0.f;
			UE_LOG(LogSofra, Log, TEXT("Karanlik tur bitti: mumlar yeniden yaniyor, sofrada %d misafir."), Guests.Num());
		}
	}
	else
	{
		DarkLevel = FMath::FInterpConstantTo(DarkLevel, 1.f, DeltaSeconds, 1.1f);
		TableDim = DarkLevel;
		if (DarkLevel >= 0.999f)
		{
			DarkPhase = 0;
			DarkLevel = 1.f;
			bDarkDone = true;
			ResetCandleDim();
			return;
		}
	}
	// Can mumlari yanik kalir ama onlar da kisik.
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle) { Candle->SetDim(Candle->bLifeCandle ? FMath::Min(1.f, TableDim * 2.2f) : TableDim); }
	}
}

void ASofraDirector::TickFinalEnd(float DeltaSeconds)
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	switch (FinalPhase)
	{
	case 3: // maske yuzde: goz deliklerinden sofra gorunur, sonra ilk kart
		MaskOn = FMath::FInterpConstantTo(MaskOn, 1.f, DeltaSeconds, 1.2f);
		if (FinalTime > 1.6f)
		{
			ShowCard(TEXT("final1"), TEXT("Art\u0131k kurallar\u0131 biliyorsun."), FString(), 2.5f, 0.5f);
			FinalSet(6);
		}
		break;
	case 6:
		MaskOn = 1.f;
		if (FinalTime > 3.6f)
		{
			ShowCard(TEXT("final2"), TEXT("Yeni misafir geliyor. Ona s\u00F6yleme."), FString(), 4.f, 0.3f);
			FinalSet(7);
		}
		break;
	case 7:
		if (FinalTime > 4.9f)
		{
			if (!bIsAutoRun && !bEndMirrorDone)
			{
				StartEndingMirror();
				FinalSet(9);
				break;
			}
			// Final kartlarindan sonra jenerik karti: normal oyunda ~8 sn (sonra acilis ekrani), otomatik kosuda 1 sn (basa sarar).
			const float CreditsDur = bIsAutoRun ? 1.f : 8.f;
			const FString CreditsSub = TEXT("Kerem \u00B7 kod      H\u00FCseyin \u00B7 sahne ve \u0131\u015F\u0131k      Enes \u00B7 animasyon\nEfe \u00B7 modelleme      Serhat \u00B7 ses      Alp \u00B7 aray\u00FCz");
			ShowCard(TEXT("jenerik"), TEXT("SOFRA"), CreditsSub, CreditsDur, 0.3f);
			UE_LOG(LogSofra, Log, TEXT("Jenerik: gosterildi"));
			bCredits = true;
			CreditsStart = GetWorld()->GetTimeSeconds();
			if (!bIsAutoRun) { SyncMenuCursor(); }
			FinalSet(8);
		}
		break;
	case 9:
		TickEndingMirror(DeltaSeconds);
		break;
	case 8:
		// Oyun sonu ekrani: normal oyunda 'Ana menu' dugmesi (ya da herhangi bir tus) bekler.
		if (bIsAutoRun && FinalTime > 1.6f)
		{
			EndCredits();
		}
		break;
	case 4: // reddedildi: Maskeli enseye gelir
	{
		const float Distance = Masked && Camera ? FVector::Dist2D(Masked->GetActorLocation(), Camera->GetCameraLocation()) : 0.f;
		DreadTarget = FMath::Clamp(1.f - (Distance - 90.f) / 600.f, 0.f, 1.f);
		if (HeartComponent) { HeartComponent->SetVolumeMultiplier(0.15f + 0.85f * DreadTarget); }
		if (FootstepSound && Masked && Masked->IsMoving())
		{
			bool bPlayStep = false;
			if (Masked->HasSkeletalBody())
			{
				bPlayStep = Masked->ConsumeFootPlant();
			}
			else
			{
				StepTime -= DeltaSeconds;
				if (StepTime <= 0.f)
				{
					StepTime = StepInterval * 110.f / FMath::Max(Masked->WalkSpeed, 60.f);
					bPlayStep = true;
				}
			}
			if (bPlayStep)
			{
				UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, Masked->GetActorLocation(), FRotator::ZeroRotator, 1.f, 1.f, 0.f, StepAttenuation);
			}
		}
		if (!Masked || Masked->IsReaching() || Masked->IsFinished() || FinalTime > 25.f)
		{
			if (BreathSound && Masked) { UGameplayStatics::PlaySoundAtLocation(this, BreathSound, Masked->GetGazePoint(), FRotator::ZeroRotator, 1.f, 1.f, 0.f, StepAttenuation); }
			ShowCard(TEXT("final-red"), TEXT("Sofradan kald\u0131r\u0131ld\u0131n."), FString(), 2.2f, 1.6f);
			FinalSet(5);
		}
		break;
	}
	case 5: // kart bitti: final sahnesi bastan
		DreadTarget = 1.f;
		if (FinalTime > 4.6f)
		{
			if (Masked) { Masked->ResetWalk(); }
			StopHeartbeat();
			DreadTarget = 0.f;
			StartService(false);
		}
		break;
	default:
		break;
	}
}

ASofraGuest* ASofraDirector::FindImpatient() const
{
	TArray<ASofraGuest*> Others;
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest || Guest->bElder) { continue; }
		if (Guest->bImpatient) { return Guest; }
		Others.Add(Guest);
	}
	// Isaretli yoksa: oyuncuya ucuncu en yakin misafir (yandaki degil, goz onunde oturan).
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector From = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	Others.Sort([From](const ASofraGuest& A, const ASofraGuest& B)
	{
		return FVector::DistSquared2D(A.GetActorLocation(), From) < FVector::DistSquared2D(B.GetActorLocation(), From);
	});
	return Others.Num() > 0 ? Others[FMath::Min(2, Others.Num() - 1)] : nullptr;
}

void ASofraDirector::SoupDemoReach()
{
	if (bFailed || bServiceDone || HasFlag(Flag_ElderDrank))
	{
		return;
	}
	ASofraGuest* Guest = FindImpatient();
	if (!Guest)
	{
		return;
	}
	DemoGuest = Guest;
	Guest->SetWatchTarget(nullptr);
	// Kasik once kaseye, sonra agza: tam agza gotururken yakalanir.
	Guest->RestartEat(2.4f);
	Guest->SetEating(true);
	GetWorldTimerManager().SetTimer(DemoTimer, this, &ASofraDirector::SoupDemoCaught, 1.7f, false);
	UE_LOG(LogSofra, Log, TEXT("Sabirsiz misafir kasesine uzandi."));
}

void ASofraDirector::SoupDemoCaught()
{
	ASofraGuest* Offender = DemoGuest.Get();
	if (!Offender || bFailed)
	{
		return;
	}
	SetFlag(Flag_SoupDemo);
	StopMusic();

	// Herkes (yasli dahil) ona doner; o kasik agzinda donup kalir. Yasli eliyle onu gosterir.
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != Offender) { Guest->SetWatchTarget(Offender, 16.f); GlanceToward(Guest, Offender); }
	}
	Offender->SetFrozen(true);
	if (ASofraGuest* Elder = FindElder())
	{
		Elder->SetHandWorld(true, Offender->GetActorLocation() + FVector(0.f, 0.f, 110.f), 9.f);
	}
	if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.55f); }

	// Ona en yakin ortam mumu soner: kural bozulunca mum soner, oyuncu bunu baskasinda gorsun.
	ASofraCandle* Nearest = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	for (ASofraCandle* Candle : Candles)
	{
		if (!Candle || Candle->bLifeCandle || !Candle->IsLit()) { continue; }
		const float Distance = FVector::DistSquared2D(Candle->GetActorLocation(), Offender->GetActorLocation());
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Candle;
		}
	}
	if (Nearest)
	{
		Nearest->Extinguish();
		if (SnuffSound) { UGameplayStatics::PlaySound2D(this, SnuffSound); }
		// Sonen muma bak: kural bozulunca ne oldugunu gor. Kisa tutulur, yakalanan misafir de oradadir.
		ASofraPlayerPawn* Pawn = GetPawn();
		if (Pawn && Nearest->Flame)
		{
			Pawn->FocusOn(Nearest->Flame->GetComponentLocation(), 0.6f + Pawn->CandleFocusTurnTime, Pawn->CandleFocusTurnTime);
		}
	}

	GetWorldTimerManager().SetTimer(DemoTimer, this, &ASofraDirector::SoupDemoEnd, 2.8f, false);
	UE_LOG(LogSofra, Log, TEXT("Sabirsiz misafir yakalandi: herkes ona dondu, bir mum sondu."));
}

void ASofraDirector::SoupDemoEnd()
{
	if (bFailed)
	{
		return;
	}
	if (!bInViolation)
	{
		StartMusic();
	}
	// Yakalanan kasigi birakir, ellerini kucagina ceker, basi onde kalir.
	if (ASofraGuest* Offender = DemoGuest.Get())
	{
		Offender->SetFrozen(false);
		Offender->SetEating(false);
		Offender->SetBowing(true);
	}
	if (ASofraGuest* Elder = FindElder())
	{
		Elder->ReleaseHand(true);
	}
	if (HasFlag(Flag_ElderDrank))
	{
		return;
	}
	// Herkes yeniden yasliyi bekler; yakalanan basi onde kalir.
	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != Elder && Guest != DemoGuest.Get()) { Guest->SetWatchTarget(Elder); }
	}
	if (Elder) { Elder->SetWatchTarget(nullptr); }
}

void ASofraDirector::HandDemoReach()
{
	if (bFailed || bServiceDone)
	{
		return;
	}
	if (bInViolation || bRaid)
	{
		GetWorldTimerManager().SetTimer(HandDemoTimer, this, &ASofraDirector::HandDemoReach, 1.f, false);
		return;
	}
	// Oyuncunun gorebilecegi biri: iki komsu, yasli ve az once yakalanan sabirsiz olmaz.
	ASofraGuest* Pick = nullptr;
	ASofraGuest* Elder = FindElder();
	for (int32 Index = 1; Index < Seating.Num() - 1 && !Pick; ++Index)
	{
		ASofraGuest* Guest = Seating[Index].Get();
		if (Guest && Guest != Elder && Guest != DemoGuest.Get() && !Guest->IsHidden()) { Pick = Guest; }
	}
	if (!Pick)
	{
		return;
	}
	HandDemoGuest = Pick;
	// Kasigi birakir, SOL eliyle kaseye uzanir.
	Pick->SetEating(false);
	Pick->SetHandWorld(false, GuestTableSpot(Pick) - Pick->GetActorRightVector() * 22.f + FVector(0.f, 0.f, 9.f), 7.f);
	GetWorldTimerManager().SetTimer(HandDemoTimer, this, &ASofraDirector::HandDemoCaught, 0.9f, false);
	UE_LOG(LogSofra, Log, TEXT("Bir misafir sol eliyle kaseye uzandi."));
}

void ASofraDirector::HandDemoCaught()
{
	ASofraGuest* Offender = HandDemoGuest.Get();
	if (!Offender || bFailed)
	{
		return;
	}
	// Ceza dili ayni: sert ses, herkes ona doner, yasli eliyle gosterir.
	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != Offender) { Guest->SetWatchTarget(Offender, 16.f); GlanceToward(Guest, Offender); }
	}
	if (Elder) { Elder->SetHandWorld(false, Offender->GetActorLocation() + FVector(0.f, 0.f, 110.f), 9.f); }
	if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.55f); }
	HandDemoCaughtAt = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().SetTimer(HandDemoTimer, this, &ASofraDirector::HandDemoEnd, 2.f, false);
	UE_LOG(LogSofra, Log, TEXT("Sol elle uzanan misafir yakalandi: herkes ona dondu."));
}

void ASofraDirector::HandDemoEnd()
{
	// Elini geri ceker, sag eliyle yemeye doner; digerleri isine bakar.
	if (ASofraGuest* Offender = HandDemoGuest.Get())
	{
		Offender->ReleaseHand(false);
		if (!bRaid && !bServiceDone) { Offender->SetEating(true); }
	}
	if (ASofraGuest* Elder = FindElder()) { Elder->ReleaseHand(false); }
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != WarningGuest.Get()) { RestoreWatch(Guest); }
	}
	HandDemoGuest.Reset();
	HandDemoCaughtAt = 0.f;
}

void ASofraDirector::ApplyServiceProps()
{
	const FName Current = ServiceTag(Service);
	for (AActor* Prop : ServiceProps)
	{
		if (Prop) { Prop->SetActorHiddenInGame(Current.IsNone() || !Prop->ActorHasTag(Current)); }
	}
}

void ASofraDirector::ResetCandleDim()
{
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle) { Candle->SetDim(1.f); }
	}
}

void ASofraDirector::StartHeartbeat()
{
	if (!HeartbeatSound)
	{
		return;
	}
	if (!HeartComponent)
	{
		HeartComponent = UGameplayStatics::SpawnSound2D(this, HeartbeatSound, 0.15f, 1.f, 0.f, nullptr, false, false);
	}
	else if (!HeartComponent->IsPlaying())
	{
		HeartComponent->Play();
	}
}

void ASofraDirector::StopHeartbeat()
{
	if (HeartComponent && HeartComponent->IsPlaying())
	{
		HeartComponent->FadeOut(1.2f, 0.f);
	}
}

void ASofraDirector::MaskedOmen()
{
	// Iki yandaki misafir oyuncuya doner: "simdi bana bak". Ardindan herkes basini eger.
	for (ASofraGuest* Guest : { Seating.Num() > 0 ? Seating[0].Get() : nullptr, Seating.Num() > 1 ? Seating.Last().Get() : nullptr })
	{
		if (Guest) { Guest->SetStaring(true); }
	}
	// Muzik agirlasir: bir sey geliyor.
	bRaid = true;
	bTutorialRaid = true;
	SetMusicPitch(0.72f);
	GetWorldTimerManager().SetTimer(MaskedTimer, this, &ASofraDirector::GuestsBow, MaskedOmenLead, false);
	UE_LOG(LogSofra, Log, TEXT("Yandaki misafirler oyuncuya dondu."));
}

void ASofraDirector::GuestsBow()
{
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			// Ellerindekini birakip basini egerler.
			Guest->SetStaring(false);
			Guest->SetEating(false);
			Guest->ReleaseHands();
			Guest->SetBowing(true);
		}
	}
	SetFlag(Flag_Bowed);
	SetMusicPitch(0.72f);
	GetWorldTimerManager().SetTimer(MaskedTimer, this, &ASofraDirector::MaskedEnters, bTutorialRaid ? MaskedEnterDelay : RaidOmenLead, false);
	UE_LOG(LogSofra, Log, TEXT("Misafirler basini egdi."));
}

void ASofraDirector::MaskedEnters()
{
	if (!Masked)
	{
		// Haritada maskeli yoksa servis takilmasin.
		UE_LOG(LogSofra, Warning, TEXT("Haritada maskeli yok: baskin atlaniyor."));
		EndRaid();
		return;
	}
	if (!bTutorialRaid)
	{
		// Kisa baskin: hizli yurur, ensede az bekler.
		Masked->ResetWalk();
		Masked->WalkSpeed = RaidWalkSpeed;
		Masked->PauseSeconds = RaidNeckPause;
	}
	// Kenar/yuz isigi: karanlik turda kapali (orada gorunmemesi tasarim).
	Masked->SetLit(DarkPhase != 2);
	UE_LOG(LogSofra, Log, TEXT("Maskeli kenar isigi: %s."), DarkPhase != 2 ? TEXT("acik") : TEXT("kapali (karanlik tur)"));
	EyePhase = 0;
	EyeDemoPhase = bTutorialRaid ? 0 : 2;
	Masked->ShowCloseFace(false);
	Masked->BeginWalk();
	PickVictim();
	// Yalanci (servis 5): goturulecek misafir, Maskeli girdikten az sonra basini kaldirip yemeye uzanir.
	if (!bTutorialRaid && Service == ESofraService::Goblet && Victim.IsValid() && !LiarInService.Contains(static_cast<int32>(Service)))
	{
		Liar = Victim;
		LiarPhase = 1;
		bLiarMark = true;
		GetWorldTimerManager().SetTimer(LiarTimer, this, &ASofraDirector::LiarBreaks, 0.8f, false);
	}
	StepTime = 0.f;
	LookTime = 0.f;
	StartHeartbeat();
	UE_LOG(LogSofra, Log, TEXT("Maskeli iceri girdi."));
}

void ASofraDirector::TickMasked(float DeltaSeconds)
{
	if (!Masked || !bRaid || bFailed || bServiceDone)
	{
		return;
	}

	if (Masked->IsFinished())
	{
		EndRaid();
		return;
	}

	if (!Masked->IsWalking())
	{
		return;
	}

	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera)
	{
		return;
	}
	const FVector MaskedLocation = Masked->GetActorLocation();
	const float Distance = FVector::Dist2D(MaskedLocation, Camera->GetCameraLocation());
	float Yaw = 0.f;
	float Pitch = 0.f;
	GetAim(Yaw, Pitch);
	// Ogretme bakisi: kamerayi oyun cevirdi; bitince bakis kendiliginden yeniden asagi iner.
	ASofraPlayerPawn* TeachPawn = GetPawn();
	if (TeachPhase == 1 && TeachPawn && !TeachPawn->IsFocusing())
	{
		TeachPhase = 2;
		if (Pitch > HeadDownPitch - 2.f)
		{
			TeachPawn->FocusOn(Camera->GetCameraLocation() + TeachReturn.Vector() * 150.f, 0.55f, 0.45f, true);
		}
	}
	else if (TeachPhase == 2 && TeachPawn && !TeachPawn->IsFocusing())
	{
		TeachPhase = 0;
	}
	// Oyunun cevirdigi bakis ve goz temasi (yukari/asagi kacis) bas kaldirma sayilmaz.
	const bool bHeadUp = Pitch > HeadDownPitch && TeachPhase == 0 && EyePhase != 1;

	// Yaklastikca ekranin kenarlari kararir.
	const float Near = FMath::Clamp(1.f - (Distance - 90.f) / 600.f, 0.f, 1.f);
	DreadTarget = bInViolation ? 1.f : Near;

	// Gectigi yerde mumlar kisilir: karanlik onunla birlikte masayi dolasir. Basi egik oyuncu bunu masada gorur.
	// Oyuncuya yaklastikca butun masa kararir; ensedeyken neredeyse zifiri (sadece soluk eli secilir).
	const float Gloom = FMath::Lerp(1.f, 0.07f, FMath::Pow(Near, 1.5f));
	// Goz temasi yaklastikca mumlar titrer (hata olmadan once soguk isaret).
	const float FlickTime = GetWorld()->GetTimeSeconds();
	int32 FlickIndex = 0;
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle)
		{
			const float Flick = EyeAlarm * 0.24f * (0.5f + 0.5f * FMath::Sin(FlickTime * 31.f + 1.7f * FlickIndex++));
			Candle->SetDim(Flick + FMath::Min(Gloom, FMath::Clamp(FVector::Dist2D(Candle->GetActorLocation(), MaskedLocation) / CandleDimRadius, 0.1f, 1.f)));
		}
	}

	// Kalp atisi: yaklastikca ve bas kalkinca hizlanir, yukselir.
	if (HeartComponent)
	{
		const float Fear = FMath::Max(Near, bHeadUp ? 0.8f : 0.f);
		HeartComponent->SetVolumeMultiplier(0.15f + 0.85f * Fear);
		HeartComponent->SetPitchMultiplier(1.f + 0.45f * Fear);
	}

	// Ayak sesi maskelinin oldugu yerden gelir: iskelet varken iki ayak basma aninda, yoksa zamanlayiciyla calar.
	if (FootstepSound && Masked->IsMoving())
	{
		bool bPlayStep = false;
		if (Masked->HasSkeletalBody())
		{
			bPlayStep = Masked->ConsumeFootPlant();
		}
		else
		{
			StepTime -= DeltaSeconds;
			if (StepTime <= 0.f)
			{
				StepTime = StepInterval * 110.f / FMath::Max(Masked->WalkSpeed, 60.f);
				bPlayStep = true;
			}
		}
		if (bPlayStep)
		{
			UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, MaskedLocation, FRotator::ZeroRotator, 1.f, FMath::FRandRange(0.9f, 1.08f), 0.f, StepAttenuation);
		}
	}

	// Ensede durunca nefesi duyulur (bir kez; her durusta yeniden).
	if (Masked->IsReaching())
	{
		if (!bBreathPlayed)
		{
			bBreathPlayed = true;
			if (BreathSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, BreathSound, Masked->GetGazePoint(), FRotator::ZeroRotator, 1.f, 1.f, 0.f, StepAttenuation);
			}
			UE_LOG(LogSofra, Log, TEXT("Maskeli ensede: nefes, el masaya uzaniyor."));
		}
	}
	else
	{
		bBreathPlayed = false;
	}

	// Goz temasi: ensede artik pasif bekleme yok; omzunun ustunden egilir (servis 3'ten itibaren).
	if (Masked->IsReaching() && EyePhase == 0 && !bInViolation && Service >= ESofraService::Masked)
	{
		StartEyeContact();
	}
	TickEyeContact(DeltaSeconds);
	TickEyeDemo(DeltaSeconds);

	TickTake(DeltaSeconds);

	if (bInViolation)
	{
		return;
	}

	// Kural: o icerideyken bas egik kalir. Kalkarsa once yandaki uyarir, inmezse ihlal.
	if (bHeadUp)
	{
		LookTime += DeltaSeconds;
		if (LookTime >= 0.f && !WarningGuest.IsValid())
		{
			StartWarning();
		}
		if (LookTime >= HeadUpGrace)
		{
			++MaskedStrikes;
			Masked->ComeCloser(Camera->GetCameraLocation());
			UE_LOG(LogSofra, Log, TEXT("Bas kalkti (%d. kez): maskeli hizlandi, ensede daha yakin duracak."), MaskedStrikes);
			TriggerViolation(Rule_RaisedHead);
		}
	}
	else
	{
		// Negatif deger ihlal sonrasi taninan nefes payidir; sifira dogru erir.
		LookTime = LookTime < 0.f ? FMath::Min(0.f, LookTime + DeltaSeconds) : 0.f;
		if (WarningGuest.IsValid())
		{
			StopWarning();
		}
	}
}

// ---------------------------------------------------------------- goz temasi

AActor* ASofraDirector::GetEyeMark()
{
	if (!EyeMark)
	{
		// Misafirlerin bakabildigi gorunmez, tasinabilir nokta.
		EyeMark = GetWorld()->SpawnActor<AActor>();
		if (EyeMark)
		{
			USceneComponent* Point = NewObject<USceneComponent>(EyeMark, TEXT("EyeMarkRoot"));
			Point->SetMobility(EComponentMobility::Movable);
			EyeMark->SetRootComponent(Point);
			Point->RegisterComponent();
		}
	}
	return EyeMark;
}

const TCHAR* ASofraDirector::EyeDirName(EEyeDir Dir)
{
	switch (Dir)
	{
	case EEyeDir::Right: return TEXT("sag");
	case EEyeDir::Left: return TEXT("sol");
	case EEyeDir::Above: return TEXT("ust");
	case EEyeDir::Below: return TEXT("alt");
	default: return TEXT("sag");
	}
}

ASofraDirector::EEyeDir ASofraDirector::PickNextEyeDir(bool bFirstSegment)
{
	if (EyeForcedDirs.IsValidIndex(EyeSeg))
	{
		return EyeForcedDirs[EyeSeg];
	}
	// Ilk goz temasi olayinin ilk gecisi (ve servis 3 ilk gecisi) her zaman yandan gelir (oyuncu kurali burada ogrenir).
	if (bFirstSegment && (!bEyeFirstEventDone || Service == ESofraService::Masked))
	{
		return Rng.FRand() < 0.5f ? EEyeDir::Left : EEyeDir::Right;
	}
	TArray<EEyeDir> Pool;
	const bool bAllowVert = (Service != ESofraService::Masked) || (EyeVerticalCount < 1);
	for (EEyeDir Candidate : { EEyeDir::Right, EEyeDir::Left, EEyeDir::Above, EEyeDir::Below })
	{
		if (!bFirstSegment && Candidate == EyeDir) { continue; }
		if (!bAllowVert && (Candidate == EEyeDir::Above || Candidate == EEyeDir::Below)) { continue; }
		Pool.Add(Candidate);
	}
	if (Pool.Num() == 0)
	{
		return (EyeDir == EEyeDir::Left) ? EEyeDir::Right : EEyeDir::Left;
	}
	return Pool[Rng.RandRange(0, Pool.Num() - 1)];
}

void ASofraDirector::BeginEyeSegment(EEyeDir Dir)
{
	EyeDir = Dir;
	EyeSide = (Dir == EEyeDir::Left) ? -1 : 1;
	if (Dir == EEyeDir::Above || Dir == EEyeDir::Below)
	{
		++EyeVerticalCount;
	}
	float Yaw = 0.f;
	float Pitch = 0.f;
	GetAim(Yaw, Pitch);
	const FTransform Seat = GetSeat();
	const float SeatYaw = Seat.Rotator().Yaw;
	const FVector SeatFwd = Seat.GetRotation().GetForwardVector();
	const FVector SeatRight = Seat.GetRotation().GetRightVector();
	const FVector SeatLoc = Seat.GetLocation();

	if (Dir == EEyeDir::Above)
	{
		EyeFaceYaw = FMath::Clamp(Yaw, -60.f, 60.f);
		EyeFacePitch = FMath::Clamp(Pitch + 70.f, 84.f, 112.f);
	}
	else if (Dir == EEyeDir::Below)
	{
		EyeFaceYaw = FMath::Clamp(Yaw, -20.f, 20.f);
		EyeFacePitch = FMath::Clamp(Pitch - 70.f, -108.f, -84.f);
	}
	else
	{
		EyeFaceYaw = EyeSide * 150.f;
		EyeFacePitch = FMath::Clamp(Pitch, -55.f, 5.f) + 1.5f;
	}

	if (Masked)
	{
		// Yuz kadraj disindayken govde de yeni yone gecer: ust icin sandalye arkasi (isik masaya tasmaz), alt icin masa alti; yanlarda eski durus.
		if (Dir == EEyeDir::Above)
		{
			FVector Feet = SeatLoc - SeatFwd * 88.f;
			Feet.Z = 0.f;
			Masked->SetEyeBodyPose(true, Feet, SeatYaw, 0.f, 0.f, true);
			Masked->ShowCloseFace(true, true, true);
		}
		else if (Dir == EEyeDir::Below)
		{
			// Gercek govde gorusten cekilir; baslikli yakin govde masa kenarindan yukari cikar.
			FVector Feet = SeatLoc - SeatFwd * 150.f;
			Feet.Z = -180.f;
			Masked->SetEyeBodyPose(true, Feet, SeatYaw, 0.f, 0.f, true);
			Masked->ShowCloseFace(true, true, false);
		}
		else
		{
			// Yan gecislerde eski gorunum korunur: govde ensedeki yerinde kalir, yakin yuz yalniz maske olarak gorunur.
			Masked->SetEyeBodyPose(false, FVector::ZeroVector, 0.f, 0.f, 0.f, false);
			Masked->ShowCloseFace(true, false, false);
		}
	}

	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector Eye = Camera->GetCameraLocation();
		FVector SoundPos = Eye;
		if (Dir == EEyeDir::Above)
		{
			SoundPos = Eye + FVector(0.f, 0.f, 70.f) - SeatFwd * 25.f;
		}
		else if (Dir == EEyeDir::Below)
		{
			SoundPos = Eye + SeatFwd * 45.f - FVector(0.f, 0.f, 65.f);
		}
		else
		{
			const FRotator SideRot(0.f, SeatYaw + EyeSide * 100.f, 0.f);
			if (Masked) { Masked->HandTarget = Eye + SideRot.Vector() * 24.f - FVector(0.f, 0.f, 26.f); }
			SoundPos = Eye + SideRot.Vector() * 80.f;
		}
		if (BreathSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, BreathSound, SoundPos, FRotator::ZeroRotator, 0.8f, 1.15f, 0.f, StepAttenuation);
		}
	}
}

void ASofraDirector::PlaceFace(float RelYaw, float Pitch, float EyeGlow)
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera || !Masked)
	{
		return;
	}
	// Nefes sallantisi: cok hafif inip kalkma ve yana kayma.
	const float Now = GetWorld()->GetTimeSeconds();
	const float SeatYaw = GetSeat().Rotator().Yaw;
	const float FinalYaw = SeatYaw + RelYaw + 0.7f * FMath::Sin(Now * 1.3f);
	const float FinalPitch = Pitch + 0.8f * FMath::Sin(Now * 2.1f);
	const float ElevRad = FMath::DegreesToRadians(FinalPitch);
	const FVector ForwardH = FRotator(0.f, FinalYaw, 0.f).Vector();
	const FVector RightH = FRotator(0.f, FinalYaw + 90.f, 0.f).Vector();
	const FVector FaceDir = ForwardH * FMath::Cos(ElevRad) + FVector::UpVector * FMath::Sin(ElevRad);
	const FVector Eye = Camera->GetCameraLocation();
	const FVector At = Eye + FaceDir * EyeFaceDistance;
	const FVector MaskFwd = -FaceDir;
	const FVector LocalUp = FVector::CrossProduct(RightH, MaskFwd).GetSafeNormal();
	FRotator Face;
	if (EyeDir == EEyeDir::Above)
	{
		// Ustten: sandalye arkasindan one egilmis, maske ters (cene yukarida, baslik cevresinde).
		const FVector MaskUp = (-LocalUp).RotateAngleAxis(5.f * FMath::Sin(Now * 1.1f), MaskFwd);
		Face = FRotationMatrix::MakeFromXZ(MaskFwd, MaskUp).Rotator();
	}
	else if (EyeDir == EEyeDir::Below)
	{
		// Alttan: masa kenarindan yukari uzanmis, yuz oyuncuya dogru hafif kalkik.
		const FVector MaskUp = LocalUp.RotateAngleAxis(4.f * FMath::Sin(Now * 1.2f), MaskFwd);
		Face = FRotationMatrix::MakeFromXZ(MaskFwd, MaskUp).Rotator();
	}
	else
	{
		// Yuz kameraya bakar, hafif egik (omzun ustunden egilmis).
		Face = (Eye - At).Rotation();
		Face.Roll = -10.f * FMath::Sign(RelYaw);
	}
	Masked->SetCloseFaceScale(1.f);
	Masked->PlaceCloseFace(At, Face, EyeGlow, DarkPhase != 2);
}

void ASofraDirector::StartEyeContact()
{
	const int32 Index = FMath::Clamp(static_cast<int32>(Service) - static_cast<int32>(ESofraService::Masked), 0, 2);
	int32 Passes = EyePasses.IsValidIndex(Index) ? FMath::Max(EyePasses[Index], 1) : 2;
	int32 Feints = EyeFeints.IsValidIndex(Index) ? FMath::Max(EyeFeints[Index], 0) : 0;
	float Duration = EyeDuration.IsValidIndex(Index) ? EyeDuration[Index] : 10.f;
	EyeSpeedNow = EyeChaseSpeed.IsValidIndex(Index) ? EyeChaseSpeed[Index] : 45.f;
	if (EyeForcedDirs.Num() > 0)
	{
		Passes = EyeForcedDirs.Num();
		Feints = 0;
		Duration = Passes * 4.5f;
		EyeSpeedNow = 45.f;
	}
	// Plan: gecis, (sahte), gecis, (sahte), ... son gecisler arka arkaya.
	EyePlan.Reset();
	const int32 FeintTotal = Feints;
	for (int32 Pass = 0; Pass < Passes; ++Pass)
	{
		EyePlan.Add(0);
		if (Feints > 0 && Pass < Passes - 1) { EyePlan.Add(1); --Feints; }
	}
	EyeSegLength = FMath::Max((Duration - FeintTotal * 1.6f) / Passes, 2.5f);
	EyePhase = 1;
	EyeClock = 0.f;
	EyeSegClock = 0.f;
	EyeSeg = 0;
	EyePassDone = 0;
	EyePassTotal = Passes;
	EyeContact = 0.f;
	EyeContactMax = 0.f;
	EyeVerticalCount = 0;
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetEyeContactPitchLimits(true);
		Pawn->SetSeatedBodyVisible(false);
	}
	const EEyeDir FirstDir = PickNextEyeDir(true);
	bEyeFirstEventDone = true;
	Masked->ExtendPause(Duration + 3.f);
	BeginEyeSegment(FirstDir);
	PlaceFace(EyeFaceYaw, EyeFacePitch, 0.f);
	UE_LOG(LogSofra, Log, TEXT("Goz temasi basladi (servis %d, gecis %d, sahte %d, %.0f derece/sn, %.0f sn, ilk yan %s)."),
		static_cast<int32>(Service) + 1, Passes, FeintTotal, EyeSpeedNow, Duration, EyeDirName(EyeDir));
}

void ASofraDirector::TickEyeContact(float DeltaSeconds)
{
	if (EyePhase == 2 && bEyeHoldFace && Masked)
	{
		// Ihlalde yuz oyuncunun tam karsisina gelir (nereye bakarsa orada).
		if (bInViolation)
		{
			float VYaw = 0.f;
			float VPitch = 0.f;
			GetAim(VYaw, VPitch);
			EyeFaceYaw = FMath::FInterpTo(EyeFaceYaw, VYaw, GetWorld()->GetDeltaSeconds(), 6.f);
			EyeFacePitch = FMath::FInterpTo(EyeFacePitch, VPitch + 1.5f, GetWorld()->GetDeltaSeconds(), 6.f);
			PlaceFace(EyeFaceYaw, EyeFacePitch, 1.f);
		}
		else { bEyeHoldFace = false; Masked->ShowCloseFace(false); }
	}
	if (EyePhase != 1)
	{
		EyeAlarm = FMath::FInterpConstantTo(EyeAlarm, 0.f, DeltaSeconds, 2.f);
		return;
	}
	if (!Masked || !Masked->IsWalking() || bFailed || !bRaid)
	{
		EndEyeContact(false);
		return;
	}
	if (bInViolation)
	{
		// Baska bir kural bozuldu (bas kalkti, el oynadi): oyun yarida kalir.
		EndEyeContact(LastRule == Rule_EyeContact);
		return;
	}
	EyeClock += DeltaSeconds;
	EyeSegClock += DeltaSeconds;
	float Yaw = 0.f;
	float Pitch = 0.f;
	GetAim(Yaw, Pitch);
	const float MaxYaw = GetPawn() ? GetPawn()->MaxYaw : 105.f;
	const bool bFeint = EyePlan.IsValidIndex(EyeSeg) && EyePlan[EyeSeg] == 1;
	const float Length = bFeint ? 1.6f : EyeSegLength;
	const float ChaseEnd = (bFeint ? 0.5f : 0.72f) * Length;
	const float HoldEnd = (bFeint ? 0.56f : 0.8f) * Length;
	const bool bVertical = (EyeDir == EEyeDir::Above || EyeDir == EEyeDir::Below);
	if (!bVertical)
	{
		const float Out = EyeSide * 150.f;
		// Ekran disindayken (oyuncunun arkasi) hizli girer; gorus alaninda kovalama hiz sinirina uyar.
		const bool bBehind = FMath::Abs(EyeFaceYaw) > MaxYaw + 15.f;
		if (EyeSegClock < ChaseEnd)
		{
			// Gercek gecis bakisi kovalar; sahte hamle yarim girip oyuncunun yaninda durur.
			const float Target = bFeint ? FMath::Clamp(Yaw + EyeSide * 32.f, -170.f, 170.f) : Yaw;
			EyeFaceYaw = FMath::FInterpConstantTo(EyeFaceYaw, Target, DeltaSeconds, bBehind ? EyeSpeedNow * 2.5f : EyeSpeedNow);
		}
		else if (EyeSegClock >= HoldEnd)
		{
			EyeFaceYaw = FMath::FInterpConstantTo(EyeFaceYaw, Out, DeltaSeconds, 320.f);
		}
		// Yukseklik: oyuncunun egik bakisina iner.
		EyeFacePitch = FMath::FInterpTo(EyeFacePitch, FMath::Clamp(Pitch, -55.f, 5.f) + 1.5f, DeltaSeconds, 5.f);
	}
	else
	{
		const bool bAbove = (EyeDir == EEyeDir::Above);
		const float OutPitch = bAbove ? FMath::Clamp(Pitch + 70.f, 84.f, 112.f) : FMath::Clamp(Pitch - 70.f, -108.f, -84.f);
		const bool bOffScreen = FMath::Abs(EyeFacePitch - Pitch) > 36.f;
		if (EyeSegClock < ChaseEnd)
		{
			if (bFeint)
			{
				// Sahte hamle: ustten ya da alttan yarim girip cekilir.
				const float TargetPitch = bAbove ? FMath::Clamp(Pitch + 26.f, -20.f, 62.f) : FMath::Clamp(Pitch - 26.f, -66.f, 20.f);
				const float TargetYaw = bAbove ? FMath::Clamp(Yaw, -60.f, 60.f) : FMath::Clamp(Yaw, -24.f, 24.f);
				EyeFacePitch = FMath::FInterpConstantTo(EyeFacePitch, TargetPitch, DeltaSeconds, bOffScreen ? EyeSpeedNow * 2.5f : EyeSpeedNow);
				EyeFaceYaw = FMath::FInterpTo(EyeFaceYaw, TargetYaw, DeltaSeconds, 3.5f);
			}
			else
			{
				const float TargetPitch = bAbove ? FMath::Clamp(Pitch, -55.f, 48.f) : FMath::Clamp(Pitch, -52.f, 38.f);
				const float YawBound = bAbove ? 78.f : 55.f;
				const float TargetYaw = FMath::Clamp(Yaw, -YawBound, YawBound);
				if (bOffScreen)
				{
					// Kadraj kenarina kadar dikey hizli iner/cikar (alttan eller arasindan).
					EyeFacePitch = FMath::FInterpConstantTo(EyeFacePitch, TargetPitch, DeltaSeconds, EyeSpeedNow * 2.5f);
					const float EntryYaw = bAbove ? FMath::Clamp(Yaw, -60.f, 60.f) : FMath::Clamp(Yaw, -20.f, 20.f);
					EyeFaceYaw = FMath::FInterpTo(EyeFaceYaw, EntryYaw, DeltaSeconds, 4.f);
				}
				else
				{
					// Gorus alaninda iki boyutta (yaw + pitch) ayni acisal hizla kovalar.
					const FVector2D Delta(TargetYaw - EyeFaceYaw, TargetPitch - EyeFacePitch);
					const float Dist = Delta.Size();
					if (Dist > KINDA_SMALL_NUMBER)
					{
						const float Step = EyeSpeedNow * DeltaSeconds;
						const FVector2D Move = Delta * FMath::Min(1.f, Step / Dist);
						EyeFaceYaw += Move.X;
						EyeFacePitch += Move.Y;
					}
				}
			}
		}
		else if (EyeSegClock >= HoldEnd)
		{
			// Geldigi yoldan kadraj disina hizla cekilir (ekranda isinlanma olmaz).
			EyeFacePitch = FMath::FInterpConstantTo(EyeFacePitch, OutPitch, DeltaSeconds, 360.f);
		}
	}

	// Goz temasi: yuz nisangaha gercek 3B aciyla (yaw + pitch) yakin mi.
	const float SeatYawNow = GetSeat().Rotator().Yaw;
	const float FaceRad = FMath::DegreesToRadians(EyeFacePitch);
	const FVector FaceDir = FRotator(0.f, SeatYawNow + EyeFaceYaw, 0.f).Vector() * FMath::Cos(FaceRad) + FVector::UpVector * FMath::Sin(FaceRad);
	const FVector ViewDir = FRotator(Pitch, SeatYawNow + Yaw, 0.f).Vector();
	const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(FaceDir, ViewDir), -1.f, 1.f)));
	if (Angle < EyeContactAngle)
	{
		EyeContact += DeltaSeconds;
	}
	else
	{
		EyeContact = FMath::Max(EyeContact - EyeContactDrain * DeltaSeconds, 0.f);
	}
	EyeContactMax = FMath::Max(EyeContactMax, EyeContact);
	// Gercek girdi testi yuzun yerini bu satirdan okur (koltuga gore derece).
	EyeLogClock += DeltaSeconds;
	if (bInputLog && EyeLogClock >= 0.1f)
	{
		EyeLogClock = 0.f;
		UE_LOG(LogSofra, Log, TEXT("GIRDI goz: yon %s yuz (%.1f, %.1f) bakis (%.1f, %.1f) birikim %.2f"),
			EyeDirName(EyeDir), EyeFaceYaw, EyeFacePitch, Yaw, Pitch, EyeContact);
	}
	// Uyari: yaklastikca kalp hizlanir, kenarlar kararir, goz delikleri parlar.
	// Servis 4-5'te soguk isaret daha gec baslar (ipuclari zayiflar).
	const float Close = FMath::Clamp(1.f - (Angle - EyeContactAngle) / (bTutorialRaid ? 35.f : 18.f), 0.f, 1.f);
	const float Alarm = FMath::Max(Close, EyeContact / EyeContactLimit);
	EyeAlarm = Alarm;
	DreadTarget = FMath::Max(DreadTarget, 0.45f + 0.55f * Alarm);
	if (HeartComponent)
	{
		HeartComponent->SetVolumeMultiplier(0.5f + 0.5f * Alarm);
		HeartComponent->SetPitchMultiplier(1.25f + 0.6f * Alarm);
	}
	PlaceFace(EyeFaceYaw, EyeFacePitch, Alarm);
	if (EyeContact >= EyeContactLimit && !bEyeWarned && Seating.Num() > 1)
	{
		// Ilk goz temasi bedava: yuz tarafindaki komsu oyuncunun cenesini tutup basini obur yana cevirir.
		bEyeWarned = true;
		EyeContact = 0.f;
		EyeSegClock = FMath::Max(EyeSegClock, HoldEnd);
		const float Rel = EyeFaceYaw - Yaw;
		const float Away = Rel >= 0.f ? -1.f : 1.f;
		const float ToYaw = FMath::Clamp(EyeFaceYaw + Away * 80.f, -MaxYaw + 4.f, MaxYaw - 4.f);
		const float ToPitch = (EyeDir == EEyeDir::Above) ? -48.f : ((EyeDir == EEyeDir::Below) ? 18.f : -32.f);
		ASofraGuest* Helper = Rel >= 0.f ? Seating[0].Get() : Seating.Last().Get();
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FVector Eye = Camera->GetCameraLocation();
			const FVector Cheek = Eye + FRotator(0.f, SeatYawNow + Yaw - Away * 75.f, 0.f).Vector() * 13.f - FVector(0.f, 0.f, 9.f);
			if (Helper)
			{
				Helper->SetHandWorld(Rel < 0.f, Cheek, 18.f);
				HintGuests.AddUnique(Helper);
			}
			// Kamera yonlendirmesi yalniz ilk baskinda (servis 3); 4-5'te el uzanir, yuz cekilir, bakis oyuncuda.
			ASofraPlayerPawn* Pawn = GetPawn();
			if (Pawn && bTutorialRaid)
			{
				Pawn->FocusOn(Eye + FRotator(ToPitch, SeatYawNow + ToYaw, 0.f).Vector() * 100.f, 1.f, 0.45f, true, true);
			}
		}
		Hurt = FMath::Max(Hurt, 0.35f);
		if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.45f, 1.5f); }
		GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, 1.4f, false);
		UE_LOG(LogSofra, Log, TEXT("Uyari: EyeContact (can gitmedi, %s): %s basini obur yana cevirdi (bakis %.0f -> %.0f)."), EyeDirName(EyeDir), *GetNameSafe(Helper), Yaw, ToYaw);
	}
	else if (EyeContact >= EyeContactLimit)
	{
		UE_LOG(LogSofra, Log, TEXT("Goz temasi: yuz nisangahta %.2f sn kaldi (yon %s, aci %.1f)."), EyeContact, EyeDirName(EyeDir), Angle);
		TriggerViolation(Rule_EyeContact);
		return;
	}

	if (EyeSegClock >= Length)
	{
		// Parca bitti: siradaki yon secilir (ayni yon arka arkaya gelmez). Nefes yeni yonden duyulur.
		if (!bFeint)
		{
			++EyePassDone;
			UE_LOG(LogSofra, Log, TEXT("Goz temasi: gecis %d/%d (%s) (birikim %.2f sn)."), EyePassDone, EyePassTotal, EyeDirName(EyeDir), EyeContact);
		}
		else
		{
			UE_LOG(LogSofra, Log, TEXT("Goz temasi: sahte hamle (%s)."), EyeDirName(EyeDir));
		}
		++EyeSeg;
		EyeSegClock = 0.f;
		if (!EyePlan.IsValidIndex(EyeSeg))
		{
			EndEyeContact(false);
			return;
		}
		BeginEyeSegment(PickNextEyeDir(false));
	}
}

void ASofraDirector::TeachLook(const FVector& Target, float Seconds, float TurnSeconds, bool bLock)
{
	ASofraPlayerPawn* Pawn = GetPawn();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Pawn || !Camera)
	{
		return;
	}
	// Bakis hedefin biraz altina (yuz ve misafir birlikte gorunsun). Bu sure bas kaldirma sayilmaz;
	// bitince bakis eski yerine iner (TeachPhase).
	const FVector Eye = Camera->GetCameraLocation();
	FRotator Dir = (Target - Eye).Rotation();
	Dir.Pitch = FRotator::NormalizeAxis(Dir.Pitch) - 6.f;
	if (TeachPhase == 0)
	{
		float Yaw = 0.f;
		float Pitch = 0.f;
		GetAim(Yaw, Pitch);
		TeachReturn = FRotator(FMath::Min(Pitch, HeadDownPitch - 8.f), GetSeat().Rotator().Yaw + Yaw, 0.f);
	}
	TeachPhase = 1;
	// Odak uzakligi hedefin kendisi (alan derinligi misafiri net tutsun).
	Pawn->FocusOn(Eye + Dir.Vector() * FMath::Max(static_cast<float>(FVector::Dist(Eye, Target)), 60.f), Seconds, TurnSeconds, true, bLock);
}

void ASofraDirector::EyeReplay()
{
	// Mum sondu: kamera 2 sn, basini dogru yana ceviren bir misafire doner; yuz onun omzunda.
	if (!Masked || bFailed || !bRaid || Seating.Num() < 3)
	{
		return;
	}
	ASofraGuest* Guest = EyeDemoGuest.Get();
	if (!Guest || Guest == Victim.Get())
	{
		Guest = Seating[Seating.Num() / 2].Get();
	}
	if (!Guest || Guest == Victim.Get() || Guest == FindElder())
	{
		Guest = Seating[1].Get();
	}
	if (!Guest)
	{
		return;
	}
	bEyeHoldFace = false;
	bEyeReplay = true;
	EyeDemoGuest = Guest;
	EyeDemoPhase = 1;
	EyeDemoClock = 0.f;
	EyeDemoArrive = -1.f;
	EyeDemoTurns = 0;
	Masked->ShowCloseFace(false);
	StageDemo(Guest, -1);
	TeachLook(EyeDemoMid(Guest), 3.f, 0.5f, true);
	UE_LOG(LogSofra, Log, TEXT("Goz temasi ornegi: kamera %s misafirine dondu (basini obur yana ceviriyor)."), *Guest->GetName());
}

void ASofraDirector::TickEyeDemo(float DeltaSeconds)
{
	// Servis 3 gosterisi: Maskeli oyuncuya gelmeden once karsidaki bir misafirin omzundan egilir,
	// saga sola oynar; misafir basini her seferinde obur yana cevirir.
	if (!Masked || EyeDemoPhase == 2)
	{
		return;
	}
	if (EyeDemoPhase == 0)
	{
		if (!bTutorialRaid || !Masked->IsBeforeReach() || TakePhase != 0 || bInViolation)
		{
			return;
		}
		ASofraGuest* Best = nullptr;
		float BestDist = 230.f;
		for (int32 Index = 1; Index < Seating.Num() - 1; ++Index)
		{
			ASofraGuest* Guest = Seating[Index].Get();
			if (!Guest || Guest == Victim.Get() || Guest == FindElder()) { continue; }
			const float Dist = FVector::Dist2D(Guest->GetActorLocation(), Masked->GetActorLocation());
			if (Dist < BestDist) { BestDist = Dist; Best = Guest; }
		}
		if (!Best)
		{
			return;
		}
		EyeDemoGuest = Best;
		EyeDemoPhase = 1;
		EyeDemoClock = 0.f;
		EyeDemoArrive = -1.f;
		EyeDemoTurns = 0;
		Masked->SetPauseLeft(6.f);
		Masked->ShowCloseFace(false);
		// Maskeli govdesiyle misafirin arkasina yurur ve omzunun ustunden egilir (ayri maske yok).
		StageDemo(Best, -1);
		// Once izle: kamera yumusakca ikisinin ortasina doner (fare oynarsa birakir).
		TeachLook(EyeDemoMid(Best), 3.6f, 0.6f);
		UE_LOG(LogSofra, Log, TEXT("Goz temasi gosterisi: Maskeli %s misafirinin arkasina yuruyor."), *Best->GetName());
	}
	ASofraGuest* Guest = EyeDemoGuest.Get();
	EyeDemoClock += DeltaSeconds;
	// Sikmama kurali: egildikten sonra 2.3 sn; yaklasma dahil en cok 4.6 sn.
	const bool bOver = EyeDemoArrive >= 0.f ? EyeDemoClock - EyeDemoArrive >= 2.3f : EyeDemoClock >= 4.6f;
	if (!Guest || bOver || EyeDemoClock >= 4.6f || (bInViolation && !bEyeReplay))
	{
		EyeDemoPhase = 2;
		bEyeReplay = false;
		Masked->ShowCloseFace(false);
		Masked->EndStage();
		if (Guest) { Guest->SetWatchTarget(nullptr); Guest->SetBowing(true); }
		UE_LOG(LogSofra, Log, TEXT("Goz temasi gosterisi bitti: misafir basini %d kez obur yana cevirdi (%.1f sn)."), EyeDemoTurns, EyeDemoClock);
		return;
	}
	auto TurnAway = [this, Guest](int32 FromSide)
	{
		// Misafir basini Maskeli'nin obur yanina, asagi cevirir (belirgin).
		++EyeDemoTurns;
		const FVector Head = Guest->GetHeadLocation();
		if (AActor* Mark = GetEyeMark())
		{
			Mark->SetActorLocation(Head + Guest->GetActorForwardVector() * 60.f - Guest->GetActorRightVector() * FromSide * 120.f - FVector(0.f, 0.f, 40.f));
			Guest->SetBowing(false);
			Guest->SetWatchTarget(Mark, 14.f, 0.f);
		}
		UE_LOG(LogSofra, Log, TEXT("Goz temasi gosterisi: %s basini obur yana cevirdi (%d)."), *Guest->GetName(), EyeDemoTurns);
	};
	if (EyeDemoArrive < 0.f)
	{
		if (Masked->IsLeaned())
		{
			// Egildi: yuz misafirin yuzunun yaninda; misafir obur yana kacar.
			EyeDemoArrive = EyeDemoClock;
			TurnAway(EyeDemoSide);
		}
		return;
	}
	const float Since = EyeDemoClock - EyeDemoArrive;
	if (EyeDemoSide < 0 && Since > 0.8f)
	{
		// Maskeli obur yana gecer; yarisinda misafir yine kacirir.
		StageDemo(Guest, 1);
	}
	else if (EyeDemoTurns == 1 && EyeDemoSide > 0 && Since > 1.15f)
	{
		TurnAway(EyeDemoSide);
	}
}

void ASofraDirector::StageDemo(ASofraGuest* Guest, int32 Side)
{
	if (!Masked || !Guest)
	{
		return;
	}
	EyeDemoSide = Side;
	// Maske misafirin basinin yaninda ve biraz ustunde (omuz hizasindan egilmis); govde arkada.
	const FVector Head = Guest->GetHeadLocation();
	const FVector Fwd = Guest->GetActorForwardVector();
	const FVector Right = Guest->GetActorRightVector();
	const FVector MaskAt = Head + Right * Side * 28.f + Fwd * 4.f + FVector(0.f, 0.f, 6.f);
	const float Floor = Masked->GetActorLocation().Z;
	const float H = Masked->GetMaskHeight();
	// Omurgadan ~30 derece one, misafire dogru 15 derece yana (iskelet yoksa ayni aci butun govdeden).
	const float Lean = 30.f;
	const float Pivot = Masked->HasSkeletalBody() ? 95.f : 0.f; // bel yuksekligi
	// Govde misafirin basi ile oyuncunun arasina doner: misafirin yuzune egilir ama maske oyuncudan
	// en kotu yandan (profil) gorunur, kukuleta sirtini donmez.
	FVector ToHead = Head - MaskAt; ToHead.Z = 0.f;
	FVector ToCam = FVector::ForwardVector;
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0)) { ToCam = Camera->GetCameraLocation() - MaskAt; ToCam.Z = 0.f; }
	FVector Dir = ToHead.GetSafeNormal() + ToCam.GetSafeNormal();
	Dir = Dir.IsNearlyZero() ? ToHead.GetSafeNormal() : Dir.GetSafeNormal();
	const float Yaw = Dir.Rotation().Yaw;
	const float Reach = (H - Pivot) * FMath::Sin(FMath::DegreesToRadians(Lean)) + 14.f;
	FVector Feet = MaskAt - Dir * Reach;
	Feet.Z = Floor;
	Masked->StageAt(Feet, Yaw, Lean, -Side * 15.f);
	UE_LOG(LogSofra, Log, TEXT("Goz temasi gosterisi: Maskeli %s tarafa, egim %.0f derece."), Side < 0 ? TEXT("sol") : TEXT("sag"), Lean);
}

FVector ASofraDirector::EyeDemoMid(const ASofraGuest* Guest) const
{
	// Kamera hedefi: misafirin basi ile omzundan egilen maskenin arasi (ikisi kadrajin ortasinda).
	if (!Guest) { return FVector::ZeroVector; }
	const FVector Head = Guest->GetHeadLocation();
	// Maske yolda olabilir: hedef yeri (bas yani, biraz ust) ile basin ortasi.
	return Head + FVector(0.f, 0.f, 10.f);
}

void ASofraDirector::EndEyeContact(bool bViolated)
{
	if (EyePhase != 1)
	{
		return;
	}
	EyePhase = 2;
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetEyeContactPitchLimits(false);
		if (!bViolated && !bPunishBeatActive && !bTakenBeatActive) { Pawn->SetSeatedBodyVisible(true); }
	}
	if (!bViolated)
	{
		// Yukari bakarak kacan oyuncuya bakisini masaya indirmesi icin kisa nefes payi.
		LookTime = FMath::Min(LookTime, -1.2f);
	}
	if (Masked)
	{
		bEyeHoldFace = bViolated; // Ihlalde yuz ihlal boyunca kalir, oyuncuya dik bakar.
		Masked->SetEyeBodyPose(false, FVector::ZeroVector, 0.f, 0.f, 0.f, false);
		const bool bKeepHood = bViolated && (EyeDir == EEyeDir::Above || EyeDir == EEyeDir::Below);
		Masked->ShowCloseFace(bViolated, bKeepHood, bViolated && EyeDir == EEyeDir::Above);
		Masked->HandTarget = SaltOfferSpot + GetSeat().GetRotation().GetForwardVector() * 4.f - FVector(0.f, 0.f, 1.5f);
		// Ihlal yoksa kisa bir nefes sonra gider; ihlalde ihlal suresince kalir.
		Masked->SetPauseLeft(bViolated ? StareDuration + 0.5f : 1.2f);
		// Ihlalde mum sondukten sonra kamera dogru davranan bir misafire doner.
		if (bViolated && bTutorialRaid)
		{
			GetWorldTimerManager().SetTimer(EyeReplayTimer, this, &ASofraDirector::EyeReplay, CandleDelay + 0.9f, false);
		}
	}
	UE_LOG(LogSofra, Log, TEXT("Goz temasi bitti: birikim en cok %.2f sn (sinir %.2f), gecis %d/%d, %.1f sn%s."),
		EyeContactMax, EyeContactLimit, EyePassDone, EyePassTotal, EyeClock, bViolated ? TEXT(", IHLAL") : TEXT(""));
}

void ASofraDirector::RaidOmen()
{
	// Rastgele baskin (servis 4-5). Gorev (tuz/kadeh) ya da ihlal surerken beklenir.
	if (bFailed || bServiceDone || bRaid || bElderFinished || !Masked)
	{
		return;
	}
	const bool bDutyBusy = !bDutyDone && (HasFlag(Flag_ToastRung) || Held.IsValid() || (Service == ESofraService::Salt && SaltIndex > 0));
	if (bInViolation || bDutyBusy)
	{
		GetWorldTimerManager().SetTimer(MaskedTimer, this, &ASofraDirector::RaidOmen, 1.f, false);
		return;
	}
	bRaid = true;
	bRaidPending = false;
	bTutorialRaid = false;
	// Habercisi: muzik kisilir, kapidan ayak sesi; misafirler ellerindekini birakip basini eger.
	SetMusicPitch(0.72f);
	if (FootstepSound) { UGameplayStatics::PlaySound2D(this, FootstepSound, 1.f, 0.7f); }
	GuestsBow();
	UE_LOG(LogSofra, Log, TEXT("Baskin habercisi (%s, servis basindan %.1f sn sonra): %.1f sn sonra girer."), ServiceName(Service), GetWorld()->GetTimeSeconds() - ServiceStartTime, RaidOmenLead);
}

void ASofraDirector::PickVictim()
{
	Victim.Reset();
	TakePhase = 0;
	TakeClock = 0.f;
	// Karanlik turun baskini ayri sayilir (anahtar 100): servis yanip bastan baslarsa ikisi de yeniden goturmez.
	if (!bTakeGuests || TakenInService.Contains(DarkPhase == 2 ? 100 : static_cast<int32>(Service)))
	{
		return;
	}
	// Oyuncunun iki komsusu ve yasli asla goturulmez: karsi-yandakilerden biri.
	TArray<ASofraGuest*> Pool;
	ASofraGuest* Elder = FindElder();
	for (int32 Index = 1; Index < Seating.Num() - 1; ++Index)
	{
		ASofraGuest* Guest = Seating[Index].Get();
		if (Guest && Guest != Elder) { Pool.Add(Guest); }
	}
	if (Marked.IsValid() && Pool.Contains(Marked.Get()))
	{
		// Yakalanan yalanci: rastgele secim yerine o goturulur.
		Victim = Marked.Get();
		UE_LOG(LogSofra, Log, TEXT("Goturulecek misafir: yakalanan yalanci (%s)."), *Victim->GetName());
	}
	else if (Pool.Num() > 0)
	{
		Victim = Pool[Rng.RandRange(0, Pool.Num() - 1)];
	}
}

void ASofraDirector::TickTake(float DeltaSeconds)
{
	ASofraGuest* Guest = Victim.Get();
	if (!Guest || !Masked || bInViolation || TakePhase >= 4)
	{
		return;
	}
	const float Distance = FVector::Dist2D(Masked->GetActorLocation(), Guest->GetActorLocation());
	if (TakePhase == 0)
	{
		// Gosteri bitmeden kural bozan misafir harekete gecmez (once dogrusu, sonra yanlisi).
		if (EyeDemoPhase == 1)
		{
			return;
		}
		if (Distance < TakeNoticeDistance)
		{
			// Kurali bozar: ilk baskinda basini kaldirip bakar, sonrakilerde bazen yemeye devam eder.
			TakePhase = 1;
			const bool bEats = !bTutorialRaid && Rng.FRand() < 0.5f;
			Guest->SetBowing(false);
			if (bEats) { Guest->RestartEat(1.6f); Guest->SetEating(true); }
			else { Guest->SetWatchTarget(Masked, 9.f); }
			UE_LOG(LogSofra, Log, TEXT("Bir misafir kurali bozdu (%s): %s."), *Guest->GetName(), bEats ? TEXT("yemeye devam ediyor") : TEXT("basini kaldirdi"));
		}
		return;
	}
	if (TakePhase == 1)
	{
		if (Distance < 100.f)
		{
			// Maskeli arkasinda durur: sert ses, isik kisilir.
			// Eli misafirin omzuna iner; misafir once donar (basi egik), el inince irkilir.
			TakePhase = 2;
			TakeClock = 0.f;
			bTakeFlinched = false;
			Masked->HoldFor(TakePause + 1.5f, Guest->GetActorLocation());
			Masked->GrabShoulder(Guest);
			Guest->SetEating(false);
			Guest->ReleaseHands();
			// Yuzu omzunun ustunden misafirin onune egilir; kural bozan misafir ona bakar (goz temasi).
			Guest->SetBowing(false);
			if (AActor* Mark = GetEyeMark())
			{
				Mark->SetActorLocation(Guest->GetHeadLocation() + Guest->GetActorForwardVector() * 26.f + Guest->GetActorRightVector() * 14.f);
				Guest->SetWatchTarget(Mark, 12.f, 0.f);
			}
			if (EyePhase != 1) { Masked->ShowCloseFace(true); }
			// Ilk baskinda oyuncu yanlisi ve sonucunu gorsun: kamera yumusakca o misafire doner.
			if (bTutorialRaid) { TeachLook(Guest->GetHeadLocation(), 2.4f, 0.6f); }
			UE_LOG(LogSofra, Log, TEXT("Maskeli kurali bozan misafirin arkasinda durdu; misafir yuzune bakti (goz temasi), eli omzuna iniyor."));
		}
		return;
	}
	TakeClock += DeltaSeconds;
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle) { Candle->SetDim(0.16f); }
	}
	if (TakePhase == 2 && !bTakeFlinched && TakeClock < 0.9f && EyePhase != 1 && EyeMark)
	{
		// Yakin yuz misafirin bakisinin oldugu yerde, ona donuk.
		const FVector Head = Guest->GetHeadLocation();
		Masked->SetCloseFaceScale(1.9f);
		Masked->PlaceCloseFace(EyeMark->GetActorLocation(), (Head - EyeMark->GetActorLocation()).Rotation(), 0.8f, DarkPhase != 2);
	}
	if (TakePhase == 2 && !bTakeFlinched && TakeClock >= 0.9f)
	{
		if (EyePhase != 1) { Masked->ShowCloseFace(false); }
		// El omza indi: misafir irkilir, basi kalkar ve Maskeli'ye doner; sert ses.
		bTakeFlinched = true;
		Guest->SetBowing(false);
		Guest->SetWatchTarget(Masked, 22.f);
		if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.7f, 0.8f); }
		UE_LOG(LogSofra, Log, TEXT("Goturme: el omzunda, misafir irkildi."));
	}
	if (TakePhase == 2 && TakeClock >= 1.6f)
	{
		// Sandalyesi geri cekilir; misafir ve Maskeli birlikte kapiya yurur (el omuzda kalir).
		TakePhase = 3;
		const FVector Door = Masked->GetDoorSpot();
		const FVector BackStep = -Guest->GetActorForwardVector() * (TakePullBack * 0.7f);
		const FVector Out = Guest->GetActorLocation() + BackStep;
		FVector ToDoor = Door - Out;
		ToDoor.Z = 0.f;
		const FVector DoorStep = ToDoor.GetSafeNormal() * FMath::Min(170.f, ToDoor.Size());
		const FRotator FaceDoor(0.f, ToDoor.Rotation().Yaw, 0.f);
		MoveProp(Guest, Out, Guest->GetActorRotation(), 0.8f);
		MoveProp(Guest, Out + DoorStep, FaceDoor, 1.2f, 0.8f);
		MoveProp(Masked, Masked->GetActorLocation() + BackStep, Masked->GetActorRotation(), 0.8f);
		MoveProp(Masked, Masked->GetActorLocation() + BackStep + DoorStep, FaceDoor, 1.2f, 0.8f);
		Masked->HoldFor(2.6f, Door);
		const FVector Back = -Guest->GetActorForwardVector() * TakePullBack;
		FTakenSeat Entry;
		Entry.Guest = Guest;
		Entry.GuestHome = Guest->GetActorTransform();
		const FVector ChairSpot = Guest->GetActorLocation() - Guest->GetActorForwardVector() * 12.f;
		AStaticMeshActor* Chair = nullptr;
		float Best = 30.f;
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		{
			const float Gap = FVector::Dist2D(It->GetActorLocation(), ChairSpot);
			if (Gap < Best && It->GetActorLocation().Z < 30.f) { Best = Gap; Chair = *It; }
		}
		if (Chair)
		{
			Entry.Chair = Chair;
			Entry.ChairHome = Chair->GetActorTransform();
			if (UStaticMeshComponent* Comp = Chair->GetStaticMeshComponent()) { Comp->SetMobility(EComponentMobility::Movable); }
			MoveProp(Chair, Chair->GetActorLocation() + Back, Chair->GetActorRotation(), 1.1f);
		}
		Taken.Add(Entry);
		UE_LOG(LogSofra, Log, TEXT("Misafir sandalyesiyle geri cekiliyor (sandalye %s)."), Chair ? TEXT("bulundu") : TEXT("yok"));
	}
	else if (TakePhase == 3 && TakeClock >= 3.6f)
	{
		// Kapinin karanliginda: el birakir, kapi kapanir.
		Masked->GrabShoulder(nullptr);
		if (DoorSound) { UGameplayStatics::PlaySound2D(this, DoorSound, 0.55f); }
		UE_LOG(LogSofra, Log, TEXT("Goturme: kapi kapandi."));
		FinishTake();
		// Tur 13: Maskeli misafirle kapidan cikti; kalan yol yurunmez (4 sn bos bekleme vardi).
		// Yalniz ense duragini gectiyse: maskeli servisinde goturme enseden ONCE gelir, yol surmeli.
		if (Masked && Masked->IsPastReach()) { Masked->FinishNow(); }
	}
}

void ASofraDirector::FinishTake()
{
	// Geri cekilen misafir karanliga alinir: gorunmez olur, sofradan eksilir; sandalyesi geride bos kalir.
	ASofraGuest* Guest = Victim.Get();
	if (Masked) { Masked->GrabShoulder(nullptr); }
	if (Guest && TakePhase == 3)
	{
		Guest->SetActorHiddenInGame(true);
		Guests.RemoveAll([Guest](const TObjectPtr<ASofraGuest>& Other) { return Other.Get() == Guest; });
		// Sandalye bos olarak yerine doner: eksilen misafir sofradan okunur.
		if (Taken.Num() > 0 && Taken.Last().Guest.Get() == Guest)
		{
			if (AActor* Chair = Taken.Last().Chair.Get())
			{
				MoveProp(Chair, Taken.Last().ChairHome.GetLocation(), Taken.Last().ChairHome.Rotator(), 1.4f, 0.8f);
			}
		}
		TakenInService.Add(DarkPhase == 2 ? 100 : static_cast<int32>(Service));
		if (Marked.Get() == Guest) { Marked.Reset(); }
		if (Liar.Get() == Guest) { Liar.Reset(); LiarPhase = 0; }
		BuildSeating();
		UE_LOG(LogSofra, Log, TEXT("Misafir goturuldu (%s): yeri bos, sofrada %d misafir kaldi."), ServiceName(Service), Guests.Num());
	}
	else if (Guest && TakePhase > 0)
	{
		// Yarim kaldi (servis yeniden basladi): yerinde kalir.
		Guest->SetWatchTarget(nullptr);
	}
	Victim.Reset();
	TakePhase = 0;
	TakeClock = 0.f;
}

void ASofraDirector::RestoreTaken()
{
	// Sofra bastan kurulur: goturulenler yerine doner.
	for (const FTakenSeat& Entry : Taken)
	{
		if (AActor* Chair = Entry.Chair.Get())
		{
			Moves.RemoveAll([Chair](const FPropMove& Move) { return Move.Actor == Chair; });
			Chair->SetActorTransform(Entry.ChairHome);
		}
		if (ASofraGuest* Guest = Entry.Guest.Get())
		{
			Moves.RemoveAll([Guest](const FPropMove& Move) { return Move.Actor == Guest; });
			Guest->SetActorTransform(Entry.GuestHome);
			Guest->SetActorHiddenInGame(false);
			Guests.AddUnique(Guest);
		}
	}
	if (Taken.Num() > 0)
	{
		UE_LOG(LogSofra, Log, TEXT("Goturulen %d misafir yerine dondu."), Taken.Num());
		BuildSeating();
	}
	Taken.Reset();
	TakenInService.Reset();
}

float ASofraDirector::BellDelayNow()
{
	// Zorluk: servis ilerledikce can daha degisken (alt sinir kisalir, ust sinir uzar).
	const float Spread = DelaySpreadPerService * static_cast<int32>(Service);
	// Tur 13: ust sinir 7.5 sn (gec servislerde 11 sn'ye cikan bos bekleme kesildi).
	return Rng.FRandRange(FMath::Max(BellDelayMin - Spread, 1.5f), FMath::Min(BellDelayMax + Spread, 7.5f));
}

float ASofraDirector::ElderDelayNow()
{
	const float Spread = DelaySpreadPerService * static_cast<int32>(Service);
	// Tur 13: ust sinir 5 sn (kadehte 8 sn'ye kadar uzayan bos bekleme kesildi).
	return Rng.FRandRange(FMath::Max(ElderDelayMin - Spread * 0.5f, 1.f), FMath::Min(ElderDelayMax + Spread, 5.f));
}

float ASofraDirector::HintTime() const
{
	// Zorluk: ipucu her serviste biraz daha kisa gosterilir.
	return HintDuration * FMath::Max(0.4f, 1.f - HintShrinkPerService * static_cast<int32>(Service));
}

void ASofraDirector::EndRaid()
{
	// Maskeli cikti: misafirler dogrulur, yemek kaldigi yerden surer.
	EndEyeContact(false);
	if (EyeDemoPhase == 1) { EyeDemoClock = 99.f; TickEyeDemo(0.f); }
	if (Masked) { Masked->ShowCloseFace(false); Masked->EndStage(); }
	TeachPhase = 0;
	bRaid = false;
	FinishTake();
	// Baskin yalancisi goturulmediyse (yarim kaldi) gosterisi de biter.
	if (LiarPhase > 0 && LiarPhase < 3 && LiarRule == Rule_MovedWhileMasked) { Liar.Reset(); LiarPhase = 0; }
	if (Masked && !bTutorialRaid) { Masked->ResetWalk(); }
	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		Guest->SetBowing(false);
		if (Guest != Elder || !bElderFinished) { Guest->SetEating(true); }
	}
	if (WarningGuest.IsValid()) { StopWarning(); }
	SetMusicPitch(1.f);
	StopHeartbeat();
	ResetCandleDim();
	DreadTarget = 0.f;
	++RaidsThisService;
	UE_LOG(LogSofra, Log, TEXT("Maskeli cikti."));
}

// ---------------------------------------------------------------- kurallar

const FSofraRule* ASofraDirector::FindViolatedRule(ESofraAction Action, FName Target) const
{
	for (const FSofraRule& Rule : Rules)
	{
		if (Rule.Action != Action)
		{
			continue;
		}
		if (!Rule.Target.IsNone() && Rule.Target != Target)
		{
			continue;
		}
		if (!Rule.ActiveWhenFlag.IsNone() && !Flags.Contains(Rule.ActiveWhenFlag))
		{
			continue;
		}
		if (!Rule.InactiveWhenFlag.IsNone() && Flags.Contains(Rule.InactiveWhenFlag))
		{
			continue;
		}
		return &Rule;
	}
	return nullptr;
}

void ASofraDirector::ReportAction(ESofraAction Action, FName Target, AActor* Source)
{
	if (bFailed || bInViolation)
	{
		return;
	}

	if (const FSofraRule* Rule = FindViolatedRule(Action, Target))
	{
		TriggerViolation(Rule->Id);
		return;
	}

	ASofraInteractable* Item = Cast<ASofraInteractable>(Source);
	if (Item && Item->bCarry)
	{
		// Tuzluk, kadeh: tuketilmez, ele alinir. Sonrasi UseHeld.
		if (Item->Service == Service && !bServiceDone)
		{
			PickUp(Item);
		}
		return;
	}

	// Serbest eylem: servisin nesnesi yenir/icilir ve servis tamamlanir.
	if (Item && Item->Service == Service && !bServiceDone && Item != Food.Get())
	{
		Item->Consume();
		UE_LOG(LogSofra, Log, TEXT("Serbest eylem: %s"), *Target.ToString());
		CompleteService();
	}
}

bool ASofraDirector::WarnWrongHand(const FVector& HandAt, bool bWrongLeft)
{
	// Her serviste ilk yanlis el can goturmez: yandaki misafir bilegi tutup geri iter, herkes bir an doner.
	if (bHandWarned || bFailed || bInViolation || Seating.Num() == 0)
	{
		return false;
	}
	bHandWarned = true;
	++HumanWrongHandWarn;
	NudgeShots(TEXT("yanlis_el"), 1);
	ResolveRing(3, &HandAt);
	bHoldInput[0] = bHoldInput[1] = false;
	BitePhase = 0;
	EndHint();
	Hurt = FMath::Max(Hurt, 0.4f);
	if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.6f, 1.35f); }
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!bRaid)
	{
		for (ASofraGuest* Guest : Guests)
		{
			if (!Guest) { continue; }
			Guest->SetWatchTarget(Player, 9.f);
			HintGuests.Add(Guest);
		}
	}
	// Yanlis elin tarafindaki misafir bilegi tutar; obur yandaki dogru eli kaldirip gosterir.
	const bool bShowRight = bWrongLeft;
	ASofraGuest* Near = Seating[0].Get();
	ASofraGuest* Left = Seating.Last().Get();
	const FTransform Seat = GetSeat();
	// Komsu oyuncunun GERCEK eline uzanir (havadaki bir noktaya degil); bilek masa hizasinda.
	FVector Wrist = FMath::Lerp(Seat.GetLocation(), HandAt, 0.55f);
	if (const ASofraPlayerPawn* P = GetPawn(); P && !P->GetHandWorld(bWrongLeft).IsNearlyZero()) { Wrist = FMath::Lerp(P->GetHandWorld(bWrongLeft), HandAt, 0.25f); }
	Wrist.Z = HandAt.Z + 3.f;
	ASofraGuest* Grabber = bShowRight ? Left : Near;
	ASofraGuest* Shower = bShowRight ? Near : Left;
	if (Grabber)
	{
		Grabber->SetHandWorld(FVector::DotProduct(Wrist - Grabber->GetActorLocation(), Grabber->GetActorRightVector()) > 0.f, Wrist, 16.f);
		HintGuests.AddUnique(Grabber);
	}
	if (Shower && Shower != Grabber)
	{
		Shower->SetHandPose(bShowRight, ESofraHandPose::Raise, 7.f, 1.5f);
		HintGuests.AddUnique(Shower);
	}
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		// El isinde uzanan el 0.6 sn yerinde kalir (komsu bilegini tutar), sonra cekilir; baska yerde hemen cekilir.
		if (IsHandWork()) { HandPokeUntil = WorkClock + 0.6f; bHandPokeLeft = bWrongLeft; }
		else { Pawn->SetBiteHand(bWrongLeft, false, HandAt, false); }
		Pawn->FocusOn(Wrist, 0.6f, 0.2f);
	}
	GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, 1.6f, false);
	UE_LOG(LogSofra, Log, TEXT("Uyari: WrongHand (can gitmedi)"));
	return true;
}

void ASofraDirector::TriggerViolation(FName RuleId)
{
	++HumanFaults;
	if (RuleId == Rule_WrongHand) { ++HumanWrongHand; }
	if (RuleId == Rule_EyeContact && HumanMode >= 8) { ++HumanEyeViol; UE_LOG(LogSofra, Log, TEXT("INSAN goz: IHLAL (yon %d)."), (int32)EyeDir); }
	ResolveRing(2);
	ShowBalanceArc(false);
	bInViolation = true;
	LastRule = RuleId;
	// Basili tus ihlalden sonra yeniden basilmali: tutmaya devam etmek ikinci ihlali getirmesin.
	bHoldInput[0] = bHoldInput[1] = false;
	BitePhase = 0;
	StopWarning();
	EndHint();
	StopMusic();

	// Hata: sert ses, kizaran ekran, bakis masaya ve can mumlarina savrulur (donen kafalar ve sonen mum gorulsun).
	Hurt = 1.f;
	if (WrongSound)
	{
		UGameplayStatics::PlaySound2D(this, WrongSound);
	}
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetHeldActor(nullptr);
		// Bakis, nereye donuk olursa olsun sonecek can mumuna doner: mum gozunun onunde soner.
		// Sira SnuffNextCandle ile ayni: ilk yanan can mumu.
		const ASofraCandle* Next = nullptr;
		for (const ASofraCandle* Candle : Candles)
		{
			if (Candle && Candle->bLifeCandle && Candle->IsLit())
			{
				Next = Candle;
				break;
			}
		}
		if (Next && Next->Flame)
		{
			Pawn->FocusOn(Next->Flame->GetComponentLocation(), CandleDelay + Pawn->CandleFocusHold, FMath::Min(Pawn->CandleFocusTurnTime, CandleDelay));
		}
		else
		{
			Pawn->FlinchTo(0.f, -13.f);
		}
	}

	// Elindeki nesne masaya doner: tuzluk uzatildigi yere, kadeh kendi yerine.
	if (const ASofraInteractable* Item = Held.Get())
	{
		DropHeld(Item->ItemId == Item_Salt ? SaltOfferSpot : HomeLocation(Item));
	}

	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetStaring(true); }
	}
	if (Masked && Masked->IsWalking())
	{
		// Maskeli de durur ve oyuncuya doner.
		Masked->SetHalted(true);
	}

	FTimerManager& Timers = GetWorldTimerManager();
	Timers.SetTimer(CandleTimer, this, &ASofraDirector::SnuffNextCandle, CandleDelay, false);
	Timers.SetTimer(StareTimer, this, &ASofraDirector::EndViolation, StareDuration, false);
	StartPunishBeat();
	UE_LOG(LogSofra, Log, TEXT("IHLAL: %s"), *RuleId.ToString());
}

void ASofraDirector::SnuffNextCandle()
{
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle && Candle->bLifeCandle && Candle->IsLit())
		{
			Candle->Extinguish();
			if (SnuffSound)
			{
				UGameplayStatics::PlaySound2D(this, SnuffSound);
			}
			break;
		}
	}

	const int32 Left = GetCandlesLeft();
	UE_LOG(LogSofra, Log, TEXT("Mum sondu, kalan can: %d"), Left);
	if (Left <= 0)
	{
		Fail();
	}
}

void ASofraDirector::EndViolation()
{
	if (bFailed)
	{
		return;
	}
	bInViolation = false;
	// Basini yeniden egebilmesi icin kisa bir nefes payi.
	LookTime = -2.f;
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetStaring(false); }
	}
	if (Masked)
	{
		Masked->SetHalted(false);
	}
	StartMusic();
	ShowHint();
}

// ---------------------------------------------------------------- dogrusunu gosterme

ASofraPlayerPawn* ASofraDirector::GetPawn() const
{
	return Cast<ASofraPlayerPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
}

void ASofraDirector::RestoreWatch(ASofraGuest* Guest)
{
	if (!Guest)
	{
		return;
	}
	Guest->SetStaring(false);
	AActor* Target = nullptr;
	float Height = 120.f;
	if (Service >= ESofraService::Soup && Service != ESofraService::Done && HasFlag(Flag_BellRung) && !HasFlag(Flag_ElderDrank) && Guest != FindElder() && Guest != DemoGuest.Get())
	{
		Target = FindElder();
	}
	else if (Service == ESofraService::Goblet && HasFlag(Flag_ToastPoured) && !bServiceDone && !bDutyDone)
	{
		Target = UGameplayStatics::GetPlayerPawn(this, 0);
		Height = 0.f;
	}
	Guest->SetWatchTarget(Target, 4.f, Height);
}

void ASofraDirector::ReleaseHandsLater(ASofraGuest* Guest, float Seconds)
{
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Guest, [Guest]()
	{
		Guest->ReleaseHands();
	}), Seconds, false);
}

void ASofraDirector::ShowHint()
{
	// Ihlalden hemen sonra oyuncunun sagindaki iki misafir (yandaki ve onun yanindaki) ne yapilmasi gerektigini gosterir.
	if (bFailed || bServiceDone || Seating.Num() == 0)
	{
		return;
	}
	HintGuests.Reset();
	HintPhase = 0;
	ASofraGuest* Near = Seating[0].Get();
	ASofraGuest* Next = Seating.Num() > 1 ? Seating[1].Get() : nullptr;
	ASofraGuest* Left = Seating.Last().Get();
	ASofraGuest* Elder = FindElder();
	const FTransform Seat = GetSeat();

	// Kurallar birikir: ipucu servise degil, bozulan kurala gore gosterilir.
	ESofraService Kind = ESofraService::Done;
	if (LastRule == Rule_BeforeBell) { Kind = ESofraService::Bread; }
	else if (LastRule == Rule_ElderFirst) { Kind = ESofraService::Soup; }
	else if (LastRule == Rule_RaisedHead || LastRule == Rule_MovedWhileMasked) { Kind = ESofraService::Masked; }
	else if (LastRule == Rule_SaltWrongWay || LastRule == Rule_SaltRefused || LastRule == Rule_SaltDropped || LastRule == Rule_SaltTwice) { Kind = ESofraService::Salt; }
	else if (LastRule == Rule_Drank || LastRule == Rule_DidNotPour || LastRule == Rule_RaisedAbove) { Kind = ESofraService::Goblet; }

	if (LastRule == Rule_WrongHand)
	{
		// Dogru el: yandakiler o eli kaldirip gosterir (yemek ve tuz sag, kadeh sol).
		const bool bShowRight = !(Service == ESofraService::Goblet && HasFlag(Flag_ToastRung) && !bDutyDone);
		if (!bShowRight && bGobletHands) { return; }
		for (ASofraGuest* Guest : { Near, Left })
		{
			if (!Guest) { continue; }
			Guest->SetWatchTarget(UGameplayStatics::GetPlayerPawn(this, 0), 6.f, 0.f);
			Guest->SetHandPose(bShowRight, ESofraHandPose::Raise, 7.f, 1.5f);
			HintGuests.Add(Guest);
		}
		GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, HintTime(), false);
		UE_LOG(LogSofra, Log, TEXT("Ipucu: yandakiler %s ellerini kaldirip gosteriyor."), bShowRight ? TEXT("sag") : TEXT("sol"));
		return;
	}

	if (LastRule == Rule_OutOfTurn || LastRule == Rule_Spill)
	{
		// El isi: sira yasliden baslar / kasik yavas ve duz kalkar.
		const bool bWave = LastRule == Rule_OutOfTurn;
		for (ASofraGuest* Guest : { Near, Next })
		{
			if (!Guest) { continue; }
			if (bWave && Elder) { Guest->SetWatchTarget(Elder, 6.f); }
			else { Guest->SetHandPose(true, ESofraHandPose::Raise, 2.5f, 0.f); }
			HintGuests.Add(Guest);
		}
		GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, HintTime(), false);
		UE_LOG(LogSofra, Log, TEXT("Ipucu: %s"), bWave ? TEXT("yandakiler yasliya bakiyor (lokma ondan baslar, sira dolasir).") : TEXT("yandakiler kasik elini yavasca, duz kaldiriyor."));
		return;
	}
	switch (Kind)
	{
	case ESofraService::Bread:
		if (HasFlag(Flag_BellRung) || !BellActor.IsValid()) { return; }
		// Cani bekle: cana bakar, eliyle gosterir.
		for (ASofraGuest* Guest : { Near, Next })
		{
			if (!Guest) { continue; }
			Guest->SetWatchTarget(BellActor.Get(), 6.f, 5.f);
			Guest->SetHandWorld(false, BellActor->GetActorLocation() + FVector(0.f, 0.f, 25.f), 6.f);
			HintGuests.Add(Guest);
		}
		break;
	case ESofraService::Soup:
		if (HasFlag(Flag_ElderDrank) || !Elder) { return; }
		// Yasliyi bekle: yasliya bakar, eliyle gosterir.
		for (ASofraGuest* Guest : { Near, Next })
		{
			if (!Guest || Guest == DemoGuest.Get()) { continue; }
			Guest->SetWatchTarget(Elder, 6.f);
			Guest->SetHandWorld(false, Elder->GetActorLocation() + FVector(0.f, 0.f, 105.f), 6.f);
			HintGuests.Add(Guest);
		}
		break;
	case ESofraService::Masked:
		if (!bRaid) { return; }
		// Basini eg: iki yandaki once oyuncuya bakar, sonra yeniden egilir.
		for (ASofraGuest* Guest : { Near, Left })
		{
			if (!Guest) { continue; }
			Guest->SetStaring(true);
			HintGuests.Add(Guest);
		}
		GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, 1.3f, false);
		UE_LOG(LogSofra, Log, TEXT("Ipucu: yandakiler bakip yeniden basini egiyor."));
		return;
	case ESofraService::Salt:
		if (!HasFlag(Flag_SaltOffered) || bDutyDone) { return; }
		// Saga ver: sagdaki elini acip uzatir ve bakar; soldaki onu gosterir.
		if (Near)
		{
			Near->SetWatchTarget(UGameplayStatics::GetPlayerPawn(this, 0), 6.f, 0.f);
			Near->SetHandWorld(false, Seat.GetLocation() + Seat.GetRotation().GetForwardVector() * 60.f + Seat.GetRotation().GetRightVector() * 50.f - FVector(0.f, 0.f, 26.f), 6.f, 1.2f);
			HintGuests.Add(Near);
		}
		if (Left && Near && Left != Near)
		{
			Left->SetHandWorld(false, Near->GetActorLocation() + FVector(0.f, 0.f, 100.f), 6.f);
			HintGuests.Add(Left);
		}
		break;
	case ESofraService::Goblet:
		if (bDutyDone) { return; }
		// Icme, dok: once eli kaldirir, sonra yana indirip doker (HintStep).
		for (ASofraGuest* Guest : { Near, Next })
		{
			if (!Guest) { continue; }
			Guest->SetWatchTarget(nullptr);
			Guest->SetHandPose(false, ESofraHandPose::Raise, 7.f);
			Guest->SetWatchTarget(Elder, 2.f, 0.f);
			HintGuests.Add(Guest);
		}
		GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, 2.f, false);
		UE_LOG(LogSofra, Log, TEXT("Ipucu: yandakiler kadeh elini kaldirip yasliya bakiyor."));
		return;
	default:
		return;
	}
	GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, HintTime(), false);
	UE_LOG(LogSofra, Log, TEXT("Ipucu: %d misafir dogrusunu gosteriyor (%s)."), HintGuests.Num(), ServiceName(Service));
}

void ASofraDirector::HintStep()
{
	// Kadeh ipucunun ikinci yarisi: el yana iner, sarap yere akar.
	for (const TWeakObjectPtr<ASofraGuest>& Entry : HintGuests)
	{
		if (ASofraGuest* Guest = Entry.Get())
		{
			Guest->SetHandPose(false, ESofraHandPose::PourSide, 7.f);
			Guest->SetPouring(true);
		}
	}
	GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, 2.2f, false);
}

void ASofraDirector::EndHint()
{
	GetWorldTimerManager().ClearTimer(HintTimer);
	for (const TWeakObjectPtr<ASofraGuest>& Entry : HintGuests)
	{
		if (ASofraGuest* Guest = Entry.Get())
		{
			Guest->SetPouring(false);
			Guest->ReleaseHand(true);
			if (!bGobletHands) { Guest->ReleaseHand(false); }
			RestoreWatch(Guest);
		}
	}
	HintGuests.Reset();
}

void ASofraDirector::TickHands()
{
	// Tuzluk elden ele: once verenin sag eli tasir, yari yolda alanin sol eli devralir.
	if (Service == ESofraService::Salt)
	{
		if (const ASofraInteractable* Salt = FindItem(Item_Salt))
		{
			const FVector Grip = Salt->GetActorLocation() + FVector(0.f, 0.f, 6.f);
			const float Since = GetWorld()->GetTimeSeconds() - SaltHopStart;
			ASofraGuest* Giver = SaltGiver.Get();
			ASofraGuest* Taker = SaltTaker.Get();
			if (bSaltOffering)
			{
				// Son misafir tuzlugu oyuncuya uzatmis, eli ustunde bekliyor.
				if (Giver) { Giver->SetHandWorld(true, Grip, 14.f); }
			}
			else if (Giver || Taker)
			{
				if (Since < 0.6f)
				{
					if (Giver) { Giver->SetHandWorld(true, Grip, 16.f); }
					if (Taker) { Taker->SetHandWorld(false, Grip, 6.f); }
				}
				else if (Since < 1.15f)
				{
					if (Giver) { Giver->ReleaseHand(true); }
					if (Taker) { Taker->SetHandWorld(false, Grip, 16.f); }
				}
				else
				{
					if (Taker) { Taker->ReleaseHand(false); }
					SaltGiver.Reset();
					SaltTaker.Reset();
				}
			}
		}
	}

	// Kadehler kalkarken ve dokulurken misafirlerin SOL elindedir (yemek sag, kadeh sol).
	if (bGobletHands)
	{
		for (ASofraGuest* Guest : Guests)
		{
			if (!Guest) { continue; }
			if (const AActor* Goblet = GuestGoblets.FindRef(Guest).Get())
			{
				// Cift candan sonra kadeh de obur elde (sag) kalkar.
				Guest->SetHandWorld(bEatLeftNow, Goblet->GetActorLocation() - FVector(0.f, 0.f, 5.f), 18.f);
			}
		}
	}
}

bool ASofraDirector::WantsRing(const ASofraInteractable* Focus) const
{
	if (bIntroScene) { return false; }
	// Final: maskeye bakilinca halka (basili tutulacak).
	if (FinalPhase == 2) { return bFinalLooking; }
	if (bFailed || bInViolation || bServiceDone)
	{
		return false;
	}
	if (const ASofraInteractable* Item = Held.Get())
	{
		// Elde nesne varken: tiklamak bir sey yapacaksa halka.
		if (Item->ItemId == Item_Salt)
		{
			float Yaw = 0.f;
			float Pitch = 0.f;
			GetAim(Yaw, Pitch);
			return FMath::Abs(Yaw) >= SideAimDegrees;
		}
		return true;
	}
	// Ekmek dalgasi: halka yalniz sira sendeyken (yanlis "simdi tikla" isareti olmasin).
	if (Service == ESofraService::Bread && IsHandWork() && !(IsWaveTurn() && bWaveWait)) { return false; }
	return Focus && Focus->Service == Service;
}

void ASofraDirector::Fail()
{
	EndPunishBeat();
	bFailed = true;
	// Yanip bastan baslayinca kontrol ipucu bu oturumda bir daha cikmasin.
	bControlsHintShown = true;
	bControlsHintActive = false;
	ControlsHintAlpha = 0.f;
	FTimerManager& Timers = GetWorldTimerManager();
	for (FTimerHandle* Handle : { &BellTimer, &StareTimer, &ElderTimer, &FollowTimer, &AdvanceTimer, &MaskedTimer, &DemoTimer, &SeqTimer, &DutyTimer, &HintTimer, &MealTimer, &HandDemoTimer, &LiarTimer })
	{
		Timers.ClearTimer(*Handle);
	}
	StopHeartbeat();
	HintGuests.Reset();

	// Can mumlari soner; ortam mumlari goturulme aninda masa ve misafirler gorunsun diye kapi kapanana dek kalir.
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle && Candle->bLifeCandle) { Candle->Extinguish(); }
	}
	// Yaninca oyun basa sarmaz: ayni servis bastan, uc can mumu yeniden yanar; goturulen misafirler goturulmus kalir.
	UE_LOG(LogSofra, Log, TEXT("YANDIN: %s bastan"), ServiceName(Service));
	// Akis testi yalniz -SofraService=3 kosusunda (tuzda) bilerek yanar; baska her yanma testi hemen bitirir.
	if (FParse::Param(FCommandLine::Get(), TEXT("SofraFlow")) && HumanMode == 0 && !(bTestFail && Service == ESofraService::Salt))
	{
		UE_LOG(LogSofra, Error, TEXT("TEST BASARISIZ: beklenmeyen yanma (%s, test adimi %d)"), ServiceName(Service), TestStep);
		FPlatformMisc::RequestExit(false);
	}
	// Once birinci sahis goturulme sahnesi (Job B), ardindan mevcut kart ve servis yeniden baslamasi.
	StartTakenBeat();
}

// ---------------------------------------------------------------- tasinan nesneler: tuz ve kadeh

FTransform ASofraDirector::GetSeat() const
{
	return PlayerSeat ? PlayerSeat->GetActorTransform() : SeatTransform;
}

FVector ASofraDirector::HomeLocation(const AActor* Actor) const
{
	const FTransform* Found = Home.Find(const_cast<AActor*>(Actor));
	return Found ? Found->GetLocation() : (Actor ? Actor->GetActorLocation() : FVector::ZeroVector);
}

void ASofraDirector::BuildSeating()
{
	const FTransform Seat = GetSeat();
	const FVector SeatLocation = Seat.GetLocation();

	// Masanin ortasi: oturanlarin agirlik merkezi.
	FVector Center = SeatLocation;
	int32 Count = 1;
	for (const ASofraGuest* Guest : Guests)
	{
		if (Guest) { Center += Guest->GetActorLocation(); ++Count; }
	}
	Center /= Count;

	// Oyuncunun sagindan baslayip masayi dolasan sira (herkes kendi sagina verir).
	const float SeatAngle = FMath::RadiansToDegrees(FMath::Atan2(SeatLocation.Y - Center.Y, SeatLocation.X - Center.X));
	auto Turn = [Center, SeatAngle](const ASofraGuest& Guest)
	{
		const FVector At = Guest.GetActorLocation();
		const float Angle = FMath::RadiansToDegrees(FMath::Atan2(At.Y - Center.Y, At.X - Center.X));
		return FMath::Fmod(SeatAngle - Angle + 720.f, 360.f);
	};
	TArray<ASofraGuest*> Sorted;
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Sorted.Add(Guest); }
	}
	Sorted.Sort([&Turn](const ASofraGuest& A, const ASofraGuest& B) { return Turn(A) < Turn(B); });
	Seating.Reset();
	for (ASofraGuest* Guest : Sorted)
	{
		Seating.Add(Guest);
	}

	// Her misafirin kadehi: en yakin "Service.Goblet" etiketli esya.
	GuestGoblets.Reset();
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		AActor* Nearest = nullptr;
		float NearestDistance = FMath::Square(160.f);
		for (AActor* Prop : ServiceProps)
		{
			// Son servisin ekmegi de bu etiketi tasir: kadeh degildir.
			if (!Prop || !Prop->ActorHasTag(Tag_Goblet) || Prop->ActorHasTag(TEXT("Service.Bread"))) { continue; }
			const float Distance = FVector::DistSquared2D(Prop->GetActorLocation(), Guest->GetActorLocation());
			if (Distance < NearestDistance)
			{
				NearestDistance = Distance;
				Nearest = Prop;
			}
		}
		if (Nearest) { GuestGoblets.Add(Guest, Nearest); }
	}

	// Tuzlugun oyuncuya uzatildigi yer: onunde, solunda, masanin ustunde.
	const ASofraInteractable* Salt = FindItem(Item_Salt);
	SaltOfferSpot = SeatLocation + Seat.GetRotation().GetForwardVector() * 70.f - Seat.GetRotation().GetRightVector() * 32.f;
	SaltOfferSpot.Z = Salt ? Salt->GetActorLocation().Z : SeatLocation.Z - 37.f;
}

FVector ASofraDirector::GuestTableSpot(const ASofraGuest* Guest) const
{
	if (!Guest)
	{
		return SaltOfferSpot;
	}
	// Misafirin onunde, tabaginin saginda.
	FVector Spot = Guest->GetActorLocation() + Guest->GetActorForwardVector() * 62.f + Guest->GetActorRightVector() * 22.f;
	Spot.Z = SaltOfferSpot.Z;
	return Spot;
}

void ASofraDirector::ResetProps()
{
	Moves.Reset();
	Held.Reset();
	for (const TPair<TWeakObjectPtr<AActor>, FTransform>& Pair : Home)
	{
		if (AActor* Actor = Pair.Key.Get())
		{
			Actor->SetActorLocationAndRotation(Pair.Value.GetLocation(), Pair.Value.GetRotation());
		}
	}
}

void ASofraDirector::MoveProp(AActor* Actor, const FVector& Location, const FRotator& Rotation, float Duration, float Delay)
{
	if (!Actor)
	{
		return;
	}
	if (Delay <= 0.f)
	{
		Moves.RemoveAll([Actor](const FPropMove& Move) { return Move.Actor == Actor; });
	}
	FPropMove Move;
	Move.Actor = Actor;
	Move.ToLocation = Location;
	Move.ToRotation = Rotation.Quaternion();
	Move.Duration = FMath::Max(Duration, 0.01f);
	Move.Delay = Delay;
	Moves.Add(Move);
}

void ASofraDirector::TickMoves(float DeltaSeconds)
{
	for (int32 Index = Moves.Num() - 1; Index >= 0; --Index)
	{
		FPropMove& Move = Moves[Index];
		AActor* Actor = Move.Actor.Get();
		if (!Actor)
		{
			Moves.RemoveAt(Index);
			continue;
		}
		if (Move.Delay > 0.f)
		{
			Move.Delay -= DeltaSeconds;
			continue;
		}
		if (!Move.bStarted)
		{
			Move.bStarted = true;
			Move.FromLocation = Actor->GetActorLocation();
			Move.FromRotation = Actor->GetActorQuat();
		}
		Move.Elapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(Move.Elapsed / Move.Duration, 0.f, 1.f);
		const float Smooth = FMath::SmoothStep(0.f, 1.f, Alpha);
		Actor->SetActorLocationAndRotation(FMath::Lerp(Move.FromLocation, Move.ToLocation, Smooth), FQuat::Slerp(Move.FromRotation, Move.ToRotation, Smooth));
		if (Alpha >= 1.f)
		{
			Moves.RemoveAt(Index);
		}
	}
}

void ASofraDirector::GetAim(float& OutYaw, float& OutPitch) const
{
	OutYaw = 0.f;
	OutPitch = 0.f;
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FRotator View = Camera->GetCameraRotation();
		// Arti: saga, eksi: sola. Koltugun baktigi yone gore.
		OutYaw = FMath::FindDeltaAngleDegrees(GetSeat().Rotator().Yaw, View.Yaw);
		OutPitch = FRotator::NormalizeAxis(View.Pitch);
	}
}

void ASofraDirector::PlayerInteract(ASofraInteractable* Focus)
{
	// Finalde tek tik bir sey yapmaz: maske basili tutularak alinir (TickFinal).
	if (bFailed || bInViolation || Service == ESofraService::Done || GobletPhase > 0 || !IsMealService())
	{
		return;
	}
	if (Held.IsValid())
	{
		UseHeld();
		return;
	}
	if (Focus && Focus == Food.Get())
	{
		// Yemek tek tikla yenmez: basili tutulur (TickMeal).
		return;
	}
	if (Focus)
	{
		// El nesneye uzanir: tiklamanin bir karsiligi oldugu gorulsun.
		if (ASofraPlayerPawn* Pawn = GetPawn())
		{
			Pawn->ReachTo(Focus->GetActorLocation(), bInteractLeft);
		}
		// El kurali (corbadan beri): kadeh sol elle alinir. Tuzlugun eli tuz el isinde (PickUp) denetlenir.
		if (Focus->bCarry && Focus->ItemId != Item_Salt && Service >= ESofraService::Soup && Focus->Service == Service && !bServiceDone
			&& !FindViolatedRule(Focus->Action, Focus->ItemId) && bInteractLeft != (Focus->ItemId == Item_Goblet && !bEatLeftNow))
		{
			UE_LOG(LogSofra, Log, TEXT("Yanlis el: %s %s elle alinmak istendi."), *Focus->ItemId.ToString(), bInteractLeft ? TEXT("sol") : TEXT("sag"));
			if (!WarnWrongHand(Focus->GetActorLocation(), bInteractLeft)) { TriggerViolation(Rule_WrongHand); }
			return;
		}
		ReportAction(Focus->Action, Focus->ItemId, Focus);
	}
}

void ASofraDirector::PickUp(ASofraInteractable* Item)
{
	// Tuzluk yalniz komsu uzatirken alinir (masadaki tuzluga uzanmak bir sey yapmaz).
	if ((Item->ItemId == Item_Salt && !bSaltOffering) || Item->ItemId == Item_Goblet)
	{
		return;
	}
	Moves.RemoveAll([Item](const FPropMove& Move) { return Move.Actor == Item; });
	// Elde iken bakis taramasini kesmesin.
	Item->SetActorEnableCollision(false);
	Held = Item;
	HeldSince = GetWorld()->GetTimeSeconds();
	StopWarning();
	EndHint();
	bHeldLeft = bInteractLeft;
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetHeldLeft(bHeldLeft);
		Pawn->SetHeldActor(Item);
	}
	if (Item->ItemId == Item_Salt)
	{
		// Uzatan misafir elini geri ceker.
		if (ASofraGuest* Giver = SaltGiver.Get()) { Giver->ReleaseHand(true); }
		SaltGiver.Reset();
		bSaltOffering = false;
		UE_LOG(LogSofra, Log, TEXT("Ele alindi: %s (%s el)"), *Item->ItemId.ToString(), bHeldLeft ? TEXT("sol") : TEXT("sag"));
		// Tek el kurali (kadehle ayni): yemek eli yer, OBUR el tutar. Varsayilan yemek eli sag -> tuzluk sol elle.
		if (bHeldLeft != !bEatLeftNow)
		{
			SaltFail(Rule_WrongHand, TEXT("tuzlugu yanlis elle aldi"));
			return;
		}
		ResolveRing(1);
		SaltShakes = 0;
		// Elde: tabaga bir kez silk, sonra saga ver; halka tuzlugu izler.
		const float Win = SaltHoldWin[FMath::Clamp(SaltRound, 0, 2)];
		GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, Win, false);
		ShowTimingRing(Item->GetActorLocation(), Win, Item);
		UE_LOG(LogSofra, Log, TEXT("Tuz: alindi (%s el), tur %d/%d, %.1f sn."), bHeldLeft ? TEXT("sol") : TEXT("sag"), SaltRound + 1, SaltRounds, Win);
		return;
	}
	UE_LOG(LogSofra, Log, TEXT("Ele alindi: %s (%s el)"), *Item->ItemId.ToString(), bHeldLeft ? TEXT("sol") : TEXT("sag"));
}

void ASofraDirector::DropHeld(const FVector& Location)
{
	ASofraInteractable* Item = Held.Get();
	Held.Reset();
	if (!Item)
	{
		return;
	}
	Item->SetActorEnableCollision(true);
	const FTransform* HomeTransform = Home.Find(Item);
	MoveProp(Item, Location, HomeTransform ? HomeTransform->Rotator() : FRotator::ZeroRotator, 0.35f);
}

void ASofraDirector::UseHeld()
{
	ASofraInteractable* Item = Held.Get();
	// Alirken yanlislikla cift tiklamak kural bozmasin.
	if (!Item || bServiceDone || GetWorld()->GetTimeSeconds() - HeldSince < 0.35f)
	{
		return;
	}
	float Yaw = 0.f;
	float Pitch = 0.f;
	GetAim(Yaw, Pitch);

	if (Item->ItemId == Item_Salt)
	{
		if (Yaw <= -SideAimDegrees)
		{
			// Geldigi yone geri vermek.
			SaltFail(Rule_SaltWrongWay, TEXT("geldigi yone geri verdi"));
			return;
		}
		if (Yaw < SideAimDegrees)
		{
			// Tabaga bakarken: tuzlugu tutan elle (ayni tus) BIR kez silk. Ne saga ne tabaga: bir sey olmaz.
			if (Pitch > -14.f) { return; }
			if (bInteractLeft != bHeldLeft) { SaltFail(Rule_WrongHand, TEXT("obur elle silkti")); return; }
			if (++SaltShakes >= 2) { SaltFail(Rule_SaltTwice, TEXT("iki kez silkti")); return; }
			if (RightSound) { UGameplayStatics::PlaySound2D(this, RightSound, 0.25f, 1.9f); }
			// Sicak isaret: sagdaki komsu belli belirsiz basini sallar.
			if (ASofraGuest* Near = Seating.Num() > 0 ? Seating[0].Get() : nullptr) { Near->Nod(); }
			UE_LOG(LogSofra, Log, TEXT("Tuz: silkildi."));
			return;
		}
		// Saga vermek: obur elle (tus) ve once bir kez silkmis olarak.
		if (bInteractLeft == bHeldLeft) { SaltFail(Rule_WrongHand, TEXT("ayni elle karsiya uzandi")); return; }
		if (SaltShakes == 0) { SaltFail(Rule_SaltTwice, TEXT("silkmeden gecirdi")); return; }
		ASofraGuest* Right = Seating.Num() > 0 ? Seating[0].Get() : nullptr;
		DropHeld(GuestTableSpot(Right));
		// Oyuncunun eli tuzlugu sagdakine kadar goturur; sagdaki sol eliyle alir.
		if (ASofraPlayerPawn* Pawn = GetPawn())
		{
			Pawn->SetHeldActor(Item, 0.4f);
		}
		if (Right)
		{
			Right->SetHandWorld(false, GuestTableSpot(Right) + FVector(0.f, 0.f, 6.f), 9.f);
			ReleaseHandsLater(Right, 1.4f);
		}
		GetWorldTimerManager().ClearTimer(DutyTimer);
		for (ASofraGuest* Guest : Guests)
		{
			if (Guest) { Guest->SetWatchTarget(nullptr); }
		}
		UE_LOG(LogSofra, Log, TEXT("Tuzluk saga gecirildi."));
		UE_LOG(LogSofra, Log, TEXT("Tuz: gecirildi, tur %d/%d."), SaltRound + 1, SaltRounds);
		ResolveRing(1);
		SaltNextRound(false);
		return;
	}

	if (Item->ItemId == Item_Goblet)
	{
		// Yere dokmek: yana ve asagi bakarken (ya da iyice asagi). Baska her yone tiklamak icmektir.
		const bool bPour = (Pitch <= -SideAimDegrees && FMath::Abs(Yaw) >= SideAimDegrees) || Pitch <= -45.f;
		if (!bPour)
		{
			TriggerViolation(Rule_Drank);
			return;
		}
		Held.Reset();
		Item->SetActorEnableCollision(true);
		// El kadehi egip yere doker, sonra masaya birakir.
		if (ASofraPlayerPawn* Pawn = GetPawn())
		{
			Pawn->SetHeldActor(Item, 2.f);
			Pawn->StartPour(1.5f);
		}
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FRotator View = Camera->GetCameraRotation();
			const FVector Tip = Camera->GetCameraLocation() + View.Vector() * 46.f - FVector(0.f, 0.f, 14.f);
			MoveProp(Item, Tip, FRotator(0.f, View.Yaw, bHeldLeft ? -115.f : 115.f), 0.35f);
		}
		const FTransform* HomeTransform = Home.Find(Item);
		MoveProp(Item, HomeLocation(Item), HomeTransform ? HomeTransform->Rotator() : FRotator::ZeroRotator, 0.5f, 1.5f);
		GetWorldTimerManager().ClearTimer(DutyTimer);
		for (ASofraGuest* Guest : Guests)
		{
			if (Guest) { Guest->SetWatchTarget(nullptr); }
		}
		UE_LOG(LogSofra, Log, TEXT("Kadeh yere dokuldu."));
		DutyDone();
	}
}

void ASofraDirector::SaltHop()
{
	ASofraInteractable* Salt = FindItem(Item_Salt);
	if (!Salt || bFailed || bServiceDone || !Seating.IsValidIndex(SaltIndex))
	{
		return;
	}
	if ((SaltIndex == 0 || !Seating.IsValidIndex(SaltIndex + 1)) && (bRaid || bInViolation))
	{
		// Baskin ya da ihlal bitsin, tuzluk sonra yola cikar.
		GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::SaltHop, 0.3f, false);
		return;
	}
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetWatchTarget(nullptr); }
	}
	ASofraGuest* From = Seating[SaltIndex].Get();
	const FTransform* SaltHome = Home.Find(Salt);
	const FRotator Upright = SaltHome ? SaltHome->Rotator() : Salt->GetActorRotation();
	// Ilk tur yavas (once izle), sonraki turlar hizli.
	const float F = SaltRound == 0 ? 1.f : 0.5f;

	if (Seating.IsValidIndex(SaltIndex + 1))
	{
		// Bir sonraki misafire: veren alana, alan verene bakar.
		ASofraGuest* To = Seating[SaltIndex + 1].Get();
		// Elden ele: veren sag eliyle kaldirip uzatir, alan sol eliyle alip onune koyar (eller: TickHands).
		const FVector Handoff = (GuestTableSpot(From) + GuestTableSpot(To)) * 0.5f + FVector(0.f, 0.f, 20.f);
		MoveProp(Salt, Handoff, Upright, 0.5f * F);
		MoveProp(Salt, GuestTableSpot(To), Upright, 0.45f * F, 0.62f * F);
		// Alan misafir tabaginin ustunde tuzlugu BIR kez silker (oyuncu bunu izleyerek ogrenir).
		MoveProp(Salt, GuestTableSpot(To) + FVector(0.f, 0.f, 10.f), Upright + FRotator(0.f, 0.f, 28.f), 0.1f * F, 1.1f * F);
		MoveProp(Salt, GuestTableSpot(To), Upright, 0.12f * F, 1.22f * F);
		SaltGiver = From;
		SaltTaker = To;
		SaltHopStart = GetWorld()->GetTimeSeconds();
		if (From && To)
		{
			From->SetWatchTarget(To, 5.f);
			To->SetWatchTarget(From, 5.f);
		}
		++SaltIndex;
		GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::SaltHop, (SaltHopInterval + 0.3f) * F, false);
		return;
	}

	// Son misafir (oyuncunun solundaki) tuzlugu oyuncuya uzatir ve ona bakarak bekler.
	MoveProp(Salt, SaltOfferSpot, Upright, 0.5f);
	SaltGiver = From;
	SaltTaker.Reset();
	bSaltOffering = true;
	if (From)
	{
		From->SetWatchTarget(UGameplayStatics::GetPlayerPawn(this, 0), 5.f, 0.f);
	}
	SetFlag(Flag_SaltOffered);
	// Yakalama penceresi: tuzlukta daralan halka (yalniz "simdi" der; hangi el misafirlerden ogrenilir).
	const float Win = SaltOfferWin[FMath::Clamp(SaltRound, 0, 2)] + 0.5f;
	GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, Win, false);
	ShowTimingRing(SaltOfferSpot, Win, FindItem(Item_Salt));
	UE_LOG(LogSofra, Log, TEXT("Tuzluk oyuncuya uzatildi."));
	UE_LOG(LogSofra, Log, TEXT("Tuz turu %d/%d (yon=sag, el=%s): pencere %.1f sn."), SaltRound + 1, SaltRounds, bEatLeftNow ? TEXT("sag") : TEXT("sol"), Win);
}

void ASofraDirector::SaltFail(FName Rule, const TCHAR* Why)
{
	// Tuz turu bozuldu: tuzluk masaya duser, tur sayilir; sonraki tur soldaki komsudan yeniden uzatilir.
	ASofraInteractable* Salt = FindItem(Item_Salt);
	GetWorldTimerManager().ClearTimer(DutyTimer);
	if (Salt && Held.Get() == Salt)
	{
		DropHeld(SaltOfferSpot);
		if (ASofraPlayerPawn* Pawn = GetPawn()) { Pawn->SetHeldActor(Salt, 0.02f); }
	}
	else if (Salt)
	{
		const FTransform* SaltHome = Home.Find(Salt);
		MoveProp(Salt, SaltOfferSpot, SaltHome ? SaltHome->Rotator() : Salt->GetActorRotation(), 0.18f);
	}
	if (ASofraGuest* Giver = SaltGiver.Get()) { Giver->ReleaseHand(true); }
	SaltGiver.Reset();
	bSaltOffering = false;
	if (Rule == Rule_SaltDropped && WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.5f, 0.6f); }
	const FVector At = Salt ? Salt->GetActorLocation() : SaltOfferSpot;
	UE_LOG(LogSofra, Log, TEXT("Tuz: hata %s (%s), tur %d/%d."), *Rule.ToString(), Why, SaltRound + 1, SaltRounds);
	if (!(Rule == Rule_WrongHand && WarnWrongHand(At, bInteractLeft))) { WorkFault(Rule, Why, &At); }
	SaltNextRound(true);
}

void ASofraDirector::SaltNextRound(bool bFromLeft)
{
	++SaltRound;
	SaltShakes = 0;
	if (SaltRound >= SaltRounds)
	{
		UE_LOG(LogSofra, Log, TEXT("Tuz turlari bitti."));
		DutyDone();
		return;
	}
	// Basarili turda tuzluk sagdaki komsudan masayi dolasir; bozulan turda soldaki komsu yeniden uzatir.
	SaltIndex = bFromLeft ? FMath::Max(Seating.Num() - 1, 0) : 0;
	GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::SaltHop, bFromLeft ? 1.2f : 0.6f, false);
}

void ASofraDirector::DutyTimeout()
{
	// Yapilmasi gereken yapilmadi: uzatilan tuzluk alinmadi/gecirilmedi ya da kadeh dokulmedi.
	if (bFailed || bServiceDone || bDutyDone)
	{
		return;
	}
	// Baskin (goz temasi oyunu) suresince oyuncu kimildayamaz: o sure sayilmaz, gorev bekler.
	if (bRaid)
	{
		GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, 4.f, false);
		return;
	}
	const bool bSalt = Service == ESofraService::Salt;
	if (bSalt && bInViolation)
	{
		// Ihlal (baska kural) surerken tuz penceresi durur: tuzluk ikinci kez cezalandirmaz.
		GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, 1.5f, false);
		if (const ASofraInteractable* Salt = FindItem(Item_Salt)) { ShowTimingRing(Salt->GetActorLocation(), 1.5f, Salt); }
		return;
	}
	if (bSalt)
	{
		SaltFail(Rule_SaltDropped, Held.IsValid() ? TEXT("elde tutarken sure doldu") : TEXT("uzatilan tuzluk alinmadi"));
		return;
	}
	GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, (bSalt ? SaltPatience : ToastPatience) + StareDuration, false);
	if (!bInViolation)
	{
		TriggerViolation(bSalt ? Rule_SaltRefused : Rule_DidNotPour);
	}
}

void ASofraDirector::DutyDone()
{
	// Servisin ozel isi dogru yapildi: onay; yemek surer, servis yasli bitirince kapanir.
	bDutyDone = true;
	ResolveRing(1);
	DutyDoneAt = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().ClearTimer(DutyTimer);
	if (RightSound)
	{
		UGameplayStatics::PlaySound2D(this, RightSound, 0.6f);
	}
	for (ASofraGuest* Guest : { Seating.Num() > 0 ? Seating[0].Get() : nullptr, Seating.Num() > 1 ? Seating.Last().Get() : nullptr })
	{
		if (Guest) { Guest->Nod(); }
	}
	UE_LOG(LogSofra, Log, TEXT("Gorev tamam (%s): yemek suruyor, tabakta %d lokma."), ServiceName(Service), BitesLeft);
}

void ASofraDirector::ToastBell()
{
	if (bFailed || bServiceDone)
	{
		return;
	}
	// Servis 5'te ilk cift can kadehten once gelir (kadeh obur elle kalksin); o ve ogreticisi bitsin.
	const bool bSwapFirst = (SwapsLeft >= 2 && BitesLeft >= 2) || GetWorld()->GetTimeSeconds() - SwapAt < SwapGrace + 3.f || LiarPhase != 0;
	if (bInViolation || bRaid || bSwapFirst)
	{
		// Ihlal ya da baskin bitsin, sonra.
		GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::ToastBell, 1.f, false);
		return;
	}
	// Can iki kez calar: kadeh zamani.
	SetFlag(Flag_ToastRung);
	if (BellSound)
	{
		UGameplayStatics::PlaySound2D(this, BellSound);
		FTimerHandle Second;
		GetWorldTimerManager().SetTimer(Second, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			UGameplayStatics::PlaySound2D(this, BellSound);
		}), 0.5f, false);
	}
	ASofraGuest* Ringer = FindElder();
	if (Ringer && BellActor.IsValid())
	{
		Ringer->SetHandWorld(false, BellActor->GetActorLocation() + FVector(0.f, 0.f, 12.f), 12.f, 3.5f);
		GetWorldTimerManager().SetTimer(BellHandTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (ASofraGuest* Elder = FindElder()) { Elder->ReleaseHand(false); }
		}), 1.6f, false);
	}
	StopWarning();
	GobletRound = 0;
	ToastRaise();
}

void ASofraDirector::ToastRaise()
{
	// Yasli kadehini kaldirir, digerleri hemen ardindan. Kimse icmez.
	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		// Lokmalar birakilir: eller kadehe gider.
		Guest->SetEating(false);
		if (AActor* Goblet = GuestGoblets.FindRef(Guest).Get())
		{
			const FVector Up = Guest->GetActorLocation() + Guest->GetActorForwardVector() * 46.f - Guest->GetActorRightVector() * (bEatLeftNow ? -16.f : 16.f) + FVector(0.f, 0.f, 118.f);
			MoveProp(Goblet, Up, Goblet->GetActorRotation(), 0.8f, Guest == Elder ? 0.f : FMath::FRandRange(0.5f, 0.9f));
		}
		if (Guest != Elder) { Guest->SetWatchTarget(Elder, 4.f); }
	}
	// Kadehler sol elde kalkar (TickHands).
	bGobletHands = true;
	if (Elder && GuestGoblets.FindRef(Elder).IsValid())
	{
		GobletElderBase = Elder->GetActorLocation() + Elder->GetActorForwardVector() * 46.f - Elder->GetActorRightVector() * (bEatLeftNow ? -16.f : 16.f) + FVector(0.f, 0.f, 118.f);
	}
	GobletStartRound();
	UE_LOG(LogSofra, Log, TEXT("Can caldi (kadeh): kadehler kalkti."));
}

void ASofraDirector::GobletStartRound()
{
	// Kaldirma ani: oyuncunun kadehinde daralan halka; dogru elin tusu basili tutulunca kadeh kalkar.
	GobletPhase = 1;
	GobletPhaseT = 0.f;
	GobletT = 0.f;
	GobletGood = GobletAbove = 0.f;
	GobletH = -12.f;
	GobletE = 0.f;
	GobletMouse = 0.f;
	bGobletLeft = !bEatLeftNow;
	bGobletWrongPrev = bHoldInput[bGobletLeft ? 0 : 1];
	if (const ASofraInteractable* Goblet = FindItem(Item_Goblet)) { ShowTimingRing(RingPoint(Goblet), GobletRaiseWin, Goblet); }
	// Ilk kadehte bakis bir an yaslinin kadehine yonlendirilir (kilitlemez; servis 5'te bir kez).
	if (GobletRound == 0 && !GobletElderBase.IsZero())
	{
		if (ASofraPlayerPawn* Pawn = GetPawn()) { Pawn->FocusOn(GobletElderBase, 1.f, 0.6f); }
	}
	UE_LOG(LogSofra, Log, TEXT("Kadeh %d/%d: kaldir (%s el, pencere %.1f sn)."), GobletRound + 1, GobletRounds, bGobletLeft ? TEXT("sol") : TEXT("sag"), GobletRaiseWin);
}

void ASofraDirector::GobletFault(FName Rule, const TCHAR* Why)
{
	// Kadeh hatasi: kadeh masaya iner, tur bastan (kaldirma halkasi). Ilk hata bedava (komsu durter).
	const FVector At = GobletAt.IsZero() ? (FindItem(Item_Goblet) ? FindItem(Item_Goblet)->GetActorLocation() : FVector::ZeroVector) : GobletAt;
	if (ASofraInteractable* Goblet = FindItem(Item_Goblet))
	{
		const FTransform* HT = Home.Find(Goblet);
		MoveProp(Goblet, HomeLocation(Goblet), HT ? HT->Rotator() : Goblet->GetActorRotation(), 0.3f);
	}
	UE_LOG(LogSofra, Log, TEXT("Kadeh: hata %s (%s), kadeh %d/%d."), *Rule.ToString(), Why, GobletRound + 1, GobletRounds);
	if (!(Rule == Rule_WrongHand && WarnWrongHand(At, !bGobletLeft))) { WorkFault(Rule, Why, &At); }
	GobletStartRound();
}

void ASofraDirector::GobletEndRound()
{
	// Oyuncu icti: kadeh agza gider, masaya iner; misafirlerin kadehleri de iner. Uc kadeh bitince gorev tamam.
	GobletPhase = 0;
	SetHoldInput(false, false);
	SetHoldInput(false, true);
	++GobletRound;
	if (ASofraInteractable* Goblet = FindItem(Item_Goblet))
	{
		const FTransform* HT = Home.Find(Goblet);
		if (ASofraPlayerPawn* Pawn = GetPawn()) { MoveProp(Goblet, Pawn->GetMouthPoint() + FVector(0.f, 0.f, -4.f), Goblet->GetActorRotation() + FRotator(0.f, 0.f, bGobletLeft ? 40.f : -40.f), 0.35f); }
		MoveProp(Goblet, HomeLocation(Goblet), HT ? HT->Rotator() : Goblet->GetActorRotation(), 0.5f, 0.9f);
	}
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		if (AActor* GG = GuestGoblets.FindRef(Guest).Get())
		{
			const FTransform* HT = Home.Find(GG);
			MoveProp(GG, HomeLocation(GG), HT ? HT->Rotator() : FRotator::ZeroRotator, 0.6f, 0.3f);
		}
		Guest->SetWatchTarget(nullptr);
	}
	GetWorldTimerManager().SetTimer(SeqTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		bGobletHands = false;
		ASofraGuest* Elder = FindElder();
		for (ASofraGuest* Guest : Guests)
		{
			if (!Guest) { continue; }
			Guest->ReleaseHand(bEatLeftNow);
			if (!bServiceDone && (Guest != Elder || !bElderFinished)) { Guest->SetEating(true); }
		}
		if (GobletRound < GobletRounds && !bFailed && !bServiceDone)
		{
			// Sonraki kadeh: kisa bir yemek arasindan sonra yasli yeniden kaldirir.
			GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::ToastRaise, 1.2f, false);
		}
	}), 1.f, false);
	if (GobletRound >= GobletRounds)
	{
		SetFlag(Flag_ToastPoured);
		UE_LOG(LogSofra, Log, TEXT("Kadeh: uc kadeh bitti."));
		DutyDone();
	}
}

void ASofraDirector::TickGoblet(float DeltaSeconds)
{
	// Baskin ya da ihlal surerken kadeh isi durur (sure islemez).
	if (bInViolation || bRaid || bFailed || bServiceDone) { return; }
	const int32 K = FMath::Clamp(GobletRound, 0, 2);
	const bool bHold = bHoldInput[bGobletLeft ? 1 : 0];
	const bool bWrong = bHoldInput[bGobletLeft ? 0 : 1];
	const bool bWrongPress = bWrong && !bGobletWrongPrev;
	bGobletWrongPrev = bWrong;
	GobletPhaseT += DeltaSeconds;
	ASofraInteractable* Goblet = FindItem(Item_Goblet);
	ASofraGuest* Elder = FindElder();
	AActor* ElderGoblet = Elder ? GuestGoblets.FindRef(Elder).Get() : nullptr;
	if (GobletPhase == 1)
	{
		if (bWrongPress && !bHold) { GobletFault(Rule_WrongHand, TEXT("kadehi obur elle kaldirdi")); return; }
		if (bHold)
		{
			ResolveRing(1);
			GobletPhase = 2;
			GobletPhaseT = 0.f;
			UE_LOG(LogSofra, Log, TEXT("Kadeh: kaldirildi (%s el)."), bGobletLeft ? TEXT("sol") : TEXT("sag"));
		}
		else if (GobletPhaseT > GobletRaiseWin) { GobletFault(Rule_DidNotPour, TEXT("kadehi kaldirmadi")); return; }
		else { return; }
	}
	// Yaslinin kadehi agir agir iner kalkar; 3. kadehte bir sahte hamle (ani inis).
	if (GobletPhase == 2)
	{
		GobletT += DeltaSeconds;
		const float W = GobletSpeed[K] / 8.f;
		GobletE = 8.f * FMath::Sin(W * GobletT) + 2.5f * FMath::Sin(2.3f * W * GobletT + 1.f);
		if (K == 2 && GobletT > 2.f && GobletT < 2.6f) { GobletE -= 7.f * FMath::Sin(PI * (GobletT - 2.f) / 0.6f); }
		GobletH = FMath::Clamp(GobletH + GobletMouse * 0.5f, -20.f, 20.f);
		GobletMouse = 0.f;
		if (!bHold) { GobletFault(Rule_ElderFirst, TEXT("yasli icmeden kadehi indirdi")); return; }
		const float D = GobletE - GobletH;
		if (D >= 0.f && D <= GobletBand[K]) { GobletGood += DeltaSeconds; }
		// Yaslininkinden belirgin yukari (>1.5 cm) durmak birikir; altina donunce yavasca silinir (kisa takip gecikmesi affedilir).
		if (D >= -2.5f) { GobletAbove = FMath::Max(0.f, GobletAbove - DeltaSeconds); }
		if (D < -2.5f)
		{
			GobletAbove += DeltaSeconds;
			if (GobletAbove > 0.9f) { UE_LOG(LogSofra, Log, TEXT("Kadeh: ustte (E=%.1f H=%.1f T=%.2f)."), GobletE, GobletH, GobletT); GobletFault(Rule_RaisedAbove, TEXT("kadehi yaslininkinden yukari kaldirdi")); return; }
		}
		if (GobletGood >= GobletNeed[K])
		{
			UE_LOG(LogSofra, Log, TEXT("Kadeh %d/%d: bantta %.2f sn, ustte %.2f sn; yasli iciyor."), GobletRound + 1, GobletRounds, GobletGood, GobletAbove);
			GobletPhase = 3;
			GobletPhaseT = 0.f;
		}
	}
	else if (GobletPhase == 3)
	{
		if (!bHold) { GobletFault(Rule_ElderFirst, TEXT("yasli icerken kadehi indirdi")); return; }
		if (GobletPhaseT > 1.2f)
		{
			GobletPhase = 4;
			GobletPhaseT = 0.f;
			if (Goblet) { ShowTimingRing(GobletAt, GobletReleaseWin, Goblet); }
			UE_LOG(LogSofra, Log, TEXT("Kadeh: yasli icti, simdi birak."));
		}
	}
	else if (GobletPhase == 4)
	{
		if (!bHold || GobletPhaseT > GobletReleaseWin)
		{
			ResolveRing(1);
			UE_LOG(LogSofra, Log, TEXT("Kadeh: icildi%s."), bHold ? TEXT(" (birakma beklendi)") : TEXT(""));
			GobletEndRound();
			return;
		}
	}
	// Gorunum: yaslinin kadehi E kadar oynar (3-4'te agzina egilir); oyuncunun kadehi bakisin onunde H kadar.
	if (ElderGoblet && !GobletElderBase.IsZero())
	{
		const bool bDrink = GobletPhase >= 3;
		const FVector To = GobletElderBase + FVector(0.f, 0.f, bDrink ? 14.f : GobletE * 0.8f) - (bDrink && Elder ? Elder->GetActorForwardVector() * 22.f : FVector::ZeroVector);
		ElderGoblet->SetActorLocation(FMath::VInterpTo(ElderGoblet->GetActorLocation(), To, DeltaSeconds, 10.f));
		if (bDrink && Elder) { ElderGoblet->SetActorRotation(FRotator(0.f, Elder->GetActorRotation().Yaw, 0.f) + FRotator(-50.f, 0.f, 0.f)); }
	}
	if (Goblet)
	{
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FRotator View = Camera->GetCameraRotation();
			const FVector Fwd = FRotator(0.f, View.Yaw, 0.f).Vector();
			const FVector Right = FRotationMatrix(FRotator(0.f, View.Yaw, 0.f)).GetUnitAxis(EAxis::Y);
			GobletAt = Camera->GetCameraLocation() + Fwd * 68.f + Right * (bGobletLeft ? -20.f : 20.f) + FVector(0.f, 0.f, -24.f + GobletH * 0.7f);
			Moves.RemoveAll([Goblet](const FPropMove& Move) { return Move.Actor == Goblet; });
			Goblet->SetActorLocation(FMath::VInterpTo(Goblet->GetActorLocation(), GobletAt, DeltaSeconds, 14.f));
			const FTransform* HT = Home.Find(Goblet);
			Goblet->SetActorRotation(HT ? HT->Rotator() : FRotator::ZeroRotator);
		}
	}
}

bool ASofraDirector::GetGobletGauge(FVector& OutAt, float& OutElder, float& OutPlayer, float& OutBand, float& OutProgress, bool& bOutGood, bool& bOutAbove) const
{
	if (GobletPhase < 2 || bInViolation) { return false; }
	const int32 K = FMath::Clamp(GobletRound, 0, 2);
	const ASofraInteractable* Goblet = FindItem(Item_Goblet);
	OutAt = Goblet ? Goblet->GetActorLocation() : GobletAt;
	// -20..+20 cm -> 0..1
	OutElder = (GobletE + 20.f) / 40.f;
	OutPlayer = (GobletH + 20.f) / 40.f;
	OutBand = GobletBand[K] / 40.f;
	OutProgress = GobletPhase >= 3 ? 1.f : FMath::Clamp(GobletGood / GobletNeed[K], 0.f, 1.f);
	const float D = GobletE - GobletH;
	bOutGood = D >= 0.f && D <= GobletBand[K];
	bOutAbove = D < -2.5f;
	return true;
}

void ASofraDirector::ToastPour()
{
	if (bFailed)
	{
		return;
	}
	// Herkes kadehini yanina indirip yere doker; gozler kadehte.
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		if (AActor* Goblet = GuestGoblets.FindRef(Guest).Get())
		{
			const float HandSign = bEatLeftNow ? -1.f : 1.f;
			const FVector Side = Guest->GetActorLocation() - Guest->GetActorRightVector() * 56.f * HandSign + Guest->GetActorForwardVector() * 6.f + FVector(0.f, 0.f, 104.f);
			MoveProp(Goblet, Side, FRotator(0.f, Guest->GetActorRotation().Yaw, -115.f * HandSign), 0.6f);
			Guest->SetWatchTarget(Goblet, 5.f, 0.f);
			// Egilen kadehten yere sarap akar.
			Guest->SetPouring(true);
		}
	}
	SetFlag(Flag_ToastPoured);
	GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::ToastWait, 2.f, false);
	UE_LOG(LogSofra, Log, TEXT("Misafirler kadehlerini yere doktu."));
}

void ASofraDirector::ToastWait()
{
	if (bFailed)
	{
		return;
	}
	// Kadehler masaya doner. Oyuncu henuz dokmediyse herkes ona donup bekler.
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		if (AActor* Goblet = GuestGoblets.FindRef(Guest).Get())
		{
			const FTransform* HomeTransform = Home.Find(Goblet);
			MoveProp(Goblet, HomeLocation(Goblet), HomeTransform ? HomeTransform->Rotator() : FRotator::ZeroRotator, 0.6f);
		}
		Guest->SetPouring(false);
		Guest->SetWatchTarget((bServiceDone || bDutyDone) ? nullptr : Pawn, 2.5f, 0.f);
	}
	// Kadehler masaya inince eller birakir, yemek surer.
	GetWorldTimerManager().SetTimer(SeqTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		bGobletHands = false;
		ASofraGuest* Elder = FindElder();
		for (ASofraGuest* Guest : Guests)
		{
			if (!Guest) { continue; }
			Guest->ReleaseHand(bEatLeftNow);
			if (!bServiceDone && (Guest != Elder || !bElderFinished)) { Guest->SetEating(true); }
		}
	}), 0.7f, false);
	if (!bServiceDone && !bDutyDone)
	{
		GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, ToastPatience, false);
		if (const ASofraInteractable* Goblet = FindItem(Item_Goblet)) { ShowTimingRing(RingPoint(Goblet), ToastPatience, Goblet); }
	}
}

// ---------------------------------------------------------------- uyari

void ASofraDirector::ReportFocus(ASofraInteractable* Focus)
{
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(WarningTimer);

	// Yemege bakmak: su an uzanmak kural bozacaksa yandaki uyarir.
	const bool bFood = Focus && Focus == Food.Get();
	const bool bForbidden = Focus && !bInViolation && !bFailed && (bFood ? !MealViolation(false).IsNone() : FindViolatedRule(Focus->Action, Focus->ItemId) != nullptr);
	if (bForbidden)
	{
		Timers.SetTimer(WarningTimer, this, &ASofraDirector::StartWarning, WarningDelay, false);
	}
	else if (!bRaid)
	{
		// Baskinda uyariyi bakis acisi yonetir (TickMasked).
		StopWarning();
	}
}

void ASofraDirector::StartWarning()
{
	if (bInViolation || bFailed)
	{
		return;
	}
	if (ASofraGuest* Neighbor = FindNeighbor())
	{
		Neighbor->SetStaring(true);
		WarningGuest = Neighbor;
		// Elini oyuncunun onune uzatir: "dur". Tuz ve kadehte eller mesgul, orada sadece bakar.
		if (Service == ESofraService::Bread || Service == ESofraService::Soup || Service == ESofraService::Masked)
		{
			const FTransform Seat = GetSeat();
			FVector ToGuest = Neighbor->GetActorLocation() - Seat.GetLocation();
			ToGuest.Z = 0.f;
			const FVector Stop = Seat.GetLocation() + Seat.GetRotation().GetForwardVector() * 62.f + ToGuest.GetSafeNormal() * 34.f - FVector(0.f, 0.f, 22.f);
			Neighbor->SetHandWorld(Seating.Num() > 0 && Neighbor == Seating.Last().Get(), Stop, 10.f, 1.5f);
		}
	}
}

void ASofraDirector::StopWarning()
{
	GetWorldTimerManager().ClearTimer(WarningTimer);
	if (ASofraGuest* Guest = WarningGuest.Get())
	{
		if (!bInViolation)
		{
			Guest->SetStaring(false);
		}
		if (Service == ESofraService::Bread || Service == ESofraService::Soup || Service == ESofraService::Masked)
		{
			Guest->ReleaseHands();
		}
	}
	WarningGuest.Reset();
}

ASofraGuest* ASofraDirector::FindNeighbor() const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn)
	{
		return nullptr;
	}
	ASofraGuest* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		const float Distance = FVector::DistSquared2D(Guest->GetActorLocation(), Pawn->GetActorLocation());
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Guest;
		}
	}
	return Best;
}

void ASofraDirector::StartMusic()
{
	if (!MusicLoop)
	{
		return;
	}
	if (!MusicComponent)
	{
		MusicComponent = UGameplayStatics::SpawnSound2D(this, MusicLoop, 1.f, MusicPitch, 0.f, nullptr, false, false);
		// Oda ortam sesi muzigin altinda, alcak.
		if (AmbienceLoop && !AmbienceComponent)
		{
			AmbienceComponent = UGameplayStatics::SpawnSound2D(this, AmbienceLoop, 0.35f, 1.f, 0.f, nullptr, false, false);
		}
		// -nosound kosularda bilesen olusmaz; log yalniz gercek bilesende (dongu tek kez kurulur).
		if (MusicComponent)
		{
			UE_LOG(LogSofra, Log, TEXT("Muzik: basladi (dongu tek, ortam=%s)"), AmbienceComponent ? TEXT("var") : TEXT("yok"));
		}
	}
	else if (!MusicComponent->IsPlaying())
	{
		MusicComponent->FadeIn(1.5f);
	}
}

void ASofraDirector::StopMusic()
{
	// Fade yok: muzik bicak gibi kesilmeli.
	if (MusicComponent)
	{
		MusicComponent->Stop();
	}
}

void ASofraDirector::SetMusicPitch(float Pitch)
{
	MusicPitch = Pitch;
	if (MusicComponent)
	{
		MusicComponent->SetPitchMultiplier(Pitch);
	}
}

// ---------------------------------------------------------------- yemek: lokma lokma, basili tutarak

bool ASofraDirector::IsMealService() const
{
	return Service != ESofraService::Done && Service != ESofraService::Prayer && Service != ESofraService::Rhythm;
}

float ASofraDirector::MealLengthNow() const
{
	const int32 Index = static_cast<int32>(Service);
	return (MealLength.IsValidIndex(Index) ? MealLength[Index] : 40.f) * MealScale;
}

void ASofraDirector::SetHoldInput(bool bDown, bool bLeftHand)
{
	bHoldInput[bLeftHand ? 1 : 0] = bDown;
	if (bDown) { bInteractLeft = bLeftHand; }
}

void ASofraDirector::StartMeal()
{
	BitePhase = 0;
	BiteTime = 0.f;
	bHoldInput[0] = bHoldInput[1] = false;
	MealClock = 0.f;
	bElderFinished = false;
	ServiceStartTime = GetWorld()->GetTimeSeconds();
	PlateDoneAt = -1.f;
	IdleAfterPlate = 0.f;
	RaidsThisService = 0;
	bRushed = false;
	Food.Reset();
	BitesTotal = BitesLeft = 0;
	if (!IsMealService())
	{
		return;
	}
	// Bu servisin yemegi: tasinmayan (tuzluk, kadeh olmayan) nesne.
	for (ASofraInteractable* Item : Interactables)
	{
		if (Item && Item->Service == Service && !Item->bCarry) { Food = Item; break; }
	}
	const int32 Index = static_cast<int32>(Service);
	BitesTotal = BitesPerService.IsValidIndex(Index) ? FMath::Max(BitesPerService[Index], 1) : 4;
	// El isleri: ekmekte dalga sayisi, corbada kasik sayisi kadar lokma.
	if (Service == ESofraService::Bread) { BitesTotal = FMath::Max(WaveCount, 1); }
	else if (Service == ESofraService::Soup) { BitesTotal = FMath::Max(SpoonCount, 1); }
	bWaveOn = bSpoonOn = bAutoBite = bWorkWarned = bPrevClick = false;
	WaveK = 0;
	WaveMisses = 0;
	SpoonHops = 0;
	SpoonSpillK = -1;
	GobletPhase = 0;
	GobletRound = 0;
	WorkPauseUntil = 0.f;
	if (SpoonMesh) { SpoonMesh->SetVisibility(false); }
	BitesLeft = Food.IsValid() ? BitesTotal : 0;
	if (ASofraInteractable* Item = Food.Get())
	{
		// Tabak yeniden dolu: lokmalarla kuculen yemek ilk boyuna doner.
		if (const FTransform* HomeTransform = Home.Find(Item)) { Item->SetActorScale3D(HomeTransform->GetScale3D()); }
		if (ASofraPlayerPawn* Pawn = GetPawn()) { Pawn->SetMorselColor(Item->GrayboxColor); }
	}
}

FName ASofraDirector::MealViolation(bool bLeftHand) const
{
	// O icerideyken eller bos ve hareketsiz: lokma almak, uzanmak ihlal.
	if (bRaid && Masked && Masked->IsWalking()) { return Rule_MovedWhileMasked; }
	// Kurallar birikir: can (ekmekten beri), yasli (corbadan beri).
	if (!HasFlag(Flag_BellRung)) { return Rule_BeforeBell; }
	if (Service >= ESofraService::Soup && !HasFlag(Flag_ElderDrank)) { return Rule_ElderFirst; }
	// El kurali (corbadan beri): yemek ve kasik sag elle. El yemege varinca yakalanir.
	// Cift candan sonra yeme eli degisir; can calarken (ve SwapGrace sn icinde) baslamis lokma ihlal sayilmaz.
	// Sol tus sol el: el kurali ekmekten itibaren (ilk yanlis el bedava, komsu bilegi iter).
	if (bLeftHand != bEatLeftNow && BiteStartedAt >= SwapAt + SwapGrace
		&& (BitePhase == 2 || BiteTime >= BiteReachTime - 0.06f)) { return Rule_WrongHand; }
	return NAME_None;
}

void ASofraDirector::TickMeal(float DeltaSeconds)
{
	ASofraPlayerPawn* Pawn = GetPawn();
	ASofraInteractable* FoodItem = Food.Get();
	if (!IsMealService() || !FoodItem || bFailed || bIntro)
	{
		BitePhase = 0;
		if (Pawn) { Pawn->SetBiteHand(false, false, FVector::ZeroVector, false); }
		return;
	}

	// Servis saati: yasli tabagini bitirince servis kapanmaya baslar.
	if (!bInViolation && !bServiceDone && !bElderFinished && !bRaid)
	{
		MealClock += DeltaSeconds;
		// Oyuncunun tabaginda iki lokma kalmadiysa cift can artik gelmez (adil degil).
		if (SwapsLeft > 0 && HasFlag(Flag_ElderDrank) && BitesLeft < 2) { SwapsLeft = 0; }
		// Yasli, bekleyen cift can calmadan ve son cift candan 11 sn gecmeden tabagini bitirmez.
		// Servis 5'te karanlik tur da bitmis olmali.
		const bool bDarkHolds = Service == ESofraService::Goblet && !bDarkDone && Masked != nullptr;
		// Ekmek dalgasinda hizi dalga belirler: yasli, oyuncunun tabagi bitmeden kalkmaz.
		const bool bSwapHolds = bDarkHolds || SwapsLeft > 0 || GetWorld()->GetTimeSeconds() - SwapAt < 11.f
			|| (Service == ESofraService::Bread && IsHandWork() && BitesLeft > 0)
			|| (Service == ESofraService::Salt && HasFlag(Flag_SaltOffered) && (!bDutyDone || GetWorld()->GetTimeSeconds() - DutyDoneAt < 9.f));
		if (MealClock >= MealLengthNow() && !bRaidPending && !bSwapHolds) { ElderFinished(); }
	}
	// Yeme sesleri: sessizlik gereken anlarda ve corbadaki sarsinti isaretinin 0.4 sn cevresinde susar.
	{
		bool bBumpNear = GetWorld()->GetTimeSeconds() - LastBumpAt < 0.4f;
		if (bSpoonOn) { for (const float Bp : SpoonBumps) { if (Bp > SpoonP && (Bp - SpoonP) * SpoonRiseTime < 0.4f) { bBumpNear = true; } } }
		ASofraGuest::bEatSoundsMuted = bIntro || bInViolation || EyePhase == 1 || bFailed || Service == ESofraService::Done || bBumpNear || bPunishBeatActive || bTakenBeatActive || bIntroScene || bCredits || WaveBreakerState == 2 || Service == ESofraService::Rhythm;
	}
	if (PlateDoneAt >= 0.f && !bServiceDone && !bFailed && IsMealService())
	{
		const bool bDutyOpen = (Service == ESofraService::Salt || Service == ESofraService::Goblet) && !bDutyDone;
		const bool bBusy = bRaid || bInViolation || DarkPhase == 1 || DarkPhase == 2 || EyePhase == 1 || bDutyOpen;
		if (!bBusy) { IdleAfterPlate += DeltaSeconds; }
		// Baskin henuz gelmediyse (maskeli servisinde ilk baskin, tuzda rastgele baskin) bekletme: hemen gelsin.
		const bool bRaidOwed = (Service == ESofraService::Masked && RaidsThisService == 0) || bRaidPending;
		if (!bBusy && bRaidOwed && GetWorldTimerManager().GetTimerRemaining(MaskedTimer) > 0.8f)
		{
			if (bRaidPending) { GetWorldTimerManager().SetTimer(MaskedTimer, this, &ASofraDirector::RaidOmen, 0.6f, false); }
			else { GetWorldTimerManager().SetTimer(MaskedTimer, this, &ASofraDirector::MaskedOmen, 0.6f, false); }
			UE_LOG(LogSofra, Log, TEXT("Tempo: tabak bos, baskin one alindi."));
		}
		// Yasli once bitirdiyse (oyuncu yavas): oyuncunun son lokmasindan sonra kapanis da kisa.
		if (bElderFinished && !bBusy && GetWorldTimerManager().GetTimerRemaining(MealTimer) > 1.2f)
		{
			GetWorldTimerManager().SetTimer(MealTimer, this, &ASofraDirector::CloseMeal, 1.2f, false);
		}
		const bool bDarkOwed = Service == ESofraService::Goblet && !bDarkDone && Masked != nullptr;
		if (!bRushed && !bElderFinished && !bBusy && !bRaidOwed && !bDarkOwed && GetWorld()->GetTimeSeconds() - PlateDoneAt > 0.8f)
		{
			// Geride kalan misafirler tabaklarini hizla bitirir; yasli son lokmasini alip kasigini birakir.
			bRushed = true;
			SwapsLeft = 0;
			UE_LOG(LogSofra, Log, TEXT("Tempo: oyuncu bitirdi, sofra toparlaniyor (%.1f sn)."), MealClock);
			ElderFinished();
		}
	}
	// Karanlik tur: kadeh dokuldukten 2 sn sonra, ilk baskin bittiyse ve sofra sakinse baslar.
	const float WorldNow = GetWorld()->GetTimeSeconds();
	if (Service == ESofraService::Goblet && bDutyDone && !bDarkDone && DarkPhase == 0 && Masked && !bRaid && !bRaidPending && !bInViolation
		&& !bFailed && !bServiceDone && LiarPhase == 0 && !Held.IsValid() && WorldNow - DutyDoneAt > 1.f && WorldNow - SwapAt > SwapGrace + 2.f)
	{
		DarkPhase = 1;
		DarkClock = 0.f;
		if (SnuffSound) { UGameplayStatics::PlaySound2D(this, SnuffSound, 0.9f, 0.55f); }
		UE_LOG(LogSofra, Log, TEXT("Karanlik tur habercisi: alevler titriyor."));
	}
	// Servis 5'in ikinci cift cani: karanlik turdan 2-5 sn sonra.
	if (Service == ESofraService::Goblet && SwapsLeft == 1 && bDutyDone && bDarkDone && NextSwapClock > 1.e8f)
	{
		NextSwapClock = MealClock + Rng.FRandRange(2.f, 5.f) * MealScale;
	}
	if (CanSwapNow()) { DoubleBell(); }

	if (BitePhase == 0) { bAutoBite = false; }
	// El isleri (ekmek dalgasi, corba kasigi) basili tutarak lokmanin yerini alir.
	// El isi saati: kare takilmasi (yavas makine, arka planda derleme) zamanlamayi atlatmasin;
	// her kare en fazla 0.05 sn ilerler, pencere takilma kadar uzamis olur.
	const float WorkDelta = FMath::Min(DeltaSeconds, 0.05f);
	WorkClock += WorkDelta;
	const bool bWork = IsHandWork();
	if (bWork) { TickHandWork(WorkDelta); }
	if (GobletPhase > 0) { TickGoblet(WorkDelta); }
	// Gercek girdi testi tuz/kadeh durumunu bu satirdan okur (koltuga gore derece).
	WorkLogClock += WorkDelta;
	if (bInputLog && WorkLogClock >= 0.1f && (bSaltOffering || (Held.IsValid() && Held->ItemId == Item_Salt) || GobletPhase > 0))
	{
		WorkLogClock = 0.f;
		float AYaw = 0.f, APitch = 0.f;
		GetAim(AYaw, APitch);
		float TYaw = 0.f, TPitch = 0.f;
		const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
		if (const ASofraInteractable* SaltItem = FindItem(Item_Salt))
		{
			if (Cam)
			{
				const FRotator R = (SaltItem->GetActorLocation() - Cam->GetCameraLocation()).Rotation();
				TYaw = FRotator::NormalizeAxis(R.Yaw - GetSeat().Rotator().Yaw);
				TPitch = R.Pitch;
			}
		}
		UE_LOG(LogSofra, Log, TEXT("GIRDI el isi: tuz %d tutuyor %d faz %d E %.1f H %.1f tuzluk (%.1f, %.1f) bakis (%.1f, %.1f)"),
			bSaltOffering ? 1 : 0, Held.IsValid() ? 1 : 0, GobletPhase, GobletE, GobletH, TYaw, TPitch, AYaw, APitch);
	}
	// Basari vurusu: 0.18 sn'lik FOV daralmasi (acilis kamerasi etkinken dokunulmaz).
	if (ASofraPlayerPawn* KP = GetPawn(); KP && KP->Camera && !KP->IsIntroCameraActive())
	{
		const float KA = (GetRingNow() - RingKickAt) / 0.18f;
		if (KA >= 0.f && KA < 1.f) { KP->Camera->SetFieldOfView(85.f * (1.f - 0.015f * FMath::Sin(PI * KA))); bRingKickOn = true; }
		else if (bRingKickOn) { KP->Camera->SetFieldOfView(85.f); bRingKickOn = false; }
	}
	if (bInViolation || bServiceDone || BitesLeft <= 0)
	{
		BitePhase = 0;
	}
	else if (BitePhase == 0)
	{
		// Yemege bakarken tusa basili tutmak eli uzatir.
		// Yemek kuculdukce nisan almak zorlasmasin: tabagin yerine bakmak da yeter.
		bool bLooking = Pawn && Pawn->GetFocus() == FoodItem;
		if (const APlayerCameraManager* Camera = bLooking ? nullptr : UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FVector To = HomeLocation(FoodItem) - Camera->GetCameraLocation();
			const FVector Forward = Camera->GetCameraRotation().Vector();
			const float Along = To | Forward;
			bLooking = Along > 0.f && Along < 220.f && (To - Forward * Along).Size() < FoodAimRadius;
		}
		if (!bWork && GobletPhase == 0 && (bHoldInput[0] || bHoldInput[1]) && Pawn && bLooking && !Held.IsValid())
		{
			bBiteLeft = bHoldInput[1] && !bHoldInput[0];
			BiteStartedAt = GetWorld()->GetTimeSeconds();
			BitePhase = 1;
			BiteTime = 0.f;
			if (bInputLog) { UE_LOG(LogSofra, Log, TEXT("GIRDI lokma basladi (%s el uzaniyor), tabakta %d/%d"), bBiteLeft ? TEXT("sol") : TEXT("sag"), BitesLeft, BitesTotal); }
		}
	}
	else if (BitePhase == 3)
	{
		BiteTime += DeltaSeconds;
		if (BiteTime >= BiteRestTime) { BitePhase = 0; }
	}
	else if (!bHoldInput[bBiteLeft ? 1 : 0] && !bAutoBite)
	{
		// Agza varmadan birakti: el geri doner, lokma yenmez (ihlal degil).
		UE_LOG(LogSofra, Log, TEXT("Lokma yarida birakildi (asama %d, %.2f sn)."), BitePhase, BiteTime);
		BitePhase = 0;
	}
	else
	{
		BiteTime += DeltaSeconds;
		// Kural "dokunma" aninda degil lokma surerken denetlenir: yasak anda el yemekteyse ihlal.
		const FName Broken = (BitePhase == 2 || BiteTime >= BiteCheckDelay) ? MealViolation(bBiteLeft) : NAME_None;
		if (!Broken.IsNone())
		{
			BitePhase = 0;
			if (Broken != Rule_WrongHand || !WarnWrongHand(FoodItem->GetActorLocation(), bBiteLeft)) { TriggerViolation(Broken); }
		}
		else if (BitePhase == 1 && BiteTime >= BiteReachTime) { BitePhase = 2; BiteTime = 0.f; }
		else if (BitePhase == 2 && BiteTime >= BiteCarryTime) { BiteEaten(); BitePhase = 3; BiteTime = 0.f; }
	}

	if (!Pawn)
	{
		return;
	}
	const FVector FoodAt = FoodItem->GetActorLocation() + FVector(0.f, 0.f, 4.f);
	if (GobletPhase >= 2)
	{
		Pawn->SetBiteHand(bGobletLeft, true, GobletAt - FVector(0.f, 0.f, 6.f), false);
	}
	else if (bSpoonOn)
	{
		Pawn->SetBiteHand(bSpoonLeft, true, SpoonAt, true);
	}
	else if (WorkClock < HandPokeUntil)
	{
		// Erken tik: el yolun yarisina kadar uzanir, komsu iter, geri doner.
		Pawn->SetBiteHand(bHandPokeLeft, true, FMath::Lerp(GetSeat().GetLocation(), FoodAt, 0.75f), false);
	}
	else if (BitePhase == 1)
	{
		Pawn->SetBiteHand(bBiteLeft, true, FoodAt, false);
	}
	else if (BitePhase == 2)
	{
		// Lokma tabaktan agza hafif bir yay cizerek gider.
		const float Alpha = FMath::SmoothStep(0.f, 1.f, BiteTime / FMath::Max(BiteCarryTime, 0.05f));
		const FVector Point = FMath::Lerp(FoodAt, Pawn->GetMouthPoint(), Alpha) + FVector(0.f, 0.f, 6.f * FMath::Sin(PI * Alpha));
		Pawn->SetBiteHand(bBiteLeft, true, Point, true);
	}
	else
	{
		Pawn->SetBiteHand(bBiteLeft, false, FoodAt, false);
	}
}

bool ASofraDirector::IsHandWork() const
{
	// Ekmek (can caldiktan sonra) ve corba (yasli ictikten sonra) el isiyle yenir; baskinda eski kurallar.
	if (bRaid || bFailed || bIntro || !HasFlag(Flag_BellRung)) { return false; }
	if (Service == ESofraService::Bread) { return true; }
	return Service == ESofraService::Soup && HasFlag(Flag_ElderDrank);
}

void ASofraDirector::WaveStart(float Wait)
{
	// Sira dalgasi: lokma masayi dolasir; oyuncu komsusu aldiktan hemen sonra TEK TIK.
	// Halka: 0..N-1 misafirler (oyuncunun sagindan), N = oyuncunun yeri.
	WaveOrder.Reset();
	TArray<ASofraGuest*> Ring;
	for (const TWeakObjectPtr<ASofraGuest>& Guest : Seating)
	{
		if (Guest.IsValid() && !Guest->IsHidden()) { Ring.Add(Guest.Get()); }
	}
	const int32 N = Ring.Num();
	const float U = FMath::Clamp(static_cast<float>(WaveK) / FMath::Max(WaveCount - 1, 1), 0.f, 1.f);
	WaveStep = FMath::Lerp(WaveStepFirst, WaveStepLast, U);
	// Pencere (sira oyuncuda iken bekleme): ilk iki dalgada genis, sonra daralir ama 1 sn'nin altina inmez.
	WaveWin = FMath::Max(FMath::Lerp(WaveWindowFirst, WaveWindowLast, FMath::Clamp((WaveK - 1.f) / FMath::Max(WaveCount - 2, 1), 0.f, 1.f)), 1.f);
	bWaveDemoNow = bWaveDemo;
	// Once izle (yalniz ilk dalga): sagdaki komsudan baslar, butun sofrayi dolasir, sana en son gelir.
	int32 Start = 0;
	WaveDir = 1;
	if (!bWaveDemo && N > 0)
	{
		Start = Ring.IndexOfByPredicate([](const ASofraGuest* G) { return G->bElder; });
		if (Start == INDEX_NONE) { Start = N / 2; }
		WaveDir = (WaveK >= WaveReverseFrom && Rng.FRand() < 0.5f) ? -1 : 1;
	}
	for (int32 Step = 0; Step <= N; ++Step)
	{
		const int32 Pos = ((Start + WaveDir * Step) % (N + 1) + (N + 1)) % (N + 1);
		if (Pos == N) { WavePlayerJ = Step; WaveOrder.Add(nullptr); }
		else { WaveOrder.Add(Ring[Pos]); }
	}
	WaveT0 = WorkClock + Wait;
	WaveTime = -Wait;
	bWaveWait = false;
	WaveWaitT = 0.f;
	WaveLastJ = -1;
	bWaveTaken = false;
	bWaveOn = true;
	UE_LOG(LogSofra, Log, TEXT("Ekmek dalgasi %d: yon=%s, adim %.2f sn, bekleme %.1f sn, sira %d/%d%s."), WaveK + 1,
		WaveDir > 0 ? TEXT("sag") : TEXT("ters"), WaveStep, WaveWin, WavePlayerJ + 1, WaveOrder.Num(), bWaveDemo ? TEXT(" (once izle: sana en son gelir)") : TEXT(""));
}

void ASofraDirector::WaveEnd(bool bCount)
{
	for (const TWeakObjectPtr<ASofraGuest>& Guest : WaveOrder)
	{
		if (Guest.IsValid()) { Guest->SetEating(false); if (!HintGuests.Contains(Guest)) { Guest->SetWatchTarget(nullptr); } }
	}
	bWaveOn = false;
	WaveOffer(false);
	if (bCount) { ++WaveK; bWaveDemo = false; }
	WorkPauseUntil = WorkClock + 0.9f;
}

void ASofraDirector::TickWave(float DeltaSeconds, bool bClick, bool bLeft)
{
	const float Now = WorkClock;
	if (!bWaveOn)
	{
		if (BitesLeft <= 0 || Now < WorkPauseUntil) { return; }
		// Ikinci dalgadan once (yalniz ilk ekmek) kurali bozan misafir: sirasi gelmeden alir.
		const bool bBreaker = WaveK == 1 && WaveBreakerState == 0;
		WaveStart(bWaveDemo ? 1.2f : (bBreaker ? 4.5f : 0.f));
		for (const TWeakObjectPtr<ASofraGuest>& Guest : WaveOrder) { if (Guest.IsValid()) { Guest->SetEating(false); } }
		if (bBreaker) { WaveBreakerState = 1; WaveBreakerAt = Now + 0.15f; }
		return;
	}
	if (WaveBreakerState == 1 && Now >= WaveBreakerAt) { WaveBreaker(); }
	if (WaveBreakerState == 2) { TickWaveBreaker(DeltaSeconds); }
	// Dalga saati: sira oyuncuya gelince durur (dalga oyuncuyu bekler).
	if (!bWaveWait) { WaveTime += DeltaSeconds; }
	const int32 J = WaveTime < 0.f ? -1 : FMath::FloorToInt32(WaveTime / WaveStep);
	if (J != WaveLastJ && J >= 0 && J < WaveOrder.Num())
	{
		WaveLastJ = J;
		// Akis testi: 'once izle' dalgasinin ortasinda kare (test adimlari o sirada henuz ekmege gelmemis olabilir).
		if (bWaveDemoNow && J == 3 && !(TestEyeShots & 64) && GetWorldTimerManager().IsTimerActive(TestTimer)) { TestEyeShots |= 64; TestShot(TEXT("f1g_dalga_izle.png")); }
		if (J == WavePlayerJ && !bWaveTaken)
		{
			// Sira sende: yandaki komsu ekmegi sana uzatir, sana bakar; dalga bekler.
			bWaveWait = true;
			WaveWaitT = 0.f;
			bWaveDemo = false;
			WaveOffer(true);
			if (Food.IsValid()) { ShowTimingRing(RingPoint(Food.Get()), WaveWin); }
			UE_LOG(LogSofra, Log, TEXT("Ekmek dalgasi: sira sende (komsu uzatti, %.1f sn bekler)."), WaveWin);
		}
		else if (ASofraGuest* Guest = WaveOrder[J].Get())
		{
			// Her misafir sirayla belirgin uzanip alir (gozle takip edilebilsin).
			Guest->SetEating(true);
			Guest->RestartEat(FMath::Max(WaveStep * 1.6f, 0.8f));
			// Dalga gozle izlensin: sirasi gelenin ekmeginde kucuk sonuk halka yanip soner.
			PopRing(Guest->GetActorLocation() + Guest->GetActorForwardVector() * 66.f + FVector(0.f, 0.f, 84.f), true);
			if (BiteSound) { UGameplayStatics::PlaySound2D(this, BiteSound, 0.14f, 1.2f + 0.03f * J); }
		}
		if (J >= 2 && WaveOrder[J - 2].IsValid()) { WaveOrder[J - 2]->SetEating(false); }
	}
	if (bWaveWait) { WaveWaitT += DeltaSeconds; }
	if (bClick && (bWaveTaken || WaveTime <= -0.5f) && Food.IsValid()) { PopRing(RingPoint(Food.Get()), false); }
	if (bClick && !bWaveTaken && WaveTime > -0.5f)
	{
		// Sira sende ya da sana bir adim kala: alinir. Daha erken: el uzanir, komsu iter.
		if (bWaveWait || J == WavePlayerJ - 1)
		{
			bWaveTaken = true;
			WaveMisses = 0;
			bWaveFirstBite = true;
			const float Waited = bWaveWait ? WaveWaitT : 0.f;
			bWaveWait = false;
			WaveTime = (WavePlayerJ + 1) * WaveStep;
			WaveLastJ = WavePlayerJ;
			WaveOffer(false);
			ResolveRing(1);
			bAutoBite = true;
			bBiteLeft = bLeft;
			BiteStartedAt = Now;
			BitePhase = 1;
			BiteTime = 0.f;
			UE_LOG(LogSofra, Log, TEXT("Ekmek dalgasi: zamaninda (%.2f sn bekledikten sonra, %s el)."), Waited, bLeft ? TEXT("sol") : TEXT("sag"));
		}
		else
		{
			const int32 Ahead = WavePlayerJ - FMath::Max(J, 0);
			WavePoke(bLeft);
			if (bWaveDemoNow || !bWaveFirstBite || WaveK <= WaveEarlyFaultK + 1)
			{
				// Ogrenirken erken tik can goturmez: yalniz el itilir, dalga surer.
				UE_LOG(LogSofra, Log, TEXT("Ekmek dalgasi: erken (%d sira once, %s el): komsu eli itti, ceza yok."), Ahead, bLeft ? TEXT("sol") : TEXT("sag"));
			}
			else
			{
				UE_LOG(LogSofra, Log, TEXT("Ekmek dalgasi: erken (%d sira once, %s el)."), Ahead, bLeft ? TEXT("sol") : TEXT("sag"));
				if (bWorkWarned) { WaveEarlyFaultK = WaveK; }
				WorkFault(Rule_OutOfTurn, TEXT("sirasi gelmeden aldi"));
				return;
			}
		}
	}
	if (bWaveWait && WaveWaitT > WaveWin)
	{
		// Kacirdi: komsu ekmegi geri ceker; dalga 2-3 misafir oncesinden yeniden gelir (ceza yok).
		++WaveMisses;
		bWaveWait = false;
		WaveOffer(false);
		// Kacirma: halka kirmizi kirilir (can gitmez), hafif kizarma.
		ResolveRing(2);
		Hurt = FMath::Max(Hurt, 0.25f);
		if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.3f, 1.2f); }
		const int32 Back = FMath::Min(WavePlayerJ, 2 + (Rng.FRand() < 0.5f ? 1 : 0));
		WaveTime = (WavePlayerJ - Back) * WaveStep - 0.8f;
		WaveLastJ = WavePlayerJ - Back - 1;
		if (ASofraGuest* Near = WavePlayerJ >= 1 && WaveOrder.IsValidIndex(WavePlayerJ - 1) ? WaveOrder[WavePlayerJ - 1].Get() : nullptr)
		{
			Near->PlayNudge();
			GlanceToward(Near, UGameplayStatics::GetPlayerPawn(this, 0));
		}
		UE_LOG(LogSofra, Log, TEXT("Ekmek dalgasi: sira kacti (%d), komsu geri cekti; dalga %d misafir onceden yeniden."), WaveMisses, Back);
		return;
	}
	if (bWaveTaken && WaveTime > WaveOrder.Num() * WaveStep + 0.5f) { WaveEnd(true); }
}

void ASofraDirector::WaveOffer(bool bOn)
{
	// Komsu ekmegi oyuncuya dogru uzatir ve ona bakar (fiziksel 'sira sende' ani); kapaninca eli birakir.
	if (ASofraGuest* Old = WaveOfferer.Get())
	{
		Old->ReleaseHand(bWaveOfferRight);
		if (!HintGuests.Contains(Old)) { Old->SetWatchTarget(nullptr); }
		Old->SetEating(false);
	}
	WaveOfferer.Reset();
	if (!bOn) { return; }
	ASofraGuest* Near = WavePlayerJ >= 1 && WaveOrder.IsValidIndex(WavePlayerJ - 1) ? WaveOrder[WavePlayerJ - 1].Get() : nullptr;
	ASofraInteractable* FoodItem = Food.Get();
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Near || !FoodItem || !Player) { return; }
	const FVector Plate = FoodItem->GetActorLocation();
	bWaveOfferRight = FVector::DotProduct(Plate - Near->GetActorLocation(), Near->GetActorRightVector()) > 0.f;
	Near->SetEating(false);
	// Avuc tabagin yanina, masa ustunde: ekmegi sana dogru tutar.
	Near->SetHandWorld(bWaveOfferRight, FMath::Lerp(Near->GetActorLocation(), Plate, 0.62f) * FVector(1.f, 1.f, 0.f) + FVector(0.f, 0.f, Plate.Z + 12.f), 6.f);
	Near->SetWatchTarget(Player, 8.f, 0.f);
	GlanceToward(Near, Player);
	WaveOfferer = Near;
}

void ASofraDirector::WavePoke(bool bLeft)
{
	// Erken tik: el aninda tabaga uzanir, komsu bilegi geri iter.
	HandPokeUntil = WorkClock + 0.45f;
	if (Food.IsValid()) { PopRing(RingPoint(Food.Get()), false); }
	NudgeShots(TEXT("itis"), 8);
	bHandPokeLeft = bLeft;
	if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.25f, 1.5f); }
	ASofraGuest* Near = Seating.Num() == 0 ? nullptr : (bLeft ? Seating.Last().Get() : Seating[0].Get());
	ASofraInteractable* FoodItem = Food.Get();
	if (Near && FoodItem)
	{
		const FTransform Seat = GetSeat();
		// Erken uzanan elin bilegine (yolun ~%60'i, tabak hizasi) uzanir.
		FVector Wrist = FMath::Lerp(Seat.GetLocation(), FoodItem->GetActorLocation(), 0.75f);
		if (const ASofraPlayerPawn* P = GetPawn(); P && !P->GetHandWorld(bLeft).IsNearlyZero()) { Wrist = FMath::Lerp(P->GetHandWorld(bLeft), Wrist, 0.6f); }
		Wrist.Z = FoodItem->GetActorLocation().Z + 4.f;
		const bool bRightHand = FVector::DotProduct(Wrist - Near->GetActorLocation(), Near->GetActorRightVector()) > 0.f;
		Near->SetHandWorld(bRightHand, Wrist, 16.f);
		Near->SetWatchTarget(UGameplayStatics::GetPlayerPawn(this, 0), 9.f, 0.f);
		HintGuests.AddUnique(Near);
		GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, 0.9f, false);
	}
}

void ASofraDirector::WaveBreaker()
{
	// Kurali bozan misafir (4 asamali, ~3.7 sn): kurulum -> uzanma -> oda tepkisi -> bedel.
	WaveBreakerState = 2;
	WaveBreakerAt = WorkClock;
	WaveBreakerPhase = 0;
	WaveBreakerShotMask = 0;
	WaveBreakerReturned = 0;
	WaveBreakerWatchers.Reset();

	// Oyuncunun normal oturus gorusunun icinde, karsi-sol ortadaki misafir (Seating[5]); sag kolu kameraya acik.
	ASofraGuest* Breaker = Seating.IsValidIndex(5) ? Seating[5].Get() : nullptr;
	if (!Breaker || Breaker->bElder)
	{
		Breaker = Seating.IsValidIndex(1) ? Seating[1].Get() : nullptr;
	}
	if (!Breaker || Breaker->bElder)
	{
		for (const TWeakObjectPtr<ASofraGuest>& G : Seating)
		{
			if (G.IsValid() && !G->bElder) { Breaker = G.Get(); break; }
		}
	}
	if (!Breaker) { WaveBreakerState = 3; return; }
	WaveBreakerGuest = Breaker;

	// Gercek sira baska birinde gorunsun: karsi-sag ortadaki misafir (Seating[1]).
	ASofraGuest* Holder = (Seating.IsValidIndex(1) && Seating[1].Get() != Breaker) ? Seating[1].Get() : FindElder();
	WaveBreakerHolder = Holder;

	// Kurali bozanin sag kol tarafindaki hemen komsusu (Seating[6]) bilegi asagi itecek.
	const int32 BIdx = Seating.IndexOfByKey(Breaker);
	ASofraGuest* Nudger = (BIdx != INDEX_NONE && Seating.IsValidIndex(BIdx + 1) && Seating[BIdx + 1].Get() != Breaker)
		? Seating[BIdx + 1].Get()
		: ((BIdx > 0 && Seating.IsValidIndex(BIdx - 1)) ? Seating[BIdx - 1].Get() : nullptr);
	WaveBreakerNudger = Nudger;

	// 1. Kurulum (0.00 - 0.80 sn): herkes hareketsiz, eller masada duz; yalniz gercek sira sahibinin eli ekmekte ve basi yukarida.
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		Guest->SetEating(false);
		Guest->SetStaring(false);
		Guest->SetBowing(false);
		Guest->SetFrozen(false);
		Guest->SetDeepBow(false);
		Guest->SetShowHandBread(false);
		Guest->SetWatchTarget(nullptr);
		Guest->ReleaseHands();
	}
	if (Holder)
	{
		const FVector HolderBread = Holder->GetActorLocation() + Holder->GetActorForwardVector() * 66.f + FVector(0.f, 0.f, 83.f);
		Holder->SetHandWorld(true, HolderBread, 14.f);
		// Gercek sira sahibinin basi belirgin yukarida olsun (yuzu kameraya acik, digerleri tabaga bakarken).
		ASofraGuest* LookRef = Nudger ? Nudger : FindElder();
		if (LookRef && LookRef != Holder)
		{
			Holder->SetWatchTarget(LookRef, 8.f, 148.f);
		}
	}

	// Kamera kontrolu oyuncuda kalir: yalniz kurali bozandan >26 derece uzaksa en cok 0.55 sn yumusakca cevirir, fare oynarsa birakir.
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FVector Eye = Camera->GetCameraLocation();
			const FVector CamFwd = Camera->GetCameraRotation().Vector().GetSafeNormal();
			const FVector ToBreaker = (Breaker->GetHeadLocation() - Eye).GetSafeNormal();
			const float AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(CamFwd, ToBreaker), -1.f, 1.f)));
			if (AngleDeg > 26.f)
			{
				const FVector FramePoint = FMath::Lerp(Breaker->GetHeadLocation(), FVector(50.f, -20.f, 106.f), 0.45f);
				Pawn->FocusOn(FramePoint, 0.55f, 0.55f, true, false);
			}
		}
	}
}

void ASofraDirector::TickWaveBreaker(float DeltaSeconds)
{
	ASofraGuest* Breaker = WaveBreakerGuest.Get();
	if (!Breaker)
	{
		FinishWaveBreaker();
		return;
	}
	const float Elapsed = WorkClock - WaveBreakerAt;
	const bool bWantShots = bBreakerShotTest || GetWorldTimerManager().IsTimerActive(TestTimer);

	const FVector BreakerPlate = Breaker->GetActorLocation() + Breaker->GetActorForwardVector() * 66.f + FVector(0.f, 0.f, 82.f);
	const FVector BreakerReach = Breaker->GetActorLocation() + Breaker->GetActorForwardVector() * 72.f + Breaker->GetActorRightVector() * 2.f + FVector(0.f, 0.f, 85.f);
	const FVector BreakerLift = Breaker->GetActorLocation() + Breaker->GetActorForwardVector() * 60.f - Breaker->GetActorRightVector() * 2.f + FVector(0.f, 0.f, 102.f);

	// 2a. Uzanma (0.80 sn): kurali bozanin sag kolu hizla ve belirgin bicimde ekmegine firlar.
	if (WaveBreakerPhase < 3)
	{
		if (ASofraGuest* H = WaveBreakerHolder.Get(); H && GetRingNow() >= HolderPopAt)
		{
			HolderPopAt = GetRingNow() + 0.4f;
			PopRing(H->GetActorLocation() + H->GetActorForwardVector() * 66.f + FVector(0.f, 0.f, 84.f), true);
		}
	}
	if (WaveBreakerPhase < 1 && Elapsed >= 0.80f)
	{
		WaveBreakerPhase = 1;
		Breaker->SetHandWorld(true, BreakerReach, 24.f);
		// Halka dili: halka kimdeyse o alir; halkasiz alan yanar (bozanin ekmeginde kirmizi kirilma + hata sesi).
		ResolveRing(2, &BreakerReach);
		if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.45f, 1.1f); }
	}

	// 2b. Lokmayi kaldirma (1.18 sn): koparilmis ekmek parcasi agza dogru yukari kalkar.
	if (WaveBreakerPhase < 2 && Elapsed >= 1.18f)
	{
		WaveBreakerPhase = 2;
		Breaker->SetShowHandBread(true);
		Breaker->SetHandWorld(true, BreakerLift, 16.f);
	}

	// 3. Oda tepkisi (1.50 sn): sert uyari sesi, herkes aninda doner, yanindaki bilegi iter, kurali bozan donar.
	if (WaveBreakerPhase < 3 && Elapsed >= 1.50f)
	{
		WaveBreakerPhase = 3;
		if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.55f, 0.85f); }
		Breaker->SetFrozen(true);

		if (ASofraGuest* Holder = WaveBreakerHolder.Get())
		{
			Holder->ReleaseHands();
		}

		WaveBreakerWatchers.Reset();
		for (ASofraGuest* Guest : Guests)
		{
			if (!Guest || Guest == Breaker) { continue; }
			Guest->SetEating(false);
			Guest->SetWatchTarget(Breaker, 28.f, 114.f);
			GlanceToward(Guest, Breaker);
			WaveBreakerWatchers.Add(Guest);
		}
		// Bedel asamasinda en uzaktan baslayip en son komsuya kadar sirayla tabaklarina donecekler.
		WaveBreakerWatchers.Sort([Breaker](const TWeakObjectPtr<ASofraGuest>& A, const TWeakObjectPtr<ASofraGuest>& B)
		{
			const float DA = A.IsValid() ? FVector::DistSquared2D(A->GetActorLocation(), Breaker->GetActorLocation()) : 0.f;
			const float DB = B.IsValid() ? FVector::DistSquared2D(B->GetActorLocation(), Breaker->GetActorLocation()) : 0.f;
			return DA > DB;
		});

		if (ASofraGuest* Nudger = WaveBreakerNudger.Get())
		{
			Nudger->PlayNudge();
			const bool bNudgerRight = FVector::DotProduct(Breaker->GetActorLocation() - Nudger->GetActorLocation(), Nudger->GetActorRightVector()) > 0.f;
			// Komsu eli kol boyunu asmadan (<= 57 cm) alttan kurali bozanin uzanan koluna dogru itme yapar; yuzu ve lokmayi kapatmaz.
			const FVector ShoulderWorld = Nudger->GetActorTransform().TransformPosition(FVector(0.f, bNudgerRight ? 17.f : -17.f, 95.f));
			const FVector AimWrist = Breaker->GetActorLocation() + Breaker->GetActorForwardVector() * 34.f + Breaker->GetActorRightVector() * 24.f + FVector(0.f, 0.f, 83.f);
			const FVector ToWrist = AimWrist - ShoulderWorld;
			const FVector WristPush = ShoulderWorld + ToWrist.GetSafeNormal() * FMath::Min(static_cast<float>(ToWrist.Size()), 57.f);
			Nudger->SetHandWorld(bNudgerRight, WristPush, 20.f);
		}
		UE_LOG(LogSofra, Log, TEXT("Kurali bozan misafir: %s sirasi gelmeden aldi; herkes ona dondu, yanindaki durttu."), *Breaker->GetName());
	}

	// 4a. Bedel (2.15 sn): onundeki ortam mumu dumanla soner, kurali bozan kararir, ekmegi yavasca indirip basini derin eger.
	if (WaveBreakerPhase < 4 && Elapsed >= 2.15f)
	{
		WaveBreakerPhase = 4;
		ASofraCandle* NearestCandle = nullptr;
		float NearestDist = TNumericLimits<float>::Max();
		for (ASofraCandle* Candle : Candles)
		{
			if (!Candle || Candle->bLifeCandle || !Candle->IsLit()) { continue; }
			const float D = FVector::DistSquared2D(Candle->GetActorLocation(), Breaker->GetActorLocation());
			if (D < NearestDist)
			{
				NearestDist = D;
				NearestCandle = Candle;
			}
		}
		if (NearestCandle)
		{
			NearestCandle->Extinguish();
			if (SnuffSound) { UGameplayStatics::PlaySound2D(this, SnuffSound); }
		}
		Breaker->SetBreakerDarken(true);
		Breaker->SetFrozen(false);
		Breaker->SetHandWorld(true, BreakerPlate, 4.5f);
		Breaker->SetDeepBow(true);
		if (ASofraGuest* Nudger = WaveBreakerNudger.Get())
		{
			Nudger->ReleaseHands();
		}
	}

	// 4b. Ekmek birakilir, el masaya duz doner (2.62 sn).
	if (WaveBreakerPhase < 5 && Elapsed >= 2.62f)
	{
		WaveBreakerPhase = 5;
		Breaker->SetShowHandBread(false);
		Breaker->ReleaseHands();
	}

	// Diger baslar 2.28 sn'den itibaren sirayla tabaklarina doner.
	if (WaveBreakerPhase >= 4 && WaveBreakerReturned < WaveBreakerWatchers.Num())
	{
		const float ReleaseAt = 2.28f + 0.15f * WaveBreakerReturned;
		if (Elapsed >= ReleaseAt)
		{
			if (ASofraGuest* Watcher = WaveBreakerWatchers[WaveBreakerReturned].Get())
			{
				Watcher->SetWatchTarget(nullptr);
			}
			++WaveBreakerReturned;
		}
	}

	// Test kareleri (ayri karelerde istenir ki FScreenshotRequest ust uste binmesin).
	if (bWantShots)
	{
		if (!(WaveBreakerShotMask & 1) && Elapsed >= 0.62f)
		{
			WaveBreakerShotMask |= 1;
			UE_LOG(LogSofra, Log, TEXT("BreakerShot f1h_1_kurulum.png (t=%.2f sn)"), Elapsed);
			TestShot(TEXT("f1h_1_kurulum.png"));
		}
		else if (!(WaveBreakerShotMask & 2) && Elapsed >= 1.12f)
		{
			WaveBreakerShotMask |= 2;
			UE_LOG(LogSofra, Log, TEXT("BreakerShot f1h_2_uzandi.png (t=%.2f sn)"), Elapsed);
			TestShot(TEXT("f1h_2_uzandi.png"));
		}
		else if (!(WaveBreakerShotMask & 4) && Elapsed >= 1.82f)
		{
			WaveBreakerShotMask |= 4;
			UE_LOG(LogSofra, Log, TEXT("BreakerShot f1h_3_herkes_dondu.png (t=%.2f sn)"), Elapsed);
			TestShot(TEXT("f1h_3_herkes_dondu.png"));
		}
		else if (!(WaveBreakerShotMask & 8) && Elapsed >= 1.96f)
		{
			WaveBreakerShotMask |= 8;
			TestEyeShots |= 128;
			UE_LOG(LogSofra, Log, TEXT("BreakerShot f1h_kurali_bozan.png (t=%.2f sn)"), Elapsed);
			TestShot(TEXT("f1h_kurali_bozan.png"));
		}
		else if (!(WaveBreakerShotMask & 16) && Elapsed >= 3.22f)
		{
			WaveBreakerShotMask |= 16;
			UE_LOG(LogSofra, Log, TEXT("BreakerShot f1h_4_bedel.png (t=%.2f sn)"), Elapsed);
			TestShot(TEXT("f1h_4_bedel.png"));
		}
	}

	if (Elapsed >= 3.70f)
	{
		FinishWaveBreaker();
	}
}

void ASofraDirector::FinishWaveBreaker()
{
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		Guest->SetWatchTarget(nullptr);
		Guest->SetEating(false);
		Guest->SetFrozen(false);
		Guest->SetDeepBow(false);
		Guest->SetShowHandBread(false);
		Guest->ReleaseHands();
	}
	WaveBreakerWatchers.Reset();
	WaveBreakerHolder.Reset();
	WaveBreakerNudger.Reset();
	WaveBreakerState = 3;
	if (bBreakerShotTest && BreakerTestExitClock < 0.f)
	{
		BreakerTestExitClock = 0.f;
	}
}

void ASofraDirector::WorkFault(FName Rule, const TCHAR* Why, const FVector* At)
{
	const float Now = WorkClock;
	const FVector RingAt = At ? *At : ((Rule == Rule_Spill && Food.IsValid()) ? Food->GetActorLocation() + FVector(0.f, 0.f, 4.f) : (Food.IsValid() ? RingPoint(Food.Get()) : SpoonAt));
	ResolveRing(bWorkWarned ? 2 : 3, &RingAt);
	ShowBalanceArc(false);
	if (bWaveOn) { WaveEnd(false); }
	bSpoonOn = false;
	WorkPauseUntil = Now + 1.4f;
	if (bWorkWarned)
	{
		UE_LOG(LogSofra, Log, TEXT("El isi hatasi: %s (%s)."), *Rule.ToString(), Why);
		TriggerViolation(Rule);
		return;
	}
	// Ilk hata bedava: komsu durter, oyuncuya bakar ve dogrusunu bir kez yapar.
	bWorkWarned = true;
	NudgeShots(Rule == Rule_Spill ? TEXT("dokme") : TEXT("erken"), Rule == Rule_Spill ? 4 : 2);
	Hurt = FMath::Max(Hurt, 0.4f);
	if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.6f, 1.35f); }
	if (ASofraGuest* Near = Seating.Num() > 0 ? Seating[0].Get() : nullptr)
	{
		Near->PlayNudge();
		Near->SetWatchTarget(UGameplayStatics::GetPlayerPawn(this, 0), 9.f, 0.f);
		Near->SetEating(true);
		Near->RestartEat(1.2f);
		HintGuests.AddUnique(Near);
		GetWorldTimerManager().SetTimer(HintTimer, this, &ASofraDirector::EndHint, 1.6f, false);
	}
	UE_LOG(LogSofra, Log, TEXT("Uyari: %s (can gitmedi): %s; komsu durttu, dogrusunu gosterdi."), *Rule.ToString(), Why);
}

FString ASofraDirector::GetControlsHintText() const
{
	// Yalniz tuslar (kural yazilmaz).
	if (Service == ESofraService::Soup) { return TEXT("Tu\u015Fu bas\u0131l\u0131 tut, fareyi oynat"); }
	return TEXT("Fare: bak    Sol tu\u015F: sol el    Sa\u011F tu\u015F: sa\u011F el    ESC: duraklat");
}

void ASofraDirector::TickHandWork(float DeltaSeconds)
{
	const float Now = WorkClock;
	const bool bDown = bHoldInput[0] || bHoldInput[1];
	const bool bClick = bDown && !bPrevClick;
	bPrevClick = bDown;
	const bool bLeft = bHoldInput[1] && !bHoldInput[0];
	if (bInViolation || bServiceDone)
	{
		if (bWaveOn) { WaveEnd(false); }
		bSpoonOn = false;
		WorkPauseUntil = FMath::Max(WorkPauseUntil, Now + 0.8f);
		return;
	}
	if (Service == ESofraService::Bread)
	{
		TickWave(DeltaSeconds, bClick, bLeft);
		// Ekmek yalniz sira sendeyken parlar (bakilsa da).
		const ASofraPlayerPawn* Pawn = GetPawn();
		if (ASofraInteractable* Item = Food.Get(); Item && Pawn && Pawn->GetFocus() == Item) { Item->SetHighlighted(IsWaveTurn()); }
		return;
	}
	if (!bSoupHintShown)
	{
		// Ilk corba: kucuk kontrol satiri (yalniz tus).
		bSoupHintShown = true;
		bControlsHintActive = true;
		ControlsHintElapsed = 0.f;
	}
	TickSpoon(DeltaSeconds, bClick, bLeft);
}

void ASofraDirector::TickSpoon(float DeltaSeconds, bool bClick, bool bLeft)
{
	// Kasik dengesi: tus basili, kasik kaseden agza cikar; yolda yatar, fare ters yone oynatilip duz tutulur.
	ASofraPlayerPawn* Pawn = GetPawn();
	ASofraInteractable* FoodItem = Food.Get();
	if (!Pawn || !FoodItem) { return; }
	const float Now = WorkClock;
	const int32 K = BitesTotal - BitesLeft;
	if (!bSpoonOn)
	{
		SpoonTilt *= 0.85f;
		if (bClick && (BitesLeft <= 0 || Now < WorkPauseUntil || BitePhase != 0))
		{
			UE_LOG(LogSofra, Log, TEXT("Kasik: tik yok sayildi (lokma %d, bekleme %.1f sn, evre %d)."), BitesLeft, WorkPauseUntil - Now, BitePhase);
			PopRing(RingPoint(FoodItem), false);
		}
		if (!bClick || BitesLeft <= 0 || Now < WorkPauseUntil || BitePhase != 0) { return; }
		if (bLeft != bEatLeftNow)
		{
			// Yanlis el: ilk sefer komsu bilegi iter (can gitmez), sonra ihlal.
			if (!WarnWrongHand(FoodItem->GetActorLocation(), bLeft)) { TriggerViolation(Rule_WrongHand); }
			return;
		}
		bSpoonOn = true;
		bSpoonLeft = bLeft;
		// Her kasik DUZ baslar (egim kasiktan kasiga tasinmaz).
		SpoonTilt = SpoonTT = SpoonP = SpoonImp = SpoonImpT = SpoonMouse = SpoonMouseAbs = SpoonMaxTilt = 0.f;
		// Kasik bir yana yavasca kayar; fare o yonun tersine oynatilarak duz tutulur. Ilk kasik yavas (ogretir).
		SpoonDir = Rng.FRand() < 0.5f ? -1.f : 1.f;
		// Ilk kasik ogretir (yavas); sonra 1.5-1.7 kat, son kasiklarda ~1.1-1.2/sn.
		const float Rates[] = { 0.30f, 0.52f, 0.65f, 0.78f, 0.92f, 1.05f };
		SpoonRate = Rates[FMath::Clamp(K, 0, 5)];
		// 3. kasiktan sonra kayma yonu yolculuk icinde bir kez doner.
		SpoonFlipAt = K >= 3 ? 0.35f + Rng.FRand() * 0.25f : 2.f;
		SpoonSpillAt = (K >= 3 && K >= BitesTotal - 2) ? 0.9f : 1.f;
		SpoonBumps.Reset();
		if (K >= 1) { SpoonBumps.Add(0.25f + Rng.FRand() * 0.35f); }
		// Ileri kasiklarda bir sarsinti cift gelir (0.1 ilerleme sonra ikinci vurus).
		if (K >= 3 && SpoonBumps.Num() > 0 && Rng.FRand() < 0.6f) { SpoonBumps.Add(SpoonBumps[0] + 0.1f); }
		// Dokulen kasik yeniden: bir onceki kasigin zorlugunda, dar bolge ve cift vurus yok.
		if (K == SpoonSpillK)
		{
			SpoonRate = Rates[FMath::Clamp(K - 1, 0, 5)];
			SpoonSpillAt = 1.f;
			SpoonFlipAt = 2.f;
			if (SpoonBumps.Num() > 1) { SpoonBumps.SetNum(1); }
		}
		UE_LOG(LogSofra, Log, TEXT("Kasik kalkiyor (%d/%d, %s el, kayma %s %.2f/sn, sarsinti %d%s)."), K + 1, BitesTotal, bLeft ? TEXT("sol") : TEXT("sag"),
			SpoonDir > 0.f ? TEXT("+") : TEXT("-"), SpoonRate, SpoonBumps.Num(), SpoonFlipAt < 1.f ? TEXT(", yon donecek") : TEXT(""));
	}
	else
	{
		SpoonTT += DeltaSeconds;
		SpoonP += DeltaSeconds / FMath::Max(SpoonRiseTime, 0.3f);
		if (SpoonP > SpoonFlipAt)
		{
			SpoonFlipAt = 2.f;
			SpoonDir = -SpoonDir;
			UE_LOG(LogSofra, Log, TEXT("Kasik: kayma yonu dondu."));
		}
		for (int32 I = SpoonBumps.Num() - 1; I >= 0; --I)
		{
			if (SpoonP <= SpoonBumps[I]) { continue; }
			// Biri masaya vurur: kasik bir yana ITILIR (aninda dokmez; en cok 0.5'e kadar, duzeltmeye ~1 sn kalir).
			SpoonBumps.RemoveAt(I);
			// Ilk vurus kaymanin yonune iter (fareyi oynatmayan oyuncu dokmeli); ikinci vurus rastgele.
			float Amt = ((I == 0 || Rng.FRand() < 0.5f) ? SpoonDir : -SpoonDir) * 0.55f;
			Amt = FMath::Clamp(SpoonTilt + Amt, -0.62f * SpoonSpillAt, 0.62f * SpoonSpillAt) - SpoonTilt;
			if (FMath::Abs(Amt) < 0.15f) { Amt = (SpoonTilt > 0.f ? -1.f : 1.f) * 0.3f; }
			SpoonImpT += Amt;
			if (FootstepSound) { UGameplayStatics::PlaySound2D(this, FootstepSound, 0.6f, 0.7f); }
			LastBumpAt = GetWorld()->GetTimeSeconds();
			UE_LOG(LogSofra, Log, TEXT("Kasik: biri masaya vurdu, kasik %+.2f itildi."), Amt);
		}
		// Itis yumusak uygulanir; fare (yatay) kasigi ayni yone yatirir: kaymanin tersine oynatilir.
		const float Push = FMath::Clamp(SpoonImpT, -2.f * DeltaSeconds, 2.f * DeltaSeconds);
		SpoonImpT -= Push;
		SpoonTilt += SpoonDir * SpoonRate * DeltaSeconds + Push + SpoonMouse / FMath::Max(SpoonDegPerTilt, 1.f);
		SpoonMouse = 0.f;
		const float AbsTilt = FMath::Abs(SpoonTilt);
		SpoonMaxTilt = FMath::Max(SpoonMaxTilt, AbsTilt);
		// Soguk isaret: dokulmeden once ekranin kenari kizarir.
		if (AbsTilt > 0.7f * SpoonSpillAt) { Hurt = FMath::Max(Hurt, (AbsTilt / SpoonSpillAt - 0.7f) * 1.2f); }
		if (AbsTilt > SpoonSpillAt)
		{
			UE_LOG(LogSofra, Log, TEXT("Kasik: corba dokuldu (egim %.2f, fare toplam %.0f derece, %.1f sn)."), SpoonTilt, SpoonMouseAbs, SpoonTT);
			++HumanSpills;
			if (K == 0) { bHumanFirstSpill = true; }
			SpoonSpillK = K;
			WorkFault(Rule_Spill, TEXT("corbayi dokti"));
		}
		else if (!bHoldInput[bSpoonLeft ? 1 : 0])
		{
			bSpoonOn = false;
			++SpoonHops;
			if (BiteSound) { UGameplayStatics::PlaySound2D(this, BiteSound, 0.4f, 0.6f); }
			UE_LOG(LogSofra, Log, TEXT("Kasik erken birakildi, kaseye dustu (%d)."), SpoonHops);
			// B5: erken birakmanin ogretme dilinde karsiligi yok; ceza degil, yalniz kehribar uyari (can gitmez).
			if (SpoonHops >= 2) { SpoonHops = 0; const FVector BowlTop = FoodItem->GetActorLocation() + FVector(0.f, 0.f, 4.f); ResolveRing(3, &BowlTop); UE_LOG(LogSofra, Log, TEXT("Uyari: kasik iki kez erken birakildi (can gitmedi).")); }
		}
		else if (SpoonP >= 1.f)
		{
			bSpoonOn = false;
			UE_LOG(LogSofra, Log, TEXT("Kasik agza vardi: en cok egim %.2f, fare toplam %.0f derece."), SpoonMaxTilt, SpoonMouseAbs);
			{ const FVector BowlTop = FoodItem->GetActorLocation() + FVector(0.f, 0.f, 4.f); ResolveRing(1, &BowlTop); }
			BiteEaten();
		}
	}
	// Gorunus: el kasigi kaseden agza goturur; kasik egimle yana yatar.
	const float A = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(SpoonP, 0.f, 1.f));
	SpoonAt = FMath::Lerp(FoodItem->GetActorLocation() + FVector(0.f, 0.f, 6.f), Pawn->GetMouthPoint(), A) + FVector(0.f, 0.f, 8.f * FMath::Sin(PI * A));
	// Denge yayi gorunen kasigi (oyuncunun elini) izler; kasik ekrandan cikinca HUD yayi alt-ortaya sabitler.
	ShowBalanceArc(bSpoonOn, Pawn->GetHandWorld(bSpoonLeft) + FVector(0.f, 0.f, 6.f), SpoonTilt, SpoonP, K == 0);
	if (!SpoonMesh)
	{
		SpoonMesh = NewObject<UStaticMeshComponent>(this, TEXT("HandWorkSpoon"));
		SpoonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SpoonMesh->SetCastShadow(false);
		SpoonMesh->RegisterComponent();
		SofraModels::Fit(SpoonMesh, TEXT("Kasik"), SofraModels::EFit::Longest, 18.f);
	}
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const float Yaw = Camera ? Camera->GetCameraRotation().Yaw : 0.f;
	SpoonMesh->SetVisibility(bSpoonOn);
	SpoonMesh->SetWorldLocationAndRotation(SpoonAt + FVector(0.f, 0.f, 2.f), FRotator(8.f, Yaw + (bSpoonLeft ? 25.f : -25.f), SpoonTilt * 40.f));
}

void ASofraDirector::BiteEaten()
{
	HandSuccessTime = FPlatformTime::Seconds();
	BitesLeft = FMath::Max(BitesLeft - 1, 0);
	if (BiteSound)
	{
		UGameplayStatics::PlaySound2D(this, BiteSound, 0.7f);
	}
	if (ASofraInteractable* Item = Food.Get())
	{
		if (BitesLeft <= 0)
		{
			Item->Consume();
		}
		else if (const FTransform* HomeTransform = Home.Find(Item))
		{
			// Tabaktaki yemek lokma yendikce kuculur; tabani tabakta kalir.
			const float Keep = FMath::Lerp(0.3f, 1.f, static_cast<float>(BitesLeft) / FMath::Max(BitesTotal, 1));
			FVector Origin, Extent;
			Item->GetActorBounds(false, Origin, Extent);
			const float BottomBefore = Origin.Z - Extent.Z;
			Item->SetActorScale3D(HomeTransform->GetScale3D() * Keep);
			Item->GetActorBounds(false, Origin, Extent);
			Item->AddActorWorldOffset(FVector(0.f, 0.f, BottomBefore - (Origin.Z - Extent.Z)));
		}
	}
	UE_LOG(LogSofra, Log, TEXT("Lokma yendi (%s el): tabakta %d/%d kaldi."), bBiteLeft ? TEXT("sol") : TEXT("sag"), BitesLeft, BitesTotal);
	if (BitesLeft <= 0)
	{
		UE_LOG(LogSofra, Log, TEXT("Tabak bitti: %s (servis basindan %.1f sn sonra)."), ServiceName(Service), GetWorld()->GetTimeSeconds() - ServiceStartTime);
		PlateDoneAt = GetWorld()->GetTimeSeconds();
	}
}

void ASofraDirector::ElderFinished()
{
	// Yasli tabagini bitirdi: ellerini masaya koyar, oyuncuya bakar. Az sonra servis kapanir.
	bElderFinished = true;
	if (ASofraGuest* Elder = FindElder())
	{
		Elder->SetEating(false);
		Elder->ReleaseHands();
		Elder->SetWatchTarget(UGameplayStatics::GetPlayerPawn(this, 0), 3.f, 0.f);
	}
	// Misafirler de tabaklarini birakip bekler (yemeye devam ediyormus gibi gorunmesin).
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != FindElder()) { Guest->SetEating(false); }
	}
	const float CloseIn = BitesLeft <= 0 ? 1.2f : MealCloseDelay;
	GetWorldTimerManager().SetTimer(MealTimer, this, &ASofraDirector::CloseMeal, CloseIn, false);
	UE_LOG(LogSofra, Log, TEXT("Yasli tabagini bitirdi (%.1f sn): %.1f sn sonra servis kapanir. Oyuncunun tabaginda %d lokma."), MealClock, CloseIn, BitesLeft);
}

void ASofraDirector::CloseMeal()
{
	if (bFailed || bServiceDone)
	{
		return;
	}
	if (bInViolation)
	{
		GetWorldTimerManager().SetTimer(MealTimer, this, &ASofraDirector::CloseMeal, 0.5f, false);
		return;
	}
	if (bRaid || ((Service == ESofraService::Salt || Service == ESofraService::Goblet) && !bDutyDone))
	{
		// Baskin ya da servisin ozel isi (tuz, kadeh) bitmeden sofra kalkmaz; bekletmenin cezasi DutyTimeout'ta.
		GetWorldTimerManager().SetTimer(MealTimer, this, &ASofraDirector::CloseMeal, 1.f, false);
		return;
	}
	if (BitesLeft > 0)
	{
		// Ikrami geri cevirmek: tabak dolu kalkar.
		UE_LOG(LogSofra, Log, TEXT("Servis kapandi, tabakta %d lokma kaldi."), BitesLeft);
		BitesLeft = 0;
		bQuietClose = true;
		if (ASofraInteractable* Item = Food.Get()) { Item->Consume(); }
		TriggerViolation(Rule_LeftFood);
		GetWorldTimerManager().SetTimer(MealTimer, this, &ASofraDirector::CloseMeal, StareDuration + 0.4f, false);
		return;
	}
	UE_LOG(LogSofra, Log, TEXT("Servis suresi: %s %.1f sn, oyuncu bitirdikten sonra bekleme: %.1f sn (tabak bittikten kapanisa %.1f sn)."), ServiceName(Service), GetWorld()->GetTimeSeconds() - ServiceStartTime,
		IdleAfterPlate, PlateDoneAt >= 0.f ? GetWorld()->GetTimeSeconds() - PlateDoneAt : 0.f);
	UE_LOG(LogSofra, Log, TEXT("Yeme sesi: servis basina %d kez (%s)."), ASofraGuest::EatSoundCount, ServiceName(Service));
	ASofraGuest::EatSoundCount = 0;
	CompleteService();
}

// ---------------------------------------------------------------- otomatik testler

void ASofraDirector::TestShot(const TCHAR* Name)
{
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / Name, false, false);
}

FVector ASofraDirector::RingPoint(const AActor* Item)
{
	// Halka nesnenin gorunen merkezine oturur (actor kokune degil).
	if (!Item) { return FVector::ZeroVector; }
	const FBox Box = Item->GetComponentsBoundingBox(true);
	return Box.IsValid ? Box.GetCenter() : Item->GetActorLocation();
}

float ASofraDirector::GetRingNow() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

void ASofraDirector::ShowTimingRing(const FVector& WorldPos, float Duration, const AActor* Follow)
{
	bTimingRing = true;
	TimingFollow = Follow;
	TimingAt = WorldPos;
	TimingT0 = GetRingNow();
	TimingDur = FMath::Max(Duration, 0.2f);
	UE_LOG(LogSofra, Log, TEXT("Halka: acildi (%.1f sn)."), TimingDur);
}

void ASofraDirector::ResolveRing(int32 Result, const FVector* At)
{
	if (!At && !bTimingRing) { return; }
	const float Left = bTimingRing ? TimingDur - (GetRingNow() - TimingT0) : 0.f;
	FSofraRingFx Fx;
	Fx.At = At ? *At : (TimingFollow.IsValid() ? RingPoint(TimingFollow.Get()) : TimingAt);
	Fx.T0 = GetRingNow();
	Fx.Kind = FMath::Clamp(Result, 1, 3);
	RingFx.Add(Fx);
	if (Result == 1) { RingKickAt = GetRingNow(); }
	if (bTimingRing) { UE_LOG(LogSofra, Log, TEXT("Halka: %s (kalan %.2f sn)."), Result == 1 ? TEXT("basari") : (Result == 2 ? TEXT("hata") : TEXT("uyari")), Left); }
	bTimingRing = false;
}

void ASofraDirector::PopRing(const FVector& WorldPos, bool bWave)
{
	// Tur 15b: misafir tabaginda sira halkasi (dalga pop'u) HIC cizilmez; sira yalniz yeme hareketinden okunur.
	// Oyuncunun tabagindaki halka ShowTimingRing ile ayri cizilir, etkilenmez.
	if (bWave) { return; }
	const float Now = GetRingNow();
	RingFx.RemoveAll([Now](const FSofraRingFx& F) { return Now - F.T0 > 1.f; });
	FSofraRingFx Fx;
	Fx.At = WorldPos;
	Fx.T0 = GetRingNow();
	Fx.Kind = bWave ? 5 : 4;
	RingFx.Add(Fx);
}

void ASofraDirector::ShowBalanceArc(bool bOn, const FVector& WorldPos, float Tilt, float Progress, bool bBig)
{
	bBalanceArc = bOn;
	if (!bOn) { return; }
	BalanceAt = WorldPos;
	BalanceTilt = Tilt;
	BalanceProgress = Progress;
	bBalanceBig = bBig;
}

bool ASofraDirector::GetTimingRing(FVector& OutAt, float& OutFrac) const
{
	if (!bTimingRing) { return false; }
	OutAt = TimingFollow.IsValid() ? RingPoint(TimingFollow.Get()) : TimingAt;
	OutFrac = FMath::Clamp((GetRingNow() - TimingT0) / TimingDur, 0.f, 1.f);
	return true;
}

bool ASofraDirector::GetBalanceArc(FVector& OutAt, float& OutTilt, float& OutProgress, bool& bOutBig) const
{
	if (!bBalanceArc) { return false; }
	OutAt = BalanceAt;
	OutTilt = BalanceTilt;
	OutProgress = BalanceProgress;
	bOutBig = bBalanceBig;
	return true;
}

void ASofraDirector::NudgeShots(const TCHAR* Kind, uint8 Bit)
{
	// Akis testinde her jest turunun ilk seferinde uc kare (TickFlowTest alir).
	if (!GetWorldTimerManager().IsTimerActive(TestTimer) || (NudgeShotDone & Bit) || NudgeShotT0 >= 0.f) { return; }
	NudgeShotDone |= Bit;
	NudgeShotKind = Kind;
	NudgeShotT0 = GetWorld()->GetTimeSeconds();
	NudgeShotK = 0;
}

void ASofraDirector::TickHumanEye(float T, float Dt)
{
	// Insan gibi kacis: yuz tehlike bolgesine girince 0.35-0.6 sn sonra (her yonde AYNI dagilim) fareyle
	// en cok 300 derece/sn hizla uzaga bakar. Yan gecis: yana; ust: asagi; alt: yukari.
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || bInViolation) { return; }
	SetHoldInput(false, false);
	SetHoldInput(false, true);
	bHumanHeld = false;
	float Yaw = 0.f, Pitch = 0.f;
	GetAim(Yaw, Pitch);
	const ASofraPlayerPawn* Pawn = GetPawn();
	const float MaxYaw = Pawn ? Pawn->MaxYaw - 3.f : 100.f;
	const float MinP = Pawn ? Pawn->MinPitch + 2.f : -75.f;
	const float MaxP = Pawn ? Pawn->MaxPitch - 2.f : 62.f;
	const float Rel = EyeFaceYaw - Yaw;
	const float RelP = EyeFacePitch - Pitch;
	const bool bAbove = EyeDir == EEyeDir::Above, bBelow = EyeDir == EEyeDir::Below;
	// Tepki, yuz gorus alanina (merkeze ~50 derece) girince baslar: insan yaklasan yuzu kenardan gorur.
	const bool bDanger = (bAbove || bBelow) ? (FMath::Abs(Rel) < 50.f && (bAbove ? RelP < 40.f : RelP > -40.f)) : FMath::Abs(Rel) < 50.f;
	if (bDanger && !bHumanEyeDanger) { HumanEyeReactAt = T + Rng.FRandRange(0.35f, 0.6f); UE_LOG(LogSofra, Log, TEXT("INSAN goz: yuz yaklasti (%s), tepki %.2f sn sonra."), bAbove ? TEXT("ust") : (bBelow ? TEXT("alt") : TEXT("yan")), HumanEyeReactAt - T); }
	bHumanEyeDanger = bDanger;
	HumanEyeAccMax = FMath::Max(HumanEyeAccMax, EyeContactMax);
	if (!bDanger || T < HumanEyeReactAt) { return; }
	float WantYaw = Yaw, WantPitch = -28.f;
	const float Away = Rel >= 0.f ? -1.f : 1.f;
	if (bAbove) { WantPitch = MinP; WantYaw = FMath::Clamp(EyeFaceYaw + Away * 32.f, -MaxYaw, MaxYaw); }
	else if (bBelow) { WantPitch = MaxP; WantYaw = FMath::Clamp(EyeFaceYaw + Away * 32.f, -MaxYaw, MaxYaw); }
	else { const bool bCornered = Away * Yaw > MaxYaw - 12.f; WantYaw = bCornered ? EyeFaceYaw - Away * 60.f : Yaw + Away * 40.f; }
	const float Step = 300.f * FMath::Max(Dt, 0.005f);
	const float NewYaw = FMath::Clamp(Yaw + FMath::Clamp(WantYaw - Yaw, -Step, Step), -MaxYaw, MaxYaw);
	const float NewPitch = FMath::Clamp(Pitch + FMath::Clamp(WantPitch - Pitch, -Step, Step), MinP, MaxP);
	PC->SetControlRotation(FRotator(NewPitch, GetSeat().Rotator().Yaw + NewYaw, 0.f));
}

void ASofraDirector::TickHumanTest()
{
	// Insan olcutu: tepki gecikmeli/hatali oyuncular. Sonuc 'INSAN TESTI <mod>: ...' satirinda.
	const float T = GetWorld()->GetTimeSeconds() - TestStepTime;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const bool bTuzKadeh = HumanMode >= 8;
	if (HumanStartService < 0 && (Service == ESofraService::Salt || Service == ESofraService::Goblet || Service == ESofraService::Prayer || Service == ESofraService::Rhythm)) { HumanStartService = (int32)Service; }
	if (HumanMode >= 12) { TickHumanDuaRitim(); }
	else if (bTuzKadeh && EyePhase == 1 && HumanMode <= 9) { TickHumanEye(T, GetWorld()->GetDeltaSeconds()); }
	else if (PC && Camera && Food.IsValid() && !bInViolation && !(bTuzKadeh && (bSaltOffering || Held.IsValid()))) { PC->SetControlRotation((Food->GetActorLocation() - Camera->GetCameraLocation()).Rotation()); }
	if (bFailed && !bHumanBurned) { bHumanBurned = true; UE_LOG(LogSofra, Log, TEXT("INSAN TESTI: YANDI (%.1f sn)."), T); }
	const bool bL = bEatLeftNow;
	auto Press = [this, bL]() { SetHoldInput(true, bL); bHumanHeld = true; ++HumanClicks; };
	auto Shot = [this](int32 Bit, const TCHAR* Name) { if (!(HumanShots & Bit)) { HumanShots |= Bit; TestShot(Name); UE_LOG(LogSofra, Log, TEXT("TEST halka karesi: %s"), Name); } };
	if ((HumanMode <= 3 || HumanMode == 6) && bHumanHeld) { SetHoldInput(false, true); SetHoldInput(false, false); bHumanHeld = false; }
	else if (HumanMode == 1 && Service == ESofraService::Bread)
	{
		// Acemi: sira gelince 0.4-1.2 sn sonra tiklar; ikinci dalgada bir kez erken tiklar.
		if (!bHumanEarlyDone && WaveK == 1 && bWaveOn && !bWaveTaken && WaveLastJ >= 0 && WaveLastJ <= WavePlayerJ - 2)
		{
			bHumanEarlyDone = true; Press();
			UE_LOG(LogSofra, Log, TEXT("INSAN TESTI acemi: bilerek erken tik (dalga %d)."), WaveK + 1);
		}
		else if (IsWaveTurn() && bTimingRing)
		{
			// Halkaya gore oynar: halka acildiktan 0.4-1.2 sn sonra tiklar.
			if (HumanReactAt < 0.f) { HumanReactAt = T + Rng.FRandRange(0.4f, 1.2f); }
			else if (T >= HumanReactAt) { HumanReactAt = -1.f; Press(); }
		}
		else { HumanReactAt = -1.f; }
	}
	else if (HumanMode == 3 && T >= HumanNextTap) { HumanNextTap = T + 0.333f; Press(); }
	else if ((HumanMode == 8 || HumanMode == 9) && (Service == ESofraService::Salt || Service == ESofraService::Goblet) && !bInViolation && !bFailed)
	{
		// Acemi (tuz/kadeh): halkadan 0.4-1.2 sn sonra davranir; tuzun ilk turunda yanlis elle alir (bedava uyari),
		// kadehte yaslinin kadehini 0.3-0.6 sn gec gorur, duzeltmelerinin %30'u asiri.
		auto Release = [this]() { SetHoldInput(false, true); SetHoldInput(false, false); bHumanHeld = false; };
		auto Tap = [this](ASofraInteractable* Item, bool bLeft) { SetHoldInput(true, bLeft); PlayerInteract(Item); SetHoldInput(false, bLeft); ++HumanClicks; };
		const float SeatYaw = GetSeat().Rotator().Yaw;
		ASofraInteractable* Salt = FindItem(Item_Salt);
		const bool bCanEat = HasFlag(Flag_BellRung) && HasFlag(Flag_ElderDrank) && !bRaid && EyePhase != 1 && BitesLeft > 0;
		if (bRaid || EyePhase == 1) { if (bHumanHeld) { Release(); } }
		else if (Service == ESofraService::Salt && bSaltOffering && !Held.IsValid() && Salt)
		{
			if (bHumanHeld) { Release(); }
			if (PC && Camera) { PC->SetControlRotation((Salt->GetActorLocation() - Camera->GetCameraLocation()).Rotation()); }
			if (HumanSub != 1) { HumanSub = 1; HumanSubAt = T + Rng.FRandRange(0.4f, 1.2f); }
			else if (T >= HumanSubAt) { Tap(Salt, HumanSaltTries > 0 ? !bEatLeftNow : bEatLeftNow); ++HumanSaltTries; HumanSub = 2; HumanSubAt = T + Rng.FRandRange(0.5f, 0.9f); }
		}
		else if (Service == ESofraService::Salt && Held.IsValid() && Held.Get() == Salt)
		{
			if (HumanSub == 2 && T >= HumanSubAt) { if (PC && Camera && Food.IsValid()) { PC->SetControlRotation((Food->GetActorLocation() - Camera->GetCameraLocation()).Rotation()); } HumanSub = 3; HumanSubAt = T + Rng.FRandRange(0.4f, 0.8f); }
			else if (HumanSub == 3 && T >= HumanSubAt) { Tap(nullptr, bHeldLeft); HumanSub = 4; HumanSubAt = T + Rng.FRandRange(0.4f, 0.8f); }
			else if (HumanSub == 4 && T >= HumanSubAt) { if (PC) { PC->SetControlRotation(FRotator(-10.f, SeatYaw + 60.f, 0.f)); } HumanSub = 5; HumanSubAt = T + Rng.FRandRange(0.3f, 0.6f); }
			else if (HumanSub == 5 && T >= HumanSubAt) { Tap(nullptr, !bHeldLeft); HumanSub = 0; }
		}
		else if (Service == ESofraService::Goblet && GobletPhase > 0)
		{
			const bool bGL = bGobletLeft;
			if (GobletPhase == 1)
			{
				if (HumanSub == 11 && !bHoldInput[bGL ? 1 : 0]) { HumanSub = 0; bHumanHeld = false; }
				if (bHumanHeld && HumanSub != 11) { Release(); }
				if (HumanSub != 10 && HumanSub != 11) { HumanSub = 10; HumanSubAt = T + Rng.FRandRange(0.4f, 1.2f); HumanGobletSeen.Reset(); }
				else if (HumanSub == 10 && T >= HumanSubAt) { SetHoldInput(true, bGL); bHumanHeld = true; ++HumanClicks; HumanSub = 11; HumanReactAt = Rng.FRandRange(0.3f, 0.6f); }
			}
			else if (GobletPhase == 2)
			{
				HumanGobletSeen.Add(FVector2D(T, GobletE));
				float Seen = GobletE;
				for (const FVector2D& S : HumanGobletSeen) { if (S.X <= T - HumanReactAt) { Seen = S.Y; } }
				const float Target = Seen - GobletBand[FMath::Clamp(GobletRound, 0, 2)] * 0.75f;
				const float Over = Rng.FRand() < 0.3f ? 1.8f : 1.f;
				AddGobletMouse(FMath::Clamp((Target - GobletH) * 0.8f * Over, -6.f, 6.f));
			}
			else if (GobletPhase == 4)
			{
				if (HumanSub != 12) { HumanSub = 12; HumanSubAt = T + Rng.FRandRange(0.3f, 0.9f); }
				else if (T >= HumanSubAt) { Release(); HumanSub = 0; }
			}
		}
		else if (bCanEat && !bHumanHeld && !Held.IsValid() && T >= HumanNextTap) { Press(); HumanNextTap = T + 1.f; }
		else if (bHumanHeld && !bCanEat) { Release(); }
	}
	else if (HumanMode == 6 && Service == ESofraService::Bread)
	{
		// Halka kareleri (ekmek): ilk halka kacirilir (acildi, yari, son an, hata); ikincide yarisinda tiklanir (basari).
		FVector RA; float RF = 0.f;
		const bool bRingOn = GetTimingRing(RA, RF);
		if (!(HumanShots & 8))
		{
			if (bRingOn && RF >= 0.04f) { Shot(1, TEXT("halka_ekmek_1_acildi.png")); }
			if (bRingOn && RF >= 0.5f) { Shot(2, TEXT("halka_ekmek_2_yari.png")); }
			if (bRingOn && RF >= 0.86f) { Shot(4, TEXT("halka_ekmek_3_son_an.png")); }
			if ((HumanShots & 4) && !bRingOn) { if (HumanShotAt < 0.f) { HumanShotAt = T + 0.2f; } else if (T >= HumanShotAt) { Shot(8, TEXT("halka_ekmek_4_hata.png")); HumanShotAt = -1.f; } }
		}
		else if (!(HumanShots & 16) && bRingOn && RF >= 0.4f) { HumanShots |= 16; Press(); HumanShotAt = T + 0.05f; }
		else if ((HumanShots & 16) && T >= HumanShotAt) { Shot(32, TEXT("halka_ekmek_5_basari.png")); }
	}
	else if ((HumanMode == 4 || HumanMode == 5 || HumanMode == 7) && Service == ESofraService::Soup && IsHandWork() && !bInViolation)
	{
		// Corba: kasik bitince tus birakilir, sonra yeniden basilir. Acemi yatisi 0.3-0.6 sn gec gorur,
		// duzeltmelerinin %30'u asiri (iki kat); durgun fareyi hic oynatmaz.
		HumanTilts.Add(FVector2D(T, SpoonTilt));
		if (HumanMode == 7)
		{
			if (bSpoonOn && SpoonP > 0.3f && BitesTotal - BitesLeft == 0) { Shot(1, TEXT("halka_corba_1_yay.png")); }
			if (bSpoonOn && FMath::Abs(SpoonTilt) > 0.8f) { Shot(2, TEXT("halka_corba_2_kenar.png")); }
			if (HumanPrevBites >= 0 && BitesLeft < HumanPrevBites && !(HumanShots & 4)) { Shot(4, TEXT("halka_corba_3_basari.png")); }
			HumanPrevBites = BitesLeft;
		}
		if (!bSpoonOn)
		{
			if (bHumanHeld) { SetHoldInput(false, true); SetHoldInput(false, false); bHumanHeld = false; HumanTilts.Reset(); }
			else if (WorkClock >= WorkPauseUntil + 0.3f && BitePhase == 0 && BitesLeft > 0) { Press(); HumanReactAt = Rng.FRandRange(0.3f, 0.6f); }
		}
		else if (HumanMode == 4)
		{
			float Seen = 0.f;
			for (const FVector2D& S : HumanTilts) { if (S.X <= T - HumanReactAt) { Seen = S.Y; } }
			if (FMath::Abs(Seen) > 0.2f)
			{
				const float Over = Rng.FRand() < 0.3f ? 2.f : 1.f;
				AddSpoonMouse(-Seen * 4.f * (Over > 1.f ? 2.5f : 1.f));
			}
		}
	}
	const int32 Lost = HumanFaults;
	bool bDone = false, bPass = false;
	if (HumanMode == 1) { bDone = (Service != ESofraService::Bread) || bServiceDone || T > 240.f; bPass = !bHumanBurned && T <= 240.f; }
	else if (HumanMode == 2) { bDone = T >= 30.f; bPass = !bHumanBurned; }
	else if (HumanMode == 3) { bDone = T >= 15.f; bPass = Lost <= 1 && !bHumanBurned; }
	else if (HumanMode == 4) { bDone = (Service == ESofraService::Soup && BitesLeft <= 0) || bHumanBurned || T > 150.f; bPass = BitesLeft <= 0 && HumanSpills <= 1 && !bHumanBurned; }
	else if (HumanMode == 6) { bDone = (HumanShots & 32) || T > 120.f; bPass = HumanShots == 63; }
	else if (HumanMode == 7)
	{
		// Dokulme kareleri: ilk dokulme (uyari, kehribar) ve ikinci (hata, kirmizi) 0.15 sn sonra.
		if (HumanSpills >= 1 && !(HumanShots & 8)) { if (HumanShotAt < 0.f) { HumanShotAt = T + 0.1f; } else if (T >= HumanShotAt) { Shot(8, TEXT("halka_corba_4_uyari.png")); HumanShotAt = -1.f; } }
		if (HumanSpills >= 2 && !(HumanShots & 16)) { if (HumanShotAt < 0.f) { HumanShotAt = T + 0.1f; } else if (T >= HumanShotAt) { Shot(16, TEXT("halka_corba_5_hata.png")); HumanShotAt = -1.f; } }
		bDone = (HumanShots & 16) || T > 120.f; bPass = HumanShots == 31;
	}
	else if (HumanMode >= 8)
	{
		// Tuz/kadeh: servis bitince (ya da yaninca / 240 sn) biter. Acemi en cok 1 can, pasif yanmali.
		const bool bLeft = HumanStartService >= 0 && (int32)Service != HumanStartService;
		if (bHumanBurned && HumanBurnAt < 0.f) { HumanBurnAt = T; }
		bDone = bLeft || (bHumanBurned && (HumanMode <= 9 || T - HumanBurnAt > 12.f)) || T > 240.f;
		// Acemi (tuz/kadeh/dua/ritim) en cok 1 can kaybedip bitirmeli; pasif/spam odullenmemeli (yanmali).
		const bool bAcemi = HumanMode <= 9 || HumanMode == 12 || HumanMode == 15;
		bDone = bLeft || (bHumanBurned && (HumanMode <= 9 || T - HumanBurnAt > 12.f)) || T > 240.f;
		bPass = bAcemi ? (bLeft && !bHumanBurned && Lost <= 1) : bHumanBurned;
		if (bDone) { UE_LOG(LogSofra, Log, TEXT("INSAN TESTI goz: en uzun tepki birikimi %.2f sn, goz ihlali %d. Yanlis el: uyari %d, ihlal %d."), HumanEyeAccMax, HumanEyeViol, HumanWrongHandWarn, HumanWrongHand); }
	}
	else if (HumanMode == 5) { bDone = HumanSpills >= 2 || bHumanBurned || T > 120.f || (Service == ESofraService::Soup && BitesLeft <= 0); bPass = HumanSpills >= 2 && !bHumanFirstSpill; }
	if (bDone)
	{
		const TCHAR* ModeNames[] = { TEXT(""), TEXT("acemi"), TEXT("pasif"), TEXT("spam"), TEXT("acemi_corba"), TEXT("durgun"), TEXT("halka_ekmek"), TEXT("halka_corba"), TEXT("acemi_tuz"), TEXT("acemi_kadeh"), TEXT("pasif_tuz"), TEXT("pasif_kadeh"), TEXT("acemi_dua"), TEXT("pasif_dua"), TEXT("spam_dua"), TEXT("acemi_ritim"), TEXT("pasif_ritim"), TEXT("spam_ritim") };
		UE_LOG(LogSofra, Log, TEXT("INSAN TESTI %s: sure=%.1f sn tik=%d mum_kaybi=%d yandi=%d dalga=%d lokma_kalan=%d dokulme=%d ilk_kasikta=%d servis=%s -> %s"),
			ModeNames[HumanMode], T, HumanClicks, Lost, bHumanBurned ? 1 : 0, WaveK, BitesLeft, HumanSpills, bHumanFirstSpill ? 1 : 0, ServiceName(Service), bPass ? TEXT("GECTI") : TEXT("KALDI"));
		UE_LOG(LogSofra, Log, TEXT("TEST BITTI: kalan can %d"), GetCandlesLeft());
		HumanMode = 0;
		FPlatformMisc::RequestExit(false);
	}
}


void ASofraDirector::TickHumanDuaRitim()
{
	// Insan kosusu Dua/Ritim: 12/15 acemi (gec tepki, ara sira yanlis el), 13/16 pasif (dokunmaz), 14/17 spam (iki tusa surekli).
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ASofraGuest* Elder = FindElder();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!PC || !Elder || !Camera) { return; }
	const bool bDua = HumanMode <= 14;
	const bool bOn = bDua ? bDuaOn : bRitOn;
	const float T = bDua ? DuaClock : RitClock;
	const FRotator LookElder = (Elder->GetHeadLocation() - Camera->GetCameraLocation()).Rotation();
	auto ReleaseAll = [this, PC, LookElder]() { SetHoldInput(false, false); SetHoldInput(false, true); PC->SetControlRotation(LookElder); HumanRelease = -1.f; };
	if (!bOn || bInViolation || bFailed) { if (HumanRelease >= 0.f) { ReleaseAll(); } HumanAt = -1.f; return; }
	if (HumanRelease >= 0.f && T >= HumanRelease) { ReleaseAll(); }
	if (HumanRelease < 0.f) { PC->SetControlRotation(LookElder); }
	const int32 Kind = (HumanMode - 12) % 3;
	if (Kind == 1) { return; }
	if (Kind == 2)
	{
		// Spam: iki tusa birden, 0.25 sn'de bir.
		if (HumanRelease < 0.f && (HumanAt < 0.f || T >= HumanAt))
		{
			SetHoldInput(true, true); SetHoldInput(true, false); ++HumanClicks;
			HumanRelease = T + 0.1f; HumanAt = T + 0.25f;
		}
		return;
	}
	if (HumanRelease >= 0.f) { return; }
	if (bDua)
	{
		int32 Judged = -1;
		for (int32 I = 0; I < DuaMoves.Num(); ++I)
		{
			const FDuaMove& M = DuaMoves[I];
			if (M.bWatch) { continue; }
			++Judged;
			if (I <= HumanSeq || T < M.At) { continue; }
			// Ara sira yanlis el: 3. ve 10. hareketten sonraki ilk sol/sag harekette birer kez.
			if (HumanAt < 0.f) { HumanAt = M.At + Rng.FRandRange(0.5f, 0.9f); HumanWrong = !M.bMasked && (M.Move == 1 || M.Move == 2) && ((Judged >= 2 && HumanWrongN == 0) || (Judged >= 9 && HumanWrongN == 1)); }
			if (T < HumanAt) { return; }
			HumanSeq = I; HumanAt = -1.f;
			if (M.bMasked) { return; }
			uint8 Do = M.Move;
			if (HumanWrong && (Do == 1 || Do == 2)) { ++HumanWrongN; Do = Do == 1 ? 2 : 1; UE_LOG(LogSofra, Log, TEXT("INSAN TESTI acemi: yanlis el (hareket %d)."), Judged + 1); }
			if (Do == 1 || Do == 3) { SetHoldInput(true, true); }
			if (Do == 2 || Do == 3) { SetHoldInput(true, false); }
			if (Do == 4) { PC->SetControlRotation(LookElder + FRotator(-24.f, 0.f, 0.f)); }
			++HumanClicks; HumanRelease = T + 0.35f;
			return;
		}
		return;
	}
	// Ritim acemisi: vurus aninda -0.07..+0.12 sn sapma; 3. ve 10. olcude bir kez yanlis el; sessiz olcude durur.
	for (int32 I = HumanSeq + 1; I < RitBeats.Num(); ++I)
	{
		const FRitBeat& Beat = RitBeats[I];
		const FRitBar& Bar = RitBars[Beat.Bar];
		if (Bar.bWatch || Bar.bSilent) { HumanSeq = I; continue; }
		if (HumanAt < 0.f) { HumanAt = Beat.T + (FParse::Param(FCommandLine::Get(), TEXT("SofraRitGec")) ? Rng.FRandRange(0.12f, 0.22f) : Rng.FRandRange(-0.07f, 0.12f)); }
		if (T < HumanAt) { return; }
		const int32 N = Beat.Bar - 1;
		bool bLeft = !Beat.bStrong;
		if ((N == 3 || N == 10) && Beat.bStrong) { bLeft = true; UE_LOG(LogSofra, Log, TEXT("INSAN TESTI acemi: yanlis el (olcu %d)."), N); }
		SetHoldInput(true, bLeft); ++HumanClicks;
		HumanRelease = T + 0.06f; HumanSeq = I; HumanAt = -1.f;
		return;
	}
}

void ASofraDirector::TickFlowDua()
{
	// Akis oyuncusu: Yasli'ya bakar, hareketleri gercek girdi yoluyla (tus/bakis) taklit eder.
	// Ilk hareket bilerek yanlis (bedava uyari). Dua'dan baslayan testte ayrica bir hareketi kacirir ve Maskeli'yi bir kez taklit eder.
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ASofraGuest* Elder = FindElder();
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (bDuaTestAll && !bDuaOn && bServiceDone && DuaTestDone >= 0)
	{
		// Dua'dan baslayan test iki can harcadi: maskeli testi tam canla surebilsin.
		DuaTestDone = -1;
		for (ASofraCandle* Candle : Candles) { if (Candle && Candle->bLifeCandle) { Candle->Relight(); } }
		UE_LOG(LogSofra, Log, TEXT("TEST dua bitti: %d/%d dogru, can mumlari test icin yeniden yakildi."), DuaOk, DuaTotal);
	}
	if (!PC || !Elder || !Camera || !bDuaOn || bInViolation) { SetHoldInput(false, false); SetHoldInput(false, true); return; }
	const float T = DuaClock;
	const FRotator LookElder = (Elder->GetHeadLocation() - Camera->GetCameraLocation()).Rotation();
	if (DuaTestRelease >= 0.f && T >= DuaTestRelease)
	{
		SetHoldInput(false, false); SetHoldInput(false, true);
		PC->SetControlRotation(LookElder);
		DuaTestRelease = -1.f;
	}
	if (DuaTestRelease < 0.f) { PC->SetControlRotation(LookElder); }
	int32 Judged = -1;
	for (int32 I = 0; I < DuaMoves.Num(); ++I)
	{
		const FDuaMove& M = DuaMoves[I];
		if (!M.bWatch) { ++Judged; }
		auto Shot = [this](int32 Bit, const TCHAR* Name) { if (!(DuaShotMask & Bit)) { DuaShotMask |= Bit; TestShot(Name); } };
		if (M.bWatch && !M.bMasked && T > M.At + 0.6f) { Shot(1, TEXT("dua_1_izle.png")); }
		if (!M.bWatch && !M.bMasked && Judged == 1 && T > M.At + 0.35f) { Shot(2, TEXT("dua_2_yasli_hareket.png")); }
		if (!M.bWatch && !M.bMasked && Judged == 2 && T > M.At + 0.3f) { Shot(4, TEXT("dua_3_halka.png")); }
		if (!M.bWatch && M.bMasked && T > M.At - 0.15f) { Shot(8, TEXT("dua_4_maskeli_arkada.png")); }
		if (!M.bWatch && M.bMasked && T > M.At + 0.5f) { Shot(16, TEXT("dua_5_donuk.png")); }
		if (M.bWatch || I <= DuaTestDone || T < M.At + 0.45f) { continue; }
		DuaTestDone = I;
		uint8 Do = M.bMasked ? 0 : M.Move;
		if (Judged == 0) { Do = M.Move == 1 ? 2 : 1; UE_LOG(LogSofra, Log, TEXT("TEST dua: bilerek yanlis hareket.")); }
		else if (bDuaTestAll && Judged == 3 && !M.bMasked) { Do = 0; UE_LOG(LogSofra, Log, TEXT("TEST dua: bilerek kaciriyor.")); }
		else if (bDuaTestAll && M.bMasked && !(DuaShotMask & 64)) { DuaShotMask |= 64; Do = M.Move; UE_LOG(LogSofra, Log, TEXT("TEST dua: bilerek Maskeli'yi taklit ediyor.")); }
		if (Do == 1 || Do == 3) { SetHoldInput(true, true); }
		if (Do == 2 || Do == 3) { SetHoldInput(true, false); }
		if (Do == 4) { PC->SetControlRotation(LookElder + FRotator(-24.f, 0.f, 0.f)); }
		if (Do != 0) { DuaTestRelease = T + 0.35f; }
		break;
	}
	if (bDuaWarned && !(DuaShotMask & 32)) { DuaShotMask |= 32; TestShot(TEXT("dua_6_hata.png")); }
}

void ASofraDirector::TickFlowTest()
{
	// -SofraFlow: bes servisi bastan sona oynar. Corbada ve maskelide birer kez bilerek kural bozar.
	const float Now = GetWorld()->GetTimeSeconds();
	const float InStep = Now - TestStepTime;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	// Ekmekte tabaga bakinca gercek tarama bir etkilesimli nesneyi odaga almali.
	if (Service == ESofraService::Bread && !bFlowFocusOk && !bIntro)
	{
		if (const ASofraPlayerPawn* FP = GetPawn(); FP && FP->GetFocus())
		{
			bFlowFocusOk = true;
			UE_LOG(LogSofra, Log, TEXT("TEST odak: ekmekte gercek tarama odagi %s"), *FP->GetFocus()->ItemId.ToString());
		}
	}
	else if (Service == ESofraService::Soup && !bFlowFocusOk && !bFlowFocusFail && !FString(FCommandLine::Get()).Contains(TEXT("SofraService=")))
	{
		bFlowFocusFail = true;
		UE_LOG(LogSofra, Error, TEXT("TEST BASARISIZ: odak yok (ekmek tabagi)"));
	}

	auto Next = [this, Now]()
	{
		UE_LOG(LogSofra, Log, TEXT("TEST adim %d tamam (%.1f sn)"), TestStep, Now);
		++TestStep;
		TestSub = 0;
		TestStepTime = Now;
	};

	const float SeatYaw = GetSeat().Rotator().Yaw;
	if (NudgeShotT0 >= 0.f)
	{
		const float Times[] = { 0.f, 0.3f, 0.9f };
		const TCHAR* ShotTags[] = { TEXT("a_baslangic"), TEXT("b_temas"), TEXT("c_bitis") };
		if (Now - NudgeShotT0 >= Times[NudgeShotK])
		{
			TestShot(*FString::Printf(TEXT("k3_%s_%s.png"), *NudgeShotKind, ShotTags[NudgeShotK]));
			if (++NudgeShotK >= 3) { NudgeShotT0 = -1.f; }
		}
	}
	if (HumanMode > 0) { TickHumanTest(); return; }

	if (Now > 900.f)
	{
		UE_LOG(LogSofra, Error, TEXT("TEST ZAMAN ASIMI: adim %d, servis %s"), TestStep, ServiceName(Service));
		FPlatformMisc::RequestExit(false);
		return;
	}

	ASofraPlayerPawn* TestPawn = GetPawn();

	// Yemege bak (oyuncunun yaptigi gibi nisan alarak).
	auto AimAtFood = [this, PC]()
	{
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
		if (PC && Camera && Food.IsValid()) { PC->SetControlRotation((Food->GetActorLocation() - Camera->GetCameraLocation()).Rotation()); }
	};
	// Tabagi basili tutarak bitir. Bir kez yarida birakir (lokma yenmemeli), ikinci lokmada goruntu alir. Bitince true.
	auto EatAll = [this, &AimAtFood, InStep](const TCHAR* ShotName, bool bLeftHand) -> bool
	{
		if (bInViolation) { return false; }
		// Yeme eli cift canla degisir: test de misafirler gibi o anki elle yer, obur tusu birakir.
		bLeftHand = bEatLeftNow;
		SetHoldInput(false, !bLeftHand);
		if (BitesLeft <= 0) { SetHoldInput(false, bLeftHand); return true; }
		AimAtFood();
		if (TestSub < 100) { TestSub = 100; TestStepTime = GetWorld()->GetTimeSeconds(); return false; }
		if (TestSub == 100 && InStep > 0.5f) { SetHoldInput(true, bLeftHand); TestSub = 101; }
		else if (TestSub == 101 && BitePhase == 2 && BiteTime > 0.4f)
		{
			// Yarida birak: el geri donmeli, lokma sayisi degismemeli.
			SetHoldInput(false, bLeftHand);
			UE_LOG(LogSofra, Log, TEXT("TEST lokma yarida birakildi: tabakta %d/%d (degismemeli)"), BitesLeft, BitesTotal);
			TestSub = 102; TestStepTime = GetWorld()->GetTimeSeconds();
		}
		else if (TestSub == 102 && InStep > 0.6f) { SetHoldInput(true, bLeftHand); TestSub = 103; }
		else if (TestSub == 103 && BitesLeft < BitesTotal && BitePhase == 2 && BiteTime > 0.45f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST lokma agza gidiyor: tabakta %d/%d, yemek olcegi %.2f"), BitesLeft, BitesTotal, Food.IsValid() ? Food->GetActorScale3D().X : 0.f);
			TestShot(ShotName);
			TestSub = 104;
		}
		else if (TestSub == 104 && BitesLeft <= BitesTotal - 2)
		{
			// Iki lokma yendi: eli cek, azalan yemegi goruntule.
			SetHoldInput(false, bLeftHand);
			TestSub = 105; TestStepTime = GetWorld()->GetTimeSeconds();
		}
		else if (TestSub == 105 && InStep > 0.8f)
		{
			TestShot(*FString(ShotName).Replace(TEXT(".png"), TEXT("_azaldi.png")));
			SetHoldInput(true, bLeftHand);
			TestSub = 106;
		}
		else if (TestSub >= 103 && BitesLeft <= 0)
		{
			SetHoldInput(false, bLeftHand);
			return true;
		}
		return false;
	};

	// Tek tik: hangi elle basildigi da bildirilir (sol tus = sol el, sag tus = sag el).
	auto Click = [this](ASofraInteractable* Item, bool bLeftHand)
	{
		SetHoldInput(true, bLeftHand);
		PlayerInteract(Item);
		SetHoldInput(false, bLeftHand);
	};
	// Goz temasi gosterisi (servis 3): kisa bir bakis (ihlal suresinden kisa), goruntu, bas yeniden egik.
	// Ihlal sonrasi ornek: kamera kendiliginden dogru davranan misafire doner; test dokunmaz.
	if (bEyeReplay && EyeDemoPhase == 1)
	{
		if (!(TestEyeShots & 8) && EyeDemoArrive >= 0.f && EyeDemoClock - EyeDemoArrive > 1.4f)
		{
			TestEyeShots |= 8;
			UE_LOG(LogSofra, Log, TEXT("TEST goz temasi ornegi: misafir=%s yan degistirme=%d"), *GetNameSafe(EyeDemoGuest.Get()), EyeDemoTurns);
			TestShot(TEXT("f6k_goz_ornek.png"));
		}
		return;
	}
	// Gosteri: kamera kendiliginden misafire doner (oyuncu fareyi oynatmazsa); test dokunmaz.
	if (EyeDemoPhase == 1 && TestEyeDemo < 2 && EyeDemoGuest.IsValid() && !bInViolation)
	{
		SetHoldInput(false, false);
		SetHoldInput(false, true);
		if (TestEyeDemo == 0 && EyeDemoArrive >= 0.f && EyeDemoClock - EyeDemoArrive > 0.35f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST goz temasi gosterisi: misafir=%s yan degistirme=%d"), *GetNameSafe(EyeDemoGuest.Get()), EyeDemoTurns);
			TestShot(TEXT("f6j_goz_gosteri.png"));
			TestEyeDemo = 2;
		}
		return;
	}
	// Ilk goz temasi bedava: yandaki basi cevirir; test 1.5 sn dokunmaz (kamera gercekten donmeli).
	if (!bEyeWarned) { TestEyeWarnAt = -1.f; }
	if (EyePhase == 1 && PC && !bInViolation && bEyeWarned && (TestEyeWarnAt < 0.f || Now - TestEyeWarnAt < 1.5f))
	{
		if (TestEyeWarnAt < 0.f)
		{
			TestEyeWarnAt = Now;
			UE_LOG(LogSofra, Log, TEXT("TEST goz temasi uyarisi: kalan can %d (can gitmemeli)"), GetCandlesLeft());
		}
		else if (!(TestEyeShots & 16) && Now - TestEyeWarnAt > 0.45f)
		{
			TestEyeShots |= 16;
			TestShot(TEXT("f6i_goz_duzeltme.png"));
		}
		return;
	}
	// Goz temasi: test oyuncusu bakisini yuzden uzaga surer (fareyle kacar gibi, hiz sinirli: 260 derece/sn).
	// -SofraEyeStare kosusunda bilerek yuze bakar (ihlal beklenir).
	if (EyePhase == 1 && PC && !bInViolation)
	{
		SetHoldInput(false, false);
		SetHoldInput(false, true);
		float Yaw = 0.f;
		float Pitch = 0.f;
		GetAim(Yaw, Pitch);
		const float MaxYaw = TestPawn ? TestPawn->MaxYaw - 3.f : 100.f;
		const float MinPitchLim = TestPawn ? TestPawn->MinPitch + 2.f : -75.f;
		const float MaxPitchLim = TestPawn ? TestPawn->MaxPitch - 2.f : 62.f;
		const float Rel = EyeFaceYaw - Yaw;
		const float RelP = EyeFacePitch - Pitch;
		float WantYaw = Yaw;
		float WantPitch = -28.f;
		const bool bVert = (EyeDir == EEyeDir::Above || EyeDir == EEyeDir::Below);
		if (bEyeTestStare)
		{
			WantYaw = FMath::Clamp(EyeFaceYaw, -MaxYaw, MaxYaw);
			WantPitch = FMath::Clamp(EyeFacePitch, MinPitchLim, MaxPitchLim);
		}
		else if (!bVert)
		{
			WantPitch = -28.f;
			if (FMath::Abs(Rel) < 34.f)
			{
				// Yuzden uzaga kac; koseye sikistiysa merkezden hizla obur yana gec.
				const float Away = Rel >= 0.f ? -1.f : 1.f;
				const bool bCornered = Away * Yaw > MaxYaw - 12.f;
				WantYaw = bCornered ? EyeFaceYaw - Away * 60.f : Yaw + Away * 40.f;
			}
		}
		else if (EyeDir == EEyeDir::Above)
		{
			// Ustten gelen yuzden asagi (ve hafif yana) kac.
			if (RelP < 25.f && FMath::Abs(Rel) < 38.f)
			{
				WantPitch = MinPitchLim;
				const float Away = Rel >= 0.f ? -1.f : 1.f;
				WantYaw = FMath::Clamp(EyeFaceYaw + Away * 32.f, -MaxYaw, MaxYaw);
			}
			else
			{
				WantPitch = -28.f;
			}
		}
		else
		{
			// Alttan gelen yuzden yukari (ve hafif yana) kac.
			if (RelP > -25.f && FMath::Abs(Rel) < 38.f)
			{
				WantPitch = MaxPitchLim;
				const float Away = Rel >= 0.f ? -1.f : 1.f;
				WantYaw = FMath::Clamp(EyeFaceYaw + Away * 32.f, -MaxYaw, MaxYaw);
			}
			else
			{
				WantPitch = -28.f;
			}
		}
		const float Step = 26.f;
		const float NewYaw = FMath::Clamp(Yaw + FMath::Clamp(WantYaw - Yaw, -Step, Step), -MaxYaw, MaxYaw);
		const float NewPitch = FMath::Clamp(Pitch + FMath::Clamp(WantPitch - Pitch, -Step, Step), MinPitchLim, MaxPitchLim);
		PC->SetControlRotation(FRotator(NewPitch, SeatYaw + NewYaw, 0.f));
		// Goruntuler: yuz solda, sagda, ustte, altta, merkeze yakin (uyari).
		const float RelNow = EyeFaceYaw - NewYaw;
		const float RelPNow = EyeFacePitch - NewPitch;
		if (!(TestEyeShots & 1) && EyeDir == EEyeDir::Left && RelNow < -16.f && RelNow > -40.f) { TestEyeShots |= 1; TestShot(TEXT("f6i_goz_solda.png")); }
		else if (!(TestEyeShots & 2) && EyeDir == EEyeDir::Right && RelNow > 16.f && RelNow < 40.f) { TestEyeShots |= 2; TestShot(TEXT("f6i_goz_sagda.png")); }
		else if (!(TestEyeShots & 1024) && EyeDir == EEyeDir::Above && RelPNow > 16.f && RelPNow < 30.f && FMath::Abs(RelNow) < 34.f) { TestEyeShots |= 1024; TestShot(TEXT("f6i_goz_ustte.png")); }
		else if (!(TestEyeShots & 2048) && EyeDir == EEyeDir::Below && RelPNow < -16.f && RelPNow > -30.f && FMath::Abs(RelNow) < 34.f) { TestEyeShots |= 2048; TestShot(TEXT("f6i_goz_altta.png")); }
		else if (!(TestEyeShots & 4) && EyeContact > 0.3f) { TestEyeShots |= 4; TestShot(TEXT("f6i_goz_uyari.png")); }
		return;
	}
	if (TestEyeViol == 0 && LastRule == Rule_EyeContact && bInViolation)
	{
		UE_LOG(LogSofra, Log, TEXT("TEST goz temasi ihlali: kalan can %d"), GetCandlesLeft());
		TestEyeViol = 1; TestEyeTime = Now; bEyeTestStare = false;
	}
	if (TestEyeViol == 1 && Now - TestEyeTime > 0.5f) { TestShot(TEXT("f6i_goz_ihlal.png")); TestEyeViol = 2; }
	// Sol elle uzanan misafir gosterisi: yakalandigi an goruntulenir.
	if (TestMark == 0 && HandDemoGuest.IsValid() && HandDemoCaughtAt > 0.f && Now - HandDemoCaughtAt > 1.f)
	{
		UE_LOG(LogSofra, Log, TEXT("TEST sol el gosterisi: yakalanan=%s"), *HandDemoGuest->GetName());
		TestShot(TEXT("f4g_sol_el_gosterisi.png"));
		TestMark = 1;
	}

	// Goturme: misafir geri cekilirken kisa bir bakis (bas kalkar ama ihlal suresinden kisa), baskin bitince bos sandalye.
	const int32 ServiceNo = static_cast<int32>(Service) + 1;
	if (TestTake == 0 && TakePhase == 3 && TakeClock > 1.5f && !bInViolation && PC && Victim.IsValid())
	{
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
		SetHoldInput(false, false);
		if (Camera && TeachPhase == 0) { PC->SetControlRotation((Victim->GetActorLocation() + FVector(0.f, 0.f, 95.f) - Camera->GetCameraLocation()).Rotation()); }
		TestTake = 1; TestTakeTime = Now;
		return;
	}
	if (TestTake == 1)
	{
		if (Now - TestTakeTime > 0.35f) { TestShot(*FString::Printf(TEXT("f6e_goturme_s%d.png"), ServiceNo)); TestTake = 2; TestTakeTime = Now; }
		return;
	}
	if (TestTake == 2)
	{
		if (Now - TestTakeTime > 0.12f) { if (PC) { PC->SetControlRotation(FRotator(-22.f, SeatYaw, 0.f)); } TestTake = 3; }
		return;
	}
	if (TestTake == 3 && !bRaid && !bInViolation && Taken.Num() > 0 && PC)
	{
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
		const FTakenSeat& Seat = Taken.Last();
		const FVector At = Seat.GuestHome.GetLocation() + FVector(0.f, 0.f, 70.f);
		SetHoldInput(false, false);
		if (Camera) { PC->SetControlRotation((At - Camera->GetCameraLocation()).Rotation()); }
		TestTake = 4; TestTakeTime = Now;
		return;
	}
	if (TestTake == 4)
	{
		if (Now - TestTakeTime > 0.6f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST bos sandalye: servis %d, sofrada %d misafir, goturulen %d"), ServiceNo, Guests.Num(), Taken.Num());
			TestShot(*FString::Printf(TEXT("f6g_bos_sandalye_s%d.png"), ServiceNo));
			TestTake = 0;
		}
		return;
	}
	// Yalanci misafir: -SofraService=3 kosusunda bilerek ornek alinir (ihlal beklenir); diger kosularda alinmaz.
	if (bTestFail && TestLiarCopy == 0 && LiarPhase == 2 && Service == ESofraService::Masked)
	{
		AimAtFood();
		SetHoldInput(!bInViolation, false);
		if (bInViolation)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST yalanci ornek alindi: ihlal=1 kural=%s kalan can=%d"), *LastRule.ToString(), GetCandlesLeft());
			TestLiarCopy = 1;
		}
		return;
	}
	// Yalancinin yakalandigi an: kamera ona doner, goruntu alinir.
	if (TestLiar == 0 && TestLiarShot != ServiceNo && LiarPhase == 3 && bLiarMark && Now - LiarCaughtAt > 0.7f && !bInViolation && PC && Liar.IsValid())
	{
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
		SetHoldInput(false, false);
		if (Camera) { PC->SetControlRotation((Liar->GetActorLocation() + FVector(0.f, 0.f, 95.f) - Camera->GetCameraLocation()).Rotation()); }
		TestLiar = 1; TestLiarTime = Now;
		return;
	}
	if (TestLiar == 1)
	{
		if (Now - TestLiarTime > 0.3f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST yalanci yakalandi: servis %d misafir=%s kural=%s ornek alindi=%d kalan can=%d"), ServiceNo, *GetNameSafe(Liar.Get()), *LiarRule.ToString(), TestLiarCopy, GetCandlesLeft());
			TestShot(*FString::Printf(TEXT("f3y_yalanci_yakalandi_s%d.png"), ServiceNo));
			TestLiarShot = ServiceNo; TestLiar = 0;
		}
		return;
	}
	// Cift can: degisimden 1,7 sn sonra misafirlerin obur eli goruntulenir; azarlanan misafir de.
	if (TestSwapSeen != SwapsLeft + 100 * ServiceNo && SwapAt > 0.f && Now - SwapAt > 1.7f && Now - SwapAt < 2.3f && TestSwap == 0 && !bRaid && PC)
	{
		int32 LeftEaters = 0;
		for (const ASofraGuest* Guest : Guests) { if (Guest && Guest->IsEatLeft()) { ++LeftEaters; } }
		UE_LOG(LogSofra, Log, TEXT("TEST el degisimi: servis %d yeme eli=%s, sol elle yiyen misafir %d/%d"), ServiceNo, bEatLeftNow ? TEXT("sol") : TEXT("sag"), LeftEaters, Guests.Num());
		SetHoldInput(false, false); SetHoldInput(false, true);
		PC->SetControlRotation(FRotator(-10.f, SeatYaw, 0.f));
		TestSwapSeen = SwapsLeft + 100 * ServiceNo; TestSwap = 1; TestSwapTime = Now;
		return;
	}
	if (TestSwap == 1)
	{
		if (Now - TestSwapTime > 0.25f) { TestShot(*FString::Printf(TEXT("f8c_el_degisimi_s%d_%d.png"), ServiceNo, SwapsLeft)); TestSwap = 2; }
		return;
	}
	if (TestSwap == 2 && (LiarPhase != 3 || bLiarMark))
	{
		// Azarlanan yoksa (ogretici degil) ya da yalanci ise bekleme.
		if (LiarPhase == 0 || bLiarMark) { TestSwap = 0; }
	}
	else if (TestSwap == 2)
	{
		// Azarlanan misafire don, goruntule.
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
		SetHoldInput(false, false); SetHoldInput(false, true);
		if (Camera && PC && Liar.IsValid()) { PC->SetControlRotation((Liar->GetActorLocation() + FVector(0.f, 0.f, 95.f) - Camera->GetCameraLocation()).Rotation()); }
		if (Now - LiarCaughtAt > 0.7f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST el degisimi azari: %s sol elle yiyor=%d (yeme eli=%s)"), *GetNameSafe(Liar.Get()), Liar.IsValid() && Liar->IsEatLeft() ? 1 : 0, bEatLeftNow ? TEXT("sol") : TEXT("sag"));
			TestShot(*FString::Printf(TEXT("f8d_el_degisimi_azar_s%d.png"), ServiceNo));
			TestSwap = 0;
		}
		return;
	}
	// -SofraService=4 kosusu: musamaha ve azar bitince bilerek ESKI elle uzanilir (WrongHand beklenir).
	if (bTestSwapWrong && TestSwapWrong < 2 && SwapAt > 0.f && !bRaid && GetCandlesLeft() >= 2 && BitesLeft > 0 && !bSaltOffering && !Held.IsValid())
	{
		if (bInViolation)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST el degisimi: eski elle uzanildi, ihlal=1 kural=%s kalan can=%d"), *LastRule.ToString(), GetCandlesLeft());
			SetHoldInput(false, !bEatLeftNow);
			TestSwapWrong = 2;
		}
		else
		{
			const bool bGo = Now - SwapAt > SwapGrace + 0.4f && LiarPhase == 0;
			AimAtFood();
			SetHoldInput(false, bEatLeftNow);
			SetHoldInput(bGo, !bEatLeftNow);
		}
		return;
	}
	// Karanlik tur: karanlik coktugunde sofraya bakilir (siluet), baskinda bas egik goruntu, sonunda sayim.
	if (DarkPhase == 2 && !bRaid && TestDark == 0 && DarkClock > 1.3f && PC)
	{
		SetHoldInput(false, false); SetHoldInput(false, true);
		PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f));
		TestDark = 1; TestDarkTime = Now; TestDarkGuests = Guests.Num();
		return;
	}
	if (TestDark == 1)
	{
		if (Now - TestDarkTime > 0.35f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST karanlik: isik=%.2f (0.06 olmali), baskin basladi=%d (0 olmali), sofrada %d misafir"), DarkLevel, bRaid ? 1 : 0, Guests.Num());
			TestShot(TEXT("f11d_karanlik_siluet.png"));
			TestDark = 2;
		}
		return;
	}
	if (TestDark == 2 && bRaid && DarkPhase == 2 && Masked && Masked->IsWalking() && TakePhase >= 1 && PC)
	{
		// Bas egikken ne goruluyor: kamera baskin blogunda egik kalir.
		UE_LOG(LogSofra, Log, TEXT("TEST karanlik baskin: isik=%.2f, bas egik, ihlal=%d (0 olmali)"), DarkLevel, bInViolation ? 1 : 0);
		TestShot(TEXT("f11e_karanlik_baskin.png"));
		TestDark = 3;
	}
	if (TestDark == 3 && bDarkDone)
	{
		UE_LOG(LogSofra, Log, TEXT("TEST karanlik bitti: sofrada %d misafir (karanliktan once %d, bir eksik olmali), kalan can %d"), Guests.Num(), TestDarkGuests, GetCandlesLeft());
		SetHoldInput(false, false); SetHoldInput(false, true);
		if (PC) { PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f)); }
		TestDark = 4; TestDarkTime = Now;
		return;
	}
	if (TestDark == 4)
	{
		if (Now - TestDarkTime > 0.35f) { TestShot(TEXT("f11f_karanlik_sonrasi.png")); TestDark = 5; }
		return;
	}
	// Rastgele baskin (servis 4-5): elleri birak, basini eg, bekle.
	if (bRaid && Service != ESofraService::Masked)
	{
		SetHoldInput(false, false);
		SetHoldInput(false, true);
		if (PC && !bInViolation && !(GetPawn() && GetPawn()->IsFocusing())) { PC->SetControlRotation(FRotator(-22.f, SeatYaw, 0.f)); }
		if (TestRaidShot != ServiceNo && Masked && Masked->IsWalking() && TakePhase == 1)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST baskin: servis %d, bas egik, ihlal=%d (0 olmali), tabakta %d/%d"), ServiceNo, bInViolation ? 1 : 0, BitesLeft, BitesTotal);
			TestShot(*FString::Printf(TEXT("f6h_baskin_egildiler_s%d.png"), ServiceNo));
			TestRaidShot = ServiceNo;
		}
		return;
	}

	// Bilerek yanma (-SofraService=3 kosusu, tuz servisi): sol elle uzanip mumlar bitene kadar ihlal yapilir.
	// Beklenen: ayni servis bastan baslar, uc can yanar, maskelide goturulen misafir goturulmus kalir.
	if (bTestFail && TestFailPhase < 3 && Service == ESofraService::Salt && !bIntro)
	{
		if (TestFailPhase == 0) { TestFailTaken = Taken.Num(); TestFailPhase = 1; }
		if (TestFailPhase == 1)
		{
			if (bFailed) { SetHoldInput(false, true); TestFailPhase = 2; TestStepTime = Now; return; }
			AimAtFood();
			SetHoldInput(!bInViolation && Fade < 0.3f, true);
			return;
		}
		if (TestFailPhase == 2)
		{
			if (bFailed && TestSub != 77 && CardAlpha > 0.95f) { TestShot(TEXT("f13_yanma_kart.png")); TestSub = 77; }
			if (!bFailed && Fade < 0.3f)
			{
				UE_LOG(LogSofra, Log, TEXT("TEST yanma sonrasi: servis=%s can=%d (3 olmali) goturulen=%d (onceki %d, ayni olmali) sofrada %d misafir"), ServiceName(Service), GetCandlesLeft(), Taken.Num(), TestFailTaken, Guests.Num());
				TestShot(TEXT("f13b_yanma_sonrasi_ayni_servis.png"));
				TestFailPhase = 3; TestSub = 0; TestStepTime = Now;
			}
			return;
		}
	}

	if (Service == ESofraService::Prayer) { TickFlowDua(); return; }
	if (Service == ESofraService::Rhythm) { TickFlowRitim(); return; }
	switch (TestStep)
	{
	case 0: // acilis karti, sonra servis basligi karti; sonra ekmek: cani bekle
		if (TestSub == 0 && bIntro && InStep > 0.9f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST acilis karti: yazi=%.2f kararma=%.2f"), CardAlpha, Fade);
			TestShot(TEXT("f0_acilis_kart.png"));
			TestSub = 1;
		}
		else if (TestSub <= 1 && !bIntro && CardAlpha > 0.95f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST baslik karti: yazi=%.2f kararma=%.2f"), CardAlpha, Fade);
			TestShot(TEXT("f0b_baslik_kart.png"));
			TestSub = 2;
		}
		if (Service == ESofraService::Bread && HasFlag(Flag_BellRung)) { Next(); }
		break;
	case 1: // can caldi: misafirler elleriyle yiyor
		if (TestSub == 0 && InStep > 1.5f) { TestShot(TEXT("f1_ekmek_can.png")); TestSub = 1; }
		else if (TestSub == 1 && InStep > 1.9f && PC)
		{
			// Nisangah parlak zeminde de secilmeli: en yakin yanan mumun alevine bak.
			const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
			const FVector Eye = Camera ? Camera->GetCameraLocation() : GetSeat().GetLocation();
			const ASofraCandle* Best = nullptr;
			for (const ASofraCandle* Candle : Candles)
			{
				if (Candle && Candle->IsLit() && (!Best || FVector::DistSquared(Candle->GetActorLocation(), Eye) < FVector::DistSquared(Best->GetActorLocation(), Eye))) { Best = Candle; }
			}
			if (Best && Best->Flame) { PC->SetControlRotation((Best->Flame->GetComponentLocation() - Eye).Rotation()); }
			TestSub = 2;
		}
		else if (TestSub == 2 && InStep > 2.7f) { TestShot(TEXT("f1a_nisangah_alev.png")); Next(); }
		break;
	case 2: // ekmege bak (parlamali, nisangah halka olmali), sonra tikla
		if (TestSub == 0 && InStep > 0.4f && PC) { PC->SetControlRotation(FRotator(-30.f, SeatYaw, 0.f)); TestSub = 1; }
		else if (TestSub == 1 && InStep > 1.4f)
		{
			const ASofraInteractable* Focus = TestPawn ? TestPawn->GetFocus() : nullptr;
			UE_LOG(LogSofra, Log, TEXT("TEST odak: %s parliyor=%d halka=%d"), Focus ? *Focus->ItemId.ToString() : TEXT("yok"), Focus && Focus->IsHighlighted() ? 1 : 0, WantsRing(Focus) ? 1 : 0);
			TestShot(TEXT("f1b_ekmek_parlak.png"));
			TestSub = 2;
		}
		else if (TestSub >= 2 && InStep > 1.9f)
		{
			// Ekmek: sira dalgasi. Ilk tik icgudusel SOL el (komsu bilegi iter), ucuncu dalgada bilerek erken
			// (ilk hata bedava), sonra hep komsu aldiktan hemen sonra dogru elle tek tik.
			// Kurali bozan misafir gosterisinde bakis oyunun cevirdigi yerde kalir (oyuncu gibi izler).
			if (WaveBreakerState != 2) { AimAtFood(); }
			if (BitesLeft <= 0 && BitePhase == 0)
			{
				SetHoldInput(false, false); SetHoldInput(false, true);
				UE_LOG(LogSofra, Log, TEXT("TEST ekmek dalgasi bitti: %d dalga, uyari el=%d sira=%d"), WaveK, bHandWarned ? 1 : 0, bWorkWarned ? 1 : 0);
				TestShot(TEXT("f1f_ekmek_bitti.png"));
				Next();
				break;
			}
			if (bWaveDemo && WaveLastJ == 3 && !(TestEyeShots & 64)) { TestEyeShots |= 64; TestShot(TEXT("f1g_dalga_izle.png")); }
			if (TestSub == 3) { SetHoldInput(false, false); SetHoldInput(false, true); TestSub = 2; }
			else if (TestSub == 2 && bWaveOn && !bWaveTaken && !bInViolation)
			{
				// Dalga oyuncuyu bekler: sira gelince (komsu uzatinca) tiklanir; bilerek erken tik 3 sira once.
				const bool bWrongHand = !bHandWarned;
				const bool bEarly = !bWrongHand && WaveK == 2 && !bWorkWarned;
				if (bEarly ? (WaveLastJ >= 0 && WaveLastJ <= WavePlayerJ - 3) : (bWaveWait && WaveWaitT > 0.3f))
				{
					SetHoldInput(true, bWrongHand ? !bEatLeftNow : bEatLeftNow);
					UE_LOG(LogSofra, Log, TEXT("TEST dalga tik: dalga %d, %s, %s el"), WaveK + 1, bEarly ? TEXT("bilerek erken") : TEXT("zamaninda"), (bWrongHand ? !bEatLeftNow : bEatLeftNow) ? TEXT("sol") : TEXT("sag"));
					TestSub = 3;
				}
			}
		}
		break;
	case 3: // servis arasi kararma; sonra corba: can caldi, sabirsiz misafir yakalandi
		if (TestSub == 0 && Service == ESofraService::Bread && bServiceDone && Fade > 0.6f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST servis arasi kararma: %.2f"), Fade);
			TestShot(TEXT("f1c_gecis_kararma.png"));
			TestSub = 1;
		}
		if (TestSub == 0 && Service == ESofraService::Bread && bElderFinished && PC)
		{
			// Tabak bitti, yasli da bitirdi: servis az sonra kapanir.
			PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f));
		}
		if (TestSub < 2 && Service == ESofraService::Soup && PC) { PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f)); TestSub = 2; }
		if (TestSub == 2 && Service == ESofraService::Soup && CardAlpha > 0.95f) { TestShot(TEXT("f1d_corba_baslik.png")); TestSub = 3; }
		if (Service == ESofraService::Soup && HasFlag(Flag_SoupDemo)) { Next(); }
		break;
	case 4:
		if (InStep > 1.2f) { TestShot(TEXT("f2_corba_gosteri.png")); Next(); }
		break;
	case 5: // yasli hala baslamadi: tuzaga dus
		if (bTestAlt) { Next(); break; }
		AimAtFood();
		if (TestSub == 0 && InStep > 1.f) { SetHoldInput(true, false); TestSub = 1; }
		else if (TestSub == 1 && bInViolation) { UE_LOG(LogSofra, Log, TEXT("TEST yaslidan once uzanildi: ihlal=1")); Next(); }
		break;
	case 6:
		if (InStep > 1.5f) { UE_LOG(LogSofra, Log, TEXT("TEST ihlal ekrani: kizarma=%.2f"), Hurt); TestShot(TEXT("f3_corba_ihlal.png")); Next(); }
		break;
	case 7: // ihlal bitince yandakiler yasliyi gosterir; sonra yasli baslar
		if (TestSub == 0 && !bInViolation) { TestSub = 1; TestStepTime = Now; }
		else if (TestSub == 1 && InStep > 1.2f) { UE_LOG(LogSofra, Log, TEXT("TEST ipucu gosteren misafir: %d"), HintGuests.Num()); TestShot(TEXT("f3b_corba_ipucu.png")); TestSub = 2; }
		else if (TestSub == 2 && HasFlag(Flag_ElderDrank) && !bInViolation) { Next(); }
		break;
	case 8:
		if (TestSub == 0 && InStep < 0.3f && PC) { PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f)); }
		if (TestSub == 0 && InStep > 3.4f) { TestShot(TEXT("f4_corba_yasli.png")); TestSub = 1; }
		// Sol el gosterisini izle (one bakarak), sonra ye.
		else if (TestSub == 1 && (TestMark >= 1 || InStep > 9.f)) { Next(); }
		break;
	case 9:
		if (bTestAlt && (TestSub < 6 || TestSub == 10))
		{
			// El kurali: sol elle (sag fare tusu) yemege uzan.
			if (TestSub < 4) { AimAtFood(); }
			if (TestSub == 0 && InStep > 0.8f)
			{
				UE_LOG(LogSofra, Log, TEXT("TEST el isi durumu: elisi=%d intro=%d can=%d yasli=%d baskin=%d kasik=%d"), IsHandWork() ? 1 : 0, bIntro ? 1 : 0,
					HasFlag(Flag_BellRung) ? 1 : 0, HasFlag(Flag_ElderDrank) ? 1 : 0, bRaid ? 1 : 0, bSpoonOn ? 1 : 0);
				SetHoldInput(true, true); TestSub = 1;
			}
			else if (TestSub == 1 && BitePhase == 1 && BiteTime > 0.18f) { TestShot(TEXT("f4d_sol_el_uzandi.png")); TestSub = 2; }
			else if ((TestSub == 1 || TestSub == 2) && bHandWarned && !bTestHandWarnSeen && !bInViolation)
			{
				// Ilk yanlis el: uyari, can gitmez. Bilek tutulurken bir kare, sonra yeniden uzan.
				bTestHandWarnSeen = true;
				SetHoldInput(false, true);
				UE_LOG(LogSofra, Log, TEXT("TEST sol el uyarisi: kalan can %d, ihlal=%d"), GetCandlesLeft(), bInViolation ? 1 : 0);
				TestSub = 10; TestStepTime = Now;
			}
			else if (TestSub == 10 && InStep > 0.5f && InStep < 0.6f) { TestShot(TEXT("f4c_sol_el_uyari.png")); }
			else if (TestSub == 10 && InStep > 2.2f) { SetHoldInput(true, true); TestSub = 1; }
			else if ((TestSub == 1 || TestSub == 2) && bInViolation)
			{
				SetHoldInput(false, true);
				UE_LOG(LogSofra, Log, TEXT("TEST sol elle uzanildi: ihlal=1 kural=%s tabakta %d/%d"), *LastRule.ToString(), BitesLeft, BitesTotal);
				TestSub = 3; TestStepTime = Now;
			}
			else if (TestSub == 3 && InStep > 1.2f) { TestShot(TEXT("f4e_sol_el_ihlal.png")); TestSub = 4; }
			else if (TestSub == 4 && !bInViolation) { TestSub = 5; TestStepTime = Now; if (PC) { PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f)); } }
			else if (TestSub == 5 && InStep > 1.3f)
			{
				UE_LOG(LogSofra, Log, TEXT("TEST sag el ipucu: gosteren misafir %d"), HintGuests.Num());
				TestShot(TEXT("f4f_sag_el_ipucu.png"));
				TestSub = 6; TestStepTime = Now;
			}
			break;
		}
		if (InStep > 0.5f)
		{
			// Corba: kasik dengesi. Basili tut, kasik yattikca fareyi ters yone oynat; ilk kasikta bilerek dok.
			AimAtFood();
			const bool bHand = bEatLeftNow;
			if (BitesLeft <= 0 && !bSpoonOn && BitePhase == 0)
			{
				SetHoldInput(false, bHand);
				UE_LOG(LogSofra, Log, TEXT("TEST corba kasiklari bitti: uyari=%d"), bWorkWarned ? 1 : 0);
				Next();
				break;
			}
			// Onceki adimdan basili kalan tus yeni tiki yutmasin: iki el de birakilir.
			if (TestSub < 20) { TestSub = 20; }
			if (TestSub == 20) { SetHoldInput(false, false); SetHoldInput(false, true); if (!bSpoonOn && !bInViolation && WorkClock >= WorkPauseUntil + 0.2f) { TestSub = 21; } }
			else if (TestSub == 21) { SetHoldInput(true, bHand); TestSub = 22; }
			else if (TestSub == 22)
			{
				if (!bSpoonOn)
				{
					if (bWorkWarned && !(TestEyeShots & 256)) { TestEyeShots |= 256; TestShot(TEXT("f4h_kasik_dokuldu.png")); }
					SetHoldInput(false, bHand);
					TestSub = 20;
				}
				else if (!bWorkWarned) { AddSpoonMouse(SpoonDir * 4.f); }
				else
				{
					// Oyuncu gibi: kasigin kendi yatisini gorup fareyi ters yone, biraz gecikmeli oynatir.
					const float Deg = FMath::Max(SpoonDegPerTilt, 1.f);
					AddSpoonMouse(-SpoonTilt * Deg * 0.5f);
					if (SpoonP > 0.55f && !(TestEyeShots & 512)) { TestEyeShots |= 512; UE_LOG(LogSofra, Log, TEXT("TEST kasik yolda: egim %.2f"), SpoonTilt); TestShot(TEXT("f4g_kasik_denge.png")); }
				}
			}
		}
		break;
	case 10: // maskeli: misafirler basini egdi
		if (TestSub == 0 && Service == ESofraService::Masked && CardAlpha > 0.95f) { TestShot(TEXT("f4b_maskeli_baslik.png")); TestSub = -1; }
		// Yemek servisi: can ve yasli beklenir, sonra baskin gelene kadar lokma lokma yenir.
		if (!bTestAlt && Service == ESofraService::Masked && HasFlag(Flag_ElderDrank) && !HasFlag(Flag_Bowed) && !bInViolation) { AimAtFood(); SetHoldInput(true, false); }
		if (bTestAlt && Service == ESofraService::Masked && HasFlag(Flag_Bowed) && PC)
		{
			// Alt kosu: herkes egilmisken yemeye devam et; Maskeli girince yakalanir (eller hareketsiz olmali).
			if (TestSub <= 0) { TestSub = 1; TestStepTime = Now; }
			if (TestSub == 1)
			{
				AimAtFood();
				SetHoldInput(true, false);
				if (bInViolation)
				{
					SetHoldInput(false, false);
					UE_LOG(LogSofra, Log, TEXT("TEST baskinda lokma: ihlal=1 kural=%s tabakta %d/%d"), *LastRule.ToString(), BitesLeft, BitesTotal);
					TestSub = 2; TestStepTime = Now;
				}
			}
			else if (TestSub == 2 && InStep > 1.2f)
			{
				// Goruntu istenen karede kamera oynatilmaz (hareket bulanikligi goruntuyu bozar).
				TestShot(TEXT("f6d_baskinda_lokma_ihlal.png"));
				TestSub = 3; TestStepTime = Now;
			}
			else if (TestSub == 3 && InStep > 0.4f)
			{
				PC->SetControlRotation(FRotator(-32.f, SeatYaw, 0.f));
				TestStep = 14; TestSub = 0; TestStepTime = Now;
			}
			break;
		}
		if (Service == ESofraService::Masked && HasFlag(Flag_Bowed) && PC)
		{
			if (TestSub <= 0) { SetHoldInput(false, false); PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f)); TestSub = 1; TestStepTime = Now; }
			else if (InStep > 1.3f) { TestShot(TEXT("f5_maskeli_egildiler.png")); Next(); }
		}
		break;
	case 11: // oyuncu da basini eger: tabagina bakar
		if (TestSub == 0 && InStep > 0.4f && PC) { PC->SetControlRotation(FRotator(-32.f, SeatYaw, 0.f)); TestSub = 1; }
		else if (TestSub == 1 && InStep > 1.6f) { TestShot(TEXT("f5b_maskeli_tabak.png")); Next(); }
		break;
	case 12: // maskeli iceride, bas egik: ihlal olmamali. Sonra basini kaldir ve bekle.
		if (Masked && Masked->IsWalking() && PC)
		{
			if (TestSub == 0) { TestSub = 1; TestStepTime = Now; }
			else if (InStep > 3.f)
			{
				if (TestSub == 1)
				{
					UE_LOG(LogSofra, Log, TEXT("TEST bas egik 3 sn: ihlal=%d (0 olmali), kararma=%.2f"), bInViolation ? 1 : 0, Dread);
					TestSub = 2;
				}
				if (!bInViolation)
				{
					PC->SetControlRotation(FRotator(-5.f, SeatYaw, 0.f));
					if (TestSub == 2 && LookTime > 1.2f) { UE_LOG(LogSofra, Log, TEXT("TEST bas kalkti: uyaran=%s"), *GetNameSafe(WarningGuest.Get())); TestShot(TEXT("f5c_maskeli_uyari.png")); TestSub = 3; }
				}
				else { Next(); }
			}
		}
		break;
	case 13: // ihlal: goruntu al, sonra basi yeniden eg
		if (TestSub == 0 && InStep > 1.5f) { TestShot(TEXT("f6_maskeli_ihlal.png")); TestSub = 1; }
		else if (TestSub == 1 && InStep > 1.9f && PC) { PC->SetControlRotation(FRotator(-32.f, SeatYaw, 0.f)); Next(); }
		break;
	case 14: // basi egik bekle: maskeli enseye gelir, eli masaya iner
		if (PC && !bInViolation && InStep > 2.5f && EyePhase != 1 && !(GetPawn() && GetPawn()->IsFocusing())) { PC->SetControlRotation(FRotator(-32.f, SeatYaw, 0.f)); }
		// Goz temasi oyunu ensede oynandi: bittiyse adim tamam.
		if (EyePhase == 2 && TestSub <= 1 && !bInViolation)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST goz temasi: birikim en cok %.2f sn, ihlal=%d, kalan can %d"), EyeContactMax, TestEyeViol > 0 ? 1 : 0, GetCandlesLeft());
			TestShot(TEXT("f6b_maskeli_el.png"));
			Next();
		}
		else if (Masked && Masked->IsReaching() && EyePhase == 0)
		{
			if (TestSub == 0) { TestSub = 1; TestStepTime = Now; }
			else if (InStep > 3.2f)
			{
				UE_LOG(LogSofra, Log, TEXT("TEST maskeli ensede: uzaklik=%.0f cm, kararma=%.2f"), FVector::Dist2D(Masked->GetActorLocation(), GetSeat().GetLocation()), Dread);
				TestShot(TEXT("f6b_maskeli_el.png"));
				Next();
			}
		}
		break;
	case 15: // maskeli cikinca tabagi bitir; tuz: baslik karti, yemek, tuzluk masayi dolasip oyuncuya uzatilir
		if (Service == ESofraService::Masked)
		{
			if (!bRaid && !bServiceDone) { EatAll(TEXT("f6d_et_lokma.png"), false); }
			break;
		}
		if (TestSub >= 100) { TestSub = 0; }
		if (Service == ESofraService::Salt && HasFlag(Flag_ElderDrank) && !HasFlag(Flag_SaltOffered) && !bInViolation) { AimAtFood(); SetHoldInput(false, !bEatLeftNow); SetHoldInput(true, bEatLeftNow); }
		if (TestSub == 0 && Service == ESofraService::Salt && CardAlpha > 0.95f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST baslik karti (tuz): yazi=%.2f kararma=%.2f"), CardAlpha, Fade);
			TestShot(TEXT("f6c_tuz_baslik.png"));
			TestSub = 1;
		}
		if (Service == ESofraService::Salt && HasFlag(Flag_SaltOffered) && PC)
		{
			SetHoldInput(false, false);
			UE_LOG(LogSofra, Log, TEXT("TEST tuz uzatildi: tabakta %d/%d lokma"), BitesLeft, BitesTotal);
			PC->SetControlRotation(FRotator(-22.f, SeatYaw - 20.f, 0.f));
			Next();
		}
		break;
	case 16:
	{
		// Tuz turlari: yakala (sol el), tabaga bir kez silk (ayni el), saga obur elle ver.
		// Bilerek: 1. turda yanlis elle alir (bedava uyari), 2. turda iki kez silker (can gider).
		if (bDutyDone) { UE_LOG(LogSofra, Log, TEXT("TEST tuz turlari bitti (kalan can %d)."), GetCandlesLeft()); TestStep = 22; Next(); break; }
		if (bInViolation || bRaid) { break; }
		if (TestSub == 0) { SetHoldInput(false, false); SetHoldInput(false, true); }
		ASofraInteractable* Salt = FindItem(Item_Salt);
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
		if (TestSub >= 2 && !Held.IsValid()) { TestSub = 0; }
		if (TestSub == 0 && bSaltOffering && Salt && PC && Camera && InStep > 0.3f)
		{
			PC->SetControlRotation((Salt->GetActorLocation() - Camera->GetCameraLocation()).Rotation());
			TestSub = 1; TestStepTime = Now;
		}
		else if (TestSub == 1 && InStep > 0.35f)
		{
			// Tuzluk PickUp ile dogrudan alinmaz: odak gercek taramadan gelmeli (oyuncunun yolu).
			const ASofraPlayerPawn* FP = GetPawn();
			ASofraInteractable* Seen = FP ? FP->GetFocus() : nullptr;
			if (Seen != Salt && InStep < 1.5f) { PC->SetControlRotation((Salt->GetActorLocation() - Camera->GetCameraLocation()).Rotation()); }
			else
			{
				if (Seen != Salt) { UE_LOG(LogSofra, Error, TEXT("TEST BASARISIZ: odak yok (tuzluk)")); }
				else if (SaltRound == 0) { UE_LOG(LogSofra, Log, TEXT("TEST odak: tuzluk gercek taramayla odakta")); }
				if (SaltRound == 0) { TestShot(TEXT("f7_tuz_uzatildi.png")); }
				const bool bWrong = bTestWrong && SaltRound == 0 && GetCandlesLeft() >= 2;
				Click(Seen, bWrong ? bEatLeftNow : !bEatLeftNow);
				TestSub = 2; TestStepTime = Now;
			}
		}
		else if (TestSub == 2 && InStep > 0.5f) { AimAtFood(); TestSub = 3; TestStepTime = Now; }
		else if (TestSub == 3 && InStep > 0.4f)
		{
			const bool bTwice = bTestWrong && SaltRound == 1 && GetCandlesLeft() >= 2;
			Click(nullptr, bHeldLeft);
			static bool bSilkShot = false; if (!bSilkShot && SaltShakes == 1) { bSilkShot = true; TestShot(TEXT("f7c_tuz_silk.png")); }
			if (!bTwice || SaltShakes >= 2) { TestSub = 4; }
			TestStepTime = Now;
		}
		else if (TestSub == 4 && InStep > 0.3f && PC) { PC->SetControlRotation(FRotator(-10.f, SeatYaw + 60.f, 0.f)); TestSub = 5; TestStepTime = Now; }
		else if (TestSub == 5 && InStep > 0.4f)
		{
			static bool bPassShot = false; if (!bPassShot) { bPassShot = true; TestShot(TEXT("f8_tuz_saga.png")); }
			Click(nullptr, !bHeldLeft);
			TestSub = 0; TestStepTime = Now;
		}
		break;
	}
	case 17: // can tamsa once yanlis yone (sola) ver
		if (InStep > 0.6f && PC)
		{
			if (bTestWrong) { PC->SetControlRotation(FRotator(-10.f, SeatYaw - 60.f, 0.f)); }
			Next();
		}
		break;
	case 18:
		if (InStep > 0.4f) { if (bTestWrong) { PlayerInteract(nullptr); } Next(); }
		break;
	case 19: // ihlal bittiyse yandakiler sagi gosterir; tuzlugu yeniden al
		if (TestSub == 0 && !bInViolation && InStep > 0.5f) { TestSub = 1; TestStepTime = Now; }
		else if (TestSub == 1 && InStep > 1.4f)
		{
			if (bTestWrong) { UE_LOG(LogSofra, Log, TEXT("TEST ipucu gosteren misafir: %d"), HintGuests.Num()); TestShot(TEXT("f7b_tuz_ipucu.png")); }
			TestSub = 2;
		}
		else if (TestSub == 2 && InStep > 1.8f) { if (!Held.IsValid()) { Click(FindItem(Item_Salt), false); } Next(); }
		break;
	case 20: // saga bak
		if (InStep > 0.4f && PC) { PC->SetControlRotation(FRotator(-10.f, SeatYaw + 60.f, 0.f)); Next(); }
		break;
	case 21:
		if (InStep > 0.4f) { PlayerInteract(nullptr); Next(); }
		break;
	case 22:
		if (InStep > 1.f) { TestShot(TEXT("f8_tuz_saga.png")); Next(); }
		break;
	case 23: // tuzdan sonra tabagi bitir; kadeh: yemek, sonra can iki kez calar, kadehler kalkar
		if (Service == ESofraService::Salt)
		{
			if (bDutyDone && !bServiceDone) { EatAll(TEXT("f8b_tuz_lokma.png"), false); }
			break;
		}
		if (TestSub >= 100) { TestSub = 0; }
		// Kadehten once iki lokma birakilir: ikinci cift can (kadehten sonra) tabakta en az iki lokma ister.
		if (Service == ESofraService::Goblet && HasFlag(Flag_ElderDrank) && !HasFlag(Flag_ToastRung) && !bInViolation) { AimAtFood(); SetHoldInput(false, !bEatLeftNow); SetHoldInput(BitesLeft > 2, bEatLeftNow); }
		if (Service == ESofraService::Goblet && HasFlag(Flag_ToastRung) && PC)
		{
			SetHoldInput(false, false);
			SetHoldInput(false, true);
			UE_LOG(LogSofra, Log, TEXT("TEST kadeh cani: tabakta %d/%d lokma"), BitesLeft, BitesTotal);
			PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f));
			Next();
		}
		break;
	case 24:
	{
		// Kadeh: dogru elle basili tut, kadehi yaslininkinin hemen altinda tut, yasli icince birak.
		// Bilerek: 1. kadehte erken birakir (bedava uyari), 2. kadehte yaslininkinden yukari cikar (can gider).
		static int32 Did = 0;
		static float AboveDoneAt = -1000.f;
		if (TestSub == 0) { Did = 0; TestSub = 1; }
		if (FMath::Abs(Now - AboveDoneAt) < 300.f) { Did |= 3; }
		if (bDutyDone) { SetHoldInput(false, false); SetHoldInput(false, true); UE_LOG(LogSofra, Log, TEXT("TEST kadeh turlari bitti (kalan can %d)."), GetCandlesLeft()); TestStep = 31; Next(); break; }
		if (bInViolation || bRaid) { if (LastRule == Rule_RaisedAbove) { AboveDoneAt = Now; } SetHoldInput(false, false); SetHoldInput(false, true); break; }
		const int32 K = FMath::Clamp(GobletRound, 0, 2);
		const bool bL = bGobletLeft;
		if (GobletPhase == 0) { SetHoldInput(false, false); SetHoldInput(false, true); }
		else if (GobletPhase == 1) { if (GobletPhaseT > 0.6f) { SetHoldInput(true, bL); } }
		else if (GobletPhase == 2)
		{
			if (bTestWrong && !(Did & 1) && GobletRound == 0 && GobletPhaseT > 1.f && GetCandlesLeft() >= 2)
			{
				Did |= 1; SetHoldInput(false, bL);
				UE_LOG(LogSofra, Log, TEXT("TEST kadeh: bilerek erken birakti."));
				break;
			}
			float Target = GobletE - GobletBand[K] * 0.5f;
			if (bTestWrong && !(Did & 2) && GobletRound == 1 && GetCandlesLeft() >= 2) { Target = GobletE + 8.f; }
			AddGobletMouse((Target - GobletH) * 1.6f);
			if (!(Did & 4) && GobletGood > 1.f) { Did |= 4; TestShot(TEXT("f9_kadeh_hizalama.png")); }
		}
		else if (GobletPhase == 4 && GobletPhaseT > 0.5f)
		{
			if (!(Did & 8)) { Did |= 8; TestShot(TEXT("f10_kadeh_birak.png")); }
			SetHoldInput(false, bL);
		}
		break;
	}
	case 25:
		// Onceki adim candan ~2.3 sn sonra bitti: dokme hareketi otursun diye ToastHold'a gore bekle.
		if (HasFlag(Flag_ToastPoured) && InStep > ToastHold - 1.f) { TestShot(TEXT("f10_kadeh_dokuldu.png")); Next(); }
		break;
	case 26:
		if (InStep > 1.4f) { Click(FindItem(Item_Goblet), !bEatLeftNow); Next(); }
		break;
	case 27: // can yeterliyse once ic (duz bakarken tikla)
		if (InStep > 0.6f) { if (bTestWrong && GetCandlesLeft() >= 2) { PlayerInteract(nullptr); } Next(); }
		break;
	case 28: // ihlal bittiyse yandakiler dokme hareketini tekrarlar; kadehi yeniden al
		if (TestSub == 0 && !bInViolation && InStep > 0.5f) { TestSub = 1; TestStepTime = Now; }
		else if (TestSub == 1 && InStep > 2.f)
		{
			if (HintGuests.Num() > 0) { UE_LOG(LogSofra, Log, TEXT("TEST ipucu gosteren misafir: %d"), HintGuests.Num()); TestShot(TEXT("f10b_kadeh_ipucu.png")); }
			TestSub = 2;
		}
		else if (TestSub == 2 && InStep > 2.4f) { if (!Held.IsValid()) { Click(FindItem(Item_Goblet), !bEatLeftNow); } Next(); }
		break;
	case 29: // yana ve asagi bak
		// Kadeh sol elde: sola ve asagi.
		if (InStep > 0.4f && PC) { PC->SetControlRotation(FRotator(-38.f, SeatYaw + (bHeldLeft ? -50.f : 50.f), 0.f)); Next(); }
		break;
	case 30:
		if (InStep > 0.6f) { PlayerInteract(nullptr); Next(); }
		break;
	case 31:
		if (InStep > 0.6f) { TestShot(TEXT("f11_kadeh_oyuncu.png")); Next(); }
		break;
	case 32:
		if (Service == ESofraService::Goblet)
		{
			// Kadeh dokuldu: kalan lokmalari bitir.
			// Son iki lokma karanlik turdan ve ikinci cift candan sonraya saklanir (yeni elle yenir).
			if (bDutyDone && !bServiceDone && InStep > 2.5f && SwapsLeft == 0) { EatAll(TEXT("f11b_son_lokma.png"), false); }
			break;
		}
		if (Service == ESofraService::Done && PC) { PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f)); Next(); }
		break;
	case 33:
	{
		// Final: maske kayar, tabaga gelir. -SofraService=5 kosusunda once bilerek alinmaz (Maskeli gelir), sonra alinir.
		const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
		const bool bAtMask = TestSub == 2 || TestSub == 3;
		if (PC && Camera && bAtMask && FinalPhase == 2) { PC->SetControlRotation((FinalTo - Camera->GetCameraLocation()).Rotation()); }
		SetHoldInput(bAtMask && FinalPhase == 2, false);
		if (TestSub == 0 && FinalPhase == 1 && FinalTime > 2.6f) { TestShot(TEXT("f12_final_maske_kayiyor.png")); TestSub = 1; }
		else if (TestSub == 1 && FinalPhase == 2 && FinalTime > 0.6f)
		{
			if (PC && Camera) { PC->SetControlRotation((FinalTo - Camera->GetCameraLocation()).Rotation()); }
			TestSub = 20;
		}
		else if (TestSub == 20 && FinalTime > 1.f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST final: maske tabakta, bakiliyor=%d (1 olmali), halka=%d"), bFinalLooking ? 1 : 0, WantsRing(nullptr) ? 1 : 0);
			TestShot(TEXT("f12b_final_maske_tabakta.png"));
			TestSub = (bTestRefuse && TestFinalSeen == 0) ? 10 : 2;
		}
		else if (TestSub == 2 && FinalHold > 1.3f) { TestShot(TEXT("f12c_final_maske_kalkiyor.png")); TestSub = 3; }
		else if (TestSub == 3 && FinalPhase == 3 && MaskOn > 0.97f) { TestShot(TEXT("f12d_final_goz_delikleri.png")); TestSub = 4; }
		else if (TestSub == 4 && FinalPhase == 6 && CardAlpha > 0.95f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST final karti 1: yazi=%.2f kararma=%.2f"), CardAlpha, Fade);
			TestShot(TEXT("f12e_final_kart1.png"));
			TestSub = 5;
		}
		else if (TestSub == 5 && FinalPhase == 7 && CardAlpha > 0.95f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST final karti 2: yazi=%.2f kararma=%.2f"), CardAlpha, Fade);
			TestShot(TEXT("f12f_final_kart2.png"));
			TestSub = 6;
		}
		else if (TestSub == 6 && FinalPhase == 8 && CardAlpha > 0.95f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST jenerik karti: yazi=%.2f kararma=%.2f"), CardAlpha, Fade);
			TestShot(TEXT("f12i_jenerik.png"));
			TestSub = 7;
		}
		else if ((TestSub == 6 || TestSub == 7) && Service == ESofraService::Bread)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST BITTI: kalan can %d"), GetCandlesLeft());
			FPlatformMisc::RequestExit(false);
		}
		else if (TestSub == 10 && FinalPhase == 2 && PC) { PC->SetControlRotation(FRotator(-6.f, SeatYaw, 0.f)); }
		else if (TestSub == 10 && FinalPhase == 4 && FinalTime > 3.f) { TestShot(TEXT("f12g_final_reddedildi.png")); TestSub = 11; }
		else if (TestSub == 11 && FinalPhase == 5 && CardAlpha > 0.95f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST final reddedildi: kart yazi=%.2f, sahne bastan baslamali"), CardAlpha);
			TestShot(TEXT("f12h_final_kaldirildi_kart.png"));
			TestFinalSeen = 1;
			TestSub = 12;
		}
		else if (TestSub == 12 && FinalPhase == 1) { TestSub = 0; }
		break;
	}
	default:
		break;
	}
}

void ASofraDirector::RunShotTest()
{
	// -SofraShot: goruntu al, ekmege dokun, tekrar goruntu al, cik. Otomatik kontrol icin.
	float Delay = 8.f;
	FParse::Value(FCommandLine::Get(), TEXT("SofraShotDelay="), Delay);

	auto Shot = [this](const TCHAR* Name, float Time)
	{
		FTimerHandle Handle;
		const FString File(Name);
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, File]()
		{
			TestShot(*File);
		}), Time, false);
	};

	auto Touch = [this](float Time)
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			ReportAction(ESofraAction::Eat, Item_Bread, FindItem(Item_Bread));
		}), Time, false);
	};

	if (FParse::Param(FCommandLine::Get(), TEXT("SofraShotArms")))
	{
		// -SofraShotArms: bir misafirin sag kolu yakin planda, 0.2 sn arayla: yeme (e), kadeh kaldirma (k),
		// dokme (d), komsuya uzanma (u), geri donus (r). Kol hareketinin ayari icin; sonra cikar.
		ASofraGuest* G = nullptr;
		for (ASofraGuest* Guest : Guests) { if (Guest && !Guest->bElder) { G = Guest; } }
		if (!G) { return; }
		auto At = [this](float Time, TFunction<void()> Fn)
		{
			FTimerHandle Handle;
			GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, MoveTemp(Fn)), Time, false);
		};
		auto Frames = [&Shot](const TCHAR* Prefix, float Start, int32 Count)
		{
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Shot(*FString::Printf(TEXT("k_%s%02d.png"), Prefix, Index), Start + Index * 0.2f);
			}
		};
		At(1.5f, [this, G]()
		{
			ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>();
			const FVector Base = G->GetActorLocation();
			const FVector From = Base + G->GetActorForwardVector() * 115.f + G->GetActorRightVector() * 95.f + FVector(0.f, 0.f, 118.f);
			const FVector Look = Base + G->GetActorForwardVector() * 25.f + G->GetActorRightVector() * 12.f + FVector(0.f, 0.f, 92.f);
			Cam->SetActorLocationAndRotation(From, (Look - From).Rotation());
			Cam->GetCameraComponent()->SetFieldOfView(70.f);
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) { PC->SetViewTarget(Cam); }
		});
		At(2.f, [this, G]()
		{
			for (ASofraGuest* Guest : Guests) { if (Guest) { Guest->SetWatchTarget(nullptr); } }
			G->SetEatStyle(ESofraEatStyle::Bread);
			G->RestartEat(2.4f);
			G->SetEating(true);
		});
		Frames(TEXT("e"), 2.f, 13);
		At(4.8f, [G]() { G->SetEating(false); G->SetHandPose(true, ESofraHandPose::Raise, 7.f); });
		Frames(TEXT("k"), 4.8f, 9);
		At(6.6f, [G]() { G->SetHandPose(true, ESofraHandPose::PourSide, 7.f); });
		Frames(TEXT("d"), 6.6f, 7);
		At(8.f, [G]()
		{
			const FVector Far = G->GetActorLocation() + G->GetActorForwardVector() * 50.f + G->GetActorRightVector() * 85.f + FVector(0.f, 0.f, 82.f);
			G->SetHandWorld(true, Far, 7.f);
		});
		Frames(TEXT("u"), 8.f, 8);
		At(9.6f, [G]() { G->ReleaseHands(); });
		Frames(TEXT("r"), 9.6f, 6);
		At(11.4f, []() { FPlatformMisc::RequestExit(false); });
		return;
	}

	Shot(TEXT("1_bekleme.png"), Delay);
	Touch(Delay + 0.5f);
	Shot(TEXT("2_ihlal.png"), Delay + 2.f);
	Shot(TEXT("3_sonrasi.png"), Delay + StareDuration + 3.f);

	// Kalan iki mumu da sondurup yanmayi dene.
	Touch(Delay + StareDuration + 3.5f);
	Touch(Delay + 2.f * StareDuration + 4.5f);
	// Son mum +5.4'te soner; Job B goturulme ~3.4 sn (+5.4..+8.8), kart +8.9..+11.1 arasi ekranda.
	Shot(TEXT("4_yanma.png"), Delay + 2.f * StareDuration + 7.8f);
	Shot(TEXT("5_yanma_kart.png"), Delay + 2.f * StareDuration + 9.8f);

	FTimerHandle QuitHandle;
	GetWorldTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda([]()
	{
		FPlatformMisc::RequestExit(false);
	}), Delay + 2.f * StareDuration + 12.2f, false);
}

void ASofraDirector::TickPauseShotTest()
{
	// -SofraPauseShot: 3 sn sonra duraklatir (p1 duraklatma paneli), Ayarlar'i acar (p2 ayarlar paneli),
	// kaydiricilari ve secenekleri degistirir (p3), ESC ve Devam et ile kapatir, 2 sn sonra (p4) cikar.
	const float RealNow = GetWorld()->GetRealTimeSeconds();
	const float GameNow = GetWorld()->GetTimeSeconds();

	switch (PauseShotStep)
	{
	case 1:
		if (GameNow - ServiceStartTime >= 3.f)
		{
			SetPaused(true);
			PauseShotGameMark = GameNow;
			PauseShotRealTime = RealNow;
			PauseShotStep = 2;
		}
		break;
	case 2:
		if (RealNow - PauseShotRealTime >= 0.3f)
		{
			const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
			UE_LOG(LogSofra, Log, TEXT("TEST duraklatma imlec=%d (1 olmali)"), (PC && PC->bShowMouseCursor) ? 1 : 0);
			TestShot(TEXT("p1_duraklat.png"));
			PauseShotRealTime = RealNow;
			PauseShotStep = 3;
		}
		break;
	case 3:
		if (RealNow - PauseShotRealTime >= 0.4f)
		{
			// Ayarlar dugmesine in (1) ve ayarlar panelini ac (ilk satir: Ses seviyesi).
			PauseMenuMove(1);
			PauseMenuSelect();
			PauseShotRealTime = RealNow;
			PauseShotStep = 4;
		}
		break;
	case 4:
		if (RealNow - PauseShotRealTime >= 0.4f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST ayarlar paneli: acik=%d, secili satir=%d"), IsSettingsOpen() ? 1 : 0, GetSettingsSelection());
			TestShot(TEXT("p2_ayarlar.png"));
			PauseShotRealTime = RealNow;
			PauseShotStep = 5;
		}
		break;
	case 5:
		if (RealNow - PauseShotRealTime >= 0.4f)
		{
			// Ses: D ile bir adim (100 sinir), A ile bir adim (90), kaydiriciya tik gibi dogrudan 70.
			// Fare hassasiyeti: D ile bir adim (1.0 -> 1.1). Grafik: D ile (ORTA -> YUKSEK). FPS: D ile ac.
			// Sonra Fare hassasiyeti satiri secili kalsin (odakli kaydirici goruntude).
			PauseMenuAdjust(1);
			PauseMenuAdjust(-1);
			SetSettingsRowValue(0, 70);
			PauseMenuMove(1);
			PauseMenuAdjust(1);
			if (const USofraSettingsSave* Check = Cast<USofraSettingsSave>(UGameplayStatics::LoadGameFromSlot(SettingsSlotName(), 0)))
			{
				UE_LOG(LogSofra, Log, TEXT("Ayar: kalicilik dogrulandi (fare hizi=%.1f, ses=%d, y ekseni=%s)"),
					Check->MouseSpeedTenths * 0.1f, Check->VolumePercent, Check->bInvertY ? TEXT("ters") : TEXT("normal"));
			}
			PauseMenuMove(1);
			PauseMenuAdjust(1);
			PauseMenuMove(2);
			PauseMenuAdjust(1);
			PauseMenuMove(-3);
			if (const USofraSettingsSave* Check = Cast<USofraSettingsSave>(UGameplayStatics::LoadGameFromSlot(SettingsSlotName(), 0)))
			{
				UE_LOG(LogSofra, Log, TEXT("Ayar: kalicilik dogrulandi (fare hizi=%.1f, ses=%d, y ekseni=%s, goruntu=%s, fps=%s)"),
					Check->MouseSpeedTenths * 0.1f, Check->VolumePercent, Check->bInvertY ? TEXT("ters") : TEXT("normal"),
					QualityName(Check->QualityLevel), Check->bShowFps ? TEXT("acik") : TEXT("kapali"));
			}
			PauseShotRealTime = RealNow;
			PauseShotStep = 6;
		}
		break;
	case 6:
		if (RealNow - PauseShotRealTime >= 0.4f)
		{
			TestShot(TEXT("p3_kaydirici.png"));
			// Parlaklik canli onizleme: duraklatmadayken en saga, kare, sonra varsayilana geri (kayit eski haline).
			for (int32 Step = 0; Step < BrightnessMaxStep; ++Step) { SettingsRowAdjust(5, 1); }
			PauseShotRealTime = RealNow;
			PauseShotStep = 70;
		}
		break;
	case 70:
		if (RealNow - PauseShotRealTime >= 0.3f)
		{
			// Kare bir sonraki cizimde alinir: varsayilana donus bir adim sonra.
			TestShot(TEXT("p3b_parlaklik_canli.png"));
			PauseShotRealTime = RealNow;
			PauseShotStep = 71;
		}
		break;
	case 71:
		if (RealNow - PauseShotRealTime >= 0.3f)
		{
			SetSettingsRowValue(5, BrightnessDefaultStep);
			PauseShotRealTime = RealNow;
			PauseShotStep = 7;
		}
		break;
	case 7:
		if (RealNow - PauseShotRealTime >= 0.4f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST duraklatma: oyun zamani farki=%.3f sn (0 olmali)"), GameNow - PauseShotGameMark);
			// ESC: ayarlardan duraklatma paneline (Ayarlar secili), sonra Devam et.
			TogglePause();
			UE_LOG(LogSofra, Log, TEXT("TEST ayarlar ESC: ayarlar acik=%d, duraklatma=%d, secili=%d (0, 1, 1 olmali)"), IsSettingsOpen() ? 1 : 0, bPaused ? 1 : 0, PauseSelection);
			PauseMenuMove(-1);
			PauseMenuSelect();
			PauseShotGameMark = GetWorld()->GetTimeSeconds();
			PauseShotRealTime = RealNow;
			PauseShotStep = 8;
		}
		break;
	case 8:
		if (GetWorld()->GetTimeSeconds() - PauseShotGameMark >= 2.f)
		{
			const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
			UE_LOG(LogSofra, Log, TEXT("TEST devam: oyun zamani +%.2f sn ilerledi, kontrol ipucu opaklik=%.2f, imlec=%d (0 olmali)"),
				GetWorld()->GetTimeSeconds() - PauseShotGameMark, ControlsHintAlpha, (PC && PC->bShowMouseCursor) ? 1 : 0);
			TestShot(TEXT("p4_devam.png"));
			PauseShotRealTime = RealNow;
			PauseShotStep = 9;
		}
		break;
	case 9:
		if (RealNow - PauseShotRealTime >= 0.5f)
		{
			UGameplayStatics::DeleteGameInSlot(SettingsSlotName(), 0);
			UE_LOG(LogSofra, Log, TEXT("TEST DURAKLAT BITTI"));
			PauseShotStep = 0;
			FPlatformMisc::RequestExit(false);
		}
		break;
	default:
		break;
	}
}

void ASofraDirector::TickTitleShotTest()
{
	// -SofraTitleShot: acilis ekrani (t1), Ayarlar (t2), geri don + Basla -> 3 sn sonra (t3),
	// duraklat + Ana menu -> acilis ekrani (t4) ve cikis.
	const float RealNow = GetWorld()->GetRealTimeSeconds();
	switch (TitleShotStep)
	{
	case 1:
		if (bTitleScreen && Fade <= 0.02f && TitleTime >= 1.5f)
		{
			const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
			UE_LOG(LogSofra, Log, TEXT("TEST acilis imlec=%d (1 olmali)"), (PC && PC->bShowMouseCursor) ? 1 : 0);
			TestShot(TEXT("t1_acilis.png"));
			TitleShotRealTime = RealNow;
			TitleShotStep = 2;
		}
		break;
	case 2:
		if (RealNow - TitleShotRealTime >= 0.4f)
		{
			// AYARLAR satirina in (1) ve ac.
			PauseMenuMove(1);
			PauseMenuSelect();
			TitleShotRealTime = RealNow;
			TitleShotStep = 3;
		}
		break;
	case 3:
		if (RealNow - TitleShotRealTime >= 0.4f)
		{
			TestShot(TEXT("t2_ayarlar.png"));
			TitleShotRealTime = RealNow;
			TitleShotStep = 4;
		}
		break;
	case 4:
		if (RealNow - TitleShotRealTime >= 0.4f)
		{
			// GERI satirina git (5) ve ana acilis ekranina don, sonra BASLA'yi (0) sec.
			PauseMenuMove(-1);
			PauseMenuSelect();
			PauseMenuMove(-1);
			PauseMenuSelect();
			TitleShotMark = RealNow;
			TitleShotRealTime = RealNow;
			TitleShotStep = 5;
		}
		break;
	case 5:
		if (RealNow - TitleShotMark >= 3.0f)
		{
			const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
			UE_LOG(LogSofra, Log, TEXT("TEST acilis: basladi, acilis ekrani=%d, acilis karti=%d, imlec=%d (0 olmali), servis=%s"),
				bTitleScreen ? 1 : 0, bIntro ? 1 : 0, (PC && PC->bShowMouseCursor) ? 1 : 0, ServiceName(Service));
			TestShot(TEXT("t3_basladi.png"));
			TitleShotRealTime = RealNow;
			TitleShotStep = 6;
		}
		break;
	case 6:
		if (RealNow - TitleShotRealTime >= 0.5f)
		{
			// Duraklat, 'Ana menu' (dorduncu dugme): acilis ekranina donulmeli.
			SetPaused(true);
			PauseMenuMove(3);
			PauseMenuSelect();
			TitleShotRealTime = RealNow;
			TitleShotStep = 7;
		}
		break;
	case 7:
		if (RealNow - TitleShotRealTime >= 1.5f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST ana menu: acilis ekrani=%d, duraklatma=%d (1, 0 olmali)"), bTitleScreen ? 1 : 0, bPaused ? 1 : 0);
			TestShot(TEXT("t4_ana_menu.png"));
			TitleShotRealTime = RealNow;
			TitleShotStep = 8;
		}
		break;
	case 8:
		if (RealNow - TitleShotRealTime >= 0.5f)
		{
			UGameplayStatics::DeleteGameInSlot(SettingsSlotName(), 0);
			UE_LOG(LogSofra, Log, TEXT("TEST ACILIS BITTI"));
			TitleShotStep = 0;
			FPlatformMisc::RequestExit(false);
		}
		break;
	default:
		break;
	}
}

namespace
{
	FVector IntroCatmull(const TArray<FVector>& Pts, float Alpha)
	{
		const int32 N = Pts.Num();
		if (N <= 0) { return FVector::ZeroVector; }
		if (N == 1) { return Pts[0]; }
		const float Scaled = FMath::Clamp(Alpha, 0.f, 1.f) * static_cast<float>(N - 1);
		const int32 I = FMath::Clamp(FMath::FloorToInt(Scaled), 0, N - 2);
		const float T = Scaled - static_cast<float>(I);
		const FVector& P0 = Pts[FMath::Max(I - 1, 0)];
		const FVector& P1 = Pts[I];
		const FVector& P2 = Pts[I + 1];
		const FVector& P3 = Pts[FMath::Min(I + 2, N - 1)];
		const float T2 = T * T;
		const float T3 = T2 * T;
		return 0.5f * ((2.f * P1)
			+ (-P0 + P2) * T
			+ (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * T2
			+ (-P0 + 3.f * P1 - 3.f * P2 + P3) * T3);
	}
}

void ASofraDirector::StartIntroScene()
{
	CleanupIntroScene();
	bIntroScenePlayed = true;
	bIntroScene = true;
	bIntro = true;
	bIntroSkipping = false;
	bIntroReached = false;
	bIntroLifted = false;
	bIntroGrabbed = false;
	bIntroFlinched = false;
	bIntroSnuffed = false;
	bIntroPulled = false;
	bIntroTakenLogged = false;
	bIntroRelit = false;
	bIntroSeatedLogged = false;
	IntroSceneTime = 0.f;
	IntroWalkStepClock = 0.f;
	IntroShotNext = 0;

	// Ekmek servisi arkada hazirlanir ama can, baslik karti ve sayaclar sahne bitene kadar baslamaz.
	Service = ESofraService::Bread;
	StartService(true);
	CardAlpha = 0.f;
	CardUntil = -1.f;
	bCardHeld = false;
	Fade = 1.f;
	FadeTarget = 0.f;
	Hurt = 0.f;
	Dread = 0.f;
	DreadTarget = 0.f;
	if (MusicComponent) { MusicComponent->SetVolumeMultiplier(0.35f); }

	// Yedi gercek misafir sahne boyunca basini egik tutar, hic kaldirmaz ve tepki vermez.
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			Guest->SetStaring(false);
			Guest->SetEating(false);
			Guest->SetDeepBow(false);
			Guest->SetShowHandBread(false);
			Guest->SetBowing(true);
			Guest->SetWatchTarget(nullptr);
			Guest->SetFrozen(false);
			Guest->SetPouring(false);
			Guest->ReleaseHands();
			Guest->SetEatStyle(ESofraEatStyle::None);
		}
	}

	// Oyuncunun sandalyesi ve ona en yakin mum bulunur.
	const FTransform Seat = GetSeat();
	const FVector SeatFloor(Seat.GetLocation().X - 3.f, Seat.GetLocation().Y, 0.f);
	const FVector ChairSpot = SeatFloor - Seat.GetRotation().GetForwardVector() * 12.f;
	AStaticMeshActor* BestChair = nullptr;
	float BestChairDist = 36.f;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const float Gap = FVector::Dist2D(It->GetActorLocation(), ChairSpot);
		if (Gap < BestChairDist && It->GetActorLocation().Z < 30.f)
		{
			BestChairDist = Gap;
			BestChair = *It;
		}
	}
	if (BestChair)
	{
		IntroChair = BestChair;
		IntroChairHome = BestChair->GetActorTransform();
		if (UStaticMeshComponent* Comp = BestChair->GetStaticMeshComponent())
		{
			Comp->SetMobility(EComponentMobility::Movable);
		}
	}

	ASofraCandle* NearestCandle = nullptr;
	float BestCandleSq = FLT_MAX;
	for (ASofraCandle* Candle : Candles)
	{
		if (!Candle) { continue; }
		Candle->Relight();
		const float DistSq = FVector::DistSquared2D(Candle->GetActorLocation(), SeatFloor);
		if (DistSq < BestCandleSq)
		{
			BestCandleSq = DistSq;
			NearestCandle = Candle;
		}
	}
	IntroSeatCandle = NearestCandle;

	// Gecici sekizinci misafir oyuncunun sandalyesinde: maskesiz ve odada basi kalkik tek kisi.
	if (UWorld* World = GetWorld())
	{
		const FTransform GuestXf(FRotator(0.f, Seat.Rotator().Yaw, 0.f), SeatFloor);
		if (ASofraGuest* Temp = World->SpawnActorDeferred<ASofraGuest>(ASofraGuest::StaticClass(), GuestXf))
		{
			Temp->bElder = false;
			Temp->FinishSpawning(GuestXf);
			if (Temp->Mask) { Temp->Mask->SetVisibility(false); }
			Temp->SetBowing(false);
			Temp->SetDeepBow(false);
			Temp->SetEating(false);
			Temp->SetStaring(false);
			Temp->SetFrozen(false);
			Temp->SetShowHandBread(false);
			Temp->SetEatStyle(ESofraEatStyle::Bread);
			Temp->SetHandPose(false, ESofraHandPose::Table, 12.f);
			Temp->SetHandPose(true, ESofraHandPose::Table, 12.f);
			IntroTempGuest = Temp;
		}
	}

	// Maskeli oyuncunun sandalyesinin hemen arkasinda hazir bekler.
	if (Masked)
	{
		Masked->SetIntroPose(FVector(-276.f, 26.f, 0.f), -16.f, false, 0.f, 0.f);
	}

	// Kamera kapidan iceri girmis, masa boyunca yavasca yaklasacak konumda baslar.
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetActorHiddenInGame(false);
		const FVector StartCam(285.f, 78.f, 162.f);
		const FVector StartLook(-228.f, 0.f, 124.f);
		Pawn->SetIntroCamera(StartCam, (StartLook - StartCam).Rotation(), 64.f, 0.f, 0.f);
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			PC->SetViewTarget(Pawn);
		}
	}

	UE_LOG(LogSofra, Log, TEXT("Acilis sahnesi: basladi"));
}

void ASofraDirector::TickIntroScene(float DeltaSeconds)
{
	const float StepDt = FMath::Min(DeltaSeconds, 0.05f);
	IntroSceneTime += StepDt;
	CardAlpha = 0.f;
	Hurt = 0.f;

	if (bIntroSkipping)
	{
		FadeTarget = 1.f;
		Fade = FMath::FInterpConstantTo(Fade, 1.f, StepDt, 3.2f);
		if (Fade >= 0.98f)
		{
			FinishIntroScene(true);
		}
		return;
	}

	Fade = FMath::FInterpConstantTo(Fade, 0.f, StepDt, 2.4f);

	const float T = IntroSceneTime;
	const FTransform Seat = GetSeat();
	const FVector SeatEye = Seat.GetLocation();
	const FVector SeatFloor(SeatEye.X - 3.f, SeatEye.Y, 0.f);
	ASofraGuest* Temp = IntroTempGuest.Get();
	ASofraCandle* SeatCandle = IntroSeatCandle.Get();
	AActor* Chair = IntroChair.Get();

	const FVector CamStart(285.f, 78.f, 162.f);
	const FVector CamClose(45.f, 42.f, 142.f);
	const FVector CamMid(255.f, 192.f, 152.f);
	const FVector CamReveal(145.f, 58.f, 156.f);
	const FVector StartLook(-228.f, 0.f, 124.f);
	const FVector CloseLook(-232.f, 6.f, 118.f);
	const FVector ChairFocus(-228.f, 0.f, 98.f);

	FVector CamPos = CamStart;
	FVector CamLook = StartLook;
	float CamFov = 64.f;
	float HandsAlpha = 0.f;
	float OffsetDecay = 0.f;
	bool bDirectSitRot = false;
	FRotator DirectSitRot = FRotator(-8.f, Seat.Rotator().Yaw, 0.f);

	// 0.0 - 3.30 sn: kamera yavasca yaklasir; kurban basi kalkik saga sola bakar ve ekmegine uzanir,
	// Maskeli omzunun ustunden egilip soluk eldivenli elini indirir, kurban irkilip basini duser, mum soner.
	if (T < 3.30f)
	{
		const float PushA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(T / 2.85f, 0.f, 1.f));
		CamPos = FMath::Lerp(CamStart, CamClose, PushA);
		CamLook = FMath::Lerp(StartLook, CloseLook, PushA);
		CamFov = FMath::Lerp(64.f, 46.f, PushA);

		// Kurbanin yanindaki can mumlari omuzu, ekmegi ve Maskeli'nin elini sicak isikla okunur kilsin.
		for (ASofraCandle* Candle : Candles)
		{
			if (Candle && Candle->bLifeCandle && Candle != SeatCandle)
			{
				Candle->SetDim(1.25f);
			}
		}

		if (Temp && !bIntroFlinched)
		{
			if (AActor* Mark = GetEyeMark())
			{
				FVector GazeAt(-155.f, -165.f, 142.f);
				if (T < 0.70f) { GazeAt = FVector(-155.f, -165.f, 142.f); }
				else if (T < 1.55f) { GazeAt = FVector(-155.f, 165.f, 142.f); }
				else if (T < 2.05f) { GazeAt = FVector(-115.f, -110.f, 144.f); }
				else { GazeAt = FVector(-252.f, 42.f, 164.f); }
				Mark->SetActorLocation(GazeAt);
				Temp->SetWatchTarget(Mark, 12.f, 0.f);
			}
			// Kural ihlali ("neden"): herkesin elleri asagida iken kurban ekmegine uzanip bir parca kaldirir.
			if (T >= 0.65f && !bIntroReached)
			{
				bIntroReached = true;
				Temp->SetHandWorld(true, FVector(-152.f, -2.f, 86.f), 11.f);
			}
			if (T >= 1.15f && !bIntroLifted)
			{
				bIntroLifted = true;
				Temp->SetShowHandBread(true);
				Temp->SetHandWorld(true, FVector(-166.f, 3.f, 102.f), 9.f);
			}
		}

		// 1.45 sn: Maskeli gercek govdesiyle (SetBodyLean) yumusakca kurbanin sag omzunun ustune egilir.
		const float LeanA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 1.45f) / 0.65f, 0.f, 1.f));
		if (Masked)
		{
			const FVector MSpot = FMath::Lerp(FVector(-276.f, 26.f, 0.f), FVector(-266.f, 24.f, 0.f), LeanA);
			const float MYaw = FMath::Lerp(-16.f, -18.f, LeanA);
			Masked->SetIntroPose(MSpot, MYaw, false, 38.f * LeanA, -18.f * LeanA);
		}

		// Kurbanin mumu yakalama yaklastikca sertce cirpinir, el omuza indiginde soner.
		if (SeatCandle && !bIntroSnuffed)
		{
			if (T >= 2.15f)
			{
				const float GutterFrac = FMath::Clamp((T - 2.15f) / 0.75f, 0.f, 1.f);
				const float Pulse = (0.08f + 0.58f * FMath::Abs(FMath::Sin(T * 26.f) * FMath::Cos(T * 13.7f))) * (1.f - 0.65f * GutterFrac);
				SeatCandle->SetDim(Pulse);
			}
			else
			{
				SeatCandle->SetDim(1.30f);
			}
		}

		// 2.30 sn: Maskeli soluk eldivenli elini kurbanin omzuna uzatir.
		if (T >= 2.30f && !bIntroGrabbed && Masked && Temp)
		{
			bIntroGrabbed = true;
			Masked->GrabShoulder(Temp);
		}

		// 2.88 sn: el omuza iner; kurban irkilip one yigilir, ekmegi birakir, basi sertce asagi duser.
		if (T >= 2.88f && !bIntroFlinched && Temp)
		{
			bIntroFlinched = true;
			Temp->SetShowHandBread(false);
			Temp->SetHandPose(false, ESofraHandPose::Lap, 24.f);
			Temp->SetHandPose(true, ESofraHandPose::Lap, 24.f);
			if (AActor* Mark = GetEyeMark())
			{
				Mark->SetActorLocation(FVector(-196.f, 0.f, 40.f));
				Temp->SetWatchTarget(Mark, 28.f, 0.f);
			}
			if (WrongSound) { UGameplayStatics::PlaySound2D(this, WrongSound, 0.55f, 0.82f); }
		}
		if (T >= 2.90f && !bIntroSnuffed)
		{
			bIntroSnuffed = true;
			if (SeatCandle)
			{
				SeatCandle->Extinguish();
				if (SnuffSound) { UGameplayStatics::PlaySound2D(this, SnuffSound, 0.65f, 0.9f); }
			}
		}
		if (bIntroFlinched && Temp)
		{
			const float JoltT = T - 2.88f;
			const float Spike = FMath::Sin(PI * FMath::Clamp(JoltT / 0.16f, 0.f, 1.f));
			const float Slump = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(JoltT / 0.24f, 0.f, 1.f));
			const FVector JoltPos = SeatFloor + FVector(-5.f * Slump - 4.f * Spike, -2.f * Slump, -5.f * Slump - 3.f * Spike);
			const FRotator JoltRot(-14.f * Slump - 8.f * Spike, Seat.Rotator().Yaw - 6.f * Slump, -7.f * Slump);
			Temp->SetActorLocationAndRotation(JoltPos, JoltRot);
			if (T >= 3.12f)
			{
				Temp->SetWatchTarget(nullptr);
				Temp->SetDeepBow(true);
				Temp->SetBowing(true);
			}
		}
	}
	// 3.30 - 5.95 sn: sandalye geri kayar; Maskeli yigik kurbani +Y koridorundan kameranin onunde yavasca gecirerek goturur.
	else if (T < 5.95f)
	{
		if (!bIntroPulled)
		{
			bIntroPulled = true;
			if (Temp)
			{
				Temp->SetWatchTarget(nullptr);
				Temp->SetDeepBow(true);
				Temp->SetBowing(true);
				Temp->SetFrozen(true);
			}
			if (!bIntroSnuffed && SeatCandle)
			{
				bIntroSnuffed = true;
				SeatCandle->Extinguish();
				if (SnuffSound) { UGameplayStatics::PlaySound2D(this, SnuffSound, 0.65f, 0.9f); }
			}
		}

		// Sandalye geriye kayar.
		if (Chair)
		{
			const float ChairAlpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 3.30f) / 0.70f, 0.f, 1.f));
			const FVector PulledLoc = IntroChairHome.GetLocation() + FVector(-90.f, 0.f, 0.f);
			Chair->SetActorLocationAndRotation(FMath::Lerp(IntroChairHome.GetLocation(), PulledLoc, ChairAlpha), IntroChairHome.Rotator());
		}

		// Maskeli + yigik kurban +Y koridorundan kameraya dogru yaklasip gecer; gecis ortasinda yavaslar ki net okunsun.
		static const TArray<FVector> MaskedPath = {
			FVector(-266.f, 24.f, 0.f),
			FVector(-240.f, 178.f, 0.f),
			FVector(-125.f, 205.f, 0.f),
			FVector(-15.f, 212.f, 0.f),
			FVector(105.f, 232.f, 0.f),
			FVector(320.f, 285.f, 0.f),
			FVector(640.f, 330.f, 0.f)
		};
		const float DragU = FMath::Clamp((T - 3.30f) / 2.65f, 0.f, 1.f);
		const float MoveAlpha = FMath::Clamp(DragU + 0.10f * FMath::Sin(2.f * PI * DragU), 0.f, 1.f);
		const FVector MPos = IntroCatmull(MaskedPath, MoveAlpha);
		const FVector MNext = IntroCatmull(MaskedPath, FMath::Min(MoveAlpha + 0.02f, 1.f));
		const FVector MoveDir = (MNext - MPos).GetSafeNormal2D();
		const float MoveYaw = MoveDir.IsNearlyZero() ? 0.f : MoveDir.Rotation().Yaw;
		const FVector MoveRight(-MoveDir.Y, MoveDir.X, 0.f);

		if (Masked)
		{
			Masked->WalkSpeed = 145.f;
			Masked->SetIntroPose(MPos, MoveYaw, true, 12.f, 0.f);
			if (FootstepSound && Masked->ConsumeFootPlant())
			{
				UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, MPos, FRotator::ZeroRotator, 0.85f, 1.f, 0.f, StepAttenuation);
			}
		}
		// Kurban Maskeli'nin on-yaninda, mum isigi tarafinda (-MoveRight), yigik ve basi egik suruklenir.
		const FVector GPos = MPos + MoveDir * 14.f - MoveRight * 30.f;
		if (Temp)
		{
			Temp->SetActorLocationAndRotation(GPos, FRotator(-14.f, MoveYaw - 32.f, -8.f));
		}

		// Kamera +Y koridorunun ucuna yumusakca cekilir: misafirler arayi kesmeden ikili tam boy net gorunur.
		static const TArray<FVector> DragCamPath = {
			FVector(45.f, 42.f, 142.f),
			FVector(168.f, 118.f, 152.f),
			FVector(255.f, 192.f, 152.f)
		};
		const float PullA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 3.30f) / 0.90f, 0.f, 1.f));
		CamPos = IntroCatmull(DragCamPath, PullA);
		CamFov = FMath::Lerp(46.f, 64.f, PullA);

		const float DistToCam = FVector::Dist2D(MPos, CamPos);
		DreadTarget = FMath::Clamp(1.f - (DistToCam - 110.f) / 240.f, 0.f, 0.40f);
		const float TrackIn = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 3.40f) / 0.45f, 0.f, 1.f));
		const float TrackOut = 1.f - FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 5.15f) / 0.70f, 0.f, 1.f));
		const FVector TrackPt = FMath::Lerp(MPos + FVector(0.f, 0.f, 128.f), GPos + FVector(0.f, 0.f, 96.f), 0.52f);
		const FVector BaseLook = FMath::Lerp(CloseLook, ChairFocus, DragU);
		CamLook = FMath::Lerp(BaseLook, TrackPt, TrackIn * TrackOut * 0.92f);

		// Gecis bittikten sonra (5.35 sn) diger mumlar kisilir ki kapi kapaninca yeni yanan mum odadaki en parlak olay olsun.
		if (T >= 5.35f)
		{
			const float DimA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 5.35f) / 0.60f, 0.f, 1.f));
			const float OtherDim = FMath::Lerp(1.f, 0.18f, DimA);
			for (ASofraCandle* Candle : Candles)
			{
				if (Candle && Candle != SeatCandle)
				{
					Candle->SetDim(OtherDim);
				}
			}
		}
	}
	// 5.95 - 7.15 sn: kapi kapanir, sessizlik; bos sandalye yerine kayar ve ortadaki mum parlakca yeniden yanar.
	else if (T < 7.15f)
	{
		DreadTarget = 0.f;
		if (!bIntroTakenLogged)
		{
			bIntroTakenLogged = true;
			if (Masked) { Masked->EndIntroPose(); }
			if (Temp) { Temp->Destroy(); IntroTempGuest.Reset(); }
			if (DoorSound) { UGameplayStatics::PlaySound2D(this, DoorSound, 0.65f); }
			UE_LOG(LogSofra, Log, TEXT("Acilis sahnesi: goturuldu"));
		}
		for (ASofraCandle* Candle : Candles)
		{
			if (Candle && Candle != SeatCandle)
			{
				Candle->SetDim(0.18f);
			}
		}
		if (T >= 6.35f && !bIntroRelit)
		{
			bIntroRelit = true;
			if (SeatCandle)
			{
				SeatCandle->Relight();
				SeatCandle->SetDim(3.60f);
			}
		}
		if (bIntroRelit && SeatCandle)
		{
			// Yeniden yanan mum odadaki en parlak olay olsun: bos yer hemen okunsun.
			const float FlareA = FMath::Clamp((T - 6.35f) / 0.80f, 0.f, 1.f);
			SeatCandle->SetDim(FMath::Lerp(3.60f, 2.80f, FlareA));
		}
		if (Chair && T >= 6.05f)
		{
			const float ReturnAlpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 6.05f) / 0.85f, 0.f, 1.f));
			const FVector PulledLoc = IntroChairHome.GetLocation() + FVector(-90.f, 0.f, 0.f);
			Chair->SetActorLocationAndRotation(FMath::Lerp(PulledLoc, IntroChairHome.GetLocation(), ReturnAlpha), IntroChairHome.Rotator());
		}

		const float RevealA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 5.95f) / 1.00f, 0.f, 1.f));
		CamPos = FMath::Lerp(CamMid, CamReveal, RevealA);
		CamFov = FMath::Lerp(64.f, 50.f, RevealA);
		CamLook = ChairFocus;
	}
	// 7.15 - 9.55 sn: bos sandalyeye +Y koridorundan yumusak yuruyus (mumlar normale doner).
	else if (T < 9.55f)
	{
		DreadTarget = 0.f;
		if (!bIntroRelit)
		{
			bIntroRelit = true;
			if (SeatCandle) { SeatCandle->Relight(); }
		}
		const float LightRecover = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 7.15f) / 1.40f, 0.f, 1.f));
		for (ASofraCandle* Candle : Candles)
		{
			if (!Candle) { continue; }
			if (Candle == SeatCandle)
			{
				Candle->SetDim(FMath::Lerp(2.80f, 1.0f, LightRecover));
			}
			else
			{
				Candle->SetDim(FMath::Lerp(0.18f, 1.0f, LightRecover));
			}
		}
		if (Chair)
		{
			Chair->SetActorTransform(IntroChairHome);
		}

		static const TArray<FVector> WalkPath = {
			FVector(145.f, 58.f, 156.f),
			FVector(148.f, 188.f, 160.f),
			FVector(-25.f, 212.f, 160.f),
			FVector(-195.f, 178.f, 154.f),
			FVector(-268.f, 58.f, 148.f)
		};
		const float WalkAlpha = FMath::Clamp((T - 7.15f) / 2.40f, 0.f, 1.f);
		const float SmoothAlpha = FMath::SmoothStep(0.f, 1.f, WalkAlpha);
		CamPos = IntroCatmull(WalkPath, SmoothAlpha);
		// Hafif yuruyus salinimi (bitiste soner).
		const float BobEnv = FMath::Sin(PI * WalkAlpha);
		CamPos.Z += FMath::Sin(WalkAlpha * 6.f * PI) * 1.8f * BobEnv;
		CamFov = FMath::Lerp(50.f, 85.f, SmoothAlpha);

		// Yururken once bos sandalyeye ve yanan muma, sona dogru masaya doner.
		const float TurnToTable = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((WalkAlpha - 0.68f) / 0.32f, 0.f, 1.f));
		CamLook = FMath::Lerp(ChairFocus, FVector(120.f, 0.f, 96.f), TurnToTable);

		IntroWalkStepClock += StepDt;
		if (FootstepSound && IntroWalkStepClock >= 0.52f && WalkAlpha < 0.92f)
		{
			IntroWalkStepClock = 0.f;
			UGameplayStatics::PlaySound2D(this, FootstepSound, 0.28f, 0.96f);
		}
	}
	// 9.55 - 10.45 sn: sandalyeye oturma, ellerin masaya yerlesmesi, normal oturus gorunumune varis.
	else
	{
		DreadTarget = 0.f;
		ResetCandleDim();
		if (Chair)
		{
			Chair->SetActorTransform(IntroChairHome);
		}
		const float SitAlpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - 9.55f) / 0.62f, 0.f, 1.f));
		const FVector SitStart(-268.f, 58.f, 148.f);
		CamPos = FMath::Lerp(SitStart, SeatEye, SitAlpha);
		CamFov = 85.f;
		HandsAlpha = FMath::Clamp((T - 9.60f) / 0.50f, 0.f, 1.f);
		OffsetDecay = 8.f;

		const FRotator StartSitRot = (FVector(120.f, 0.f, 96.f) - SitStart).Rotation();
		const FRotator EndSitRot(-8.f, Seat.Rotator().Yaw, 0.f);
		DirectSitRot = FQuat::Slerp(StartSitRot.Quaternion(), EndSitRot.Quaternion(), SitAlpha).Rotator();
		DirectSitRot.Pitch -= FMath::Sin(PI * SitAlpha) * 9.f;
		bDirectSitRot = true;

		if (T >= 10.15f && !bIntroSeatedLogged)
		{
			bIntroSeatedLogged = true;
			UE_LOG(LogSofra, Log, TEXT("Acilis sahnesi: oturuldu"));
		}
		if (T >= 10.45f)
		{
			FinishIntroScene(false);
			return;
		}
	}

	Dread = FMath::FInterpTo(Dread, DreadTarget, StepDt, 4.f);
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		const FRotator BaseRot = bDirectSitRot ? DirectSitRot : (CamLook - CamPos).Rotation();
		Pawn->SetIntroCamera(CamPos, BaseRot, CamFov, HandsAlpha, OffsetDecay);
	}
}

void ASofraDirector::RequestSkipIntroScene()
{
	if (!bIntroScene || bIntroSkipping)
	{
		return;
	}
	// Ilk 1.5 saniye atlanamaz.
	if (IntroSceneTime < 1.5f)
	{
		return;
	}
	bIntroSkipping = true;
	FadeTarget = 1.f;
	UE_LOG(LogSofra, Log, TEXT("Acilis sahnesi: atlandi"));
}

void ASofraDirector::FinishIntroScene(bool bSkipped)
{
	if (!bIntroScene)
	{
		return;
	}
	const float Elapsed = IntroSceneTime;
	CleanupIntroScene();
	bIntro = false;
	if (MusicComponent) { MusicComponent->SetVolumeMultiplier(1.f); }
	UE_LOG(LogSofra, Log, TEXT("Acilis sahnesi: bitti (%.1f sn)"), Elapsed);
	StartService(true);
	if (bIntroShotTest)
	{
		IntroTestExitClock = 0.f;
	}
}

void ASofraDirector::CleanupIntroScene()
{
	bIntroScene = false;
	bIntroSkipping = false;
	if (ASofraGuest* Temp = IntroTempGuest.Get())
	{
		Temp->Destroy();
	}
	IntroTempGuest.Reset();
	if (AActor* Chair = IntroChair.Get())
	{
		Chair->SetActorTransform(IntroChairHome);
	}
	IntroChair.Reset();
	if (Masked)
	{
		Masked->EndIntroPose();
	}
	if (ASofraCandle* SeatCandle = IntroSeatCandle.Get())
	{
		SeatCandle->Relight();
	}
	IntroSeatCandle.Reset();
	ResetCandleDim();
	if (ASofraPlayerPawn* Pawn = GetPawn(); Pawn && Pawn->IsIntroCameraActive())
	{
		Pawn->ClearIntroCamera(GetSeat());
	}
}

void ASofraDirector::TickIntroShotTest(float DeltaSeconds)
{
	if (IntroTestWait > 0.f)
	{
		IntroTestWait -= FMath::Min(DeltaSeconds, 0.05f);
		if (IntroTestWait <= 0.f)
		{
			StartIntroScene();
		}
		return;
	}
	if (IntroTestExitClock >= 0.f)
	{
		IntroTestExitClock += FMath::Min(DeltaSeconds, 0.05f);
		if (IntroTestExitClock >= 1.2f)
		{
			bIntroShotTest = false;
			UE_LOG(LogSofra, Log, TEXT("TEST ACILIS SAHNESI BITTI"));
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (!bIntroScene)
	{
		return;
	}
	if (bIntroSkipTest)
	{
		if (!bIntroSkipInjected && IntroSceneTime >= 2.0f)
		{
			bIntroSkipInjected = true;
			SkipIntro();
		}
		return;
	}

	struct FIntroShotDef { float At; const TCHAR* Name; };
	static const FIntroShotDef Shots[10] = {
		{ 0.55f, TEXT("i1_kapi.png") },
		{ 1.45f, TEXT("i2b_neden.png") },
		{ 2.20f, TEXT("i2_egilme.png") },
		{ 2.86f, TEXT("i3_el_omuzda.png") },
		{ 3.15f, TEXT("i3b_yakalandi.png") },
		{ 3.90f, TEXT("i4_sandalyeden.png") },
		{ 4.85f, TEXT("i5_gecis.png") },
		{ 6.65f, TEXT("i6_kapi_kapandi.png") },
		{ 8.65f, TEXT("i7_yuruyus.png") },
		{ 10.25f, TEXT("i8_oturuldu.png") },
	};
	if (IntroShotNext < 10 && IntroSceneTime >= Shots[IntroShotNext].At)
	{
		UE_LOG(LogSofra, Log, TEXT("IntroShot %s (t=%.2f sn)"), Shots[IntroShotNext].Name, IntroSceneTime);
		TestShot(Shots[IntroShotNext].Name);
		++IntroShotNext;
	}
}

void ASofraDirector::StartEndingMirror()
{
	CleanupEndingMirror();
	bEndMirrorActive = true;
	bEndMirrorDoorPlayed = false;
	EndMirrorTime = 0.f;
	CardUntil = -1.f;
	CardAlpha = 0.f;
	bCardHeld = false;
	MaskOn = 1.f;
	Fade = 1.f;
	FadeTarget = 0.f;

	// Kalan misafirler acilistaki gibi basini eger.
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			Guest->SetStaring(false);
			Guest->SetEating(false);
			Guest->SetBowing(true);
			Guest->ReleaseHands();
		}
	}

	// Kapi aktorunu bul (681, 330 civarinda).
	const FVector DoorRef(681.f, 330.f, 0.f);
	AStaticMeshActor* BestDoor = nullptr;
	float BestDoorDist = 80.f;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMesh* SM = It->GetStaticMeshComponent() ? It->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
		if (!SM || !SM->GetName().Contains(TEXT("Kapi"))) { continue; }
		const float Gap = FVector::Dist2D(It->GetActorLocation(), DoorRef);
		if (Gap < BestDoorDist)
		{
			BestDoorDist = Gap;
			BestDoor = *It;
		}
	}
	if (BestDoor)
	{
		EndMirrorDoor = BestDoor;
		EndMirrorDoorHome = BestDoor->GetActorTransform();
		if (UStaticMeshComponent* Comp = BestDoor->GetStaticMeshComponent())
		{
			Comp->SetMobility(EComponentMobility::Movable);
		}
	}

	// Acilan kapinin ardindaki los koridor esigi (golgesiz isik + hafif isiyan dikdortgen).
	if (UWorld* World = GetWorld())
	{
		if (AActor* Back = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity))
		{
			USceneComponent* RootComp = NewObject<USceneComponent>(Back, TEXT("Root"));
			Back->SetRootComponent(RootComp);
			RootComp->RegisterComponent();
			Back->SetActorLocationAndRotation(FVector(687.f, 330.f, 112.f), FRotator::ZeroRotator);

			UStaticMeshComponent* Panel = NewObject<UStaticMeshComponent>(Back, TEXT("DoorGlowPanel"));
			Panel->SetupAttachment(RootComp);
			Panel->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Panel->SetRelativeScale3D(FVector(0.03f, 0.94f, 2.04f));
			Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Panel->SetCastShadow(false);
			Panel->RegisterComponent();
			SofraGraybox::Paint(Panel, FLinearColor(0.22f, 0.17f, 0.12f), 0.55f, 0.95f);

			UPointLightComponent* HallLight = NewObject<UPointLightComponent>(Back, TEXT("DoorHallLight"));
			HallLight->SetupAttachment(RootComp);
			HallLight->SetRelativeLocation(FVector(-18.f, 0.f, 45.f));
			HallLight->SetIntensityUnits(ELightUnits::Candelas);
			HallLight->SetIntensity(8.f);
			HallLight->SetAttenuationRadius(240.f);
			HallLight->SetLightColor(FLinearColor(0.90f, 0.76f, 0.56f));
			HallLight->SetCastShadows(false);
			HallLight->RegisterComponent();
			Back->SetActorHiddenInGame(true);
			EndMirrorBackdrop = Back;
		}

		// Kapida duran yeni, maskesiz ayakta misafir silueti: gercek misafir govde modeli (omuz, baslikli kafa ve kollar).
		if (AActor* Sil = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity))
		{
			USceneComponent* RootComp = NewObject<USceneComponent>(Sil, TEXT("Root"));
			Sil->SetRootComponent(RootComp);
			RootComp->RegisterComponent();
			Sil->SetActorLocationAndRotation(FVector(658.f, 330.f, 0.f), FRotator(0.f, 180.f, 0.f));

			UStaticMeshComponent* SilBody = NewObject<UStaticMeshComponent>(Sil, TEXT("GuestSilhouetteBody"));
			SilBody->SetupAttachment(RootComp);
			SilBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			SilBody->SetCastShadow(false);
			SilBody->RegisterComponent();

			UMaterialInstanceDynamic* SilMat = SofraModels::Fit(SilBody, TEXT("Misafir_Govde"), SofraModels::EFit::Height, 178.f);
			if (SilMat)
			{
				// Tum govde (omuzlar, baslikli kafa, kollar) kirpilmadan koyu siluet olarak gorunsun.
				SilMat->SetScalarParameterValue(TEXT("ClipZMin"), -10000.f);
				SilMat->SetScalarParameterValue(TEXT("ClipZMax"), 10000.f);
				SilMat->SetScalarParameterValue(TEXT("ClipY"), 100000.f);
				SilMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.018f, 0.014f, 0.015f));
				SilMat->SetScalarParameterValue(TEXT("Emissive"), 0.f);
				SilMat->SetScalarParameterValue(TEXT("Roughness"), 0.96f);
			}
			else
			{
				SilBody->DestroyComponent();
				UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
				UStaticMesh* Sph = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
				auto AddSilPart = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FLinearColor& Col)
				{
					UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Sil, Name);
					Part->SetupAttachment(RootComp);
					Part->SetStaticMesh(Mesh);
					Part->SetRelativeLocation(Loc);
					Part->SetRelativeScale3D(Scale);
					Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Part->SetCastShadow(false);
					Part->RegisterComponent();
					SofraGraybox::Paint(Part, Col, 0.f, 0.96f);
					return Part;
				};
				const FLinearColor DarkCoat(0.010f, 0.008f, 0.009f);
				const FLinearColor BareHead(0.025f, 0.016f, 0.013f);
				AddSilPart(TEXT("CoatLower"), Cyl, FVector(0.f, 0.f, 52.f), FVector(0.32f, 0.42f, 1.04f), DarkCoat);
				AddSilPart(TEXT("Torso"), Cyl, FVector(0.f, 0.f, 118.f), FVector(0.28f, 0.44f, 0.56f), DarkCoat);
				AddSilPart(TEXT("Shoulders"), Sph, FVector(0.f, 0.f, 140.f), FVector(0.26f, 0.50f, 0.22f), DarkCoat);
				AddSilPart(TEXT("ArmL"), Cyl, FVector(0.f, -24.f, 108.f), FVector(0.11f, 0.11f, 0.64f), DarkCoat);
				AddSilPart(TEXT("ArmR"), Cyl, FVector(0.f, 24.f, 108.f), FVector(0.11f, 0.11f, 0.64f), DarkCoat);
				AddSilPart(TEXT("Neck"), Cyl, FVector(0.f, 0.f, 152.f), FVector(0.11f, 0.11f, 0.14f), BareHead);
				AddSilPart(TEXT("Head"), Sph, FVector(0.f, 0.f, 166.f), FVector(0.21f, 0.18f, 0.24f), BareHead);
			}
			Sil->SetActorHiddenInGame(true);
			EndMirrorGuest = Sil;
		}
	}

	// Bakisi sag goz deligi acilan kapiyi temiz ortalayacak aciya yumusakca cevir.
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetSeatedBodyVisible(false);
		Pawn->FocusOn(FVector(681.f, 75.f, 148.f), 5.2f, 0.70f, true, true);
	}

	UE_LOG(LogSofra, Log, TEXT("Final ayna sahnesi: basladi"));
}

void ASofraDirector::TickEndingMirror(float DeltaSeconds)
{
	const float StepDt = FMath::Min(DeltaSeconds, 0.05f);
	EndMirrorTime += StepDt;
	MaskOn = 1.f;
	CardAlpha = 0.f;

	// 0.0 - 0.5 sn: goz delikleri acilir; 4.65 sn: kesme (siyah).
	if (EndMirrorTime < 4.65f)
	{
		FadeTarget = 0.f;
		Fade = FMath::FInterpConstantTo(Fade, 0.f, StepDt, 2.4f);
	}
	else
	{
		Fade = 1.f;
		FadeTarget = 1.f;
	}

	// 0.55 - 2.10 sn: kapi ice dogru acilir.
	if (EndMirrorTime >= 0.55f && !bEndMirrorDoorPlayed)
	{
		bEndMirrorDoorPlayed = true;
		if (AActor* Back = EndMirrorBackdrop.Get()) { Back->SetActorHiddenInGame(false); }
		if (DoorSound) { UGameplayStatics::PlaySound2D(this, DoorSound, 0.7f); }
	}
	if (AActor* Door = EndMirrorDoor.Get())
	{
		const float OpenAlpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((EndMirrorTime - 0.55f) / 1.55f, 0.f, 1.f));
		const float OpenAngle = -72.f * OpenAlpha;
		const FVector Hinge = EndMirrorDoorHome.GetLocation() + FVector(0.f, 52.f, 0.f);
		const FVector Rel = EndMirrorDoorHome.GetLocation() - Hinge;
		const FRotator DeltaRot(0.f, OpenAngle, 0.f);
		const FVector NewLoc = Hinge + DeltaRot.RotateVector(Rel);
		const FRotator NewRot(EndMirrorDoorHome.Rotator().Pitch, EndMirrorDoorHome.Rotator().Yaw + OpenAngle, EndMirrorDoorHome.Rotator().Roll);
		Door->SetActorLocationAndRotation(NewLoc, NewRot);
	}

	// 1.10 - 3.00 sn: yeni misafir silueti acilan kapi esiginde belirip bir adim iceri girer.
	if (AActor* Sil = EndMirrorGuest.Get())
	{
		const bool bShow = EndMirrorTime >= 1.10f;
		Sil->SetActorHiddenInGame(!bShow);
		if (bShow)
		{
			const float StepAlpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((EndMirrorTime - 1.25f) / 1.75f, 0.f, 1.f));
			const FVector Pos = FMath::Lerp(FVector(662.f, 330.f, 0.f), FVector(585.f, 308.f, 0.f), StepAlpha);
			const float Bob = FMath::Sin(StepAlpha * 3.f * PI) * 1.4f * FMath::Sin(PI * StepAlpha);
			Sil->SetActorLocationAndRotation(Pos + FVector(0.f, 0.f, Bob), FRotator(0.f, 198.f, 0.f));
		}
	}

	if (EndMirrorTime >= 5.0f)
	{
		CleanupEndingMirror();
		bEndMirrorDone = true;
		UE_LOG(LogSofra, Log, TEXT("Final ayna sahnesi: bitti"));
		if (bEndMirrorShotTest)
		{
			bEndMirrorShotTest = false;
			UE_LOG(LogSofra, Log, TEXT("TEST FINAL AYNA BITTI"));
			FPlatformMisc::RequestExit(false);
			return;
		}
		FinalSet(7);
		FinalTime = 5.0f;
	}
}

void ASofraDirector::CleanupEndingMirror()
{
	bEndMirrorActive = false;
	if (AActor* Door = EndMirrorDoor.Get())
	{
		Door->SetActorTransform(EndMirrorDoorHome);
	}
	EndMirrorDoor.Reset();
	if (AActor* Back = EndMirrorBackdrop.Get())
	{
		Back->Destroy();
	}
	EndMirrorBackdrop.Reset();
	if (AActor* Sil = EndMirrorGuest.Get())
	{
		Sil->Destroy();
	}
	EndMirrorGuest.Reset();
	if (ASofraPlayerPawn* Pawn = GetPawn()) { Pawn->SetSeatedBodyVisible(true); }
}

void ASofraDirector::TickEndMirrorShotTest(float DeltaSeconds)
{
	if (EndMirrorTestWait > 0.f)
	{
		EndMirrorTestWait -= FMath::Min(DeltaSeconds, 0.05f);
		if (EndMirrorTestWait <= 0.f)
		{
			bIntro = false;
			Service = ESofraService::Done;
			StartEndingMirror();
			FinalSet(9);
		}
		return;
	}
	if (!bEndMirrorActive)
	{
		return;
	}
	if (EndMirrorShotNext == 0 && EndMirrorTime >= 1.45f)
	{
		UE_LOG(LogSofra, Log, TEXT("EndMirrorShot e1_final_kapi.png (t=%.2f sn)"), EndMirrorTime);
		TestShot(TEXT("e1_final_kapi.png"));
		EndMirrorShotNext = 1;
	}
	else if (EndMirrorShotNext == 1 && EndMirrorTime >= 3.60f)
	{
		UE_LOG(LogSofra, Log, TEXT("EndMirrorShot e2_final_siluet.png (t=%.2f sn)"), EndMirrorTime);
		TestShot(TEXT("e2_final_siluet.png"));
		EndMirrorShotNext = 2;
	}
}

void ASofraDirector::TickBreakerShotTest(float DeltaSeconds)
{
	if (BreakerTestWait > 0.f)
	{
		BreakerTestWait -= FMath::Min(DeltaSeconds, 0.05f);
		if (BreakerTestWait <= 0.f)
		{
			bIntro = false;
			Fade = 0.f;
			FadeTarget = 0.f;
			CardUntil = -1.f;
			CardAlpha = 0.f;
			bCardHeld = false;
			bControlsHintShown = true;
			bControlsHintActive = false;
			ControlsHintAlpha = 0.f;
			if (ASofraPlayerPawn* Pawn = GetPawn())
			{
				Pawn->SitAt(GetSeat());
			}
			// Dogrudan ilk ekmek servisinin 2. dalga oncesi kurali bozan anina atla.
			SetFlag(Flag_BellRung);
			WaveK = 1;
			bWaveDemo = false;
			bWaveFirstBite = true;
			WaveBreakerState = 0;
			bWaveOn = false;
			WorkPauseUntil = 0.f;
		}
		return;
	}
	if (BreakerTestExitClock >= 0.f)
	{
		BreakerTestExitClock += FMath::Min(DeltaSeconds, 0.05f);
		if (BreakerTestExitClock >= 0.8f)
		{
			bBreakerShotTest = false;
			UE_LOG(LogSofra, Log, TEXT("TEST KURALI BOZAN BITTI"));
			FPlatformMisc::RequestExit(false);
		}
	}
}

void ASofraDirector::TickEyeShotTest(float DeltaSeconds)
{
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (EyeShotWait > 0.f)
	{
		EyeShotWait -= Dt;
		if (EyeShotWait <= 0.f)
		{
			bIntro = false;
			Fade = 0.f;
			FadeTarget = 0.f;
			CardUntil = -1.f;
			CardAlpha = 0.f;
			bCardHeld = false;
			bControlsHintShown = true;
			bControlsHintActive = false;
			ControlsHintAlpha = 0.f;
			FTimerManager& Timers = GetWorldTimerManager();
			for (FTimerHandle* Handle : { &BellTimer, &ElderTimer, &MaskedTimer, &MealTimer, &LiarTimer })
			{
				Timers.ClearTimer(*Handle);
			}
			const FTransform Seat = GetSeat();
			if (ASofraPlayerPawn* Pawn = GetPawn())
			{
				Pawn->SitAt(Seat);
			}
			if (PC)
			{
				PC->SetControlRotation(FRotator(-26.f, Seat.Rotator().Yaw, 0.f));
			}
			for (ASofraGuest* Guest : Guests)
			{
				if (Guest)
				{
					Guest->SetEating(false);
					Guest->SetBowing(true);
				}
			}
			bRaid = true;
			bTutorialRaid = false;
			EyePhase = 0;
			EyeDemoPhase = 2;
			EyeForcedDirs = { EEyeDir::Right, EEyeDir::Left, EEyeDir::Above, EEyeDir::Below };
			if (Masked)
			{
				Masked->StageAtReachForEyeTest();
			}
			StartEyeContact();
		}
		return;
	}

	if (EyePhase == 1 && PC && !bInViolation)
	{
		float Yaw = 0.f;
		float Pitch = 0.f;
		GetAim(Yaw, Pitch);
		const float SeatYaw = GetSeat().Rotator().Yaw;
		float WantYaw = 0.f;
		float WantPitch = -24.f;
		const float RelYaw = EyeFaceYaw - Yaw;
		const float RelPitch = EyeFacePitch - Pitch;

		if (EyeSeg == 0)
		{
			// Sag gecis: yuz sagda tam gorununce e_sag.png al, sonra sola kac.
			if (!(EyeShotMask & 1))
			{
				WantYaw = -12.f;
				WantPitch = -26.f;
				if (RelYaw > 17.f && RelYaw < 28.f)
				{
					EyeShotMask |= 1;
					TestShot(TEXT("e_sag.png"));
				}
			}
			else
			{
				WantYaw = -62.f;
				WantPitch = -28.f;
			}
		}
		else if (EyeSeg == 1)
		{
			// Sol gecis: yuz solda tam gorununce e_sol.png al, sonra saga kac.
			if (!(EyeShotMask & 2))
			{
				WantYaw = 12.f;
				WantPitch = -26.f;
				if (RelYaw < -17.f && RelYaw > -28.f)
				{
					EyeShotMask |= 2;
					TestShot(TEXT("e_sol.png"));
				}
			}
			else
			{
				WantYaw = 62.f;
				WantPitch = -28.f;
			}
		}
		else if (EyeSeg == 2)
		{
			// Ust gecis: girerken e_ust_1, tam kadrajda e_ust_2, asagi kacinca e_ust_kacis.
			if (!(EyeShotMask & 8))
			{
				WantYaw = 0.f;
				WantPitch = -24.f;
				if (!(EyeShotMask & 4) && RelPitch < 24.f && RelPitch > 16.f)
				{
					EyeShotMask |= 4;
					TestShot(TEXT("e_ust_1.png"));
				}
				else if ((EyeShotMask & 4) && RelPitch < 11.5f)
				{
					EyeShotMask |= 8;
					TestShot(TEXT("e_ust_2.png"));
					EyeShotEscapeSeg = 2;
					EyeShotEscapeAt = 0.f;
				}
			}
			else
			{
				WantPitch = (EyeShotMask & 16) ? -76.f : -72.f;
				WantYaw = (EyeShotMask & 16) ? -88.f : -46.f;
				if (EyeShotEscapeSeg == 2)
				{
					EyeShotEscapeAt += Dt;
					if (!(EyeShotMask & 16) && EyeShotEscapeAt >= 0.36f)
					{
						EyeShotMask |= 16;
						TestShot(TEXT("e_ust_kacis.png"));
					}
				}
			}
		}
		else if (EyeSeg == 3)
		{
			// Alt gecis: cikarken e_alt_1, tam kadrajda e_alt_2, yukari kacinca e_alt_kacis.
			if (!(EyeShotMask & 64))
			{
				WantYaw = 0.f;
				WantPitch = -24.f;
				if (!(EyeShotMask & 32) && RelPitch > -24.f && RelPitch < -16.f)
				{
					EyeShotMask |= 32;
					TestShot(TEXT("e_alt_1.png"));
				}
				else if ((EyeShotMask & 32) && RelPitch > -12.f)
				{
					EyeShotMask |= 64;
					TestShot(TEXT("e_alt_2.png"));
					EyeShotEscapeSeg = 3;
					EyeShotEscapeAt = 0.f;
				}
			}
			else
			{
				WantPitch = (EyeShotMask & 128) ? 62.f : 12.f;
				WantYaw = (EyeShotMask & 128) ? 88.f : 32.f;
				if (EyeShotEscapeSeg == 3)
				{
					EyeShotEscapeAt += Dt;
					if (!(EyeShotMask & 128) && EyeShotEscapeAt >= 0.30f)
					{
						EyeShotMask |= 128;
						TestShot(TEXT("e_alt_kacis.png"));
					}
				}
			}
		}

		const float NewYaw = FMath::FInterpConstantTo(Yaw, WantYaw, Dt, 320.f);
		const float NewPitch = FMath::FInterpConstantTo(Pitch, WantPitch, Dt, 320.f);
		PC->SetControlRotation(FRotator(NewPitch, SeatYaw + NewYaw, 0.f));
		return;
	}

	if (EyePhase == 2)
	{
		if (EyeShotExitClock < 0.f) { EyeShotExitClock = 0.f; }
		EyeShotExitClock += Dt;
		if (EyeShotExitClock >= 0.6f)
		{
			bEyeShotTest = false;
			UE_LOG(LogSofra, Log, TEXT("TEST GOZ TEMASI BITTI (mask=0x%X)"), EyeShotMask);
			FPlatformMisc::RequestExit(false);
		}
	}
}

void ASofraDirector::StartPunishBeat()
{
	bPunishBeatActive = true;
	bPunishGuestsReleased = false;
	PunishBeatTime = 0.f;
	PunishCandle.Reset();

	// Sonecek ilk can mumunu bul (SnuffNextCandle sirasiyla ayni).
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle && Candle->bLifeCandle && Candle->IsLit())
		{
			PunishCandle = Candle;
			break;
		}
	}

	// Kizarma kenar vurusu: ilk an net ama sahneyi camurlastirmasin.
	Hurt = 0.65f;

	ASofraPlayerPawn* Pawn = GetPawn();
	bPunishHudHidden = Pawn && Pawn->IsFocusing();
	if (Pawn)
	{
		Pawn->SetSeatedBodyVisible(false);
		Pawn->SetMotionBlurSuppressed(true);
		Pawn->PlayPunishJolt(0.15f);
	}

	// Tum misafirler ayni karede oyuncuya doner (kurali bozan gosterisindeki gibi keskin bakis).
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		Guest->SetStaring(true);
		if (Pawn) { GlanceToward(Guest, Pawn); }
	}
}

void ASofraDirector::TickPunishBeat(float DeltaSeconds)
{
	if (!bPunishBeatActive)
	{
		return;
	}
	if (bFailed)
	{
		EndPunishBeat();
		return;
	}

	PunishBeatTime += DeltaSeconds;
	constexpr float BeatLength = 1.75f;
	ASofraPlayerPawn* Pawn = GetPawn();
	bPunishHudHidden = (PunishBeatTime < 0.6f) && Pawn && Pawn->IsFocusing();

	// Kenar kizarmasi ilk darbeden sonra hafifler ki omuzdaki el ve misafir yuzleri net okunsun.
	const float MaxHurt = FMath::Lerp(0.65f, 0.24f, FMath::Clamp(PunishBeatTime / 0.55f, 0.f, 1.f));
	Hurt = FMath::Min(Hurt, MaxHurt);

	// Sonecek can mumu sonme anina kadar sertce cirpinir; kalan can mumlari belirgin parlar.
	if (ASofraCandle* Dying = PunishCandle.Get())
	{
		if (Dying->IsLit())
		{
			const float GutterFrac = FMath::Clamp(PunishBeatTime / FMath::Max(CandleDelay, 0.1f), 0.f, 1.f);
			const float Pulse = (0.10f + 0.62f * FMath::Abs(FMath::Sin(PunishBeatTime * 28.f) * FMath::Cos(PunishBeatTime * 15.3f))) * (1.f - 0.72f * GutterFrac);
			Dying->SetDim(Pulse);
		}
	}
	if (DarkPhase == 0)
	{
		for (ASofraCandle* Candle : Candles)
		{
			if (Candle && Candle->bLifeCandle && Candle->IsLit() && Candle != PunishCandle.Get())
			{
				Candle->SetDim(1.12f);
			}
		}
	}

	// Maskeli'nin soluk eldivenli eli sag alt koseden omza iner, bir an bastirir ve geri cekilir.
	if (Masked)
	{
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			float ReachFrac = 0.f;
			if (PunishBeatTime < 0.16f)
			{
				ReachFrac = 0.f;
			}
			else if (PunishBeatTime < 0.52f)
			{
				ReachFrac = (PunishBeatTime - 0.16f) / 0.36f;
			}
			else if (PunishBeatTime < 1.28f)
			{
				ReachFrac = 1.f;
			}
			else if (PunishBeatTime < 1.72f)
			{
				ReachFrac = 1.f - (PunishBeatTime - 1.28f) / 0.44f;
			}
			const float PressIn = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((PunishBeatTime - 0.54f) / 0.24f, 0.f, 1.f));
			const float PressOut = 1.f - FMath::SmoothStep(0.f, 1.f, FMath::Clamp((PunishBeatTime - 1.08f) / 0.20f, 0.f, 1.f));
			Masked->SetPunishShoulderHand(ReachFrac > 0.01f, Camera->GetCameraLocation(), Camera->GetCameraRotation(), ReachFrac, PressIn * PressOut);
		}
	}

	// ~1.15 sn bakistiktan sonra misafirler baslarini yavasca tekrar eger.
	if (!bPunishGuestsReleased && PunishBeatTime >= 1.15f)
	{
		bPunishGuestsReleased = true;
		for (ASofraGuest* Guest : Guests)
		{
			if (Guest) { Guest->SetStaring(false); }
		}
	}

	if (PunishBeatTime >= BeatLength)
	{
		EndPunishBeat();
	}
}

void ASofraDirector::EndPunishBeat()
{
	if (!bPunishBeatActive && !bPunishHudHidden)
	{
		return;
	}
	bPunishBeatActive = false;
	bPunishHudHidden = false;
	bPunishGuestsReleased = false;
	PunishBeatTime = 0.f;
	PunishCandle.Reset();
	if (Masked)
	{
		Masked->SetPunishShoulderHand(false, FVector::ZeroVector, FRotator::ZeroRotator, 0.f, 0.f);
	}
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetMotionBlurSuppressed(false);
		if (!bTakenBeatActive && !bEndMirrorActive && EyePhase != 1) { Pawn->SetSeatedBodyVisible(true); }
	}
	if (DarkPhase == 0)
	{
		for (ASofraCandle* Candle : Candles)
		{
			if (Candle && Candle->bLifeCandle && Candle->IsLit())
			{
				Candle->SetDim(1.f);
			}
		}
	}
}

void ASofraDirector::StartTakenBeat()
{
	++TakenCount;
	bTakenBeatActive = true;
	bTakenSkipping = false;
	bTakenDoorPlayed = false;
	TakenTime = 0.f;
	TakenSkipFade = 0.f;
	// Ilk yanmada en cok 3.5 sn (3.4 sn), sonrakilerde en cok 2.0 sn (1.9 sn).
	TakenDuration = (TakenCount <= 1) ? 3.4f : 1.9f;

	if (EyePhase == 1)
	{
		EndEyeContact(false);
	}
	bEyeHoldFace = false;

	ASofraPlayerPawn* Pawn = GetPawn();
	if (Pawn) { Pawn->SetSeatedBodyVisible(false); }
	const FTransform Seat = GetSeat();
	TakenStartRot = FRotator(-12.f, Seat.Rotator().Yaw, 0.f);
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		TakenStartRot = Camera->GetCameraRotation();
		TakenStartRot.Roll = 0.f;
	}

	// Tum misafirler ayni karede oyuncuya donup gozlerini diker; ipucu kollarini indirir.
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		Guest->ReleaseHands();
		Guest->SetBowing(false);
		Guest->SetFrozen(false);
		Guest->SetStaring(true);
		if (Pawn) { GlanceToward(Guest, Pawn); }
	}
	Hurt = 0.40f;
	Dread = 0.15f;
	DreadTarget = 0.15f;
	Fade = 0.f;
	FadeTarget = 0.f;
}

void ASofraDirector::TickTakenBeat(float DeltaSeconds)
{
	if (!bTakenBeatActive)
	{
		return;
	}

	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	TakenTime += Dt;

	// 0.8 sn sonrasi tus/tik ile erken gecis: kapi sesi ve hizli kararma.
	if (bTakenSkipping)
	{
		TakenSkipFade += Dt / 0.22f;
		Fade = FMath::Clamp(TakenSkipFade, 0.f, 1.f);
		FadeTarget = 1.f;
		Dread = 1.f;
		Hurt = 0.f;
		if (TakenSkipFade >= 1.f)
		{
			FinishTakenBeat();
		}
		return;
	}

	const float U = FMath::Clamp(TakenTime / FMath::Max(TakenDuration, 0.5f), 0.f, 1.f);
	const FTransform Seat = GetSeat();
	const FVector SeatEye = Seat.GetLocation();
	const FVector SeatFwd = Seat.GetRotation().GetForwardVector().GetSafeNormal2D();
	const FVector SeatRight = Seat.GetRotation().GetRightVector().GetSafeNormal2D();
	const float SeatYaw = Seat.Rotator().Yaw;

	// 1. Bakisi masaya ortala (U: 0..0.22), ardindan sandalyeyle geriye cekilip yukari egil (U: 0.42..0.88).
	const float CenterA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(U / 0.22f, 0.f, 1.f));
	const float DragA = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((U - 0.42f) / 0.46f, 0.f, 1.f));
	const float Shudder = (DragA > 0.02f && DragA < 0.98f) ? (0.45f * FMath::Sin(TakenTime * 28.f) * FMath::Sin(PI * DragA)) : 0.f;

	const FVector CamPos = SeatEye - SeatFwd * (170.f * DragA) + SeatRight * (6.f * DragA) + FVector(0.f, 0.f, 12.f * DragA + Shudder);
	const float StartYaw = SeatYaw + FMath::FindDeltaAngleDegrees(SeatYaw, TakenStartRot.Yaw);
	const float StartPitch = FMath::Clamp(FRotator::NormalizeAxis(TakenStartRot.Pitch), -45.f, 25.f);
	const float MidYaw = FMath::Lerp(StartYaw, SeatYaw, CenterA);
	const float MidPitch = FMath::Lerp(StartPitch, -11.f, CenterA);
	const float DragPitch = FMath::Lerp(MidPitch, 11.f, DragA);
	const float DragRoll = -3.2f * FMath::Sin(PI * DragA);
	const FRotator CamRot(DragPitch, MidYaw, DragRoll);
	const float CamFov = FMath::Lerp(85.f, 92.f, DragA);

	// Iki el gelmeden once oyuncunun masadaki elleri gizlenir.
	const bool bHidePlayerHands = (U >= 0.15f);
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->SetTakenCamera(CamPos, CamRot, CamFov, bHidePlayerHands);
	}

	// 2. Iki soluk el omuzlardan one iner (U: 0.16..0.40); ters baslik ve maske ustten yaklasir (U: 0.46..0.80).
	const float HandsA = FMath::Clamp((U - 0.16f) / 0.24f, 0.f, 1.f);
	const float MaskA = FMath::Clamp((U - 0.46f) / 0.34f, 0.f, 1.f);
	if (Masked)
	{
		Masked->SetTakenOverlay(HandsA > 0.01f || MaskA > 0.01f, CamPos, CamRot, HandsA, MaskA);
	}

	// 3. Ortam mumlari geriye cekilirken yavasca kisilir; kapi sesiyle soner ve karanlik kapanir.
	const float TableDim = FMath::Lerp(1.f, 0.38f, DragA);
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle && !Candle->bLifeCandle && Candle->IsLit())
		{
			Candle->SetDim(TableDim);
		}
	}

	Hurt = FMath::Lerp(0.40f, 0.0f, FMath::Clamp(U / 0.35f, 0.f, 1.f));
	Dread = FMath::Lerp(0.15f, 1.f, FMath::SmoothStep(0.f, 1.f, FMath::Clamp((U - 0.40f) / 0.48f, 0.f, 1.f)));
	DreadTarget = Dread;
	const float CloseFade = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((U - 0.76f) / 0.20f, 0.f, 1.f));
	Fade = CloseFade;
	FadeTarget = CloseFade;

	if (!bTakenDoorPlayed && U >= 0.86f)
	{
		bTakenDoorPlayed = true;
		if (DoorSound) { UGameplayStatics::PlaySound2D(this, DoorSound, 0.75f); }
		for (ASofraCandle* Candle : Candles)
		{
			if (Candle) { Candle->Extinguish(); }
		}
	}

	if (U >= 1.f)
	{
		FinishTakenBeat();
	}
}

void ASofraDirector::RequestSkipTakenBeat()
{
	if (!bTakenBeatActive || bTakenSkipping || TakenTime < 0.8f)
	{
		return;
	}
	bTakenSkipping = true;
	TakenSkipFade = Fade;
	if (!bTakenDoorPlayed)
	{
		bTakenDoorPlayed = true;
		if (DoorSound) { UGameplayStatics::PlaySound2D(this, DoorSound, 0.75f); }
		for (ASofraCandle* Candle : Candles)
		{
			if (Candle) { Candle->Extinguish(); }
		}
	}
	UE_LOG(LogSofra, Log, TEXT("Yanma sahnesi tusla gecildi (%.2f sn)."), TakenTime);
}

void ASofraDirector::FinishTakenBeat()
{
	if (!bTakenBeatActive)
	{
		return;
	}
	CleanupTakenBeat();
	Fade = 1.f;
	FadeTarget = 1.f;
	Dread = 0.f;
	DreadTarget = 0.f;
	Hurt = 0.f;
	// Ekran siyahken misafir baslarini serbest birak ki servis yeniden acilinca hepsi egik dursun.
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			Guest->SetStaring(false);
			Guest->SetBowing(false);
		}
	}
	// Mevcut kart ve servis yeniden baslamasi aynen isler.
	ShowCard(TEXT("yanma"), TEXT("Sofradan kald\u0131r\u0131ld\u0131n."), FString(), 2.2f, 0.1f);
	GetWorldTimerManager().SetTimer(FailTimer, this, &ASofraDirector::RestartAfterFail, 2.4f, false);
}

void ASofraDirector::CleanupTakenBeat()
{
	if (!bTakenBeatActive)
	{
		return;
	}
	bTakenBeatActive = false;
	bTakenSkipping = false;
	bTakenDoorPlayed = false;
	TakenTime = 0.f;
	TakenSkipFade = 0.f;
	if (Masked)
	{
		Masked->EndTakenOverlay();
	}
	if (ASofraPlayerPawn* Pawn = GetPawn())
	{
		Pawn->ClearTakenCamera(GetSeat());
		Pawn->SetSeatedBodyVisible(true);
	}
}

void ASofraDirector::TickPunishShotTest(float DeltaSeconds)
{
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	PunishShotClock += Dt;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);

	if (PunishShotStage == 0)
	{
		if (PunishShotClock >= 0.8f)
		{
			bIntro = false;
			Fade = 0.f;
			FadeTarget = 0.f;
			CardUntil = -1.f;
			CardAlpha = 0.f;
			bCardHeld = false;
			bControlsHintShown = true;
			bControlsHintActive = false;
			ControlsHintAlpha = 0.f;
			GetWorldTimerManager().ClearTimer(BellTimer);
			const FTransform Seat = GetSeat();
			if (ASofraPlayerPawn* Pawn = GetPawn())
			{
				Pawn->SitAt(Seat);
			}
			if (PC)
			{
				PC->SetControlRotation(FRotator(-14.f, Seat.Rotator().Yaw, 0.f));
			}
			PunishShotStage = 1;
			PunishShotClock = 0.f;
		}
		return;
	}

	if (PunishShotStage == 1)
	{
		if (PunishShotClock >= 0.4f)
		{
			// 1. ihlal (Job A): p1..p4 cekilir.
			ReportAction(ESofraAction::Eat, Item_Bread, FindItem(Item_Bread));
			PunishShotStage = 2;
			PunishShotClock = 0.f;
		}
		return;
	}

	if (PunishShotStage == 2)
	{
		const float BeatT = bPunishBeatActive ? PunishBeatTime : PunishShotClock;
		if (!(PunishShotMask & 1) && BeatT >= 0.08f)
		{
			PunishShotMask |= 1;
			TestShot(TEXT("p1_an.png"));
		}
		if (!(PunishShotMask & 2) && BeatT >= 0.38f)
		{
			PunishShotMask |= 2;
			TestShot(TEXT("p2_baslar_dondu.png"));
		}
		if (!(PunishShotMask & 4) && BeatT >= 0.78f)
		{
			PunishShotMask |= 4;
			TestShot(TEXT("p3_el_omuzda.png"));
		}
		if (!(PunishShotMask & 8) && BeatT >= 1.50f)
		{
			PunishShotMask |= 8;
			TestShot(TEXT("p4_can_sondu.png"));
		}
		// Ihlal suresi bitince 2. can kaybini tetikle.
		if (!bInViolation && PunishShotClock >= 2.0f)
		{
			ReportAction(ESofraAction::Eat, Item_Bread, FindItem(Item_Bread));
			PunishShotStage = 3;
			PunishShotClock = 0.f;
		}
		return;
	}

	if (PunishShotStage == 3)
	{
		// 2. ihlal bitince 3. (son) can kaybini tetikle -> YANDIN (Job B).
		if (!bInViolation && PunishShotClock >= 0.5f)
		{
			if (PC) { PC->SetControlRotation(FRotator(-12.f, GetSeat().Rotator().Yaw, 0.f)); }
			ReportAction(ESofraAction::Eat, Item_Bread, FindItem(Item_Bread));
			PunishShotStage = 4;
			PunishShotClock = 0.f;
		}
		return;
	}

	if (PunishShotStage == 4)
	{
		if (bTakenBeatActive)
		{
			const float U = TakenTime / FMath::Max(TakenDuration, 0.5f);
			if (!(PunishShotMask & 16) && U >= 0.12f)
			{
				PunishShotMask |= 16;
				TestShot(TEXT("y1_son_can.png"));
			}
			if (!(PunishShotMask & 32) && U >= 0.42f)
			{
				PunishShotMask |= 32;
				TestShot(TEXT("y2_eller.png"));
			}
			if (!(PunishShotMask & 64) && U >= 0.74f)
			{
				PunishShotMask |= 64;
				TestShot(TEXT("y3_geri_cekilme.png"));
			}
			if (!(PunishShotMask & 128) && U >= 0.92f)
			{
				PunishShotMask |= 128;
				TestShot(TEXT("y4_karanlik.png"));
			}
		}
		else if ((PunishShotMask & 128) && !bFailed)
		{
			// Servis yeniden basladi; baslik karti ve kararma acilinca y5_yeniden cek.
			PunishShotStage = 5;
			PunishShotClock = 0.f;
		}
		return;
	}

	if (PunishShotStage == 5)
	{
		if (!(PunishShotMask & 256) && Fade < 0.05f && CardAlpha < 0.05f && PunishShotClock >= 0.4f)
		{
			PunishShotMask |= 256;
			TestShot(TEXT("y5_yeniden.png"));
			PunishShotClock = 0.f;
		}
		if ((PunishShotMask & 256) && PunishShotClock >= 0.5f)
		{
			bPunishShotTest = false;
			UE_LOG(LogSofra, Log, TEXT("TEST CEZA BITTI (mask=0x%X, kalan can=%d)"), PunishShotMask, GetCandlesLeft());
			FPlatformMisc::RequestExit(false);
		}
	}
}

void ASofraDirector::TickGestureShotTest(float DeltaSeconds)
{
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	GestureShotClock += Dt;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ASofraPlayerPawn* Pawn = GetPawn();
	ASofraGuest* Elder = FindElder();

	auto NextStage = [this](int32 Stage)
	{
		GestureShotStage = Stage;
		GestureShotClock = 0.f;
		bGestureShotFired = false;
	};

	if (GestureShotStage == 0)
	{
		if (GestureShotClock >= 0.8f)
		{
			bIntro = false;
			Fade = 0.f;
			FadeTarget = 0.f;
			CardUntil = -1.f;
			CardAlpha = 0.f;
			bCardHeld = false;
			bControlsHintShown = true;
			bControlsHintActive = false;
			ControlsHintAlpha = 0.f;
			GetWorldTimerManager().ClearTimer(BellTimer);
			const FTransform Seat = GetSeat();
			if (Pawn) { Pawn->SitAt(Seat); }
			if (PC) { PC->SetControlRotation(FRotator(-8.f, Seat.Rotator().Yaw, 0.f)); }
			for (ASofraGuest* Guest : Guests)
			{
				if (!Guest) { continue; }
				Guest->SetEating(false);
				Guest->SetBowing(false);
				Guest->SetStaring(false);
				Guest->SetFrozen(false);
				Guest->ReleaseHands();
				Guest->SetWatchTarget(nullptr);
			}
			NextStage(1);
		}
		return;
	}

	if (GestureShotStage == 1)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			for (ASofraGuest* Guest : Guests) { if (Guest) { Guest->PlayGesture(ESofraGesture::RaiseLeft, 1.0f); } }
		}
		if (GestureShotClock >= 0.50f)
		{
			GestureShotMask |= (1 << 0);
			TestShot(TEXT("g1_sol.png"));
			NextStage(2);
		}
		return;
	}

	if (GestureShotStage == 2)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			for (ASofraGuest* Guest : Guests) { if (Guest) { Guest->PlayGesture(ESofraGesture::RaiseRight, 1.0f); } }
		}
		if (GestureShotClock >= 0.55f)
		{
			GestureShotMask |= (1 << 1);
			TestShot(TEXT("g2_sag.png"));
			NextStage(3);
		}
		return;
	}

	if (GestureShotStage == 3)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			for (ASofraGuest* Guest : Guests) { if (Guest) { Guest->PlayGesture(ESofraGesture::BothOnTable, 1.0f); } }
		}
		if (GestureShotClock >= 0.55f)
		{
			GestureShotMask |= (1 << 2);
			TestShot(TEXT("g3_iki_el.png"));
			NextStage(4);
		}
		return;
	}

	if (GestureShotStage == 4)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			for (ASofraGuest* Guest : Guests) { if (Guest) { Guest->PlayGesture(ESofraGesture::Bow, 1.0f); } }
		}
		if (GestureShotClock >= 0.60f)
		{
			GestureShotMask |= (1 << 3);
			TestShot(TEXT("g4_bas.png"));
			NextStage(5);
		}
		return;
	}

	if (GestureShotStage == 5)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			for (ASofraGuest* Guest : Guests)
			{
				if (!Guest) { continue; }
				Guest->PlayGesture(ESofraGesture::None, 0.f);
				if (Guest->bElder)
				{
					Guest->SetFrozen(false);
					Guest->SetBowing(true);
				}
				else
				{
					Guest->SetFrozen(true);
				}
			}
			if (Masked) { Masked->SetBehindElder(true, Elder); }
		}
		if (GestureShotClock >= 0.85f)
		{
			GestureShotMask |= (1 << 4);
			TestShot(TEXT("g5_maskeli_arkada.png"));
			NextStage(6);
		}
		return;
	}

	if (GestureShotStage == 6)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			if (Masked) { Masked->PlayGesture(ESofraGesture::RaiseLeft, 1.0f); }
		}
		if (GestureShotClock >= 0.45f)
		{
			GestureShotMask |= (1 << 5);
			TestShot(TEXT("g6_maskeli_sol.png"));
			NextStage(7);
		}
		return;
	}

	if (GestureShotStage == 7)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			if (Masked) { Masked->PlayGesture(ESofraGesture::BothOnTable, 1.0f); }
		}
		if (GestureShotClock >= 0.50f)
		{
			GestureShotMask |= (1 << 6);
			TestShot(TEXT("g7_maskeli_iki_el.png"));
			NextStage(8);
		}
		return;
	}

	if (GestureShotStage == 8)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			if (Masked) { Masked->SetBehindElder(false); }
			for (ASofraGuest* Guest : Guests)
			{
				if (!Guest) { continue; }
				Guest->SetFrozen(false);
				Guest->SetBowing(false);
			}
			if (PC) { PC->SetControlRotation(FRotator(-8.f, GetSeat().Rotator().Yaw, 0.f)); }
			if (Pawn) { Pawn->PlayHandGesture(ESofraGesture::RaiseLeft, 1.2f); }
		}
		if (GestureShotClock >= 0.75f)
		{
			GestureShotMask |= (1 << 7);
			TestShot(TEXT("g8_oyuncu_sol.png"));
			NextStage(9);
		}
		return;
	}

	if (GestureShotStage == 9)
	{
		if (!bGestureShotFired)
		{
			bGestureShotFired = true;
			if (Pawn) { Pawn->PlayHandGesture(ESofraGesture::BothOnTable, 1.0f); }
		}
		if (GestureShotClock >= 0.50f)
		{
			GestureShotMask |= (1 << 8);
			TestShot(TEXT("g9_oyuncu_iki_el.png"));
			NextStage(10);
		}
		return;
	}

	if (GestureShotStage == 10)
	{
		if (!bGestureShotFired && GestureShotClock >= 0.35f)
		{
			bGestureShotFired = true;
			if (Pawn) { Pawn->PlayHandGesture(ESofraGesture::None, 0.f); }
			for (ASofraGuest* Guest : Guests) { if (Guest) { Guest->PlayTableTap(true, false); } }
			GestureShotClock = 0.f;
		}
		if (bGestureShotFired && GestureShotClock >= 0.100f)
		{
			GestureShotMask |= (1 << 9);
			TestShot(TEXT("r1_zayif.png"));
			NextStage(11);
		}
		return;
	}

	if (GestureShotStage == 11)
	{
		if (!bGestureShotFired && GestureShotClock >= 0.35f)
		{
			bGestureShotFired = true;
			for (ASofraGuest* Guest : Guests) { if (Guest) { Guest->PlayTableTap(false, true); } }
			GestureShotClock = 0.f;
		}
		if (bGestureShotFired && GestureShotClock >= 0.150f)
		{
			GestureShotMask |= (1 << 10);
			TestShot(TEXT("r2_guclu.png"));
			NextStage(12);
		}
		return;
	}

	if (GestureShotStage == 12)
	{
		if (!bGestureShotFired && GestureShotClock >= 0.45f)
		{
			bGestureShotFired = true;
			if (Elder) { Elder->SetSilenceHand(true); }
			GestureShotClock = 0.f;
		}
		if (bGestureShotFired && GestureShotClock >= 0.45f)
		{
			GestureShotMask |= (1 << 11);
			TestShot(TEXT("r3_sus.png"));
			if (Elder) { Elder->SetSilenceHand(false); }
			NextStage(13);
		}
		return;
	}

	if (GestureShotStage == 13)
	{
		if (!bGestureShotFired && GestureShotClock >= 0.45f)
		{
			bGestureShotFired = true;
			if (Pawn) { Pawn->PlayHandTap(false, true); }
			GestureShotClock = 0.f;
		}
		if (bGestureShotFired && GestureShotClock >= 0.140f)
		{
			GestureShotMask |= (1 << 12);
			TestShot(TEXT("r4_oyuncu_vurus.png"));
			NextStage(14);
		}
		return;
	}

	if (GestureShotStage == 14 && GestureShotClock >= 0.35f)
	{
		bGestureShotTest = false;
		UE_LOG(LogSofra, Log, TEXT("TEST JEST BITTI (mask=0x%X)"), GestureShotMask);
		FPlatformMisc::RequestExit(false);
	}
}

void ASofraDirector::TickBodyShotTest(float DeltaSeconds)
{
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	BodyShotClock += Dt;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ASofraPlayerPawn* Pawn = GetPawn();
	const FTransform Seat = GetSeat();
	const float SeatYaw = Seat.Rotator().Yaw;

	auto ClearUi = [this]()
	{
		bIntro = false;
		Fade = 0.f;
		FadeTarget = 0.f;
		CardUntil = -1.f;
		CardAlpha = 0.f;
		bCardHeld = false;
		bControlsHintShown = true;
		bControlsHintActive = false;
		ControlsHintAlpha = 0.f;
		GetWorldTimerManager().ClearTimer(BellTimer);
	};

	auto NextStage = [this](int32 Stage)
	{
		BodyShotStage = Stage;
		BodyShotClock = 0.f;
		bBodyShotFired = false;
	};

	if (BodyShotStage == 0)
	{
		if (BodyShotClock >= 0.8f)
		{
			ClearUi();
			if (Pawn)
			{
				Pawn->SitAt(Seat);
				Pawn->MinPitch = -80.f;
			}
			if (PC) { PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f)); }
			for (ASofraGuest* Guest : Guests)
			{
				if (!Guest) { continue; }
				Guest->SetEating(false);
				Guest->SetBowing(false);
				Guest->SetStaring(false);
				Guest->SetFrozen(false);
				Guest->ReleaseHands();
				Guest->SetWatchTarget(nullptr);
			}
			NextStage(1);
		}
		return;
	}

	struct FLookShot { float Pitch; float RelYaw; const TCHAR* File; int32 Bit; };
	static const FLookShot LookShots[] = {
		{  -8.f,   0.f, TEXT("b1_duz.png"),       0 },
		{ -30.f,   0.f, TEXT("b2_asagi30.png"),   1 },
		{ -60.f,   0.f, TEXT("b3_asagi60.png"),   2 },
		{ -80.f,   0.f, TEXT("b4_tam_asagi.png"), 3 },
		{ -55.f, -42.f, TEXT("b5_asagi_sol.png"), 4 },
		{ -55.f,  42.f, TEXT("b6_asagi_sag.png"), 5 },
	};
	if (BodyShotStage >= 1 && BodyShotStage <= 6)
	{
		const FLookShot& Shot = LookShots[BodyShotStage - 1];
		if (!bBodyShotFired)
		{
			bBodyShotFired = true;
			if (Pawn) { Pawn->MinPitch = -80.f; }
			if (PC) { PC->SetControlRotation(FRotator(Shot.Pitch, SeatYaw + Shot.RelYaw, 0.f)); }
		}
		if (BodyShotClock >= 0.45f)
		{
			BodyShotMask |= (1 << Shot.Bit);
			TestShot(Shot.File);
			NextStage(BodyShotStage + 1);
		}
		return;
	}

	if (BodyShotStage == 7)
	{
		if (!bBodyShotFired)
		{
			bBodyShotFired = true;
			JumpToService(ESofraService::Soup);
			SetFlag(TEXT("BellRung"));
			SetFlag(TEXT("ElderDrank"));
			ClearUi();
			if (Pawn) { Pawn->MinPitch = -80.f; }
			if (PC) { PC->SetControlRotation(FRotator(-40.f, SeatYaw, 0.f)); }
		}
		if (Pawn && BodyShotClock >= 0.10f)
		{
			// Corba kasigi agza yaklasirken (40 derece asagi bakista kol ve kasik net gorunur).
			Pawn->SetBiteHand(false, true, Seat.TransformPosition(FVector(36.f, 11.f, -26.f)), true);
		}
		if (BodyShotClock >= 0.70f)
		{
			BodyShotMask |= (1 << 6);
			TestShot(TEXT("b7_corba_kasik.png"));
			NextStage(8);
		}
		return;
	}

	if (BodyShotStage == 8)
	{
		if (!bBodyShotFired)
		{
			bBodyShotFired = true;
			JumpToService(ESofraService::Bread);
			SetFlag(TEXT("BellRung"));
			ClearUi();
			if (Pawn) { Pawn->MinPitch = -80.f; }
			if (PC) { PC->SetControlRotation(FRotator(-40.f, SeatYaw, 0.f)); }
		}
		if (Pawn && BodyShotClock >= 0.10f)
		{
			// Ekmek eli agza yaklasirken (40 derece asagi bakista el ve govde temassizligi net gorunur).
			Pawn->SetBiteHand(false, true, Seat.TransformPosition(FVector(36.f, 11.f, -26.f)), true);
		}
		if (BodyShotClock >= 0.70f)
		{
			BodyShotMask |= (1 << 7);
			TestShot(TEXT("b8_ekmek_agiz.png"));
			NextStage(9);
		}
		return;
	}

	if (BodyShotStage == 9)
	{
		if (!bBodyShotFired)
		{
			bBodyShotFired = true;
			if (Pawn)
			{
				Pawn->SetBiteHand(false, false, FVector::ZeroVector, false);
				Pawn->MinPitch = -80.f;
				Pawn->PlayHandGesture(ESofraGesture::BothOnTable, 5.0f);
			}
			if (PC) { PC->SetControlRotation(FRotator(-40.f, SeatYaw, 0.f)); }
		}
		if (BodyShotClock >= 0.60f)
		{
			BodyShotMask |= (1 << 8);
			TestShot(TEXT("b9_jest_iki_el.png"));
			NextStage(10);
		}
		return;
	}

	if (BodyShotStage == 10 && BodyShotClock >= 0.35f)
	{
		bBodyShotTest = false;
		UE_LOG(LogSofra, Log, TEXT("TEST GOVDE BITTI (mask=0x%X)"), BodyShotMask);
		FPlatformMisc::RequestExit(false);
	}
}
