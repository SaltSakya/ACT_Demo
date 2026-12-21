// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "GameFramework/Character.h"
#include "ActCharacter.generated.h"

class UMotionWarpingComponent;
class UActLockOnComponent;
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
	EActGameActionInput RequiredInput;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "输入事件"))
	TEnumAsByte<EInputEvent> InputEvent;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "移动需求"))
	EActGameMovementInputRequirement MovementRequirement;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "自动索敌"))
    bool AutoTargeting = false;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "最大索敌范围"))
	float MaxTargetingRange = 500.0f;
	
	UPROPERTY(BlueprintReadOnly, EditAnywhere, meta = (DisplayName = "游戏技能"))
	TSubclassOf<UGameplayAbility> GameplayAbility;
};

UCLASS()
class ACT_DEMO_API AActCharacter : public ACharacter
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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true", DisplayName="锁定组件"))
	TObjectPtr<UActLockOnComponent> LockOnComponent;
	
protected:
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
	
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void UnPossessed() override;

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
	const FGameplayTag InputCollectingTag = FGameplayTag::RequestGameplayTag(FName("ActGame.State.InputCollecting"));
	const FGameplayTag RecoveringTag = FGameplayTag::RequestGameplayTag(FName("ActGame.State.Recovering"));
	const FGameplayTag ActionTag = FGameplayTag::RequestGameplayTag(FName("ActGame.Action"));
	const FGameplayTagContainer ActionTagContainer = FGameplayTagContainer(ActionTag);
	
	UPROPERTY()
	TObjectPtr<UDataTable> ComboAbilityTable;
	UPROPERTY(BlueprintReadOnly, Category="Input", meta = (AllowPrivateAccess = "true", DisplayName = "最近移动输入"))
	FVector2D CurrentMovementInput = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Input", meta = (AllowPrivateAccess = "true", DisplayName = "缓存移动输入"))
	FVector2D CachedMovementInput = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Input", meta = (AllowPrivateAccess = "true", DisplayName = "缓存输入"))
	EActGameActionInput CachedActionInput = EActGameActionInput::None;
	
public:
	TObjectPtr<UAbilitySystemComponent> GetAbilitySystemComponent() const { return AbilitySystemComponent; }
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
	bool ActivateAbilityByActionRowName(const FName RowName);
	void UpdateMotionWarpingTargeting(const FGameplayAbilityComboTableRow* RowData);
///endregion
};
