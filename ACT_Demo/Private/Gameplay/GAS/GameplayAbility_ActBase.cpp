// Fill out your copyright notice in the Description page of Project Settings.


#include "Gameplay/GAS/GameplayAbility_ActBase.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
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
	if (!IsEndAbilityValid(Handle, ActorInfo)) return;

	// Montage and GE callbacks may cancel the ability before its handles are recorded.
	FScopedTargetListLock ActivationLock(*ActorInfo->AbilitySystemComponent.Get(), *this);
	UAnimInstance* AnimInstance = ActorInfo->GetAnimInstance();
	if (!AnimInstance || !MontageToPlay || MontageToPlay->SlotAnimTracks.IsEmpty() ||
		!CommitCheck(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AnimInstance->StopSlotAnimation(0, MontageToPlay->SlotAnimTracks[0].SlotName);
	if (AnimInstance->Montage_Play(MontageToPlay, PlayRate) <= 0.f)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(MontageToPlay);
	if (!MontageInstance)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	BoundAnimInstance = AnimInstance;
	MontageInstanceID = MontageInstance->GetInstanceID();
	MontageInstance->OnMontageEnded.BindUObject(this, &UGameplayAbility_ActBase::OnMontageEnded, MontageInstanceID);
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AnimInstance->OnPlayMontageNotifyBegin.AddDynamic(this, &UGameplayAbility_ActBase::OnNotifyBeginReceived);
	AnimInstance->OnPlayMontageNotifyEnd.AddDynamic(this, &UGameplayAbility_ActBase::OnNotifyEndReceived);

	if (SectionName != NAME_None)
	{
		AnimInstance->Montage_JumpToSection(SectionName, MontageToPlay);
	}
	ApplyAbilityEffects(Handle, ActorInfo);
}

void UGameplayAbility_ActBase::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo)) return;
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &UGameplayAbility_ActBase::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}

	{
		// Removing a window effect can synchronously activate the next action.
		TGuardValue<bool> EndingGuard(bIsAbilityEnding, true);
		ReleaseMontageAndEffects(*ActorInfo->AbilitySystemComponent.Get());
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGameplayAbility_ActBase::ReleaseMontageAndEffects(UAbilitySystemComponent& AbilitySystemComponent)
{
	if (UAnimInstance* AnimInstance = BoundAnimInstance.Get())
	{
		AnimInstance->OnPlayMontageNotifyBegin.RemoveDynamic(this, &UGameplayAbility_ActBase::OnNotifyBeginReceived);
		AnimInstance->OnPlayMontageNotifyEnd.RemoveDynamic(this, &UGameplayAbility_ActBase::OnNotifyEndReceived);
		if (FAnimMontageInstance* MontageInstance = AnimInstance->GetMontageInstanceForID(MontageInstanceID))
		{
			if (MontageInstance->OnMontageEnded.IsBoundToObject(this))
			{
				MontageInstance->OnMontageEnded.Unbind();
			}
			if (MontageInstance->IsActive())
			{
				AnimInstance->Montage_Stop(0.25f, MontageInstance->Montage);
			}
		}
	}
	BoundAnimInstance.Reset();
	MontageInstanceID = INDEX_NONE;

	for (FActiveGameplayEffectHandle EffectHandle : AppliedEffects)
	{
		AbilitySystemComponent.RemoveActiveGameplayEffect(EffectHandle);
	}
	AppliedEffects.Reset();
	for (const auto& NotifyEffectPair : NotifyAppliedEffects)
	{
		AbilitySystemComponent.RemoveActiveGameplayEffect(NotifyEffectPair.Value);
	}
	NotifyAppliedEffects.Reset();
}

void UGameplayAbility_ActBase::OnNotifyBeginReceived(FName NotifyName,
	const FBranchingPointNotifyPayload& BranchingPointNotifyPayload)
{
	if (MontageInstanceID == INDEX_NONE || BranchingPointNotifyPayload.MontageInstanceID != MontageInstanceID || !GlobalNotify2GE) return;

	// 查找通知对应的GE
	FNotifyGameplayEffectRow* NotifyRow = GlobalNotify2GE->FindRow<FNotifyGameplayEffectRow>(NotifyName, TEXT("OnNotifyBeginReceived"));
	if (!NotifyRow || !NotifyRow->GameplayEffect) return;

	// 应用GE
	UAbilitySystemComponent* const AbilitySystemComponent = CurrentActorInfo->AbilitySystemComponent.Get();
	if (AbilitySystemComponent)
	{
		FScopedTargetListLock EffectLock(*AbilitySystemComponent, *this);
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
	if (MontageInstanceID == INDEX_NONE || BranchingPointNotifyPayload.MontageInstanceID != MontageInstanceID) return;
	// 移除GE
	UAbilitySystemComponent* const AbilitySystemComponent = CurrentActorInfo->AbilitySystemComponent.Get();
	if (AbilitySystemComponent)
	{
		if (FActiveGameplayEffectHandle* EffectHandlePtr = NotifyAppliedEffects.Find(NotifyName))
		{
			const FActiveGameplayEffectHandle EffectHandle = *EffectHandlePtr;
			NotifyAppliedEffects.RemoveSingle(NotifyName, EffectHandle);
			AbilitySystemComponent->RemoveActiveGameplayEffect(EffectHandle);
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

void UGameplayAbility_ActBase::OnMontageEnded(UAnimMontage* Montage, bool bInterrupted, int32 EndedInstanceID)
{
	if (EndedInstanceID == MontageInstanceID)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bInterrupted);
	}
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


