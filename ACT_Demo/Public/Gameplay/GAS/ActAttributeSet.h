#pragma once

#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "ActAttributeSet.generated.h"

/**
 * 角色基础属性。GAS 分别维护基础值和叠加 GE 后的当前值。
 * 新增属性时，配套添加 ATTRIBUTE_ACCESSORS_BASIC、OnRep 函数和 GetLifetimeReplicatedProps 中的注册。
 */
UCLASS()
class ACT_DEMO_API UActAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;

	/** 当前生命值。 */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Health, Category="角色属性", meta=(DisplayName="生命值"))
	FGameplayAttributeData Health{100.f};
	ATTRIBUTE_ACCESSORS_BASIC(UActAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_AttackPower, Category="角色属性", meta=(DisplayName="攻击力"))
	FGameplayAttributeData AttackPower{10.f};
	ATTRIBUTE_ACCESSORS_BASIC(UActAttributeSet, AttackPower)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Defense, Category="角色属性", meta=(DisplayName="防御力"))
	FGameplayAttributeData Defense{0.f};
	ATTRIBUTE_ACCESSORS_BASIC(UActAttributeSet, Defense)

	/** 取值 0 到 1，例如 0.2 表示 20% 暴击率。 */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_CriticalChance, Category="角色属性", meta=(DisplayName="暴击率"))
	FGameplayAttributeData CriticalChance{0.f};
	ATTRIBUTE_ACCESSORS_BASIC(UActAttributeSet, CriticalChance)

	/** 暴击时的总伤害倍率，例如 1.5 表示造成 150% 伤害。 */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_CriticalMultiplier, Category="角色属性", meta=(DisplayName="暴击倍率"))
	FGameplayAttributeData CriticalMultiplier{1.5f};
	ATTRIBUTE_ACCESSORS_BASIC(UActAttributeSet, CriticalMultiplier)

	/** 行走速度，单位为 cm/s。角色初始化时从 CMC 的 MaxWalkSpeed 读取基础值。 */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MoveSpeed, Category="角色属性", meta=(DisplayName="移动速度"))
	FGameplayAttributeData MoveSpeed;
	ATTRIBUTE_ACCESSORS_BASIC(UActAttributeSet, MoveSpeed)

private:
	static void ClampAttribute(const FGameplayAttribute& Attribute, float& Value);

	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_AttackPower(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_Defense(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_CriticalChance(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_CriticalMultiplier(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_MoveSpeed(const FGameplayAttributeData& OldValue);
};
