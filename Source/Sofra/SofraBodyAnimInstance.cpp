#include "SofraBodyAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimTypes.h"
#include "AnimationRuntime.h"

void USofraBodyAnimInstance::Configure(UAnimSequence* InAnimA, UAnimSequence* InAnimB, float InBlendSpeed, float InitialPhase)
{
	DesiredAnimA = InAnimA;
	DesiredAnimB = InAnimB;
	DesiredBlendSpeed = FMath::Max(InBlendSpeed, 0.1f);
	InitialPhaseValue = FMath::Frac(FMath::Max(InitialPhase, 0.f));
	bPhasePending = true;
}

void USofraBodyAnimInstance::SetBlendState(float InTargetAlpha, float InRateA, float InRateB)
{
	DesiredTargetAlpha = FMath::Clamp(InTargetAlpha, 0.f, 1.f);
	DesiredRateA = FMath::Clamp(InRateA, 0.f, 4.f);
	DesiredRateB = FMath::Clamp(InRateB, 0.f, 4.f);
}

void FSofraBodyAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (USofraBodyAnimInstance* Inst = Cast<USofraBodyAnimInstance>(InAnimInstance))
	{
		AnimA = Inst->DesiredAnimA;
		AnimB = Inst->DesiredAnimB;
		RateA = Inst->DesiredRateA;
		RateB = Inst->DesiredRateB;
		TargetAlpha = Inst->DesiredTargetAlpha;
		BlendSpeed = Inst->DesiredBlendSpeed;
		if (Inst->bPhasePending)
		{
			PendingPhase = Inst->InitialPhaseValue;
			bInitializedPhase = false;
			Inst->bPhasePending = false;
		}
	}
}

void FSofraBodyAnimProxy::Update(float DeltaSeconds)
{
	auto Advance = [](UAnimSequence* Seq, float& Time, float Rate, float Dt, bool bInitPhase, float Phase)
	{
		if (!Seq)
		{
			return;
		}
		const float Len = Seq->GetPlayLength();
		if (Len <= KINDA_SMALL_NUMBER)
		{
			Time = 0.f;
			return;
		}
		if (bInitPhase)
		{
			Time = Phase * Len;
		}
		Time = FMath::Fmod(Time + Dt * Rate, Len);
		if (Time < 0.f)
		{
			Time += Len;
		}
	};

	const bool bApplyPhase = !bInitializedPhase;
	Advance(AnimA, TimeA, RateA, DeltaSeconds, bApplyPhase, PendingPhase);
	Advance(AnimB, TimeB, RateB, DeltaSeconds, bApplyPhase, PendingPhase);
	bInitializedPhase = true;
	CurrentAlpha = FMath::FInterpConstantTo(CurrentAlpha, TargetAlpha, DeltaSeconds, BlendSpeed);
}

bool FSofraBodyAnimProxy::Evaluate(FPoseContext& Output)
{
	if (!AnimA && !AnimB)
	{
		return false;
	}

	FAnimationPoseData OutData(Output);
	if (AnimA && (!AnimB || CurrentAlpha <= 0.001f))
	{
		AnimA->GetAnimationPose(OutData, FAnimExtractContext(static_cast<double>(TimeA), false));
		return true;
	}
	if (AnimB && (!AnimA || CurrentAlpha >= 0.999f))
	{
		AnimB->GetAnimationPose(OutData, FAnimExtractContext(static_cast<double>(TimeB), false));
		return true;
	}

	FPoseContext CtxA(this);
	FPoseContext CtxB(this);
	FAnimationPoseData DataA(CtxA);
	FAnimationPoseData DataB(CtxB);
	AnimA->GetAnimationPose(DataA, FAnimExtractContext(static_cast<double>(TimeA), false));
	AnimB->GetAnimationPose(DataB, FAnimExtractContext(static_cast<double>(TimeB), false));
	FAnimationRuntime::BlendTwoPosesTogether(DataA, DataB, 1.f - CurrentAlpha, OutData);
	return true;
}
