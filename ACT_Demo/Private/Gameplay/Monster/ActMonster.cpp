#include "Gameplay/Monster/ActMonster.h"

#include "Gameplay/LockOn/ActLockTargetComponent.h"

AActMonster::AActMonster()
{
	LockTargetComponent = CreateDefaultSubobject<UActLockTargetComponent>(TEXT("LockTargetComponent"));
	LockTargetComponent->SetupAttachment(GetRootComponent());
}

FActDamageResult AActMonster::ReceiveDamage_Implementation(const FActDamageInfo& DamageInfo)
{
	// 预留怪物受击结算入口。
	return {};
}
