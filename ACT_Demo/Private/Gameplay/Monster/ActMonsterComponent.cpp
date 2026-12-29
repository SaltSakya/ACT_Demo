#include "Gameplay/Monster/ActMonsterComponent.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"

UActMonsterComponent::UActMonsterComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UActMonsterComponent::BeginPlay()
{
	Super::BeginPlay();
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		// 用移动后的位置计算朝向，兼容没有角色移动组件的 Pawn。
		if (UPawnMovementComponent* Movement = Pawn->GetMovementComponent())
		{
			AddTickPrerequisiteComponent(Movement);
		}
	}
	// 控制器可能已在 Possess 时指定目标。
	RefreshFacing();
}

void UActMonsterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DetachTarget();
	RefreshFacing();
	Super::EndPlay(EndPlayReason);
}

void UActMonsterComponent::SetCombatTarget(AActor* NewTarget)
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority() || Owner->IsActorBeingDestroyed() || IsBeingDestroyed()) return;
	if (NewTarget && (!IsValid(NewTarget) || NewTarget == Owner || NewTarget->IsActorBeingDestroyed() ||
		NewTarget->GetWorld() != GetWorld())) return;

	AActor* PreviousTarget = CombatTarget.Get();
	if (NewTarget == PreviousTarget && !CombatTarget.IsStale()) return;

	DetachTarget();
	CombatTarget = NewTarget;
	if (NewTarget)
	{
		// 即使暂停转向、关闭 Tick，也能在目标销毁或随关卡卸载时及时清理。
		NewTarget->OnEndPlay.AddDynamic(this, &UActMonsterComponent::OnTargetEndPlay);
	}
	RefreshFacing();
	OnCombatTargetChanged.Broadcast(PreviousTarget, NewTarget);
}

void UActMonsterComponent::DetachTarget()
{
	if (AActor* Target = CombatTarget.Get())
	{
		Target->OnEndPlay.RemoveDynamic(this, &UActMonsterComponent::OnTargetEndPlay);
	}
	CombatTarget.Reset();
}

void UActMonsterComponent::OnTargetEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	if (Actor == CombatTarget.Get()) ClearCombatTarget();
}

void UActMonsterComponent::SetAutoFaceTarget(bool bEnabled)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	bAutoFaceTarget = bEnabled;
	RefreshFacing();
}

void UActMonsterComponent::RefreshFacing()
{
	const bool bShouldFace = HasBegunPlay() && bAutoFaceTarget && HasCombatTarget();
	if (bControllingFacing == bShouldFace) return;

	bControllingFacing = bShouldFace;
	SetComponentTickEnabled(bShouldFace);

	// 接管期间避免控制器、移动组件同时写入 Yaw，释放时恢复各自原有的配置。
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn) return;
	if (bShouldFace) bSavedUseControllerYaw = Pawn->bUseControllerRotationYaw;
	Pawn->bUseControllerRotationYaw = bShouldFace ? false : bSavedUseControllerYaw;

	if (auto* Movement = Cast<UCharacterMovementComponent>(Pawn->GetMovementComponent()))
	{
		if (bShouldFace)
		{
			bSavedOrientToMovement = Movement->bOrientRotationToMovement;
			bSavedUseDesiredRotation = Movement->bUseControllerDesiredRotation;
		}
		Movement->bOrientRotationToMovement = bShouldFace ? false : bSavedOrientToMovement;
		Movement->bUseControllerDesiredRotation = bShouldFace ? false : bSavedUseDesiredRotation;
	}
}

void UActMonsterComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* Target = GetCombatTarget();
	if (!Target)
	{
		ClearCombatTarget();
		return;
	}

	AActor* Owner = GetOwner();
	const FVector ToTarget = Target->GetActorLocation() - Owner->GetActorLocation();
	// 正上方或正下方没有确定的水平朝向，保留原姿态。
	if (ToTarget.SizeSquared2D() <= UE_SMALL_NUMBER) return;

	FRotator Rotation = Owner->GetActorRotation();
	const double DeltaYaw = FRotator::NormalizeAxis(ToTarget.Rotation().Yaw - Rotation.Yaw);
	if (FMath::IsNearlyZero(DeltaYaw)) return;

	const double MaxStep = TurnSpeed * DeltaTime;
	Rotation.Yaw += TurnSpeed > 0.f ? FMath::Clamp(DeltaYaw, -MaxStep, MaxStep) : DeltaYaw;
	Owner->SetActorRotation(Rotation);
}
