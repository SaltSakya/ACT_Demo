#pragma once

#include "Blueprint/UserWidget.h"
#include "ActLockMarkerWidget.generated.h"

class USceneComponent;

/** 锁定标记 WBP 的父类。同一控件会在切敌和切换部位时复用。 */
UCLASS(Abstract, Blueprintable)
class ACT_DEMO_API UActLockMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 当前锁定的 Actor。可供 WBP 的属性绑定读取，解锁后为空。 */
	UFUNCTION(BlueprintPure, Category="锁定机制|标记")
	AActor* GetLockTargetActor() const { return TargetActor.Get(); }

	/** 当前瞄准的部位。目标未配置独立部位时，这是目标的可锁定组件。 */
	UFUNCTION(BlueprintPure, Category="锁定机制|标记")
	USceneComponent* GetLockTargetPoint() const;

	/** 由锁定组件在选点、切点和解锁时调用。 */
	void SetLockTarget(USceneComponent* NewPoint);

protected:
	/** WBP 可在此解除旧目标的订阅、读取新目标的初值并订阅变化。解锁时 NewTarget 和 NewPoint 为空。 */
	UFUNCTION(BlueprintImplementableEvent, Category="锁定机制|标记")
	void OnLockTargetChanged(AActor* PreviousTarget, AActor* NewTarget, USceneComponent* NewPoint);

private:
	TWeakObjectPtr<AActor> TargetActor;
	TWeakObjectPtr<USceneComponent> TargetPoint;
};
