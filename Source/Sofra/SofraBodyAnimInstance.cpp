#include "SofraBodyAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimTypes.h"
#include "AnimationRuntime.h"
#include "BonePose.h"

namespace
{
	FCompactPoseBoneIndex FindBodyBone(const FBoneContainer& Bones, const TCHAR* Prefixed, const TCHAR* Short)
	{
		const int32 IdxA = Bones.GetPoseBoneIndexForBoneName(FName(Prefixed));
		if (IdxA != INDEX_NONE)
		{
			return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(IdxA));
		}
		const int32 IdxB = Bones.GetPoseBoneIndexForBoneName(FName(Short));
		if (IdxB != INDEX_NONE)
		{
			return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(IdxB));
		}
		return FCompactPoseBoneIndex(INDEX_NONE);
	}

	void ApplySpineLeanToPose(FCompactPose& Pose, float ForwardDeg, float SideDeg, float YawDeg)
	{
		if (FMath::Abs(ForwardDeg) < 0.05f && FMath::Abs(SideDeg) < 0.05f && FMath::Abs(YawDeg) < 0.05f)
		{
			return;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		struct FSpineSpec { const TCHAR* Prefixed; const TCHAR* Short; float FwdW; float SideW; float YawW; };
		static const FSpineSpec Specs[] = {
			{ TEXT("mixamorig:Spine"),  TEXT("Spine"),  0.24f, 0.25f, 0.15f },
			{ TEXT("mixamorig:Spine1"), TEXT("Spine1"), 0.30f, 0.30f, 0.30f },
			{ TEXT("mixamorig:Spine2"), TEXT("Spine2"), 0.32f, 0.30f, 0.35f },
			{ TEXT("mixamorig:Neck"),   TEXT("Neck"),   0.14f, 0.15f, 0.20f },
		};

		FCSPose<FCompactPose> CSPose;
		for (const FSpineSpec& Spec : Specs)
		{
			const FCompactPoseBoneIndex Idx = FindBodyBone(Bones, Spec.Prefixed, Spec.Short);
			if (Idx == INDEX_NONE)
			{
				continue;
			}
			CSPose.InitPose(Pose);
			const FQuat BoneCSQ = CSPose.GetComponentSpaceTransform(Idx).GetRotation();
			// Mixamo iskeletinde +Y ileri, +Z yukari, +X sol:
			// (-1,0,0) etrafinda +aci one eger; (0,-1,0) etrafinda +aci saga eger; (0,0,1) etrafinda +aci saga cevirir.
			const FQuat DeltaFwd(FVector(-1.f, 0.f, 0.f), FMath::DegreesToRadians(ForwardDeg * Spec.FwdW));
			const FQuat DeltaSide(FVector(0.f, -1.f, 0.f), FMath::DegreesToRadians(SideDeg * Spec.SideW));
			const FQuat DeltaYaw(FVector(0.f, 0.f, 1.f), FMath::DegreesToRadians(YawDeg * Spec.YawW));
			const FQuat CSDelta = DeltaYaw * DeltaSide * DeltaFwd;
			const FQuat LocalDelta = BoneCSQ.Inverse() * CSDelta * BoneCSQ;
			Pose[Idx].SetRotation((Pose[Idx].GetRotation() * LocalDelta).GetNormalized());
		}
	}
}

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

void USofraBodyAnimInstance::SetBaseSpinePitch(float InPitchA, float InPitchB)
{
	DesiredBasePitchA = FMath::Clamp(InPitchA, -45.f, 45.f);
	DesiredBasePitchB = FMath::Clamp(InPitchB, -45.f, 45.f);
}

void USofraBodyAnimInstance::SetSpineLean(float InForwardDeg, float InSideDeg, float InInterpSpeed)
{
	DesiredLeanForward = FMath::Clamp(InForwardDeg, -30.f, 60.f);
	DesiredLeanSide = FMath::Clamp(InSideDeg, -40.f, 40.f);
	DesiredLeanSpeed = FMath::Max(InInterpSpeed, 0.5f);
}

void USofraBodyAnimInstance::SetSpineYaw(float InYawDeg, float InInterpSpeed)
{
	DesiredSpineYaw = FMath::Clamp(InYawDeg, -45.f, 45.f);
	DesiredYawSpeed = FMath::Max(InInterpSpeed, 0.5f);
}

void USofraBodyAnimInstance::SetArmHide(bool bRightArm, float HideAlpha)
{
	const float Clamped = FMath::Clamp(HideAlpha, 0.f, 1.f);
	if (bRightArm)
	{
		DesiredHideRightArm = Clamped;
	}
	else
	{
		DesiredHideLeftArm = Clamped;
	}
}

void USofraBodyAnimInstance::SetHideHead(bool bInHideHead)
{
	bDesiredHideHead = bInHideHead;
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
		BasePitchA = Inst->DesiredBasePitchA;
		BasePitchB = Inst->DesiredBasePitchB;
		TargetLeanForward = Inst->DesiredLeanForward;
		TargetLeanSide = Inst->DesiredLeanSide;
		LeanInterpSpeed = Inst->DesiredLeanSpeed;
		TargetSpineYaw = Inst->DesiredSpineYaw;
		YawInterpSpeed = Inst->DesiredYawSpeed;
		TargetHideLeftArm = Inst->DesiredHideLeftArm;
		TargetHideRightArm = Inst->DesiredHideRightArm;
		bHideHead = Inst->bDesiredHideHead;
		const float LenB = AnimB ? AnimB->GetPlayLength() : 0.f;
		Inst->ReportedPhaseB = (LenB > KINDA_SMALL_NUMBER) ? FMath::Frac(TimeB / LenB) : 0.f;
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
	CurrentLeanForward = FMath::FInterpTo(CurrentLeanForward, TargetLeanForward, DeltaSeconds, LeanInterpSpeed);
	CurrentLeanSide = FMath::FInterpTo(CurrentLeanSide, TargetLeanSide, DeltaSeconds, LeanInterpSpeed);
	CurrentSpineYaw = FMath::FInterpTo(CurrentSpineYaw, TargetSpineYaw, DeltaSeconds, YawInterpSpeed);
	const float HideRateL = (TargetHideLeftArm > CurrentHideLeftArm) ? 14.f : 6.f;
	const float HideRateR = (TargetHideRightArm > CurrentHideRightArm) ? 14.f : 6.f;
	if (bHideHead)
	{
		CurrentHideLeftArm = TargetHideLeftArm;
		CurrentHideRightArm = TargetHideRightArm;
	}
	else
	{
		CurrentHideLeftArm = FMath::FInterpTo(CurrentHideLeftArm, TargetHideLeftArm, DeltaSeconds, HideRateL);
		CurrentHideRightArm = FMath::FInterpTo(CurrentHideRightArm, TargetHideRightArm, DeltaSeconds, HideRateR);
	}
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
	}
	else if (AnimB && (!AnimA || CurrentAlpha >= 0.999f))
	{
		AnimB->GetAnimationPose(OutData, FAnimExtractContext(static_cast<double>(TimeB), false));
	}
	else
	{
		FPoseContext CtxA(this);
		FPoseContext CtxB(this);
		FAnimationPoseData DataA(CtxA);
		FAnimationPoseData DataB(CtxB);
		AnimA->GetAnimationPose(DataA, FAnimExtractContext(static_cast<double>(TimeA), false));
		AnimB->GetAnimationPose(DataB, FAnimExtractContext(static_cast<double>(TimeB), false));
		FAnimationRuntime::BlendTwoPosesTogether(DataA, DataB, 1.f - CurrentAlpha, OutData);
	}

	const float TotalPitch = FMath::Lerp(BasePitchA, BasePitchB, CurrentAlpha) + CurrentLeanForward;
	ApplySpineLeanToPose(Output.Pose, TotalPitch, CurrentLeanSide, CurrentSpineYaw);

	// Kodla uzanan kol varken ayni taraftaki iskelet kol zincirini omuz altina katla (cift kol olmasin).
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (CurrentHideRightArm > 0.005f)
	{
		const FCompactPoseBoneIndex Idx = FindBodyBone(Bones, TEXT("mixamorig:RightArm"), TEXT("RightArm"));
		if (Idx != INDEX_NONE)
		{
			const float Scale = FMath::Lerp(1.f, 0.001f, FMath::SmoothStep(0.f, 1.f, CurrentHideRightArm));
			Output.Pose[Idx].SetScale3D(FVector(Scale));
		}
	}
	if (CurrentHideLeftArm > 0.005f)
	{
		const FCompactPoseBoneIndex Idx = FindBodyBone(Bones, TEXT("mixamorig:LeftArm"), TEXT("LeftArm"));
		if (Idx != INDEX_NONE)
		{
			const float Scale = FMath::Lerp(1.f, 0.001f, FMath::SmoothStep(0.f, 1.f, CurrentHideLeftArm));
			Output.Pose[Idx].SetScale3D(FVector(Scale));
		}
	}
	if (bHideHead)
	{
		const FCompactPoseBoneIndex NeckIdx = FindBodyBone(Bones, TEXT("mixamorig:Neck"), TEXT("Neck"));
		if (NeckIdx != INDEX_NONE)
		{
			Output.Pose[NeckIdx].SetScale3D(FVector(0.001f));
		}
		const FCompactPoseBoneIndex HeadIdx = FindBodyBone(Bones, TEXT("mixamorig:Head"), TEXT("Head"));
		if (HeadIdx != INDEX_NONE)
		{
			Output.Pose[HeadIdx].SetScale3D(FVector(0.001f));
		}
	}
	return true;
}
