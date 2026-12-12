#include "SofraBench.h"

#include "SofraCandle.h"
#include "SofraGuest.h"
#include "SofraMasked.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RenderTimer.h"

DEFINE_LOG_CATEGORY_STATIC(LogSofra, Log, All);

namespace
{
	float Pct(TArray<float> V, float P)
	{
		if (V.Num() == 0) { return 0.f; }
		V.Sort();
		return V[FMath::Clamp(FMath::FloorToInt32(P * (V.Num() - 1) + 0.5f), 0, V.Num() - 1)];
	}
	float Mean(const TArray<float>& V)
	{
		double S = 0.0;
		for (float X : V) { S += X; }
		return V.Num() ? static_cast<float>(S / V.Num()) : 0.f;
	}
	void SetCVar(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name)) { Var->Set(Value, ECVF_SetByConsole); }
	}
	FString CVarInfo(const TCHAR* Name)
	{
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
		if (!Var) { return FString::Printf(TEXT("%s=?"), Name); }
		return FString::Printf(TEXT("%s=%s(%s)"), Name, *Var->GetString(), GetConsoleVariableSetByName(Var->GetFlags()));
	}
}

ASofraBench::ASofraBench()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ASofraBench::BeginPlay()
{
	Super::BeginPlay();
	Sections = { TEXT("masa"), TEXT("maskeli"), TEXT("yuz") };
	FString List = TEXT("skelshadow0,animfreeze,skelcache,guestshadow0,candleshadow0,closelight0,rimlight0,glow0,dust0");
	FParse::Value(FCommandLine::Get(), TEXT("SofraBenchVariants="), List);
	TArray<FString> Raw;
	List.ParseIntoArray(Raw, TEXT(","));
	// Her varyanttan once bir base penceresi: ayni anda kosan baska islerin GPU yukune karsi oran komsu base'e gore alinir.
	for (const FString& V : Raw)
	{
		if (V != TEXT("base")) { Variants.Add(TEXT("base")); }
		Variants.Add(V);
	}
	if (Variants.Num() == 0) { Variants.Add(TEXT("base")); }
	FParse::Value(FCommandLine::Get(), TEXT("SofraBenchRounds="), Rounds);
	FParse::Value(FCommandLine::Get(), TEXT("SofraBenchMeasure="), Measure);
	SetCVar(TEXT("r.VSync"), 0);
	SetCVar(TEXT("t.MaxFPS"), 0);
	PhaseStart = GetWorld()->GetRealTimeSeconds();
	UE_LOG(LogSofra, Log, TEXT("BENCH basladi: %d bolum x %d pencere x %d tur, olcum %.1f sn"), Sections.Num(), Variants.Num(), Rounds, Measure);
}

void ASofraBench::ApplyVariant(const FString& V, bool bOn)
{
	UWorld* World = GetWorld();
	auto Save = [this](UActorComponent* C, bool bValue) { if (!SavedState.Contains(C)) { SavedState.Add(C, bValue); } };
	auto Restore = [this](UActorComponent* C, bool bDefault) { const bool* B = SavedState.Find(C); return B ? *B : bDefault; };
	if (V == TEXT("skelshadow0") || V == TEXT("skelcache") || V == TEXT("skelauto"))
	{
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("sofra.SkelShadow"));
		if (bOn) { SavedSkel = Var ? Var->GetInt() : 1; SetCVar(TEXT("sofra.SkelShadow"), V == TEXT("skelshadow0") ? 0 : (V == TEXT("skelcache") ? 2 : 1)); }
		else { SetCVar(TEXT("sofra.SkelShadow"), SavedSkel); }
	}
	else if (V == TEXT("animfreeze")) { SetCVar(TEXT("sofra.AnimFreeze"), bOn ? 1 : 0); }
	else if (V == TEXT("guestshadow0"))
	{
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("sofra.SkelShadow"));
		if (bOn) { SavedSkel = Var ? Var->GetInt() : 1; }
		SetCVar(TEXT("sofra.SkelShadow"), bOn ? 0 : SavedSkel);
		for (TActorIterator<ASofraGuest> It(World); It; ++It)
		{
			TArray<UPrimitiveComponent*> Comps;
			It->GetComponents<UPrimitiveComponent>(Comps);
			for (UPrimitiveComponent* C : Comps)
			{
				if (bOn) { Save(C, C->CastShadow); C->SetCastShadow(false); }
				else { C->SetCastShadow(Restore(C, C->CastShadow)); }
			}
		}
	}
	else if (V == TEXT("candleshadow0"))
	{
		for (TActorIterator<ASofraCandle> It(World); It; ++It)
		{
			TArray<UPointLightComponent*> Lights;
			It->GetComponents<UPointLightComponent>(Lights);
			for (UPointLightComponent* L : Lights)
			{
				if (bOn) { Save(L, L->CastShadows); L->SetCastShadows(false); }
				else { L->SetCastShadows(Restore(L, L->CastShadows)); }
			}
		}
	}
	else if (V == TEXT("closelight0") || V == TEXT("rimlight0") || V == TEXT("glow0"))
	{
		const FName Name = V == TEXT("closelight0") ? FName(TEXT("CloseLight")) : (V == TEXT("rimlight0") ? FName(TEXT("RimLight")) : FName(TEXT("Glow")));
		for (TActorIterator<ASofraMasked> It(World); It; ++It)
		{
			TArray<UPointLightComponent*> Lights;
			It->GetComponents<UPointLightComponent>(Lights);
			for (UPointLightComponent* L : Lights)
			{
				if (L->GetFName() != Name) { continue; }
				if (bOn) { Save(L, L->bAffectsWorld); L->bAffectsWorld = false; }
				else { L->bAffectsWorld = Restore(L, true); }
				L->MarkRenderStateDirty();
			}
		}
	}
	else if (V == TEXT("dust0"))
	{
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			TArray<UInstancedStaticMeshComponent*> Comps;
			It->GetComponents<UInstancedStaticMeshComponent>(Comps);
			for (UInstancedStaticMeshComponent* C : Comps)
			{
				if (C->GetFName() == TEXT("DustMotes")) { C->SetVisibility(!bOn); }
			}
		}
	}
	if (!bOn) { SavedState.Reset(); }
}

void ASofraBench::EnterSection(int32 Index)
{
	SectionIdx = Index;
	RoundIdx = 0;
	VariantIdx = 0;
	bMeasuring = false;
	bApplied = false;
	bProfiled = false;
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	if (Index == 1)
	{
		for (TActorIterator<ASofraMasked> It(World); It; ++It) { It->SetLit(true); It->ResetWalk(); It->BeginWalk(); }
		MaskedStillSince = -1.0;
	}
	else if (Index == 2 && PC && PC->PlayerCameraManager)
	{
		const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
		const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
		const FVector At = Cam + Fwd * 38.f + FVector(0.f, 0.f, -4.f);
		for (TActorIterator<ASofraMasked> It(World); It; ++It)
		{
			It->ShowCloseFace(true);
			It->PlaceCloseFace(At, (Cam - At).Rotation(), 0.8f, true);
		}
	}
	UE_LOG(LogSofra, Log, TEXT("BENCH bolum: %s"), *Sections[Index]);
}

void ASofraBench::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	const double Now = World->GetRealTimeSeconds();

	if (SectionIdx < 0)
	{
		if (Now - PhaseStart < Warmup) { return; }
		FIntPoint Size(0, 0);
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) { Size = GEngine->GameViewport->Viewport->GetSizeXY(); }
		UE_LOG(LogSofra, Log, TEXT("BENCH ayarlar: ekran %dx%d %s %s %s %s %s %s"), Size.X, Size.Y,
			*CVarInfo(TEXT("r.ScreenPercentage")), *CVarInfo(TEXT("sg.ShadowQuality")), *CVarInfo(TEXT("sg.GlobalIlluminationQuality")),
			*CVarInfo(TEXT("sg.ResolutionQuality")), *CVarInfo(TEXT("r.Shadow.Virtual.Enable")), *CVarInfo(TEXT("sofra.SkelShadow")));
		EnterSection(0);
		PhaseStart = Now;
		return;
	}
	if (SectionIdx >= Sections.Num()) { return; }

	// Maskeli bolumu: dururken (ensede bekleme) 1.5 sn sonra yeniden yurut ki bolum boyunca yuruyus olculsun.
	if (SectionIdx == 1)
	{
		for (TActorIterator<ASofraMasked> It(World); It; ++It)
		{
			if (It->IsMoving()) { MaskedStillSince = -1.0; }
			else if (MaskedStillSince < 0.0) { MaskedStillSince = Now; }
			else if (Now - MaskedStillSince > 1.5) { It->ResetWalk(); It->BeginWalk(); MaskedStillSince = -1.0; }
		}
	}

	const FString& Variant = Variants[VariantIdx];
	if (!bMeasuring)
	{
		if (!bApplied) { bApplied = true; ApplyVariant(Variant, Variant != TEXT("base")); }
		if (Now - PhaseStart >= Settle)
		{
			bMeasuring = true;
			PhaseStart = Now;
			Frame.Reset(); Game.Reset(); Render.Reset(); Gpu.Reset();
			if (!bProfiled && Variant == TEXT("base") && FParse::Param(FCommandLine::Get(), TEXT("SofraBenchProfile")))
			{
				bProfiled = true;
				UE_LOG(LogSofra, Log, TEXT("BENCH ProfileGPU: %s"), *Sections[SectionIdx]);
				GEngine->Exec(World, TEXT("ProfileGPU"));
			}
		}
		return;
	}
	Frame.Add(FApp::GetDeltaTime() * 1000.f);
	Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
	Render.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
	Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
	if (Now - PhaseStart >= Measure)
	{
		FinishWindow();
	}
}

void ASofraBench::FinishWindow()
{
	const FString& Section = Sections[SectionIdx];
	const FString& Variant = Variants[VariantIdx];
	FSample S;
	S.Avg = Mean(Frame);
	S.P99 = Pct(Frame, 0.99f);
	S.Game = Pct(Game, 0.5f);
	S.Render = Pct(Render, 0.5f);
	S.Gpu = Pct(Gpu, 0.5f);
	Results.FindOrAdd(Section).FindOrAdd(Variant).Add(S);
	if (Variant == TEXT("base")) { LastBase = S.Avg; }
	else if (LastBase > 0.f) { Ratios.FindOrAdd(Section).FindOrAdd(Variant).Add(S.Avg / LastBase); }
	UE_LOG(LogSofra, Log, TEXT("BENCH ornek %s/%s tur%d: ort=%.2fms p99=%.2fms game=%.2f render=%.2f gpu=%.2f kare=%d"),
		*Section, *Variant, RoundIdx + 1, S.Avg, S.P99, S.Game, S.Render, S.Gpu, Frame.Num());
	ApplyVariant(Variant, false);

	bMeasuring = false;
	bApplied = false;
	PhaseStart = GetWorld()->GetRealTimeSeconds();
	if (++VariantIdx >= Variants.Num())
	{
		VariantIdx = 0;
		if (++RoundIdx >= Rounds)
		{
			if (SectionIdx + 1 < Sections.Num()) { EnterSection(SectionIdx + 1); }
			else { SectionIdx = Sections.Num(); Report(); }
		}
	}
}

void ASofraBench::Report()
{
	for (const FString& Section : Sections)
	{
		const TMap<FString, TArray<FSample>>* PerVariant = Results.Find(Section);
		if (!PerVariant) { continue; }
		TArray<FString> Unique;
		for (const FString& V : Variants) { Unique.AddUnique(V); }
		for (const FString& Variant : Unique)
		{
			const TArray<FSample>* List = PerVariant->Find(Variant);
			if (!List || List->Num() == 0) { continue; }
			TArray<float> A, P, G, R, U;
			for (const FSample& S : *List) { A.Add(S.Avg); P.Add(S.P99); G.Add(S.Game); R.Add(S.Render); U.Add(S.Gpu); }
			float Lo = A[0], Hi = A[0];
			for (float X : A) { Lo = FMath::Min(Lo, X); Hi = FMath::Max(Hi, X); }
			const FString Name = Variant == TEXT("base") ? Section : Section + TEXT("/") + Variant;
			FString RatioText;
			if (const TArray<float>* Rs = Ratios.Contains(Section) ? Ratios[Section].Find(Variant) : nullptr)
			{
				float RLo = 9.f, RHi = 0.f;
				for (float X : *Rs) { RLo = FMath::Min(RLo, X); RHi = FMath::Max(RHi, X); }
				RatioText = FString::Printf(TEXT(" oran=%.3f (%.3f-%.3f)"), Pct(*Rs, 0.5f), RLo, RHi);
			}
			UE_LOG(LogSofra, Log, TEXT("BENCH %s ort=%.2fms p99=%.2fms game=%.2f render=%.2f gpu=%.2f (ortanca n=%d, ort aralik %.2f-%.2f)%s"),
				*Name, Pct(A, 0.5f), Pct(P, 0.5f), Pct(G, 0.5f), Pct(R, 0.5f), Pct(U, 0.5f), A.Num(), Lo, Hi, *RatioText);
		}
	}
	UE_LOG(LogSofra, Log, TEXT("BENCH BITTI"));
	FPlatformMisc::RequestExit(false);
}
