#pragma once

#include "Components/SceneComponent.h"
#include "ActLockTargetComponent.generated.h"

/** Optional aim point. Attach to a mesh socket to follow an animated body part. */
UCLASS(ClassGroup=(ACT), meta=(BlueprintSpawnableComponent))
class ACT_DEMO_API UActLockPointComponent : public USceneComponent
{
	GENERATED_BODY()
};

/** Add one per target actor. Its own location is used when no explicit points are present. */
UCLASS(ClassGroup=(ACT), meta=(BlueprintSpawnableComponent))
class ACT_DEMO_API UActLockTargetComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="Lock On")
	bool IsTargetable() const { return bTargetable; }

	/** Set false on death or while invisible. Re-enabling only restores eligibility. */
	UFUNCTION(BlueprintCallable, Category="Lock On")
	void SetTargetable(bool bEnabled);

	/** Release all current locks without preventing a later manual lock (e.g. teleport). */
	UFUNCTION(BlueprintCallable, Category="Lock On")
	void BreakLocks();

	FSimpleMulticastDelegate OnLocksBroken;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(EditAnywhere, Category="Lock On")
	bool bTargetable = true;
};
