#pragma once

#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "Gameplay/Damage/ActDamageable.h"
#include "ActMonster.generated.h"

class UAbilitySystemComponent;
class UActAttributeSet;
class UActLockTargetComponent;
class UActMonsterComponent;
struct FOnAttributeChangeData;

/** 使用角色移动组件的普通怪物基类。具体外观和锁定部位由子类配置。 */
UCLASS(Blueprintable)
class ACT_DEMO_API AActMonster : public ACharacter, public IAbilitySystemInterface, public IActDamageable
{
	GENERATED_BODY()

public:
	AActMonster();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystemComponent.Get(); }
	virtual FActDamageResult ReceiveDamage_Implementation(const FActDamageInfo& DamageInfo) override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(DisplayName="怪物组件"))
	TObjectPtr<UActMonsterComponent> MonsterComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(DisplayName="技能系统组件"))
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	/** 与玩家共用属性定义，每只怪物独立持有自己的属性值。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性", meta=(DisplayName="角色属性集"))
	TObjectPtr<UActAttributeSet> Attributes;

	/** 未添加独立的锁定点时，玩家默认瞄准此组件的位置。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(DisplayName="锁定目标组件"))
	TObjectPtr<UActLockTargetComponent> LockTargetComponent;

private:
	void OnMoveSpeedChanged(const FOnAttributeChangeData& Change);
	FDelegateHandle MoveSpeedChangedHandle;
};
