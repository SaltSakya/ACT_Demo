#include "Gameplay/GAS/ActAttributeSet.h"

#include "Net/UnrealNetwork.h"

void UActAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// 即使预测值与服务器一致，也需要让 GAS 收到通知并校正聚合器。
	DOREPLIFETIME_CONDITION_NOTIFY(UActAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UActAttributeSet, AttackPower, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UActAttributeSet, Defense, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UActAttributeSet, CriticalChance, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UActAttributeSet, CriticalMultiplier, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UActAttributeSet, MoveSpeed, COND_None, REPNOTIFY_Always);
}

void UActAttributeSet::ClampAttribute(const FGameplayAttribute& Attribute, float& Value)
{
	if (Attribute == GetCriticalChanceAttribute())
	{
		Value = FMath::Clamp(Value, 0.f, 1.f);
	}
	else if (Attribute == GetHealthAttribute() || Attribute == GetMoveSpeedAttribute())
	{
		Value = FMath::Max(0.f, Value);
	}
}

void UActAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	ClampAttribute(Attribute, NewValue);
}

void UActAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	// 持续 GE 可单独改变当前值。只限制计算结果，移除效果时仍能恢复基础值。
	ClampAttribute(Attribute, NewValue);
}

void UActAttributeSet::OnRep_Health(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UActAttributeSet, Health, OldValue);
}

void UActAttributeSet::OnRep_AttackPower(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UActAttributeSet, AttackPower, OldValue);
}

void UActAttributeSet::OnRep_Defense(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UActAttributeSet, Defense, OldValue);
}

void UActAttributeSet::OnRep_CriticalChance(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UActAttributeSet, CriticalChance, OldValue);
}

void UActAttributeSet::OnRep_CriticalMultiplier(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UActAttributeSet, CriticalMultiplier, OldValue);
}

void UActAttributeSet::OnRep_MoveSpeed(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UActAttributeSet, MoveSpeed, OldValue);
}
