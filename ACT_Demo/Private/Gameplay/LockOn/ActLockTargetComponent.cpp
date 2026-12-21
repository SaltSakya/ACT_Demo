#include "Gameplay/LockOn/ActLockTargetComponent.h"

void UActLockTargetComponent::SetTargetable(bool bEnabled)
{
	bTargetable = bEnabled;
	if (!bEnabled)
	{
		BreakLocks();
	}
}

void UActLockTargetComponent::BreakLocks()
{
	OnLocksBroken.Broadcast();
}

void UActLockTargetComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	BreakLocks();
	Super::EndPlay(Reason);
}
