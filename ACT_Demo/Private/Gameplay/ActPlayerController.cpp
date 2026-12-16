// Fill out your copyright notice in the Description page of Project Settings.


#include "ACT_Demo/Public/Gameplay/ActPlayerController.h"

#include "EnhancedInputSubsystems.h"

void AActPlayerController::BeginPlay()
{
	Super::BeginPlay();
}

void AActPlayerController::SetupInputComponent()
{
	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
		// add the input mapping context
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}
		}
	}
}