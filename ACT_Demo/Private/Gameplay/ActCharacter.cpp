// Fill out your copyright notice in the Description page of Project Settings.


#include "ACT_Demo/Public/Gameplay/ActCharacter.h"

#include "AbilitySystemComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedPlayerInput.h"
#include "MotionWarpingComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Gameplay/LockOn/ActLockOnComponent.h"

// Sets default values
AActCharacter::AActCharacter()
{
 	// 允许该角色每帧调用 Tick()
 	// 如果无需调用 Tick，可以关闭以提升性能
	PrimaryActorTick.bCanEverTick = true;

	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(35.0f, 90.0f);

	// Configure character movement
	GetCharacterMovement()->MaxWalkSpeed = 400.0f;

	// create the camera boom
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	CameraBoom->SetupAttachment(RootComponent);

	CameraBoom->TargetArmLength = 200.0f;
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->bEnableCameraRotationLag = true;

	// create the orbiting camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	LockOnComponent = CreateDefaultSubobject<UActLockOnComponent>(TEXT("LockOnComponent"));
	
	// Motion Warping
	MotionWarpingComponent = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarpingComponent"));
	
	// ASC
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->RegisterGameplayTagEvent(InputCollectingTag, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &AActCharacter::OnInputCollectingStateChanged);

	// set the player tag
	Tags.Add(FName("Player"));

}

// Called when the game starts or when spawned
void AActCharacter::BeginPlay()
{
	LockOnComponent->InitializeRig(FollowCamera, CameraBoom);
	Super::BeginPlay();
}

void AActCharacter::UnPossessed()
{
	LockOnComponent->ClearLock();
	Super::UnPossessed();
}

// Called every frame
void AActCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

// Called to bind functionality to input
void AActCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 设置操作绑定
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		// 移动
		if (MoveAction)
		{
			EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AActCharacter::Move);
		}

		// 视角
		if (ViewAction)
		{
			EnhancedInputComponent->BindAction(ViewAction, ETriggerEvent::Triggered, this, &AActCharacter::Look);
		}
		if (GamepadViewAction)
		{
			EnhancedInputComponent->BindAction(GamepadViewAction, ETriggerEvent::Triggered, this, &AActCharacter::LookWithGamepad);
			EnhancedInputComponent->BindAction(GamepadViewAction, ETriggerEvent::Completed, this, &AActCharacter::LookWithGamepad);
			EnhancedInputComponent->BindAction(GamepadViewAction, ETriggerEvent::Canceled, this, &AActCharacter::LookWithGamepad);
		}
		if (LockOnAction)
		{
			EnhancedInputComponent->BindAction(LockOnAction, ETriggerEvent::Started, LockOnComponent.Get(), &UActLockOnComponent::ToggleLock);
		}

		// 攻击
		if (CommonAttackAction)
		{
			EnhancedInputComponent->BindAction(CommonAttackAction, ETriggerEvent::Started, this, &AActCharacter::OnCommonAttackPressed);
		}
		if (SpecialAttackAction)
		{
			EnhancedInputComponent->BindAction(SpecialAttackAction, ETriggerEvent::Started, this, &AActCharacter::OnSpecialAttackPressed);
		}

		// 动作
		if (JumpAction)
		{
			EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AActCharacter::OnJumpPressed);
		}
		if (DodgeAction)
		{
			EnhancedInputComponent->BindAction(DodgeAction, ETriggerEvent::Started, this, &AActCharacter::OnDodgePressed);
		}
		if (DefenceAction)
		{
			EnhancedInputComponent->BindAction(DefenceAction, ETriggerEvent::Started, this, &AActCharacter::OnDefencePressed);
			EnhancedInputComponent->BindAction(DefenceAction, ETriggerEvent::Ongoing, this, &AActCharacter::OnDefenceTriggered);
			EnhancedInputComponent->BindAction(DefenceAction, ETriggerEvent::Completed, this, &AActCharacter::OnDefenceReleased);
		}
	}
}

void AActCharacter::Move(const FInputActionValue& Value)
{
	// input is a Vector2D
	const FVector2D MovementVector = Value.Get<FVector2D>();
	
	// route the input
	DoMove(MovementVector.X, MovementVector.Y);
}

void AActCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D LookAxisVector = Value.Get<FVector2D>();

	// route the input
	if (!LockOnComponent->HandleLook(LookAxisVector, false))
		DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void AActCharacter::LookWithGamepad(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!LockOnComponent->HandleLook(Axis, true))
		DoLook(Axis.X, Axis.Y);
}

void AActCharacter::OnCommonAttackPressed()
{
	DoCommonAttack();
}

void AActCharacter::OnSpecialAttackPressed()
{
	DoSpecialAttack();
}

void AActCharacter::OnJumpPressed()
{
	if (CanJump())
		Jump();
}

void AActCharacter::OnDodgePressed()
{
	DoDodge();
}

void AActCharacter::OnDefencePressed()
{
	DoDefence(IE_Pressed);
}

void AActCharacter::OnDefenceTriggered()
{
	DoDefence(IE_Repeat);
}

void AActCharacter::OnDefenceReleased()
{
	DoDefence(IE_Released);
}

void AActCharacter::DoMove(const float Right, const float Forward)
{
	if (GetController() != nullptr)
	{
		// find out which way is forward
		const FRotator Rotation = LockOnComponent->GetLockedPoint() ? FollowCamera->GetComponentRotation() : GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
		
		if (Forward != 0.f || Right != 0.f)
		{
			const auto ASC = GetAbilitySystemComponent();
			if (ASC != nullptr && ASC->HasMatchingGameplayTag(RecoveringTag))
			{
				ASC->CancelAbilities(&ActionTagContainer);
				//ASC->CancelAllAbilities();
			}
		}
	}
}

void AActCharacter::DoLook(const float Yaw, const float Pitch)
{
	//if (LockOn->HandleLook(FVector2D(Yaw, Pitch), false)) return;
	if (GetController() != nullptr)
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AActCharacter::DoCommonAttack()
{
	UE_LOG(LogTemp, Log, TEXT("Common Attack Pressed"));
	const auto ASC = GetAbilitySystemComponent();
	if (ASC == nullptr) return;
		
	if (ASC->HasMatchingGameplayTag(InputCollectingTag))
	{
		CachedMovementInput = GetCurrentMovementInput();
		CachedActionInput = EActGameActionInput::CommonAttack;
	}
	else
	{
		TryActivateAbilityByInput(EActGameActionInput::CommonAttack);
	}
}

void AActCharacter::DoSpecialAttack()
{
	UE_LOG(LogTemp, Log, TEXT("Special Attack Pressed"));
	const auto ASC = GetAbilitySystemComponent();
	if (ASC == nullptr) return;
		
	if (ASC->HasMatchingGameplayTag(InputCollectingTag))
	{
		CachedMovementInput = GetCurrentMovementInput();
		CachedActionInput = EActGameActionInput::SpecialAttack;
	}
	else
	{
		TryActivateAbilityByInput(EActGameActionInput::SpecialAttack);
	}
}

void AActCharacter::DoDodge()
{
	UE_LOG(LogTemp, Log, TEXT("Dodge Pressed"));
	const auto ASC = GetAbilitySystemComponent();
	if (ASC == nullptr) return;
		
	if (ASC->HasMatchingGameplayTag(InputCollectingTag))
	{
		CachedMovementInput = GetCurrentMovementInput();
		CachedActionInput = EActGameActionInput::Dodge;
	}
	else
	{
		TryActivateAbilityByInput(EActGameActionInput::Dodge);
	}
	
}

void AActCharacter::DoDefence(const EInputEvent InputEvent)
{
	UE_LOG(LogTemp, Log, TEXT("Defence Pressed, %d"), static_cast<int32>(InputEvent));
	const auto ASC = GetAbilitySystemComponent();
	if (ASC == nullptr) return;
	
	if (InputEvent == IE_Released)
	{
		if (CachedActionInput == EActGameActionInput::Defence)
		{
			CachedMovementInput = FVector2D::ZeroVector;
			CachedActionInput = EActGameActionInput::None;
		}
		TryActivateAbilityByInput(EActGameActionInput::Defence, EInputEvent::IE_Released);
	}
	else
	{
		if (ASC->HasMatchingGameplayTag(InputCollectingTag))
		{
			CachedMovementInput = GetCurrentMovementInput();
			CachedActionInput = EActGameActionInput::Defence;
		}
		else
		{
			TryActivateAbilityByInput(EActGameActionInput::Defence, EInputEvent::IE_Pressed);
		}
	}
}

FName AActCharacter::GetActionAbility(const EActGameActionInput Input, const EInputEvent InputEvent, const FVector2D MovementInput) const
{
	if (ComboAbilityTable == nullptr) return NAME_None;
	
	FName NextComboAbility = NAME_None;
	
	for (const FName RowName: ComboAbilityTable->GetRowNames())
	{
		const FGameplayAbilityComboTableRow* Row = ComboAbilityTable->FindRow<FGameplayAbilityComboTableRow>(RowName, TEXT("GetNextComboAbility"));
		if (Row == nullptr) continue;

		if (Row->RequiredInput == Input
		 && Row->InputEvent == InputEvent
		 && CheckMovementRequirementSatisfied(Row->MovementRequirement, MovementInput)
		 && Row->RequiredIncludeTag.RequirementsMet(GetAbilitySystemComponent()->GetOwnedGameplayTags()))
		{
			return RowName;
		}
	}

	return NAME_None;
}

void AActCharacter::SetupComboAbilityTable(UDataTable* InComboAbilityTable)
{
	const auto ASC = GetAbilitySystemComponent();
	
	if (ASC == nullptr) return;
	
	if (ComboAbilityTable != nullptr)
	{
		// 移除被赋予的能力
		ComboAbilityTable->ForeachRow<FGameplayAbilityComboTableRow>(TEXT("SetupComboAbilityTable"), [&](const FName& RowName, const FGameplayAbilityComboTableRow& Row)
			{
				if (const auto Spec = ASC->FindAbilitySpecFromClass(Row.GameplayAbility))
				{
					ASC->ClearAbility(Spec->Handle);
				}
			}
		);
	}
	
	ComboAbilityTable = InComboAbilityTable;
	
	// 赋予新的能力
	ComboAbilityTable->ForeachRow<FGameplayAbilityComboTableRow>(TEXT("SetupComboAbilityTable"), [&](const FName& RowName, const FGameplayAbilityComboTableRow& Row)
		{
			if (ASC->FindAbilitySpecFromClass(Row.GameplayAbility) != nullptr) return;
			ASC->GiveAbility(FGameplayAbilitySpec(Row.GameplayAbility, 1));
		}
	);
}

FVector2D AActCharacter::GetCurrentMovementInput() const
{
	if (MoveAction == nullptr) return FVector2D::ZeroVector;

	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (const UEnhancedPlayerInput* PlayerInput = Cast<UEnhancedPlayerInput>(PC->PlayerInput))
		{
			return PlayerInput->GetActionValue(MoveAction).Get<FVector2D>();
		}
	}
	return FVector2D::ZeroVector;
}

void AActCharacter::OnInputCollectingStateChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("OnInputCollectingStateChanged - No input"));
		// 停止收集输入，尝试激活技能
		const auto NextAction = GetActionAbility(CachedActionInput, IE_Pressed, CachedMovementInput);
		
		// 消费缓存
		CachedMovementInput = FVector2D::ZeroVector;
		CachedActionInput = EActGameActionInput::None;
		
		if (NextAction == NAME_None) return;
		
		ActivateAbilityByActionRowName(NextAction);
	}
}

bool AActCharacter::TryActivateAbilityByInput(const EActGameActionInput Input, const EInputEvent InputEvent)
{
	const auto ASC = GetAbilitySystemComponent();
	if (ASC == nullptr) return false;
	
	const auto NextAction = GetActionAbility(Input, InputEvent, GetCurrentMovementInput());
	if (NextAction == NAME_None) return false;
	
	UE_LOG(LogTemp, Log, TEXT("TryActivateClass Ability: %s"), *NextAction.ToString());
	
	return ActivateAbilityByActionRowName(NextAction);
}

bool AActCharacter::CheckMovementRequirementSatisfied(const EActGameMovementInputRequirement MovementInputRequirement, const FVector2D MovementInput) const
{
	switch (MovementInputRequirement)
	{
	case EActGameMovementInputRequirement::None:
		return true;
	case EActGameMovementInputRequirement::AnyMovement:
		return !MovementInput.IsNearlyZero();
	case EActGameMovementInputRequirement::AnyStatic:
		return MovementInput.IsNearlyZero();
	default: ;
	}
	
	if (MovementInput.IsNearlyZero()) return false;
	const auto CharacterForwardXY = GetActorForwardVector().GetSafeNormal2D();
	const auto CharacterRightXY = GetActorRightVector().GetSafeNormal2D();
	const auto CameraForwardXY = FollowCamera->GetForwardVector().GetSafeNormal2D();
	const auto CameraRightXY = FollowCamera->GetRightVector().GetSafeNormal2D();
	const auto MovementInputXY = MovementInput.X * CameraRightXY + MovementInput.Y * CameraForwardXY;
	
	switch (MovementInputRequirement)
	{
	case EActGameMovementInputRequirement::Forward:
		return CharacterForwardXY.Dot(MovementInputXY) > 0.5f;
	case EActGameMovementInputRequirement::Backward:
		return CharacterForwardXY.Dot(MovementInputXY) < -0.5f;
	case EActGameMovementInputRequirement::Left:
		return CharacterRightXY.Dot(MovementInputXY) <= -0.5f;
	case EActGameMovementInputRequirement::Right:
		return CharacterRightXY.Dot(MovementInputXY) >=  0.5f;
	default:
		return false;
	}
}

bool AActCharacter::ActivateAbilityByActionRowName(const FName RowName)
{
	const auto ASC = GetAbilitySystemComponent();
	if (ASC == nullptr || RowName == NAME_None) return false;
	const auto RowData = ComboAbilityTable->FindRow<FGameplayAbilityComboTableRow>(RowName, TEXT("ActivateAbilityByActionRowName"));
	if (RowData == nullptr || RowData->GameplayAbility == nullptr) return false;
	
	UpdateMotionWarpingTargeting(RowData);
	
	return ASC->TryActivateAbilityByClass(RowData->GameplayAbility);
}

void AActCharacter::UpdateMotionWarpingTargeting(const FGameplayAbilityComboTableRow* RowData)
{
	if (!RowData->AutoTargeting) return;
	
	//MotionWarpingComponent->AddOrUpdateWarpTargetFromLocation(FName("AutoTarget"), GetActorLocation() + GetActorForwardVector() * RowData->MaxTargetingRange, GetActorRotation());
}
