#pragma once

#include "Gameplay/Damage/ActDamageable.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ActDamageLibrary.generated.h"

UCLASS()
class ACT_DEMO_API UActDamageLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 在目标的权威端分发一次伤害，直接返回受击方的处理结果。不会自动发送 RPC。
	 * 目标无效、无权威、未实现接口，或伤害值非正、非有限时，不分发并返回默认结果。
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="ACT|伤害", meta=(DisplayName="施加 ACT 伤害"))
	static FActDamageResult ApplyActDamage(AActor* Target, const FActDamageInfo& DamageInfo);
};
