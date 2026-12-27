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
#include "Gameplay/GAS/ActAttributeSet.h"
#include "Gameplay/LockOn/ActLockOnComponent.h"
#include "Gameplay/LockOn/ActLockTargetComponent.h"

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
	// ASC 在 InitializeComponent 中自动注册角色持有的属性集子对象。
	Attributes = CreateDefaultSubobject<UActAttributeSet>(TEXT("ActAttributes"));
	AbilitySystemComponent->RegisterGameplayTagEvent(InputCollectingTag, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &AActCharacter::OnInputCollectingStateChanged);

	// set the player tag
	Tags.Add(FName("Player"));

}

FActDamageResult AActCharacter::ReceiveDamage_Implementation(const FActDamageInfo& DamageInfo)
{
	// 预留受击结算入口，暂不修改角色属性。
	return {};
}

void AActCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 此时蓝图对 MaxWalkSpeed 的配置已经生效。只在初始化时读取一次，后续由 GE 驱动。
	if (HasAuthority())
	{
		Attributes->SetMoveSpeed(GetCharacterMovement()->MaxWalkSpeed);
	}
}

void AActCharacter::BeginPlay()
{
	LockOnComponent->InitializeRig(FollowCamera, CameraBoom);
	AbilitySystemComponent->OnAbilityEnded.AddUObject(this, &AActCharacter::OnActionEnded);
	MoveSpeedChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UActAttributeSet::GetMoveSpeedAttribute()).AddUObject(this, &AActCharacter::OnMoveSpeedChanged);
	GetCharacterMovement()->MaxWalkSpeed = Attributes->GetMoveSpeed();
	Super::BeginPlay();
}

void AActCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UActAttributeSet::GetMoveSpeedAttribute()).Remove(MoveSpeedChangedHandle);
	AbilitySystemComponent->OnAbilityEnded.RemoveAll(this);
	ClearAttackWarp();
	Super::EndPlay(EndPlayReason);
}

void AActCharacter::OnMoveSpeedChanged(const FOnAttributeChangeData& Change)
{
	GetCharacterMovement()->MaxWalkSpeed = Change.NewValue;
}

void AActCharacter::UnPossessed()
{
	ClearAttackWarp();
	LockOnComponent->ClearLock();
	Super::UnPossessed();
}

void AActCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	LockOnComponent->UpdateCameraFocus();
	Super::CalcCamera(DeltaTime, OutResult);
	OutResult.Rotation.Pitch = LockOnComponent->LimitViewPitch(FRotator::NormalizeAxis(OutResult.Rotation.Pitch));
}

// Called every frame
void AActCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 控制器已合并鼠标和手柄输入。在弹簧臂更新前限制自由视角，避免到达边界后继续累积输入。
	if (Controller && Controller->IsLocalPlayerController() && !LockOnComponent->GetLockedPoint())
	{
		FRotator View = Controller->GetControlRotation();
		const double Pitch = FRotator::NormalizeAxis(View.Pitch);
		View.Pitch = LockOnComponent->UpdateFreePitch(Pitch, DeltaTime);
		if (View.Pitch != Pitch) Controller->SetControlRotation(View);
	}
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
		const FVector2D MovementInput = CachedMovementInput;
		const auto NextAction = GetActionAbility(CachedActionInput, IE_Pressed, MovementInput);
		
		// 消费缓存
		CachedMovementInput = FVector2D::ZeroVector;
		CachedActionInput = EActGameActionInput::None;
		
		if (NextAction == NAME_None) return;
		
		ActivateAbilityByActionRowName(NextAction, MovementInput);
	}
}

bool AActCharacter::TryActivateAbilityByInput(const EActGameActionInput Input, const EInputEvent InputEvent)
{
	const auto ASC = GetAbilitySystemComponent();
	if (ASC == nullptr) return false;
	
	const FVector2D MovementInput = GetCurrentMovementInput();
	const auto NextAction = GetActionAbility(Input, InputEvent, MovementInput);
	if (NextAction == NAME_None) return false;
	
	UE_LOG(LogTemp, Log, TEXT("TryActivateClass Ability: %s"), *NextAction.ToString());
	
	return ActivateAbilityByActionRowName(NextAction, MovementInput);
}

FVector AActCharacter::GetCameraRelativeDirection(FVector2D MovementInput) const
{
	const FVector CameraForward = FollowCamera->GetForwardVector().GetSafeNormal2D();
	const FVector CameraRight = FollowCamera->GetRightVector().GetSafeNormal2D();
	return MovementInput.X * CameraRight + MovementInput.Y * CameraForward;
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
	const FVector MovementInputXY = GetCameraRelativeDirection(MovementInput);
	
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

bool AActCharacter::ActivateAbilityByActionRowName(FName RowName, FVector2D MovementInput)
{
	const auto ASC = GetAbilitySystemComponent();
	if (!ASC || !ComboAbilityTable || RowName.IsNone()) return false;
	const auto RowData = ComboAbilityTable->FindRow<FGameplayAbilityComboTableRow>(RowName, TEXT("ActivateAbilityByActionRowName"));
	if (RowData == nullptr || RowData->GameplayAbility == nullptr) return false;

	// 激活失败时保留正在播放的攻击目标。激活可能同步结束技能，返回后重新查找 Spec。
	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(RowData->GameplayAbility);
	if (!Spec) return false;
	const FGameplayAbilitySpecHandle Handle = Spec->Handle;
	const float MaxRange = RowData->AutoTargeting ? RowData->MaxTargetingRange : 0.f;
	const float FollowRange = FMath::Min(RowData->FollowRange, MaxRange);
	if (!ASC->TryActivateAbility(Handle)) return false;
	Spec = ASC->FindAbilitySpecFromHandle(Handle);
	if (Spec && Spec->IsActive())
	{
		UpdateMotionWarpingTargeting(Handle, MovementInput, MaxRange, FollowRange);
	}
	return true;
}

void AActCharacter::UpdateMotionWarpingTargeting(FGameplayAbilitySpecHandle Ability,
	FVector2D MovementInput, float MaxRange, float FollowRange)
{
	ClearAttackWarp();
	if (MaxRange <= 0.f || WarpTargetName.IsNone()) return;

	const auto Candidate = LockOnComponent->FindAttackTarget(GetCameraRelativeDirection(MovementInput).GetSafeNormal2D(),
		AttackTargetHalfAngle, MaxRange);
	if (!Candidate.Point) return; // 空挥时使用蒙太奇原本的根运动。

	AttackWarp.Ability = Ability;
	AttackWarp.Name = WarpTargetName;
	AttackWarp.Origin = GetActorLocation();
	AttackWarp.Range = MaxRange;
	const FVector ToTarget = Candidate.Point->GetComponentLocation() - AttackWarp.Origin;
	const FRotator Facing(0.0, ToTarget.Rotation().Yaw, 0.0);

	// 中距离只记录出招时的位置，超距时沿目标方向截到本招的最大距离。
	if (FollowRange <= 0.f || ToTarget.SizeSquared() > FMath::Square(FollowRange))
	{
		const FVector Destination = AttackWarp.Origin + ToTarget.GetClampedToMaxSize(AttackWarp.Range);
		MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(AttackWarp.Name, Destination, Facing);
		return;
	}

	// 近距离跟随实际锁定部位。校正初始朝向，兼容使用目标旋转的扭曲窗口。
	AttackWarp.Target = Candidate.Target;
	AttackWarp.LastSampleTime = GetWorld()->GetTimeSeconds();
	AttackWarp.LastValidTransform = FTransform(Facing, Candidate.Point->GetComponentLocation());
	const FQuat RotationOffset = Candidate.Point->GetComponentQuat().Inverse() * Facing.Quaternion();
	MotionWarpingComponent->AddOrUpdateWarpTargetFromComponent(AttackWarp.Name, Candidate.Point, NAME_None, true,
		EWarpTargetLocationOffsetDirection::TargetsForwardVector, FVector::ZeroVector, RotationOffset.Rotator());
	Candidate.Target->OnLocksBroken.AddUObject(this, &AActCharacter::FreezeAttackTarget);
	MotionWarpingComponent->OnPreUpdate.AddDynamic(this, &AActCharacter::ValidateAttackTarget);
}

void AActCharacter::ValidateAttackTarget(UMotionWarpingComponent* Warping)
{
	const FMotionWarpingTarget* Warp = Warping->FindWarpTarget(AttackWarp.Name);
	// 外部移除或替换了跟随目标时，不再重新创建这个目标。
	if (!Warp || !Warp->bFollowComponent)
	{
		StopFollowingAttackTarget();
		AttackWarp = {};
		return;
	}
	const USceneComponent* Point = Warp->Component.Get();
	if (!Point || !Point->IsRegistered() || !AttackWarp.Target.IsValid() ||
		!AttackWarp.Target->IsRegistered() || !AttackWarp.Target->IsTargetable())
	{
		FreezeAttackTarget();
		return;
	}

	// 始终从起手位置量距离，避免攻击者向前移动时把可追击范围一起向前推。
	const double Now = GetWorld()->GetTimeSeconds();
	// 出招与首次根运动更新可能在同一帧，期间目标仍可能正常移动。
	const double Elapsed = Now > AttackWarp.LastSampleTime ? Now - AttackWarp.LastSampleTime : GetWorld()->GetDeltaSeconds();
	const double MaxStep = MaxTargetFollowSpeed * Elapsed;
	const FVector Location = Point->GetComponentLocation();
	if (FVector::DistSquared(Location, AttackWarp.Origin) > FMath::Square(AttackWarp.Range) ||
		FVector::DistSquared(Location, AttackWarp.LastValidTransform.GetLocation()) > FMath::Square(MaxStep))
	{
		FreezeAttackTarget();
		return;
	}
	AttackWarp.LastValidTransform = Warp->GetTargetTrasform();
	AttackWarp.LastSampleTime = Now;
}

void AActCharacter::StopFollowingAttackTarget()
{
	if (AttackWarp.Target.IsValid()) AttackWarp.Target->OnLocksBroken.RemoveAll(this);
	AttackWarp.Target.Reset();
	MotionWarpingComponent->OnPreUpdate.RemoveDynamic(this, &AActCharacter::ValidateAttackTarget);
}

void AActCharacter::FreezeAttackTarget()
{
	// 断锁、瞬移或超距时只冻结这一次攻击。之后即使重新接锁，也不把当前招式拉向新目标。
	StopFollowingAttackTarget();
	MotionWarpingComponent->AddOrUpdateWarpTargetFromTransform(AttackWarp.Name, AttackWarp.LastValidTransform);
}

void AActCharacter::ClearAttackWarp()
{
	if (AttackWarp.Name.IsNone()) return;
	StopFollowingAttackTarget();
	MotionWarpingComponent->RemoveWarpTarget(AttackWarp.Name);
	AttackWarp = {};
}

void AActCharacter::OnActionEnded(const FAbilityEndedData& Ended)
{
	// 连段中旧技能的结束通知可能晚于下一招的激活。
	if (Ended.AbilitySpecHandle == AttackWarp.Ability) ClearAttackWarp();
}
