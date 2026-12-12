// -SofraBench: sabit senaryo, bolum x varyant kare suresi olcumu (LogSofra: BENCH ...).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraBench.generated.h"

UCLASS(NotPlaceable)
class ASofraBench : public AActor
{
	GENERATED_BODY()

public:
	ASofraBench();
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	struct FSample
	{
		float Avg = 0.f, P99 = 0.f, Game = 0.f, Render = 0.f, Gpu = 0.f;
	};

	void ApplyVariant(const FString& Variant, bool bOn);
	void EnterSection(int32 Index);
	void FinishWindow();
	void Report();

	TArray<FString> Sections;
	TArray<FString> Variants;
	int32 Rounds = 3;
	float Warmup = 6.f;
	float Settle = 0.5f;
	float Measure = 1.2f;

	int32 SectionIdx = -1;
	int32 RoundIdx = 0;
	int32 VariantIdx = 0;
	bool bMeasuring = false;
	bool bApplied = false;
	double PhaseStart = 0.0;
	double MaskedStillSince = -1.0;
	bool bProfiled = false;

	TArray<float> Frame, Game, Render, Gpu;
	// Bolum -> varyant -> turlar.
	TMap<FString, TMap<FString, TArray<FSample>>> Results;
	TMap<FString, TMap<FString, TArray<float>>> Ratios;
	float LastBase = 0.f;
	int32 SavedSkel = 1;
	TMap<TWeakObjectPtr<UActorComponent>, bool> SavedState;
};
