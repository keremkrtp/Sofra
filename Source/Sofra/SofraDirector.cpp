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

	FName ServiceTag(ESofraService Service)
	{
		switch (Service)
		{
		case ESofraService::Bread: return Tag_Bread;
		case ESofraService::Soup: return Tag_Soup;
		case ESofraService::Masked: return Tag_Masked;
		default: return NAME_None;
		}
	}

	const TCHAR* ServiceName(ESofraService Service)
	{
		switch (Service)
		{
		case ESofraService::Bread: return TEXT("ekmek");
		case ESofraService::Soup: return TEXT("corba");
		case ESofraService::Masked: return TEXT("maskeli");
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
		if (It->ActorHasTag(Tag_Bread) || It->ActorHasTag(Tag_Soup) || It->ActorHasTag(Tag_Masked))
		{
			ServiceProps.Add(*It);
		}
	}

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

	// -SofraService=2 gibi bir arguman dogrudan o servisten baslatir (1 ekmek, 2 corba, 3 maskeli).
	Service = StartingService;
	int32 ServiceIndex = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("SofraService="), ServiceIndex))
	{
		Service = static_cast<ESofraService>(FMath::Clamp(ServiceIndex - 1, 0, static_cast<int32>(ESofraService::Masked)));
	}

	StartService(true);

	if (bShotTest)
	{
		RunShotTest();
	}
	else if (bFlowTest)
	{
		TestStep = 0;
		TestStepTime = GetWorld()->GetTimeSeconds();
		GetWorldTimerManager().SetTimer(TestTimer, this, &ASofraDirector::TickFlowTest, 0.1f, true);
	}
}

void ASofraDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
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
	for (FTimerHandle* Handle : { &BellTimer, &CandleTimer, &StareTimer, &WarningTimer, &FailTimer, &ElderTimer, &FollowTimer, &AdvanceTimer, &MaskedTimer, &DemoTimer })
	{
		Timers.ClearTimer(*Handle);
	}
	DemoGuest.Reset();
	StopHeartbeat();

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
	default:
		// GECICI: tuz, kadeh ve final yazilana kadar yemek burada biter ve bastan baslar.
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
		if (Guest && Guest != Offender) { Guest->SetWatchTarget(Offender, 16.f); }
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

	// Serbest eylem: servisin nesnesi yenir/icilir ve servis tamamlanir.
	ASofraInteractable* Item = Cast<ASofraInteractable>(Source);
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
	for (FTimerHandle* Handle : { &BellTimer, &StareTimer, &ElderTimer, &FollowTimer, &AdvanceTimer, &MaskedTimer, &DemoTimer })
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

	if (Now > 240.f)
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
	case 15:
		if (Service == ESofraService::Done) { TestShot(TEXT("f7_bitti.png")); Next(); }
		break;
	case 16:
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
