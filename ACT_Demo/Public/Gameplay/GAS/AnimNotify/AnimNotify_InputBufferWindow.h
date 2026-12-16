// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AnimNotifies/AnimNotify_PlayMontageNotify.h"
#include "AnimNotify_InputBufferWindow.generated.h"

/**
 * 
 */
UCLASS(meta=(DisplayName="输入缓冲窗口"))
class ACT_DEMO_API UAnimNotify_InputBufferWindow : public UAnimNotify_PlayMontageNotifyWindow
{
	GENERATED_BODY()
	UAnimNotify_InputBufferWindow(const FObjectInitializer& InitializerModule);
};
