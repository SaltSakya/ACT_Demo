// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayEffectTypes.h"
#include "GameFramework/Character.h"
#include "Gameplay/Damage/ActDamageable.h"
#include "ActCharacter.generated.h"

class UMotionWarpingComponent;
class UActAttributeSet;
class UActLockOnComponent;
class UActLockTargetComponent;
struct FAbilityEndedData;
struct FOnAttributeChangeData;
struct FInputActionValue;
class UInputAction;
class UCameraComponent;
class UGameplayAbility;
class USpringArmComponent;
class UAbilitySystemComponent;

UENUM(BlueprintType)
enum class EActGameActionInput: uint8
{
	None			UMETA(DisplayName="无操作"),
	CommonAttack	UMETA(DisplayName="普通攻击"),
	SpecialAttack	UMETA(DisplayName="特殊攻击"),
	Jump			UMETA(DisplayName="跳跃"),
	Dodge			UMETA(DisplayName="闪避"),
	Defence			UMETA(DisplayName="防御"),
};

UENUM(BlueprintType)
enum class EActGameMovementInputRequirement: uint8
{
	None			UMETA(DisplayName="无需求"),
	AnyMovement		UMETA(DisplayName="任意移动"),
	AnyStatic		UMETA(DisplayName="任意静止"),
	Forward			UMETA(DisplayName="前向移动"),
	Backward		UMETA(DisplayName="背向移动"),
	Left			UMETA(DisplayName="向左移动"),
	Right			UMETA(DisplayName="向右移动"),
};

USTRUCT(BlueprintType)
struct FGameplayAbilityComboTableRow : public FTableRowBase
{
	GENERATED_USTRUCT_BODY()

public:
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "要求Tag"))
	FGameplayTagRequirements RequiredIncludeTag;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "输入需求"))
	EActGameActionInput RequiredInput = EActGameActionInput::None;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "输入事件"))
	TEnumAsByte<EInputEvent> InputEvent = IE_Pressed;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "移动需求"))
	EActGameMovementInputRequirement MovementRequirement = EActGameMovementInputRequirement::None;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "自动索敌"))
	bool AutoTargeting = false;
	
	/** 从本次出招位置量起，限制运动扭曲的目标点。 */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "最大索敌范围", ClampMin="0", Units="cm"))
	float MaxTargetingRange = 500.0f;

	/** 起手时位于此距离内才跟随目标部位，设为 0 时始终使用起手位置快照。 */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "近距离跟随范围", ClampMin="0", Units="cm", EditCondition="AutoTargeting"))
	float FollowRange = 200.f;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "游戏技能"))
	TSubclassOf<UGameplayAbility> GameplayAbility;
};

UCLASS()
class ACT_DEMO_API AActCharacter : public ACharacter, public IAbilitySystemInterface, public IActDamageable
{
	GENERATED_BODY()
	
	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true", DisplayName="弹簧臂"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true", DisplayName="摄像机"))
	TObjectPtr<UCameraComponent> FollowCamera;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true", DisplayName="运动扭曲组件"))
	TObjectPtr<UMotionWarpingComponent> MotionWarpingComponent;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true", DisplayName="技能系统组件"))
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性", meta=(AllowPrivateAccess="true", DisplayName="角色属性集"))
	TObjectPtr<UActAttributeSet> Attributes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true", DisplayName="锁定组件"))
	TObjectPtr<UActLockOnComponent> LockOnComponent;
	
protected:
	/** 自由视角的最低俯仰角，负值表示俯视。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="相机", meta=(ClampMin="-89.9", ClampMax="89.9", Units="deg", DisplayName="非锁定俯仰角下限"))
	float FreePitchMin = -89.9f;

	/** 自由视角的最高俯仰角，正值表示仰视。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="相机", meta=(ClampMin="-89.9", ClampMax="89.9", Units="deg", DisplayName="非锁定俯仰角上限"))
	float FreePitchMax = 89.9f;

	/** 与攻击蒙太奇的 Motion Warping 通知中 Warp Target Name 对应。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="动作|自动索敌")
	FName WarpTargetName = TEXT("Vault");

	/** 未锁定时，分别以移动方向和角色朝向为中心搜索的水平半角。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="动作|自动索敌", meta=(DisplayName="索敌半角", ClampMin="0", ClampMax="180", Units="deg"))
	float AttackTargetHalfAngle = 45.f;

	/** 跟随部位的移动速度超过此值时，本招冻结在上一次有效位置。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="动作|自动索敌", meta=(DisplayName="最大目标跟随速度", ClampMin="0", Units="cm/s"))
	float MaxTargetFollowSpeed = 1200.f;

	/** 移动输入操作 */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* MoveAction;

	/** 视角输入操作 */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* ViewAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> GamepadViewAction;

	UPROPERTY(EditDefaultsOnly, Category="Input")
	TObjectPtr<UInputAction> LockOnAction;

	/** 普通攻击输入操作 */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* CommonAttackAction;

	/** 特殊攻击输入操作 */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* SpecialAttackAction;
	
	/** 跳跃输入操作 */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* JumpAction;
	
	/** 闪避输入操作 */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* DodgeAction;
	
	/** 防御输入操作 */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* DefenceAction;

public:
	// Sets default values for this character's properties
	AActCharacter();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystemComponent.Get(); }
	virtual FActDamageResult ReceiveDamage_Implementation(const FActDamageInfo& DamageInfo) override;
	virtual void PostInitializeComponents() override;
	
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UnPossessed() override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	FVector2f GetFreePitchLimits() const { return FVector2f(FreePitchMin, FreePitchMax); }

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// Called to bind functionality to input
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

protected:
	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** Called for looking input */
	void Look(const FInputActionValue& Value);
	void LookWithGamepad(const FInputActionValue& Value);
	
	void OnCommonAttackPressed();
	void OnSpecialAttackPressed();
	void OnJumpPressed();
	void OnDodgePressed();
	void OnDefencePressed();
	void OnDefenceTriggered();
	void OnDefenceReleased();

public:
	
	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(const float Right, const float Forward);

	/** Handles look inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoLook(const float Yaw, const float Pitch);

	/** Handles combo attack pressed from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoCommonAttack();
	
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoSpecialAttack();
	
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoDodge();
	
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoDefence(const EInputEvent InputEvent);

private:
	/** 将 GAS 聚合后的当前移速同步给角色移动组件。 */
	void OnMoveSpeedChanged(const FOnAttributeChangeData& Change);
	FDelegateHandle MoveSpeedChangedHandle;

	const FGameplayTag InputCollectingTag = FGameplayTag::RequestGameplayTag(FName("ActGame.State.InputCollecting"));
	const FGameplayTag RecoveringTag = FGameplayTag::RequestGameplayTag(FName("ActGame.State.Recovering"));
	const FGameplayTag ActionTag = FGameplayTag::RequestGameplayTag(FName("ActGame.Action"));
	const FGameplayTagContainer ActionTagContainer = FGameplayTagContainer(ActionTag);
	
	UPROPERTY()
	TObjectPtr<UDataTable> ComboAbilityTable;

	/** 一次出招只选一次目标。冻结后保留静态目标，直到本招结束或被下一招接管。 */
	struct FAttackWarp
	{
		FGameplayAbilitySpecHandle Ability;
		FName Name;
		FVector Origin = FVector::ZeroVector;
		float Range = 0.f;
		TWeakObjectPtr<UActLockTargetComponent> Target;
		FTransform LastValidTransform = FTransform::Identity;
		double LastSampleTime = 0.0;
	};
	FAttackWarp AttackWarp;

	void OnActionEnded(const FAbilityEndedData& Ended);
	void ClearAttackWarp();
	void StopFollowingAttackTarget();
	void FreezeAttackTarget();
	/** 在 UE 读取本帧扭曲目标之前检查跟随条件，阻止瞬移位置参与根运动计算。 */
	UFUNCTION()
	void ValidateAttackTarget(UMotionWarpingComponent* Warping);

	UPROPERTY(BlueprintReadOnly, Category="Input", meta = (AllowPrivateAccess = "true", DisplayName = "最近移动输入"))
	FVector2D CurrentMovementInput = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Input", meta = (AllowPrivateAccess = "true", DisplayName = "缓存移动输入"))
	FVector2D CachedMovementInput = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Input", meta = (AllowPrivateAccess = "true", DisplayName = "缓存输入"))
	EActGameActionInput CachedActionInput = EActGameActionInput::None;
	
protected:
	UFUNCTION(BlueprintCallable, Category="ActUtils")
	FName GetActionAbility(const EActGameActionInput Input, const EInputEvent InputEvent = IE_Pressed, const FVector2D MovementInput = FVector2D::ZeroVector) const;
	UFUNCTION(BlueprintCallable, Category="ActUtils")
	void SetupComboAbilityTable(UDataTable* InComboAbilityTable);
	UFUNCTION(BlueprintCallable, Category="ActUtils")
	FVector2D GetCurrentMovementInput() const;
	
	void OnInputCollectingStateChanged(const FGameplayTag Tag, int32 NewCount);
	
///region Utils
	bool TryActivateAbilityByInput(const EActGameActionInput Input, const EInputEvent InputEvent = IE_Pressed);
	bool CheckMovementRequirementSatisfied(const EActGameMovementInputRequirement MovementInputRequirement, const FVector2D MovementInput) const;
	FVector GetCameraRelativeDirection(FVector2D MovementInput) const;
	bool ActivateAbilityByActionRowName(FName RowName, FVector2D MovementInput);
	/** 技能激活成功后按起手距离选择跟随、固定位置或沿目标方向截断。 */
	void UpdateMotionWarpingTargeting(FGameplayAbilitySpecHandle Ability, FVector2D MovementInput, float MaxRange, float FollowRange);
///endregion
};
