#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraTypes.h"
#include "SofraDirector.generated.h"

class ASofraGuest;
class ASofraCandle;
class ASofraInteractable;
class UAudioComponent;
class USoundBase;

/**
 * Yemegi yoneten aktor: kurallari tutar, oyuncunun eylemlerini denetler,
 * ihlalde misafirleri oyuncuya cevirir, mum sondurur.
 * Haritada bir tane olmali. Yoksa oyun modu kuplerden bir test sahnesi kurar.
 */
UCLASS()
class SOFRA_API ASofraDirector : public AActor
{
	GENERATED_BODY()

public:
	ASofraDirector();

	static ASofraDirector* Get(const UObject* WorldContext);

	/** Oyuncunun oturacagi yer. Bos ise SeatTransform kullanilir. Konum goz hizasidir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	TObjectPtr<AActor> PlayerSeat;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	FTransform SeatTransform;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	TArray<FSofraRule> Rules;

	/** Yemek basladiktan kac saniye sonra can calar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float BellTime = 15.f;

	/** Ihlalde misafirler oyuncuya kac saniye bakar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float StareDuration = 3.5f;

	/** Kafalar dondukten kac saniye sonra mum soner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float CandleDelay = 0.9f;

	/** Yasak bir seye bu kadar saniye bakarsan yanindaki misafir sana doner (uyari). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float WarningDelay = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> MusicLoop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> BellSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> SnuffSound;

	/** Oyuncu bir eylem yapti. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ReportAction(ESofraAction Action, FName Target, AActor* Source);

	/** Oyuncunun baktigi nesne degisti (nullptr: hicbir seye bakmiyor). */
	void ReportFocus(ASofraInteractable* Focus);

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetFlag(FName Flag);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool HasFlag(FName Flag) const { return Flags.Contains(Flag); }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	int32 GetCandlesLeft() const;

	virtual void BeginPlay() override;

private:
	const FSofraRule* FindViolatedRule(ESofraAction Action, FName Target) const;
	void StartService();
	void RingBell();
	void TriggerViolation(const FSofraRule& Rule);
	void SnuffNextCandle();
	void EndViolation();
	void Fail();
	void StartWarning();
	void StopWarning();
	ASofraGuest* FindNeighbor() const;
	void StartMusic();
	void StopMusic();
	void RunShotTest();

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraGuest>> Guests;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraCandle>> Candles;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraInteractable>> Interactables;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;

	TSet<FName> Flags;
	TWeakObjectPtr<ASofraGuest> WarningGuest;
	bool bInViolation = false;
	bool bFailed = false;

	FTimerHandle BellTimer;
	FTimerHandle CandleTimer;
	FTimerHandle StareTimer;
	FTimerHandle WarningTimer;
	FTimerHandle FailTimer;
};
