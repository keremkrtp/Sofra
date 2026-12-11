#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "SofraPlayerPawn.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UStaticMeshComponent;
class ASofraInteractable;
class ASofraDirector;
struct FInputActionValue;

/** Sandalyeden kalkamayan oyuncu: sadece bakar ve onundekilerle etkilesir. */
UCLASS()
class SOFRA_API ASofraPlayerPawn : public APawn
{
	GENERATED_BODY()

public:
	ASofraPlayerPawn();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UCameraComponent> Camera;

	/** Birinci sahis sag el ve kol: beklerken masada durur, tiklayinca uzanir, nesneyi tutar. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> HandMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> ArmMesh;

	/** Kadehten yere dokulen sarap. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> PourStream;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float LookSensitivity = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	bool bInvertY = false;

	/** Oturus yonune gore saga sola en fazla kac derece bakilabilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float MaxYaw = 105.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float MinPitch = -65.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Look")
	float MaxPitch = 40.f;

	/** Kol mesafesi (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float Reach = 135.f;

	/** Elin bekledigi yer: goz hizasina gore ileri, saga, yukari (cm). Masanin kenari. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Hand")
	FVector HandRest = FVector(47.f, 26.f, -40.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Hand")
	FVector ShoulderOffset = FVector(-10.f, 27.f, -38.f);

	/** Oyuncuyu verilen noktaya oturtur. Konum goz hizasidir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SitAt(const FTransform& Seat);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	ASofraInteractable* GetFocus() const { return Focus.Get(); }

	/** El bir kez o noktaya uzanir ve geri doner. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ReachTo(const FVector& WorldPoint);

	/** El bu nesneyi tutar (nullptr: birak). ReleaseAfter > 0 ise o kadar saniye sonra kendiliginden birakir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetHeldActor(AActor* Actor, float ReleaseAfter = 0.f);

	/** Tutulan nesneden yere sarap akar (Seconds kadar). */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void StartPour(float Seconds);

	/** Bakisi kisa bir irkilmeyle verilen yone cevir (oturus yonune gore yaw, pitch). Ihlalde bakanlari gorsun diye. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void FlinchTo(float Yaw, float Pitch);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

private:
	void EnsureInputAssets();
	void ApplyLook();
	void SyncLook();
	void TickHand(float DeltaSeconds);
	void OnLook(const FInputActionValue& Value);
	void OnInteract(const FInputActionValue& Value);
	ASofraDirector* GetDirector();

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	TWeakObjectPtr<ASofraInteractable> Focus;
	TWeakObjectPtr<ASofraDirector> Director;
	TWeakObjectPtr<AActor> HeldActor;

	float BaseYaw = 0.f;
	float LookYaw = 0.f;
	float LookPitch = -8.f;

	FVector HandLocation = FVector::ZeroVector;
	FVector ReachPoint = FVector::ZeroVector;
	float ReachLeft = 0.f;
	float HeldRelease = 0.f;
	float PourLeft = 0.f;
	float PourTotal = 0.f;
	float FlinchLeft = 0.f;
	float FlinchYaw = 0.f;
	float FlinchPitch = 0.f;
	bool bHandPlaced = false;
};
