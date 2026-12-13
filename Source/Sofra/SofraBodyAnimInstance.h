#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "SofraBodyAnimInstance.generated.h"

class UAnimSequence;

/**
 * Saf C++ animasyon vekili: iki AnimSequence arasinda yumusak gecis yapar (Blueprint gerekmez).
 * Maskeli (durus <-> yuruyus) ve misafirler (oturus <-> bas egme) icin kullanilir.
 */
USTRUCT()
struct FSofraBodyAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FSofraBodyAnimProxy() = default;
	explicit FSofraBodyAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TObjectPtr<UAnimSequence> AnimA = nullptr;
	TObjectPtr<UAnimSequence> AnimB = nullptr;
	float TimeA = 0.f;
	float TimeB = 0.f;
	float RateA = 1.f;
	float RateB = 1.f;
	float TargetAlpha = 0.f;
	float CurrentAlpha = 0.f;
	float BlendSpeed = 4.5f;
	bool bInitializedPhase = false;
	float PendingPhase = 0.f;

	// Omurga durus/egilme duzeltmesi (derece): durusta one egik, yuruyuste dik; dinamik SetBodyLean icin temel.
	float BasePitchA = 0.f;
	float BasePitchB = 0.f;
	float TargetLeanForward = 0.f;
	float TargetLeanSide = 0.f;
	float CurrentLeanForward = 0.f;
	float CurrentLeanSide = 0.f;
	float LeanInterpSpeed = 8.f;
	float TargetSpineYaw = 0.f;
	float CurrentSpineYaw = 0.f;
	float YawInterpSpeed = 14.f;

	// Kodla uzanan kol aktifken ayni taraftaki iskelet kolunu yumusakca gizle (cift kol olmasin).
	float TargetHideLeftArm = 0.f;
	float TargetHideRightArm = 0.f;
	float CurrentHideLeftArm = 0.f;
	float CurrentHideRightArm = 0.f;

	// Birinci sahis oyuncu govdesinde kafa/boyun kemiklerini sifirla (kameraya girmesin).
	bool bHideHead = false;
};

/** Blueprint gerektirmeyen iki durumlu govde animasyon ornegi. */
UCLASS()
class SOFRA_API USofraBodyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	void Configure(UAnimSequence* InAnimA, UAnimSequence* InAnimB, float InBlendSpeed = 4.5f, float InitialPhase = 0.f);
	void SetBlendState(float InTargetAlpha, float InRateA = 1.f, float InRateB = 1.f);
	void SetBaseSpinePitch(float InPitchA, float InPitchB);
	void SetSpineLean(float InForwardDeg, float InSideDeg, float InInterpSpeed = 8.f);
	void SetSpineYaw(float InYawDeg, float InInterpSpeed = 14.f);
	void SetArmHide(bool bRightArm, float HideAlpha);
	void SetHideHead(bool bInHideHead);
	float GetCyclePhaseB() const { return ReportedPhaseB; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return &Proxy; }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override {}

private:
	friend struct FSofraBodyAnimProxy;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> DesiredAnimA;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> DesiredAnimB;

	float DesiredRateA = 1.f;
	float DesiredRateB = 1.f;
	float DesiredTargetAlpha = 0.f;
	float DesiredBlendSpeed = 4.5f;
	float InitialPhaseValue = 0.f;
	bool bPhasePending = false;
	float DesiredBasePitchA = 0.f;
	float DesiredBasePitchB = 0.f;
	float DesiredLeanForward = 0.f;
	float DesiredLeanSide = 0.f;
	float DesiredLeanSpeed = 8.f;
	float DesiredSpineYaw = 0.f;
	float DesiredYawSpeed = 14.f;
	float DesiredHideLeftArm = 0.f;
	float DesiredHideRightArm = 0.f;
	bool bDesiredHideHead = false;
	float ReportedPhaseB = 0.f;

	UPROPERTY(Transient)
	FSofraBodyAnimProxy Proxy{ this };
};
