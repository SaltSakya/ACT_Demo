#include "Gameplay/LockOn/ActLockMarkerWidget.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

USceneComponent* UActLockMarkerWidget::GetLockTargetPoint() const
{
	return TargetPoint.Get();
}

void UActLockMarkerWidget::SetLockTarget(USceneComponent* NewPoint)
{
	AActor* PreviousTarget = TargetActor.Get();
	TargetPoint = NewPoint;
	TargetActor = NewPoint ? NewPoint->GetOwner() : nullptr;
	OnLockTargetChanged(PreviousTarget, TargetActor.Get(), NewPoint);
}
