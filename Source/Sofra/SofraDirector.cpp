#include "SofraDirector.h"
#include "SofraCandle.h"
#include "SofraGuest.h"
#include "SofraInteractable.h"
#include "SofraMasked.h"
#include "SofraPlayerPawn.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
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
	const FName Rule_LookedAtMasked(TEXT("LookedAtMasked"));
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
	const FName Rule_Drank(TEXT("DrankFromGoblet"));
	const FName Rule_DidNotPour(TEXT("DidNotPour"));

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
		default: return TEXT("bitti");
		}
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
}

ASofraDirector::ASofraDirector()
{
	PrimaryActorTick.bCanEverTick = true;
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
	DrinkRule.InactiveWhenFlag = Flag_BellRung;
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
	if (!HeartbeatSound) { HeartbeatSound = LoadPlaceholderSound(TEXT("S_Heartbeat_Loop")); }

	// Ayak sesi maskelinin oldugu yerden gelir: yaklastikca yukselir, saga sola kayar.
	StepAttenuation = NewObject<USoundAttenuation>(this);
	StepAttenuation->Attenuation.bAttenuate = true;
	StepAttenuation->Attenuation.bSpatialize = true;
	StepAttenuation->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	StepAttenuation->Attenuation.AttenuationShapeExtents = FVector(140.f);
	StepAttenuation->Attenuation.FalloffDistance = 1500.f;

	if (ASofraPlayerPawn* Pawn = Cast<ASofraPlayerPawn>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Pawn->SitAt(PlayerSeat ? PlayerSeat->GetActorTransform() : SeatTransform);
	}

	UE_LOG(LogSofra, Log, TEXT("Sofra kuruldu: %d misafir, %d mum (%d can), %d nesne, maskeli=%s"), Guests.Num(), Candles.Num(), GetCandlesLeft(), Interactables.Num(), Masked ? TEXT("var") : TEXT("yok"));
	UE_LOG(LogSofra, Log, TEXT("Sesler: muzik=%s can=%s mum=%s adim=%s kalp=%s; servis nesnesi=%d"), *GetNameSafe(MusicLoop), *GetNameSafe(BellSound), *GetNameSafe(SnuffSound), *GetNameSafe(FootstepSound), *GetNameSafe(HeartbeatSound), ServiceProps.Num());

	const bool bShotTest = FParse::Param(FCommandLine::Get(), TEXT("SofraShot"));
	const bool bFlowTest = FParse::Param(FCommandLine::Get(), TEXT("SofraFlow"));
	if (bShotTest)
	{
		// Test boyunca can calmasin ki ihlal ve yanma denenebilsin.
		BellTime = 600.f;
	}

	// -SofraService=2 gibi bir arguman dogrudan o servisten baslatir (1 ekmek, 2 corba, 3 maskeli, 4 tuz, 5 kadeh).
	Service = StartingService;
	int32 ServiceIndex = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("SofraService="), ServiceIndex))
	{
		Service = static_cast<ESofraService>(FMath::Clamp(ServiceIndex - 1, 0, static_cast<int32>(ESofraService::Goblet)));
	}

	StartService(true);

	if (bShotTest)
	{
		RunShotTest();
	}
	else if (bFlowTest)
	{
		// Tuzdan ya da kadehten baslatilan testte can tam oldugu icin once bilerek yanlis yapilir.
		bTestWrong = Service >= ESofraService::Salt;
		TestStep = Service == ESofraService::Goblet ? 23 : (Service == ESofraService::Salt ? 15 : 0);
		TestStepTime = GetWorld()->GetTimeSeconds();
		GetWorldTimerManager().SetTimer(TestTimer, this, &ASofraDirector::TickFlowTest, 0.1f, true);
	}
}

void ASofraDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickMoves(DeltaSeconds);

	// Elde tutulan nesne bakisin sag altinda durur.
	if (ASofraInteractable* Item = Held.Get())
	{
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FRotator View = Camera->GetCameraRotation();
			const FRotationMatrix Axes(View);
			const FVector Want = Camera->GetCameraLocation() + Axes.GetUnitAxis(EAxis::X) * 42.f + Axes.GetUnitAxis(EAxis::Y) * 15.f - Axes.GetUnitAxis(EAxis::Z) * 13.f;
			Item->SetActorLocationAndRotation(FMath::VInterpTo(Item->GetActorLocation(), Want, DeltaSeconds, 18.f), FRotator(0.f, View.Yaw, 0.f));
		}
	}

	if (Service == ESofraService::Masked)
	{
		TickMasked(DeltaSeconds);
	}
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
	LookTime = 0.f;
	Flags.Reset();
	WarningGuest.Reset();

	FTimerManager& Timers = GetWorldTimerManager();
	for (FTimerHandle* Handle : { &BellTimer, &CandleTimer, &StareTimer, &WarningTimer, &FailTimer, &ElderTimer, &FollowTimer, &AdvanceTimer, &MaskedTimer, &DemoTimer, &SeqTimer, &DutyTimer })
	{
		Timers.ClearTimer(*Handle);
	}
	DemoGuest.Reset();
	StopHeartbeat();
	ResetProps();

	// Can mumlari sadece bastan baslarken yanar; ortam mumlari her serviste.
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle && (bRelight || !Candle->bLifeCandle)) { Candle->Relight(); }
	}
	ResetCandleDim();
	ApplyServiceProps();

	// Her servisin yemegi masaya baska dokulur: ekmek kirintisi, corba damlasi, et parcasi.
	FLinearColor SpillColor(0.3f, 0.08f, 0.05f);
	bool bSpillDrops = false;
	switch (Service)
	{
	case ESofraService::Bread: SpillColor = FLinearColor(0.42f, 0.24f, 0.09f); break;
	case ESofraService::Soup: SpillColor = FLinearColor(0.38f, 0.12f, 0.03f); bSpillDrops = true; break;
	case ESofraService::Goblet: SpillColor = FLinearColor(0.2f, 0.01f, 0.03f); bSpillDrops = true; break;
	default: break;
	}
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			Guest->SetStaring(false);
			Guest->SetEating(false);
			Guest->SetBowing(false);
			Guest->SetWatchTarget(nullptr);
			Guest->ClearSpill();
			Guest->SetSpillStyle(SpillColor, bSpillDrops);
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

	SetMusicPitch(1.f);
	StartMusic();

	switch (Service)
	{
	case ESofraService::Bread:
		Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, BellTime, false);
		break;
	case ESofraService::Soup:
		Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, SoupBellTime, false);
		Timers.SetTimer(DemoTimer, this, &ASofraDirector::SoupDemoReach, SoupDemoTime, false);
		Timers.SetTimer(ElderTimer, this, &ASofraDirector::ElderBegins, ElderTime, false);
		break;
	case ESofraService::Masked:
		Timers.SetTimer(MaskedTimer, this, &ASofraDirector::GuestsBow, MaskedBowTime, false);
		break;
	case ESofraService::Salt:
	{
		// Tuzluk oyuncunun sagindaki misafirden baslar, masayi hep ayni yone dolasip soldan oyuncuya gelir.
		ASofraInteractable* Salt = FindItem(Item_Salt);
		SaltIndex = 0;
		if (!Salt || Seating.Num() == 0)
		{
			UE_LOG(LogSofra, Warning, TEXT("Haritada tuzluk ya da misafir yok: servis atlaniyor."));
			CompleteService();
			break;
		}
		Salt->SetActorLocation(GuestTableSpot(Seating[0].Get()));
		for (ASofraGuest* Guest : Guests)
		{
			if (Guest) { Guest->SetEating(true); }
		}
		Timers.SetTimer(SeqTimer, this, &ASofraDirector::SaltHop, SaltStartTime, false);
		break;
	}
	case ESofraService::Goblet:
		if (!FindItem(Item_Goblet))
		{
			UE_LOG(LogSofra, Warning, TEXT("Haritada kadeh yok: servis atlaniyor."));
			CompleteService();
			break;
		}
		// Can calinca kadehler kalkar (RingBell -> ToastRaise).
		Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, ToastTime, false);
		break;
	default:
		// GECICI: final yazilana kadar yemek burada biter ve bastan baslar.
		for (ASofraGuest* Guest : Guests)
		{
			if (Guest) { Guest->SetEating(true); }
		}
		Timers.SetTimer(AdvanceTimer, this, &ASofraDirector::RestartMeal, 8.f, false);
		break;
	}

	UE_LOG(LogSofra, Log, TEXT("Servis basladi: %s (kalan can: %d)"), ServiceName(Service), GetCandlesLeft());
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

void ASofraDirector::JumpToService(ESofraService NewService)
{
	Service = NewService;
	StartService(true);
}

void ASofraDirector::CompleteService()
{
	if (bServiceDone)
	{
		return;
	}
	bServiceDone = true;
	StopWarning();
	UE_LOG(LogSofra, Log, TEXT("Servis tamam: %s"), ServiceName(Service));
	GetWorldTimerManager().SetTimer(AdvanceTimer, this, &ASofraDirector::AdvanceService, AdvanceDelay, false);
}

void ASofraDirector::AdvanceService()
{
	if (Service != ESofraService::Done)
	{
		Service = static_cast<ESofraService>(static_cast<uint8>(Service) + 1);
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

	if (Service == ESofraService::Goblet)
	{
		StopWarning();
		ToastRaise();
		return;
	}

	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		if (Service == ESofraService::Soup)
		{
			// Kimse baslamaz: herkes yasliya doner ve bekler.
			if (Guest != Elder) { Guest->SetWatchTarget(Elder); }
		}
		else
		{
			Guest->SetEating(true);
		}
	}
	if (Service != ESofraService::Soup)
	{
		// Corbada can calsa da kase hala yasak: yandaki bakmaya devam etsin.
		StopWarning();
	}
	UE_LOG(LogSofra, Log, TEXT("Can caldi (%s)."), ServiceName(Service));
}

void ASofraDirector::ElderBegins()
{
	SetFlag(Flag_ElderDrank);
	if (ASofraGuest* Elder = FindElder())
	{
		Elder->SetEating(true);
	}
	StopWarning();
	GetWorldTimerManager().SetTimer(FollowTimer, this, &ASofraDirector::GuestsFollowElder, 1.5f, false);
	UE_LOG(LogSofra, Log, TEXT("Yasli ilk kasigi aldi: artik icilebilir."));
}

void ASofraDirector::GuestsFollowElder()
{
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			Guest->SetWatchTarget(nullptr);
			Guest->SetBowing(false);
			Guest->SetEating(true);
		}
	}
}

// Corbada kurali once bir misafir bozar: oyuncu ne olacagini baskasinin basina gelirken gorur.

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
	Guest->SetEating(true);
	GetWorldTimerManager().SetTimer(DemoTimer, this, &ASofraDirector::SoupDemoCaught, 1.1f, false);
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

	// Herkes (yasli dahil) ona doner; o basini egip donup kalir.
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest && Guest != Offender) { Guest->SetWatchTarget(Offender, 6.f); }
	}
	Offender->SetEating(false);
	Offender->SetBowing(true);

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

void ASofraDirector::GuestsBow()
{
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetBowing(true); }
	}
	// Muzik agirlasir: bir sey geliyor.
	SetMusicPitch(0.72f);
	GetWorldTimerManager().SetTimer(MaskedTimer, this, &ASofraDirector::MaskedEnters, MaskedEnterDelay, false);
	UE_LOG(LogSofra, Log, TEXT("Misafirler basini egdi."));
}

void ASofraDirector::MaskedEnters()
{
	if (!Masked)
	{
		// Haritada maskeli yoksa servis takilmasin.
		UE_LOG(LogSofra, Warning, TEXT("Haritada maskeli yok: servis atlaniyor."));
		CompleteService();
		return;
	}
	Masked->BeginWalk();
	StepTime = 0.f;
	StartHeartbeat();
	UE_LOG(LogSofra, Log, TEXT("Maskeli iceri girdi."));
}

void ASofraDirector::TickMasked(float DeltaSeconds)
{
	if (!Masked || bFailed || bServiceDone)
	{
		return;
	}

	if (Masked->IsFinished())
	{
		for (ASofraGuest* Guest : Guests)
		{
			if (Guest) { Guest->SetBowing(false); }
		}
		SetMusicPitch(1.f);
		StopHeartbeat();
		ResetCandleDim();
		UE_LOG(LogSofra, Log, TEXT("Maskeli cikti."));
		CompleteService();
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
	const FVector ToMasked = Masked->GetGazePoint() - Camera->GetCameraLocation();
	const float Dot = FVector::DotProduct(Camera->GetCameraRotation().Vector(), ToMasked.GetSafeNormal());
	const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.f, 1.f)));

	// Gectigi yerde mumlar kisilir: karanlik onunla birlikte masayi dolasir.
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle)
		{
			Candle->SetDim(FMath::Clamp(FVector::Dist2D(Candle->GetActorLocation(), MaskedLocation) / CandleDimRadius, 0.12f, 1.f));
		}
	}

	// Kalp atisi: yaklastikca ve bakis ona kaydikca hizlanir, yukselir. Tabaga bakinca yatisir.
	if (HeartComponent)
	{
		const float Near = FMath::Clamp(1.f - ToMasked.Size2D() / 750.f, 0.f, 1.f);
		const float Gaze = FMath::Clamp(1.f - (Angle - LookConeDegrees) / 50.f, 0.f, 1.f);
		const float Fear = FMath::Max(Near, Gaze);
		HeartComponent->SetVolumeMultiplier(0.15f + 0.85f * Fear);
		HeartComponent->SetPitchMultiplier(1.f + 0.45f * Fear);
	}

	if (FootstepSound && Masked->IsMoving())
	{
		StepTime -= DeltaSeconds;
		if (StepTime <= 0.f)
		{
			StepTime = StepInterval;
			UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, MaskedLocation, FRotator::ZeroRotator, 1.f, FMath::FRandRange(0.9f, 1.08f), 0.f, StepAttenuation);
		}
	}

	if (bInViolation)
	{
		return;
	}

	if (Angle < LookConeDegrees)
	{
		LookTime += DeltaSeconds;
		if (LookTime >= LookGrace)
		{
			TriggerViolation(Rule_LookedAtMasked);
			return;
		}
	}
	else
	{
		// Negatif deger ihlal sonrasi taninan nefes payidir; sifira dogru erir.
		LookTime = LookTime < 0.f ? FMath::Min(0.f, LookTime + DeltaSeconds) : 0.f;
	}

	// Bakis yaklasinca yandaki misafir uyarir.
	const bool bWarn = Angle < WarnConeDegrees;
	if (bWarn && !WarningGuest.IsValid())
	{
		StartWarning();
	}
	else if (!bWarn && WarningGuest.IsValid())
	{
		StopWarning();
	}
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
	if (Item && Item->Service == Service && !bServiceDone)
	{
		Item->Consume();
		UE_LOG(LogSofra, Log, TEXT("Serbest eylem: %s"), *Target.ToString());
		CompleteService();
	}
}

void ASofraDirector::TriggerViolation(FName RuleId)
{
	bInViolation = true;
	StopWarning();
	StopMusic();

	// Elindeki nesne masaya doner: tuzluk uzatildigi yere, kadeh kendi yerine.
	if (const ASofraInteractable* Item = Held.Get())
	{
		DropHeld(Item->ItemId == Item_Salt ? SaltOfferSpot : HomeLocation(Item));
	}

	// Herkes basini kaldirip oyuncuya sinirli bakar (SofraGuest: AngryRaiseTime + AngryTurnTime, mumdan once).
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetAngry(true); }
	}
	if (Masked && Masked->IsWalking())
	{
		// Maskeli de durur ve oyuncuya doner.
		Masked->SetHalted(true);
	}

	FTimerManager& Timers = GetWorldTimerManager();
	Timers.SetTimer(CandleTimer, this, &ASofraDirector::SnuffNextCandle, CandleDelay, false);
	Timers.SetTimer(StareTimer, this, &ASofraDirector::EndViolation, StareDuration, false);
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
	// Maskeliden gozunu cekebilmesi icin kisa bir nefes payi.
	LookTime = -1.5f;
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetStaring(false); }
	}
	if (Masked)
	{
		Masked->SetHalted(false);
	}
	StartMusic();
}

void ASofraDirector::Fail()
{
	bFailed = true;
	FTimerManager& Timers = GetWorldTimerManager();
	for (FTimerHandle* Handle : { &BellTimer, &StareTimer, &ElderTimer, &FollowTimer, &AdvanceTimer, &MaskedTimer, &DemoTimer, &SeqTimer, &DutyTimer })
	{
		Timers.ClearTimer(*Handle);
	}
	StopHeartbeat();

	// Butun isiklar soner, misafirler bakmaya devam eder.
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle) { Candle->Extinguish(); }
	}
	UE_LOG(LogSofra, Log, TEXT("YANDIN: %s servisi bastan baslayacak."), ServiceName(Service));
	Timers.SetTimer(FailTimer, this, &ASofraDirector::RestartAfterFail, 3.f, false);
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
			if (!Prop || !Prop->ActorHasTag(Tag_Goblet)) { continue; }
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
	if (bFailed || bInViolation)
	{
		return;
	}
	if (Held.IsValid())
	{
		UseHeld();
		return;
	}
	if (Focus)
	{
		ReportAction(Focus->Action, Focus->ItemId, Focus);
	}
}

void ASofraDirector::PickUp(ASofraInteractable* Item)
{
	Moves.RemoveAll([Item](const FPropMove& Move) { return Move.Actor == Item; });
	// Elde iken bakis taramasini kesmesin.
	Item->SetActorEnableCollision(false);
	Held = Item;
	HeldSince = GetWorld()->GetTimeSeconds();
	StopWarning();
	if (Item->ItemId == Item_Salt)
	{
		// Elde bekletmek de reddetmek sayilir.
		GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, SaltPatience, false);
	}
	UE_LOG(LogSofra, Log, TEXT("Ele alindi: %s"), *Item->ItemId.ToString());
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
			TriggerViolation(Rule_SaltWrongWay);
			return;
		}
		if (Yaw < SideAimDegrees)
		{
			// Ne saga ne sola bakiyor: bir sey olmaz.
			return;
		}
		ASofraGuest* Right = Seating.Num() > 0 ? Seating[0].Get() : nullptr;
		DropHeld(GuestTableSpot(Right));
		GetWorldTimerManager().ClearTimer(DutyTimer);
		for (ASofraGuest* Guest : Guests)
		{
			if (Guest) { Guest->SetWatchTarget(nullptr); }
		}
		UE_LOG(LogSofra, Log, TEXT("Tuzluk saga gecirildi."));
		CompleteService();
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
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			const FRotator View = Camera->GetCameraRotation();
			const FVector Tip = Camera->GetCameraLocation() + View.Vector() * 46.f - FVector(0.f, 0.f, 14.f);
			MoveProp(Item, Tip, FRotator(0.f, View.Yaw, 115.f), 0.35f);
		}
		const FTransform* HomeTransform = Home.Find(Item);
		MoveProp(Item, HomeLocation(Item), HomeTransform ? HomeTransform->Rotator() : FRotator::ZeroRotator, 0.5f, 1.5f);
		GetWorldTimerManager().ClearTimer(DutyTimer);
		for (ASofraGuest* Guest : Guests)
		{
			if (Guest) { Guest->SetWatchTarget(nullptr); }
		}
		UE_LOG(LogSofra, Log, TEXT("Kadeh yere dokuldu."));
		CompleteService();
	}
}

void ASofraDirector::SaltHop()
{
	ASofraInteractable* Salt = FindItem(Item_Salt);
	if (!Salt || bFailed || bServiceDone || !Seating.IsValidIndex(SaltIndex))
	{
		return;
	}
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetWatchTarget(nullptr); }
	}
	ASofraGuest* From = Seating[SaltIndex].Get();
	const FRotator Upright = Salt->GetActorRotation();

	if (Seating.IsValidIndex(SaltIndex + 1))
	{
		// Bir sonraki misafire: veren alana, alan verene bakar.
		ASofraGuest* To = Seating[SaltIndex + 1].Get();
		MoveProp(Salt, GuestTableSpot(To), Upright, 0.7f);
		if (From && To)
		{
			From->SetWatchTarget(To, 5.f);
			To->SetWatchTarget(From, 5.f);
		}
		++SaltIndex;
		GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::SaltHop, SaltHopInterval, false);
		return;
	}

	// Son misafir (oyuncunun solundaki) tuzlugu oyuncuya uzatir ve ona bakarak bekler.
	MoveProp(Salt, SaltOfferSpot, Upright, 0.8f);
	if (From)
	{
		From->SetWatchTarget(UGameplayStatics::GetPlayerPawn(this, 0), 5.f, 0.f);
	}
	SetFlag(Flag_SaltOffered);
	GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, SaltPatience, false);
	UE_LOG(LogSofra, Log, TEXT("Tuzluk oyuncuya uzatildi."));
}

void ASofraDirector::DutyTimeout()
{
	// Yapilmasi gereken yapilmadi: uzatilan tuzluk alinmadi/gecirilmedi ya da kadeh dokulmedi.
	if (bFailed || bServiceDone)
	{
		return;
	}
	const bool bSalt = Service == ESofraService::Salt;
	GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, (bSalt ? SaltPatience : ToastPatience) + StareDuration, false);
	if (!bInViolation)
	{
		TriggerViolation(bSalt ? Rule_SaltRefused : Rule_DidNotPour);
	}
}

void ASofraDirector::ToastRaise()
{
	// Yasli kadehini kaldirir, digerleri hemen ardindan. Kimse icmez.
	ASofraGuest* Elder = FindElder();
	for (ASofraGuest* Guest : Guests)
	{
		if (!Guest) { continue; }
		if (AActor* Goblet = GuestGoblets.FindRef(Guest).Get())
		{
			const FVector Up = Guest->GetActorLocation() + Guest->GetActorForwardVector() * 46.f + Guest->GetActorRightVector() * 16.f + FVector(0.f, 0.f, 118.f);
			MoveProp(Goblet, Up, Goblet->GetActorRotation(), 0.8f, Guest == Elder ? 0.f : FMath::FRandRange(0.5f, 0.9f));
		}
		if (Guest != Elder) { Guest->SetWatchTarget(Elder, 4.f); }
	}
	GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::ToastPour, ToastHold, false);
	UE_LOG(LogSofra, Log, TEXT("Can caldi (kadeh): kadehler kalkti."));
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
			const FVector Side = Guest->GetActorLocation() + Guest->GetActorRightVector() * 46.f + Guest->GetActorForwardVector() * 8.f + FVector(0.f, 0.f, 92.f);
			MoveProp(Goblet, Side, FRotator(0.f, Guest->GetActorRotation().Yaw, 115.f), 0.6f);
			Guest->SetWatchTarget(Goblet, 5.f, 0.f);
		}
	}
	SetFlag(Flag_ToastPoured);
	GetWorldTimerManager().SetTimer(SeqTimer, this, &ASofraDirector::ToastWait, 2.6f, false);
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
		Guest->SetWatchTarget(bServiceDone ? nullptr : Pawn, 2.5f, 0.f);
	}
	if (!bServiceDone)
	{
		GetWorldTimerManager().SetTimer(DutyTimer, this, &ASofraDirector::DutyTimeout, ToastPatience, false);
	}
}

// ---------------------------------------------------------------- uyari

void ASofraDirector::ReportFocus(ASofraInteractable* Focus)
{
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(WarningTimer);

	const bool bForbidden = Focus && !bInViolation && !bFailed && FindViolatedRule(Focus->Action, Focus->ItemId) != nullptr;
	if (bForbidden)
	{
		Timers.SetTimer(WarningTimer, this, &ASofraDirector::StartWarning, WarningDelay, false);
	}
	else if (Service != ESofraService::Masked)
	{
		// Maskeli servisinde uyariyi bakis acisi yonetir (TickMasked).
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

// ---------------------------------------------------------------- otomatik testler

void ASofraDirector::TestShot(const TCHAR* Name)
{
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / Name, false, false);
}

void ASofraDirector::TickFlowTest()
{
	// -SofraFlow: uc servisi bastan sona oynar. Corbada ve maskelide birer kez bilerek kural bozar.
	const float Now = GetWorld()->GetTimeSeconds();
	const float InStep = Now - TestStepTime;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);

	auto Next = [this, Now]()
	{
		UE_LOG(LogSofra, Log, TEXT("TEST adim %d tamam (%.1f sn)"), TestStep, Now);
		++TestStep;
		TestStepTime = Now;
	};

	const float SeatYaw = GetSeat().Rotator().Yaw;

	if (Now > 400.f)
	{
		UE_LOG(LogSofra, Error, TEXT("TEST ZAMAN ASIMI: adim %d, servis %s"), TestStep, ServiceName(Service));
		FPlatformMisc::RequestExit(false);
		return;
	}

	switch (TestStep)
	{
	case 0: // ekmek: cani bekle
		if (Service == ESofraService::Bread && HasFlag(Flag_BellRung)) { Next(); }
		break;
	case 1:
		if (InStep > 1.5f) { TestShot(TEXT("f1_ekmek_can.png")); Next(); }
		break;
	case 2:
		if (InStep > 0.5f) { ReportAction(ESofraAction::Eat, Item_Bread, FindItem(Item_Bread)); Next(); }
		break;
	case 3: // corba: can caldi, sabirsiz misafir yakalandi
		if (Service == ESofraService::Soup && HasFlag(Flag_SoupDemo)) { Next(); }
		break;
	case 4:
		if (InStep > 1.2f) { TestShot(TEXT("f2_corba_gosteri.png")); Next(); }
		break;
	case 5: // gosteri bitti, yasli hala baslamadi: tuzaga dus
		if (InStep > 2.2f) { ReportAction(ESofraAction::Drink, Item_Soup, FindItem(Item_Soup)); Next(); }
		break;
	case 6:
		if (InStep > 1.5f) { TestShot(TEXT("f3_corba_ihlal.png")); Next(); }
		break;
	case 7:
		if (HasFlag(Flag_ElderDrank) && !bInViolation) { Next(); }
		break;
	case 8:
		if (InStep > 2.5f) { TestShot(TEXT("f4_corba_yasli.png")); Next(); }
		break;
	case 9:
		if (InStep > 0.5f) { ReportAction(ESofraAction::Drink, Item_Soup, FindItem(Item_Soup)); Next(); }
		break;
	case 10: // maskeli
		if (Service == ESofraService::Masked && Masked && Masked->IsWalking()) { Next(); }
		break;
	case 11:
		if (InStep > 1.5f) { TestShot(TEXT("f5_maskeli_giris.png")); Next(); }
		break;
	case 12: // maskeliye bak
		if (InStep > 0.5f && PC && Masked)
		{
			if (const APlayerCameraManager* Camera = PC->PlayerCameraManager)
			{
				PC->SetControlRotation((Masked->GetGazePoint() - Camera->GetCameraLocation()).Rotation());
			}
			if (bInViolation) { Next(); }
		}
		break;
	case 13:
		if (InStep > 1.5f) { TestShot(TEXT("f6_maskeli_ihlal.png")); Next(); }
		break;
	case 14: // gozunu tabagina indir
		if (InStep > 0.3f && PC) { PC->SetControlRotation(FRotator(-50.f, 0.f, 0.f)); Next(); }
		break;
	case 15: // tuz: tuzluk masayi dolasip oyuncuya uzatilir
		if (Service == ESofraService::Salt && HasFlag(Flag_SaltOffered) && PC)
		{
			PC->SetControlRotation(FRotator(-22.f, SeatYaw - 20.f, 0.f));
			Next();
		}
		break;
	case 16:
		if (InStep > 1.2f) { TestShot(TEXT("f7_tuz_uzatildi.png")); PlayerInteract(FindItem(Item_Salt)); Next(); }
		break;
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
	case 19: // ihlal bittiyse tuzlugu yeniden al
		if (!bInViolation && InStep > 0.5f) { if (!Held.IsValid()) { PlayerInteract(FindItem(Item_Salt)); } Next(); }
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
	case 23: // kadeh: can calar, kadehler kalkar
		if (Service == ESofraService::Goblet && HasFlag(Flag_BellRung) && PC)
		{
			PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f));
			Next();
		}
		break;
	case 24:
		if (InStep > 2.2f) { TestShot(TEXT("f9_kadeh_kalkti.png")); Next(); }
		break;
	case 25:
		// Onceki adim candan ~2.3 sn sonra bitti: dokme hareketi otursun diye ToastHold'a gore bekle.
		if (HasFlag(Flag_ToastPoured) && InStep > ToastHold - 1.f) { TestShot(TEXT("f10_kadeh_dokuldu.png")); Next(); }
		break;
	case 26:
		if (InStep > 1.4f) { PlayerInteract(FindItem(Item_Goblet)); Next(); }
		break;
	case 27: // can yeterliyse once ic (duz bakarken tikla)
		if (InStep > 0.6f) { if (bTestWrong && GetCandlesLeft() >= 2) { PlayerInteract(nullptr); } Next(); }
		break;
	case 28:
		if (!bInViolation && InStep > 0.5f) { if (!Held.IsValid()) { PlayerInteract(FindItem(Item_Goblet)); } Next(); }
		break;
	case 29: // yana ve asagi bak
		if (InStep > 0.4f && PC) { PC->SetControlRotation(FRotator(-38.f, SeatYaw + 50.f, 0.f)); Next(); }
		break;
	case 30:
		if (InStep > 0.6f) { PlayerInteract(nullptr); Next(); }
		break;
	case 31:
		if (InStep > 0.6f) { TestShot(TEXT("f11_kadeh_oyuncu.png")); Next(); }
		break;
	case 32:
		if (Service == ESofraService::Done && PC) { PC->SetControlRotation(FRotator(-8.f, SeatYaw, 0.f)); Next(); }
		break;
	case 33:
		if (InStep > 2.f)
		{
			UE_LOG(LogSofra, Log, TEXT("TEST BITTI: kalan can %d"), GetCandlesLeft());
			FPlatformMisc::RequestExit(false);
		}
		break;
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

	Shot(TEXT("1_bekleme.png"), Delay);
	Touch(Delay + 0.5f);
	Shot(TEXT("2_ihlal.png"), Delay + 2.f);
	Shot(TEXT("3_sonrasi.png"), Delay + StareDuration + 3.f);

	// Kalan iki mumu da sondurup yanmayi dene.
	Touch(Delay + StareDuration + 3.5f);
	Touch(Delay + 2.f * StareDuration + 4.5f);
	Shot(TEXT("4_yanma.png"), Delay + 2.f * StareDuration + 6.5f);

	FTimerHandle QuitHandle;
	GetWorldTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda([]()
	{
		FPlatformMisc::RequestExit(false);
	}), Delay + 2.f * StareDuration + 10.5f, false);
}
