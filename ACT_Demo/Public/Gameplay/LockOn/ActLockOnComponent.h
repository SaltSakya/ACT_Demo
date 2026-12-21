#pragma once

#include "Components/ActorComponent.h"
#include "ActLockOnComponent.generated.h"

class AActCharacter;
class UActLockTargetComponent;
class UCameraComponent;
class USpringArmComponent;
class UWidgetComponent;

UENUM(BlueprintType)
enum class EActLockMode : uint8
{
	FreeLook UMETA(DisplayName="A · 临时调整视角"),
	SwitchTarget UMETA(DisplayName="C · 视角输入切敌")
};

UCLASS(ClassGroup=(ACT))
class ACT_DEMO_API UActLockOnComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UActLockOnComponent();
	void InitializeRig(UCameraComponent* InCamera, USpringArmComponent* InBoom);

	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void ToggleLock();

	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void ClearLock();

	UFUNCTION(BlueprintPure, Category="锁定机制")
	USceneComponent* GetLockedPoint() const { return LockedPoint.Get(); }

	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void SetMode(EActLockMode NewMode);

	// Returns true when the lock consumes this look input.
	bool HandleLook(const FVector2D& Look, bool bGamepad);

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="锁定机制", meta=(AllowPrivateAccess="true", DisplayName="锁定模式"))
	EActLockMode Mode = EActLockMode::FreeLook;
	UPROPERTY(EditAnywhere, Category="锁定机制", meta=(ClampMin="1", Units="cm", DisplayName="锁定范围"))
	float LockRange = 2000.f;
	UPROPERTY(EditAnywhere, Category="锁定机制", meta=(ClampMin="0", Units="s", DisplayName="遮挡脱锁超时", ToolTip="当锁定目标被遮挡时，经过该时间后将自动脱锁"))
	float OcclusionGrace = 0.6f;
	UPROPERTY(EditAnywhere, Category="锁定机制|相机", meta=(ClampMin="0.1", DisplayName="相机插值速度"))
	float CameraSpeed = 12.f;
	UPROPERTY(EditAnywhere, Category="锁定机制|相机", meta=(ClampMin="0", Units="cm", DisplayName="相机高度"))
	float LockCameraHeight = 65.f;
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A", meta=(Units="deg", DisplayName="最大视角偏移"))
	FVector2D MaxLookOffset = FVector2D(65, 30);
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A", meta=(ClampMin="0.1", DisplayName="视角回归速度"))
	float ReturnSpeed = 5.f;
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A", meta=(ClampMin="1", DisplayName="摇杆旋转速度"))
	float StickDegreesPerSecond = 120.f;
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0.1", ClampMax="1", DisplayName="摇杆切换阈值"))
	float StickSwitchThreshold = 0.65f;
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0.01", DisplayName="鼠标切换距离"))
	float MouseSwitchDistance = 4.f;
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0", Units="s", DisplayName="鼠标切换间隔"))
	float MouseSwitchInterval = 0.3f;

	struct FCandidate
	{
		UActLockTargetComponent* Target = nullptr;
		USceneComponent* Point = nullptr;
	};
	FCandidate FindCandidate(int32 Direction = 0, const AActor* Excluded = nullptr) const;
	bool HasSightTo(const USceneComponent& Point) const;
	void Select(const FCandidate& Candidate);
	void OnTargetLost();
	bool SwitchSide(int32 Direction);
	void UpdateCameraOffsets(float DeltaTime);
	void ResetGestures();

	UPROPERTY(Transient)
	TObjectPtr<AActCharacter> Character;
	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(Transient)
	TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY(Transient)
	TObjectPtr<UWidgetComponent> Marker;
	TWeakObjectPtr<UActLockTargetComponent> LockedTarget;
	TWeakObjectPtr<USceneComponent> LockedPoint;
	TWeakObjectPtr<AActor> LostActor;
	FVector SavedSocketOffset = FVector::ZeroVector;
	FVector SavedTargetOffset = FVector::ZeroVector;
	FVector2D LookOffset = FVector2D::ZeroVector;
	double LastMouseSwitch = -DBL_MAX;
	double LastMouseMove = -DBL_MAX;
	float MouseTravel = 0.f;
	float OccludedFor = 0.f;
	bool bTracking = false;
	bool bRestoringCamera = false;
	bool bAcquireAfterLoss = false;
	bool bLookThisFrame = false;
	bool bStickLatched = false;
	bool bSavedUseControlYaw = false;
	bool bSavedOrientToMovement = false;
	bool bSavedUseDesiredRotation = false;
};
