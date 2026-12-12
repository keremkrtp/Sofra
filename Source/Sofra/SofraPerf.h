// Performans ayarlari: iskeletli govdelerin golge/animasyon maliyeti (kalite ayari ve -SofraBench).
#pragma once

#include "CoreMinimal.h"

class AActor;
class USkeletalMeshComponent;

namespace SofraPerf
{
	/** -SofraNoSkel: iskeletli govdeler yokmus gibi statik govdeye dus (olcum icin). */
	bool NoSkel();

	/**
	 * Her kare govde kurulumundan cagrilir. sofra.SkelShadow: 0 golge yok, 1 golge (her kare gecersiz),
	 * 2 golge ama yalniz govde hareket ederken gecersiz (bos durusta onbellekten). sofra.AnimFreeze: 1 poz sabit.
	 * bPoseChanging: govde belirgin hareket ediyor (egilme gecisi, durtme, yurume).
	 */
	void ApplyBody(USkeletalMeshComponent* Body, bool bPoseChanging);

	/** Oturan misafir: ApplyBody + sofra.SkelShadow=2 iken golge onbellegi (yalniz belirgin harekette yenilenir). */
	void TickShadowCache(AActor* Actor, USkeletalMeshComponent* Body);
}
