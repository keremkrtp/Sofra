#pragma once

#include "CoreMinimal.h"

class UPoseableMeshComponent;

/**
 * Koddan surulen iskelet (Mixamo adli kemikler, Scripts/rig/rig_guest.py ile uretilen meshler).
 * Dinlenme pozunu (A pozu) bir kez okur; kemikleri bilesen uzayinda yonlendirir.
 * Aim: kemigin dinlenmedeki yonu yeni yone, dinlenmedeki kutup vektoru yeni kutba gelir (bukulme ve burulma).
 */
struct SOFRA_API FSofraSkeleton
{
	struct FBone
	{
		FName Name;  // kisa ad (Spine2, LeftArm ...)
		FName Bone;  // meshteki ad (onek ':' ya da '_' ile ya da oneksiz)
		FQuat RefRot = FQuat::Identity;
		FVector RefPos = FVector::ZeroVector;
		/** FBX donusumunden gelen kemik olcegi (1 olmayabilir): olcek degistirilirken ve kemige gore yer olculurken kullanilir. */
		FVector RefScale = FVector::OneVector;
		FVector RefDir = FVector::UpVector;
		float Length = 0.f;
	};

	/** Meshi yukler, kemikleri okur. Mesh ya da kemik yoksa false (bilesen gizlenir). */
	bool Init(UPoseableMeshComponent* InComp, const TCHAR* Package, const TCHAR* ObjectName);
	bool IsValid() const { return Comp != nullptr && Bones.Num() > 0; }

	const FBone* Find(const TCHAR* Name) const;
	FVector Location(const TCHAR* Name) const;
	/** Kemigin o anki bilesen uzayi donusumu. */
	FTransform Transform(const TCHAR* Name) const;
	void SetLocation(const TCHAR* Name, const FVector& Location) const;
	void SetRotation(const TCHAR* Name, const FQuat& Rotation) const;
	void SetScale(const TCHAR* Name, float Scale) const;
	void Aim(const TCHAR* Name, const FVector& NewDir, const FVector& NewPole, const FVector& RefPole) const;

	/** Yukari ekseni +X'e dogru Angle (radyan) kadar yatiran donus (one egilme). */
	static FQuat Tilt(float Angle);

	UPoseableMeshComponent* Comp = nullptr;
	TArray<FBone> Bones;
};
