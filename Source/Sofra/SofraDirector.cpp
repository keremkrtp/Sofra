#include "SofraDirector.h"
#include "SofraCandle.h"
#include "SofraGuest.h"
#include "SofraInteractable.h"
#include "SofraPlayerPawn.h"
#include "Components/AudioComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogSofra, Log, All);

namespace
{
	const FName Flag_BellRung(TEXT("BellRung"));
	const FName Flag_BreadEaten(TEXT("BreadEaten"));
	const FName Item_Bread(TEXT("Bread"));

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
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	SeatTransform = FTransform(FRotator::ZeroRotator, FVector(-225.f, 0.f, 118.f));

	// Servis 1: can calmadan yemege dokunulmaz.
	FSofraRule BreadRule;
	BreadRule.Id = TEXT("NoEatingBeforeBell");
	BreadRule.Action = ESofraAction::Eat;
	BreadRule.InactiveWhenFlag = Flag_BellRung;
	Rules.Add(BreadRule);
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

	// Can mumlari soldan saga sirayla sonsun.
	Candles.Sort([](const ASofraCandle& A, const ASofraCandle& B)
	{
		return A.GetActorLocation().Y < B.GetActorLocation().Y;
	});

	if (!MusicLoop) { MusicLoop = LoadPlaceholderSound(TEXT("S_Music_Loop")); }
	if (!BellSound) { BellSound = LoadPlaceholderSound(TEXT("S_Bell")); }
	if (!SnuffSound) { SnuffSound = LoadPlaceholderSound(TEXT("S_Snuff")); }

	if (ASofraPlayerPawn* Pawn = Cast<ASofraPlayerPawn>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Pawn->SitAt(PlayerSeat ? PlayerSeat->GetActorTransform() : SeatTransform);
	}

	UE_LOG(LogSofra, Log, TEXT("Sofra kuruldu: %d misafir, %d mum (%d can), %d nesne"), Guests.Num(), Candles.Num(), GetCandlesLeft(), Interactables.Num());
	UE_LOG(LogSofra, Log, TEXT("Sesler: muzik=%s can=%s mum=%s"), *GetNameSafe(MusicLoop), *GetNameSafe(BellSound), *GetNameSafe(SnuffSound));

	const bool bShotTest = FParse::Param(FCommandLine::Get(), TEXT("SofraShot"));
	if (bShotTest)
	{
		// Test boyunca can calmasin ki ihlal ve yanma denenebilsin.
		BellTime = 600.f;
	}

	StartService();

	if (bShotTest)
	{
		RunShotTest();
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

void ASofraDirector::StartService()
{
	bFailed = false;
	bInViolation = false;
	Flags.Reset();
	WarningGuest.Reset();

	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(CandleTimer);
	Timers.ClearTimer(StareTimer);
	Timers.ClearTimer(WarningTimer);
	Timers.ClearTimer(FailTimer);

	for (ASofraCandle* Candle : Candles)
	{
		if (Candle) { Candle->Relight(); }
	}
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest)
		{
			Guest->SetStaring(false);
			Guest->SetEating(false);
		}
	}
	for (ASofraInteractable* Item : Interactables)
	{
		if (Item) { Item->Restore(); }
	}

	StartMusic();
	Timers.SetTimer(BellTimer, this, &ASofraDirector::RingBell, BellTime, false);
	UE_LOG(LogSofra, Log, TEXT("Servis basladi: ekmek. Can %0.1f sn sonra calacak."), BellTime);
}

void ASofraDirector::RingBell()
{
	SetFlag(Flag_BellRung);
	if (BellSound)
	{
		UGameplayStatics::PlaySound2D(this, BellSound);
	}
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetEating(true); }
	}
	StopWarning();
	UE_LOG(LogSofra, Log, TEXT("Can caldi: artik yenebilir."));
}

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
		TriggerViolation(*Rule);
		return;
	}

	// Serbest eylem.
	if (Action == ESofraAction::Eat && Target == Item_Bread && !HasFlag(Flag_BreadEaten))
	{
		if (ASofraInteractable* Item = Cast<ASofraInteractable>(Source))
		{
			Item->Consume();
		}
		SetFlag(Flag_BreadEaten);
		UE_LOG(LogSofra, Log, TEXT("Ekmek yendi: servis 1 tamam."));
	}
}

void ASofraDirector::TriggerViolation(const FSofraRule& Rule)
{
	bInViolation = true;
	StopWarning();
	StopMusic();

	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetStaring(true); }
	}

	FTimerManager& Timers = GetWorldTimerManager();
	Timers.SetTimer(CandleTimer, this, &ASofraDirector::SnuffNextCandle, CandleDelay, false);
	Timers.SetTimer(StareTimer, this, &ASofraDirector::EndViolation, StareDuration, false);
	UE_LOG(LogSofra, Log, TEXT("IHLAL: %s"), *Rule.Id.ToString());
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
	for (ASofraGuest* Guest : Guests)
	{
		if (Guest) { Guest->SetStaring(false); }
	}
	StartMusic();
}

void ASofraDirector::Fail()
{
	bFailed = true;
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(BellTimer);
	Timers.ClearTimer(StareTimer);

	// Butun isiklar soner, misafirler bakmaya devam eder.
	for (ASofraCandle* Candle : Candles)
	{
		if (Candle) { Candle->Extinguish(); }
	}
	UE_LOG(LogSofra, Log, TEXT("YANDIN: servis bastan baslayacak."));
	Timers.SetTimer(FailTimer, this, &ASofraDirector::StartService, 3.f, false);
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
	else
	{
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
		MusicComponent = UGameplayStatics::SpawnSound2D(this, MusicLoop, 1.f, 1.f, 0.f, nullptr, false, false);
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

void ASofraDirector::RunShotTest()
{
	// -SofraShot: goruntu al, ekmege dokun, tekrar goruntu al, cik. Otomatik kontrol icin.
	float Delay = 8.f;
	FParse::Value(FCommandLine::Get(), TEXT("SofraShotDelay="), Delay);
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Shots");

	auto Shot = [this, Dir](const TCHAR* Name, float Time)
	{
		FTimerHandle Handle;
		const FString File = Dir / Name;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [File]()
		{
			FScreenshotRequest::RequestScreenshot(File, false, false);
		}), Time, false);
	};

	auto Touch = [this](float Time)
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			ASofraInteractable* Bread = nullptr;
			for (ASofraInteractable* Item : Interactables)
			{
				if (Item && Item->ItemId == Item_Bread) { Bread = Item; break; }
			}
			ReportAction(ESofraAction::Eat, Item_Bread, Bread);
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
