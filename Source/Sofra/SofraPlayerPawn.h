#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "SofraPlayerPawn.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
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

	/** Oyuncuyu verilen noktaya oturtur. Konum goz hizasidir. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SitAt(const FTransform& Seat);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	ASofraInteractable* GetFocus() const { return Focus.Get(); }

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

private:
	void EnsureInputAssets();
	void ApplyLook();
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

	float BaseYaw = 0.f;
	float LookYaw = 0.f;
	float LookPitch = -8.f;
};
