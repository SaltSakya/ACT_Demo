// Fill out your copyright notice in the Description page of Project Settings.


#include "Gameplay/GAS/GameplayAbility_ActBase.h"

#include "AbilitySystemComponent.h"
#include "Gameplay/GAS/Settings/ActGameDeveloperSettings.h"

UGameplayAbility_ActBase::UGameplayAbility_ActBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PlayRate = 1.f;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerInitiated;
	LoadNotify2GEDataTable();
}


void UGameplayAbility_ActBase::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo)) return;

	UAnimInstance* AnimInstance = ActorInfo->GetAnimInstance();

	if (MontageToPlay != nullptr && AnimInstance != nullptr/* && AnimInstance->GetActiveMontageInstance() == nullptr*/)
	{
		// 应用贯穿动画全城的GE
		ApplyAbilityEffects(Handle, ActorInfo);

		// 播放蒙太奇
		AnimInstance->StopSlotAnimation(0, MontageToPlay->SlotAnimTracks[0].SlotName);
		float const Duration = AnimInstance->Montage_Play(MontageToPlay, PlayRate);

		// 绑定蒙太奇结束回调
		FOnMontageEnded EndDelegate;
		EndDelegate.BindUObject(this, &UGameplayAbility_ActBase::OnMontageEnded);
		AnimInstance->Montage_SetEndDelegate(EndDelegate, MontageToPlay);
		
		// 绑定蒙太奇状态回调
		AnimInstance->OnPlayMontageNotifyBegin.AddDynamic(this, &UGameplayAbility_ActBase::OnNotifyBeginReceived);
		AnimInstance->OnPlayMontageNotifyEnd.AddDynamic(this, &UGameplayAbility_ActBase::OnNotifyEndReceived);

		// 片段跳转
		if (SectionName != NAME_None)
		{
			AnimInstance->Montage_JumpToSection(SectionName);
		}
	}
	else
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
	}
}

void UGameplayAbility_ActBase::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	UAnimInstance* AnimInstance = ActorInfo->GetAnimInstance();
	if (AnimInstance->Montage_IsPlaying(MontageToPlay))
		AnimInstance->Montage_Stop(0.25, MontageToPlay);
	
	// 移除所有应用的GE
	if (UAbilitySystemComponent* const AbilitySystemComponent = ActorInfo->AbilitySystemComponent.Get())
	{
		// 移除技能GE
		for (FActiveGameplayEffectHandle EffectHandle : AppliedEffects)
		{
			AbilitySystemComponent->RemoveActiveGameplayEffect(EffectHandle);
		}
		
		// 移除通知添加的GE
		for (auto& NotifyEffectPair : NotifyAppliedEffects)
		{
			AbilitySystemComponent->RemoveActiveGameplayEffect(NotifyEffectPair.Value);
		}
	}
	
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGameplayAbility_ActBase::OnNotifyBeginReceived(FName NotifyName,
	const FBranchingPointNotifyPayload& BranchingPointNotifyPayload)
{
	if (GlobalNotify2GE == nullptr) return;

	// 查找通知对应的GE
	FNotifyGameplayEffectRow* NotifyRow = GlobalNotify2GE->FindRow<FNotifyGameplayEffectRow>(NotifyName, TEXT("OnNotifyBeginReceived"));
	if (NotifyRow == nullptr) return;

	// 应用GE
	UAbilitySystemComponent* const AbilitySystemComponent = CurrentActorInfo->AbilitySystemComponent.Get();
	if (AbilitySystemComponent)
	{
		FActiveGameplayEffectHandle EffectHandle = AbilitySystemComponent->ApplyGameplayEffectToSelf(NotifyRow->GameplayEffect->GetDefaultObject<UGameplayEffect>(), 1.f, MakeEffectContext(CurrentSpecHandle, CurrentActorInfo));
		if (EffectHandle.IsValid())
		{
			NotifyAppliedEffects.Add(NotifyName, EffectHandle);
		}
	}
}

void UGameplayAbility_ActBase::OnNotifyEndReceived(FName NotifyName,
	const FBranchingPointNotifyPayload& BranchingPointNotifyPayload)
{
	// 移除GE
	UAbilitySystemComponent* const AbilitySystemComponent = CurrentActorInfo->AbilitySystemComponent.Get();
	if (AbilitySystemComponent)
	{
		if (FActiveGameplayEffectHandle* EffectHandlePtr = NotifyAppliedEffects.Find(NotifyName))
		{
			AbilitySystemComponent->RemoveActiveGameplayEffect(*EffectHandlePtr);
			NotifyAppliedEffects.Remove(NotifyName);
		}
	}
}

void UGameplayAbility_ActBase::ApplyAbilityEffects(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo)
{
	// 应用技能 GE
	UAbilitySystemComponent* const AbilitySystemComponent = ActorInfo->AbilitySystemComponent.Get();
	
	for ( auto EffectClass : GameplayEffectClassesWhileAnimating )
	{
		if ( EffectClass )
		{
			FActiveGameplayEffectHandle EffectHandle = AbilitySystemComponent->ApplyGameplayEffectToSelf(EffectClass->GetDefaultObject<UGameplayEffect>(), 1.f, MakeEffectContext(Handle, ActorInfo));
			if (EffectHandle.IsValid())
			{
				AppliedEffects.Add(EffectHandle);
			}
		}
	}
}

void UGameplayAbility_ActBase::OnMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bInterrupted);
}

bool UGameplayAbility_ActBase::LoadNotify2GEDataTable()
{
	const UActGameDeveloperSettings* ActGameSettings = GetDefault<UActGameDeveloperSettings>();
	if (ActGameSettings->GlobalNotify2GETableName.IsValid())
	{
		GlobalNotify2GE = Cast<UDataTable>(ActGameSettings->GlobalNotify2GETableName.TryLoad());
		return true;
	}
	return false;
}


