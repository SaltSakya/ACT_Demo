#pragma once

#include "Components/ActorComponent.h"
#include "ActMonsterComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FActCombatTargetChanged, AActor*, PreviousTarget, AActor*, NewTarget);

/** 怪物在权威端维护战斗目标和朝向。可挂在普通 Character 或自定义 Pawn 上，无需依赖玩家锁定系统。 */
UCLASS(ClassGroup=(ACT), meta=(BlueprintSpawnableComponent))
class ACT_DEMO_API UActMonsterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UActMonsterComponent();

	/** 由 AI 或蓝图指定目标。传入空值可清除目标，重复设置、自身或无效对象会被忽略。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="ACT|怪物", meta=(DisplayName="设置战斗目标"))
	void SetCombatTarget(AActor* NewTarget);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="ACT|怪物", meta=(DisplayName="清除战斗目标"))
	void ClearCombatTarget() { SetCombatTarget(nullptr); }

	UFUNCTION(BlueprintPure, Category="ACT|怪物", meta=(DisplayName="获取战斗目标"))
	AActor* GetCombatTarget() const { return CombatTarget.Get(); }

	UFUNCTION(BlueprintPure, Category="ACT|怪物", meta=(DisplayName="是否有战斗目标"))
	bool HasCombatTarget() const { return CombatTarget.IsValid(); }

	/** 切换、主动清除或目标离场时通知监听者。失去目标时 NewTarget 为空。 */
	UPROPERTY(BlueprintAssignable, Category="ACT|怪物", meta=(DisplayName="战斗目标变化"))
	FActCombatTargetChanged OnCombatTargetChanged;

	/** 关闭时交还转向控制权，保留战斗目标，技能结束后可重新开启。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="ACT|怪物", meta=(DisplayName="设置自动面向战斗目标"))
	void SetAutoFaceTarget(bool bEnabled);

	/** 水平转速，单位为度/秒。设为 0 时直接转向目标。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="ACT|怪物", meta=(DisplayName="转向速度", ClampMin="0", Units="deg/s"))
	float TurnSpeed = 360.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ACT|怪物", meta=(AllowPrivateAccess="true", DisplayName="自动面向战斗目标"))
	bool bAutoFaceTarget = true;

	TWeakObjectPtr<AActor> CombatTarget;

	UFUNCTION()
	void OnTargetEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	void DetachTarget();
	void RefreshFacing();

	// 切敌时仍在控制朝向，不能用已被关闭的设置覆盖最初的快照。
	bool bControllingFacing = false;
	bool bSavedUseControllerYaw = false;
	bool bSavedOrientToMovement = false;
	bool bSavedUseDesiredRotation = false;
};
