#include "SofraSkeleton.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"

namespace
{
	FQuat Frame(const FVector& InDir, const FVector& InPole)
	{
		const FVector Dir = InDir.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		FVector Pole = InPole - Dir * FVector::DotProduct(InPole, Dir);
		if (!Pole.Normalize())
		{
			Pole = FVector::UpVector - Dir * Dir.Z;
			if (!Pole.Normalize()) { Pole = FVector::ForwardVector; }
		}
		return FMatrix(Dir, Pole, FVector::CrossProduct(Dir, Pole), FVector::ZeroVector).ToQuat();
	}
}

bool FSofraSkeleton::Init(UPoseableMeshComponent* InComp, const TCHAR* Package, const TCHAR* ObjectName)
{
	Comp = nullptr;
	Bones.Reset();
	if (!InComp || !FPackageName::DoesPackageExist(Package))
	{
		return false;
	}
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), Package, ObjectName));
	if (!Mesh)
	{
		return false;
	}

	const FReferenceSkeleton& RefSkel = Mesh->GetRefSkeleton();
	const TArray<FTransform>& LocalPose = RefSkel.GetRefBonePose();
	TArray<FTransform> CompPose;
	CompPose.SetNum(LocalPose.Num());
	for (int32 Index = 0; Index < LocalPose.Num(); ++Index)
	{
		const int32 Parent = RefSkel.GetParentIndex(Index);
		CompPose[Index] = Parent >= 0 ? LocalPose[Index] * CompPose[Parent] : LocalPose[Index];
	}
	auto Resolve = [&RefSkel](const TCHAR* Short) -> int32
	{
		for (const TCHAR* Prefix : { TEXT("mixamorig:"), TEXT("mixamorig_"), TEXT("") })
		{
			const int32 Found = RefSkel.FindBoneIndex(FName(*FString::Printf(TEXT("%s%s"), Prefix, Short)));
			if (Found != INDEX_NONE) { return Found; }
		}
		return INDEX_NONE;
	};
	struct FDef { const TCHAR* Name; const TCHAR* Child; };
	static const FDef Defs[] = {
		{ TEXT("Hips"), TEXT("Spine") }, { TEXT("Spine"), TEXT("Spine1") }, { TEXT("Spine1"), TEXT("Spine2") },
		{ TEXT("Spine2"), TEXT("Neck") }, { TEXT("Neck"), TEXT("Head") }, { TEXT("Head"), nullptr },
		{ TEXT("LeftShoulder"), TEXT("LeftArm") }, { TEXT("LeftArm"), TEXT("LeftForeArm") }, { TEXT("LeftForeArm"), TEXT("LeftHand") }, { TEXT("LeftHand"), nullptr },
		{ TEXT("RightShoulder"), TEXT("RightArm") }, { TEXT("RightArm"), TEXT("RightForeArm") }, { TEXT("RightForeArm"), TEXT("RightHand") }, { TEXT("RightHand"), nullptr },
		{ TEXT("LeftUpLeg"), TEXT("LeftLeg") }, { TEXT("LeftLeg"), TEXT("LeftFoot") }, { TEXT("LeftFoot"), TEXT("LeftToeBase") },
		{ TEXT("RightUpLeg"), TEXT("RightLeg") }, { TEXT("RightLeg"), TEXT("RightFoot") }, { TEXT("RightFoot"), TEXT("RightToeBase") },
	};
	TArray<FBone> Found;
	for (const FDef& Def : Defs)
	{
		const int32 Index = Resolve(Def.Name);
		if (Index == INDEX_NONE)
		{
			UE_LOG(LogTemp, Warning, TEXT("SofraSkeleton: %s icinde kemik yok: %s"), ObjectName, Def.Name);
			return false;
		}
		FBone Bone;
		Bone.Name = Def.Name;
		Bone.Bone = RefSkel.GetBoneName(Index);
		Bone.RefRot = CompPose[Index].GetRotation();
		Bone.RefPos = CompPose[Index].GetLocation();
		Bone.RefScale = CompPose[Index].GetScale3D();
		if (Def.Child)
		{
			const int32 Child = Resolve(Def.Child);
			const FVector ToChild = Child != INDEX_NONE ? CompPose[Child].GetLocation() - Bone.RefPos : FVector::UpVector;
			Bone.RefDir = ToChild.GetSafeNormal();
			Bone.Length = ToChild.Size();
		}
		Found.Add(Bone);
	}
	// El kemiginin cocugu yok: dinlenmede on kolun devami.
	for (const TCHAR* Side : { TEXT("Left"), TEXT("Right") })
	{
		const FName ForeName(*FString::Printf(TEXT("%sForeArm"), Side));
		const FName HandName(*FString::Printf(TEXT("%sHand"), Side));
		const FBone* Fore = Found.FindByPredicate([&ForeName](const FBone& B) { return B.Name == ForeName; });
		FBone* HandBone = Found.FindByPredicate([&HandName](const FBone& B) { return B.Name == HandName; });
		HandBone->RefDir = Fore->RefDir;
		HandBone->Length = 16.f;
	}

	InComp->SetSkinnedAssetAndUpdate(Mesh, true);
	if (InComp->BoneSpaceTransforms.Num() != LocalPose.Num())
	{
		InComp->AllocateTransformData();
	}
	Comp = InComp;
	Bones = MoveTemp(Found);
	return true;
}

const FSofraSkeleton::FBone* FSofraSkeleton::Find(const TCHAR* Name) const
{
	const FName Key(Name);
	return Bones.FindByPredicate([&Key](const FBone& Bone) { return Bone.Name == Key; });
}

FVector FSofraSkeleton::Location(const TCHAR* Name) const
{
	const FBone* Bone = Find(Name);
	return (Bone && Comp) ? Comp->GetBoneLocationByName(Bone->Bone, EBoneSpaces::ComponentSpace) : FVector::ZeroVector;
}

FTransform FSofraSkeleton::Transform(const TCHAR* Name) const
{
	const FBone* Bone = Find(Name);
	return (Bone && Comp) ? Comp->GetBoneTransformByName(Bone->Bone, EBoneSpaces::ComponentSpace) : FTransform::Identity;
}

void FSofraSkeleton::SetLocation(const TCHAR* Name, const FVector& Location) const
{
	if (const FBone* Bone = Find(Name))
	{
		FTransform Xf = Comp->GetBoneTransformByName(Bone->Bone, EBoneSpaces::ComponentSpace);
		Xf.SetLocation(Location);
		Comp->SetBoneTransformByName(Bone->Bone, Xf, EBoneSpaces::ComponentSpace);
	}
}

void FSofraSkeleton::SetRotation(const TCHAR* Name, const FQuat& Rotation) const
{
	if (const FBone* Bone = Find(Name))
	{
		FTransform Xf = Comp->GetBoneTransformByName(Bone->Bone, EBoneSpaces::ComponentSpace);
		Xf.SetRotation(Rotation.GetNormalized());
		Comp->SetBoneTransformByName(Bone->Bone, Xf, EBoneSpaces::ComponentSpace);
	}
}

void FSofraSkeleton::SetScale(const TCHAR* Name, float Scale) const
{
	if (const FBone* Bone = Find(Name))
	{
		FTransform Xf = Comp->GetBoneTransformByName(Bone->Bone, EBoneSpaces::ComponentSpace);
		Xf.SetScale3D(Bone->RefScale * Scale);
		Comp->SetBoneTransformByName(Bone->Bone, Xf, EBoneSpaces::ComponentSpace);
	}
}

void FSofraSkeleton::Aim(const TCHAR* Name, const FVector& NewDir, const FVector& NewPole, const FVector& RefPole) const
{
	if (const FBone* Bone = Find(Name))
	{
		const FQuat Delta = Frame(NewDir, NewPole) * Frame(Bone->RefDir, RefPole).Inverse();
		SetRotation(Name, Delta * Bone->RefRot);
	}
}

FQuat FSofraSkeleton::Tilt(float Angle)
{
	return FQuat::FindBetweenNormals(FVector::UpVector, FVector(FMath::Sin(Angle), 0.f, FMath::Cos(Angle)));
}
