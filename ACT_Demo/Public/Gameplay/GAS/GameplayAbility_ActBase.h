// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayAbility_ActBase.generated.h"

/**
 * 
 */

USTRUCT()
struct FNotifyGameplayEffectRow : public FTableRowBase
{
	GENERATED_USTRUCT_BODY()

public:

	UPROPERTY(EditAnywhere, meta = (DisplayName = "游戏效果"))
	TSubclassOf<UGameplayEffect> GameplayEffect;
};

UCLASS()
class ACT_DEMO_API UGameplayAbility_ActBase : public UGameplayAbility
{
	GENERATED_BODY()
	UGameplayAbility_ActBase(const FObjectInitializer& ObjectInitializer);
	
public:
	UPROPERTY(EditDefaultsOnly, Category = MontageAbility, meta = (DisplayName = "蒙太奇"))
	TObjectPtr<UAnimMontage> 	MontageToPlay;

	UPROPERTY(EditDefaultsOnly, Category = MontageAbility, meta = (DisplayName = "播放速率"))
	float	PlayRate;

	UPROPERTY(EditDefaultsOnly, Category = MontageAbility, meta = (DisplayName = "片段名称"))
	FName	SectionName = NAME_Default;;
	
	UPROPERTY(EditDefaultsOnly, Category = MontageAbility, meta = (DisplayName = "技能期间应用的游戏效果"))
	TArray<TSubclassOf<UGameplayEffect>> GameplayEffectClassesWhileAnimating;
	
	UPROPERTY()
	UDataTable* GlobalNotify2GE = nullptr;
	
	TArray<FActiveGameplayEffectHandle>	AppliedEffects;
	TMultiMap<FName, FActiveGameplayEffectHandle> NotifyAppliedEffects;
	
protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	UFUNCTION()
	void OnNotifyBeginReceived(FName NotifyName, const FBranchingPointNotifyPayload& BranchingPointNotifyPayload);
	UFUNCTION()
	void OnNotifyEndReceived(FName NotifyName, const FBranchingPointNotifyPayload& BranchingPointNotifyPayload);
	
private:
	TWeakObjectPtr<UAnimInstance> BoundAnimInstance;
	int32 MontageInstanceID = INDEX_NONE;

	void ReleaseMontageAndEffects(UAbilitySystemComponent& AbilitySystemComponent);
	void ApplyAbilityEffects(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo);
	void OnMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 EndedInstanceID);
	bool LoadNotify2GEDataTable();
};
