#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraTypes.h"
#include "SofraDirector.generated.h"

class ASofraGuest;
class ASofraCandle;
class ASofraInteractable;
class ASofraMasked;
class UAudioComponent;
class USoundAttenuation;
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	ESofraService StartingService = ESofraService::Bread;

	/** Ekmek servisi basladiktan kac saniye sonra can calar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float BellTime = 15.f;

	/** Corba servisinde can erken calar; tuzak, yaslinin henuz baslamamis olmasi. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float SoupBellTime = 5.f;

	/** Corba servisi basladiktan kac saniye sonra sabirsiz misafir kasesine uzanir (ve yakalanir). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float SoupDemoTime = 7.5f;

	/** Corba servisi basladiktan kac saniye sonra yasli ilk kasigi alir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float ElderTime = 14.5f;

	/** Maskeli servisi basladiktan kac saniye sonra misafirler basini eger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float MaskedBowTime = 4.f;

	/** Baslar egildikten kac saniye sonra maskeli kapida belirir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float MaskedEnterDelay = 2.5f;

	/** Servis tamamlaninca sonrakine gecmeden once beklenen sure. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float AdvanceDelay = 4.f;

	/** Ihlalde misafirler oyuncuya kac saniye bakar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float StareDuration = 3.5f;

	/** Kafalar dondukten kac saniye sonra mum soner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float CandleDelay = 0.9f;

	/** Yasak bir seye bu kadar saniye bakarsan yanindaki misafir sana doner (uyari). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Timing")
	float WarningDelay = 0.7f;

	/** Bakis maskeliye bu aci icindeyse (derece) bakiyor sayilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float LookConeDegrees = 18.f;

	/** Bu aci icindeyse yandaki misafir uyarir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float WarnConeDegrees = 32.f;

	/** Maskeliye kac saniye bakilirsa ihlal olur. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float LookGrace = 0.4f;

	/** Maskeli bir muma bu mesafeden yakinsa mum kisilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float CandleDimRadius = 450.f;

	/** Iki ayak sesi arasi sure. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Masked")
	float StepInterval = 0.62f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> MusicLoop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> BellSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> SnuffSound;

	/** Maskelinin ayak sesi (mono olmali: konumdan calinir). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> FootstepSound;

	/** Maskeli icerideyken calan kalp atisi dongusu. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Audio")
	TObjectPtr<USoundBase> HeartbeatSound;

	/** Oyuncu bir eylem yapti. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ReportAction(ESofraAction Action, FName Target, AActor* Source);

	/** Oyuncunun baktigi nesne degisti (nullptr: hicbir seye bakmiyor). */
	void ReportFocus(ASofraInteractable* Focus);

	/** Verilen servisin basina atlar, mumlari yeniden yakar. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void JumpToService(ESofraService NewService);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	ESofraService GetService() const { return Service; }

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetFlag(FName Flag);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool HasFlag(FName Flag) const { return Flags.Contains(Flag); }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	int32 GetCandlesLeft() const;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	const FSofraRule* FindViolatedRule(ESofraAction Action, FName Target) const;
	void StartService(bool bRelight);
	void RestartAfterFail();
	void RestartMeal();
	void CompleteService();
	void AdvanceService();
	void RingBell();
	void ElderBegins();
	void GuestsFollowElder();
	void SoupDemoReach();
	void SoupDemoCaught();
	void SoupDemoEnd();
	ASofraGuest* FindImpatient() const;
	void ApplyServiceProps();
	void ResetCandleDim();
	void StartHeartbeat();
	void StopHeartbeat();
	void GuestsBow();
	void MaskedEnters();
	void TickMasked(float DeltaSeconds);
	void TriggerViolation(FName RuleId);
	void SnuffNextCandle();
	void EndViolation();
	void Fail();
	void StartWarning();
	void StopWarning();
	ASofraGuest* FindNeighbor() const;
	ASofraGuest* FindElder() const;
	ASofraInteractable* FindItem(FName ItemId) const;
	void StartMusic();
	void StopMusic();
	void SetMusicPitch(float Pitch);

	// Otomatik testler (-SofraShot, -SofraFlow).
	void RunShotTest();
	void TickFlowTest();
	void TestShot(const TCHAR* Name);

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraGuest>> Guests;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraCandle>> Candles;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ASofraInteractable>> Interactables;

	UPROPERTY(Transient)
	TObjectPtr<ASofraMasked> Masked;

	/** "Service.Bread" / "Service.Soup" / "Service.Masked" etiketli aktorler: sadece kendi servisinde gorunur. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> ServiceProps;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HeartComponent;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> StepAttenuation;

	TSet<FName> Flags;
	TWeakObjectPtr<ASofraGuest> WarningGuest;
	TWeakObjectPtr<ASofraGuest> DemoGuest;
	float StepTime = 0.f;
	ESofraService Service = ESofraService::Bread;
	bool bInViolation = false;
	bool bFailed = false;
	bool bServiceDone = false;
	float LookTime = 0.f;
	float MusicPitch = 1.f;

	FTimerHandle BellTimer;
	FTimerHandle CandleTimer;
	FTimerHandle StareTimer;
	FTimerHandle WarningTimer;
	FTimerHandle FailTimer;
	FTimerHandle ElderTimer;
	FTimerHandle FollowTimer;
	FTimerHandle AdvanceTimer;
	FTimerHandle MaskedTimer;
	FTimerHandle DemoTimer;

	FTimerHandle TestTimer;
	int32 TestStep = 0;
	float TestStepTime = 0.f;
};
