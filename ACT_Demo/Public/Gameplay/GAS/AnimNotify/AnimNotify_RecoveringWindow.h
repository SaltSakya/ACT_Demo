// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AnimNotifies/AnimNotify_PlayMontageNotify.h"
#include "AnimNotify_RecoveringWindow.generated.h"

/**
 * 
 */
UCLASS(meta=(DisplayName="恢复窗口"))
class ACT_DEMO_API UAnimNotify_RecoveringWindow : public UAnimNotify_PlayMontageNotifyWindow
{
	GENERATED_BODY()
	UAnimNotify_RecoveringWindow(const FObjectInitializer& ObjectInitializer);
};
