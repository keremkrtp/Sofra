#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SofraMasked.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Maskeli: ucuncu serviste odaya girer, masanin etrafini dolasir ve cikar.
 * Ona bakmak yasak. Yonetmen yurutur; kendi basina bir sey yapmaz.
 */
UCLASS()
class SOFRA_API ASofraMasked : public AActor
{
	GENERATED_BODY()

public:
	ASofraMasked();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Head;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> Mask;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> EyeLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UStaticMeshComponent> EyeRight;

	/** Golgesiz, cok los soguk isik: karanlik odada siluet okunsun diye. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sofra")
	TObjectPtr<UPointLightComponent> Glow;

	/** Yuruyus yolu. Noktalar aktorun yerlestirildigi konuma goredir; ilki kapi, sonuncusu cikis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra", meta = (MakeEditWidget))
	TArray<FVector> Path;

	/** Bu sira numarali noktalara varinca durup oyuncuya doner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	TArray<int32> PauseAt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float PauseSeconds = 3.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float WalkSpeed = 110.f;

	/** Oyuncunun bakisinin olculdugu nokta, zeminden yukseklik. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra")
	float GazeHeight = 140.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sofra|Graybox")
	bool bGrayboxColors = true;

	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void BeginWalk();

	/** Gizle ve basa sar. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void ResetWalk();

	/** Ihlalde: oldugu yerde durup oyuncuya doner. */
	UFUNCTION(BlueprintCallable, Category = "Sofra")
	void SetHalted(bool bInHalted);

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsWalking() const { return State == EState::Walking; }

	/** Su an adim atiyor mu (durmus ya da beklemiyor). Ayak sesi icin. */
	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsMoving() const { return State == EState::Walking && !bHalted && PauseLeft <= 0.f; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	bool IsFinished() const { return State == EState::Finished; }

	UFUNCTION(BlueprintPure, Category = "Sofra")
	FVector GetGazePoint() const;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class EState : uint8 { Idle, Walking, Finished };

	void EnsurePath();
	void FaceCamera(float DeltaSeconds);

	TArray<FVector> WorldPath;
	EState State = EState::Idle;
	int32 Index = 0;
	float PauseLeft = 0.f;
	bool bHalted = false;
};
