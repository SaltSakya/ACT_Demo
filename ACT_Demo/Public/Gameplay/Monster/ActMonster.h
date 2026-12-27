#pragma once

#include "GameFramework/Character.h"
#include "Gameplay/Damage/ActDamageable.h"
#include "ActMonster.generated.h"

class UActLockTargetComponent;

/** 使用角色移动组件的普通怪物基类。具体外观和锁定部位由子类配置。 */
UCLASS(Blueprintable)
class ACT_DEMO_API AActMonster : public ACharacter, public IActDamageable
{
	GENERATED_BODY()

public:
	AActMonster();

	virtual FActDamageResult ReceiveDamage_Implementation(const FActDamageInfo& DamageInfo) override;

protected:
	/** 未添加独立的锁定点时，玩家默认瞄准此组件的位置。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(DisplayName="锁定目标组件"))
	TObjectPtr<UActLockTargetComponent> LockTargetComponent;
};
