#include "Gameplay/Damage/ActDamageLibrary.h"

#include "GameFramework/Actor.h"

FActDamageResult UActDamageLibrary::ApplyActDamage(AActor* Target, const FActDamageInfo& DamageInfo)
{
	if (!IsValid(Target) || Target->IsActorBeingDestroyed() || !Target->HasAuthority() ||
		!Target->Implements<UActDamageable>() || !FMath::IsFinite(DamageInfo.Damage) || DamageInfo.Damage <= 0.f)
	{
		return {};
	}

	// 只规范化副本，攻击方可以复用同一份命中参数。Execute_ 同时支持 C++ 与纯蓝图实现。
	FActDamageInfo Hit = DamageInfo;
	Hit.DamageDirection = Hit.DamageDirection.ContainsNaN() ? FVector::ZeroVector : Hit.DamageDirection.GetSafeNormal();
	return IActDamageable::Execute_ReceiveDamage(Target, Hit);
}
