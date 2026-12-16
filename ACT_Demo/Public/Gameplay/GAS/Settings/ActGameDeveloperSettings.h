// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ActGameDeveloperSettings.generated.h"

/**
 * 
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "ACT游戏设置"))
class ACT_DEMO_API UActGameDeveloperSettings : public UDeveloperSettings
{
	GENERATED_BODY()
	
public:
	UPROPERTY(Config, EditDefaultsOnly, Category=Gameplay, meta=(DisplayName = "全局通知-GE映射表", AllowedClasses="/Script/Engine.DataTable", RequiredAssetDataTags = "RowStructure=/Script/ACT_Demo.NotifyGameplayEffectRow"))
	FSoftObjectPath GlobalNotify2GETableName;
};
