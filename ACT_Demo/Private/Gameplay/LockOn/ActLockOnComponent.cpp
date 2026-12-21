#include "Gameplay/LockOn/ActLockOnComponent.h"

#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Gameplay/ActCharacter.h"
#include "Gameplay/LockOn/ActLockTargetComponent.h"
#include "SceneView.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Text/STextBlock.h"

UActLockOnComponent::UActLockOnComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UActLockOnComponent::InitializeRig(UCameraComponent* InCamera, USpringArmComponent* InBoom)
{
	Character = CastChecked<AActCharacter>(GetOwner());
	Camera = InCamera;
	Boom = InBoom;
	AddTickPrerequisiteComponent(Character->GetCharacterMovement());
	Boom->AddTickPrerequisiteComponent(this);
}

bool UActLockOnComponent::HasSightTo(const USceneComponent& Point) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ActLockSight), false, Character);
	Params.AddIgnoredActor(Point.GetOwner());
	return !GetWorld()->LineTraceTestByChannel(Camera->GetComponentLocation(), Point.GetComponentLocation(),
		ECC_Visibility, Params);
}

UActLockOnComponent::FCandidate UActLockOnComponent::FindCandidate(int32 Direction, const AActor* Excluded) const
{
	const auto* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	const ULocalPlayer* Player = PC ? PC->GetLocalPlayer() : nullptr;
	FSceneViewProjectionData View;
	if (!Player || !Player->ViewportClient || !Player->GetProjectionData(Player->ViewportClient->Viewport, View)) return {};

	const FIntRect Rect = View.GetConstrainedViewRect();
	const FMatrix Matrix = View.ComputeViewProjectionMatrix();
	FVector2D Origin = FVector2D(Rect.Min) + FVector2D(Rect.Size()) * 0.5;
	if (Direction && (!LockedPoint.IsValid() ||
		!FSceneView::ProjectWorldToScreen(LockedPoint->GetComponentLocation(), Rect, Matrix, Origin))) return {};

	FCandidate Best;
	double BestScore = TNumericLimits<double>::Max();
	const auto Consider = [&](UActLockTargetComponent* Target, USceneComponent* Point)
	{
		const FVector Location = Point->GetComponentLocation();
		if (FVector::DistSquared(Character->GetActorLocation(), Location) > FMath::Square(LockRange)) return;
		FVector2D Screen;
		if (!FSceneView::ProjectWorldToScreen(Location, Rect, Matrix, Screen) ||
			Screen.X < Rect.Min.X || Screen.X >= Rect.Max.X || Screen.Y < Rect.Min.Y || Screen.Y >= Rect.Max.Y) return;
		const FVector2D Delta = Screen - Origin;
		if (Direction && (Point == LockedPoint.Get() || Direction * Delta.X <= 0.0)) return;
		const double Score = Delta.SizeSquared();
		if (Score < BestScore && HasSightTo(*Point))
		{
			Best = {Target, Point};
			BestScore = Score;
		}
	};

	// Acquisition is event-driven. Only the current point is validated every frame.
	for (TObjectIterator<UActLockTargetComponent> It; It; ++It)
	{
		UActLockTargetComponent* Target = *It;
		if (!Target->IsRegistered() || Target->GetWorld() != GetWorld() || !Target->IsTargetable()) continue;
		AActor* Owner = Target->GetOwner();
		if (!IsValid(Owner) || Owner == Character || Owner == Excluded || Owner->IsActorBeingDestroyed()) continue;
		TInlineComponentArray<UActLockPointComponent*> Points(Owner);
		if (Points.IsEmpty()) Consider(Target, Target);
		for (UActLockPointComponent* Point : Points)
		{
			if (Point->IsRegistered()) Consider(Target, Point);
		}
	}
	return Best;
}

void UActLockOnComponent::ToggleLock()
{
	if (!Character || !Character->IsLocallyControlled()) return;
	if (bTracking && Mode == EActLockMode::SwitchTarget)
	{
		ClearLock();
		return;
	}
	const FCandidate Candidate = FindCandidate();
	if (!Candidate.Point || Candidate.Point == LockedPoint.Get()) ClearLock();
	else Select(Candidate);
}

bool UActLockOnComponent::SwitchSide(int32 Direction)
{
	const FCandidate Candidate = FindCandidate(Direction);
	if (!Candidate.Point) return false;
	Select(Candidate);
	return true;
}

void UActLockOnComponent::Select(const FCandidate& Candidate)
{
	if (LockedTarget.IsValid()) LockedTarget->OnLocksBroken.RemoveAll(this);
	if (!bTracking)
	{
		UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		bSavedOrientToMovement = Movement->bOrientRotationToMovement;
		bSavedUseDesiredRotation = Movement->bUseControllerDesiredRotation;
		bSavedUseControlYaw = Character->bUseControllerRotationYaw;
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
		Character->bUseControllerRotationYaw = false;

		// Put the pivot above the character and remove the free-camera shoulder offset.
		if (!bRestoringCamera)
		{
			SavedSocketOffset = Boom->SocketOffset;
			SavedTargetOffset = Boom->TargetOffset;
		}
		bRestoringCamera = false;
		ResetGestures();
	}
	bTracking = true;
	bAcquireAfterLoss = false;
	LockedTarget = Candidate.Target;
	LockedPoint = Candidate.Point;
	LockedTarget->OnLocksBroken.AddUObject(this, &UActLockOnComponent::OnTargetLost);
	LookOffset = FVector2D::ZeroVector;
	OccludedFor = 0.f;
	SetComponentTickEnabled(true);

	if (!Marker)
	{
		Marker = NewObject<UWidgetComponent>(Character);
		Marker->SetWidgetSpace(EWidgetSpace::Screen);
		Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Marker->SetDrawAtDesiredSize(true);
		Marker->SetSlateWidget(SNew(STextBlock).Text(FText::FromString(TEXT("◇")))
			.Visibility(EVisibility::HitTestInvisible).ColorAndOpacity(FLinearColor::White)
			.ShadowColorAndOpacity(FLinearColor::Black).ShadowOffset(FVector2D(1, 1)));
		Marker->RegisterComponent();
	}
	Marker->SetOwnerPlayer(CastChecked<APlayerController>(Character->GetController())->GetLocalPlayer());
	Marker->SetWorldLocation(Candidate.Point->GetComponentLocation());
	Marker->SetVisibility(true);
}

void UActLockOnComponent::ClearLock()
{
	if (LockedTarget.IsValid()) LockedTarget->OnLocksBroken.RemoveAll(this);
	LockedTarget.Reset();
	LockedPoint.Reset();
	LostActor.Reset();
	bAcquireAfterLoss = false;
	if (!bTracking)
	{
		SetComponentTickEnabled(bRestoringCamera);
		return;
	}
	bTracking = false;
	bRestoringCamera = true;
	if (Marker) Marker->SetVisibility(false);
	Character->bUseControllerRotationYaw = bSavedUseControlYaw;
	Character->GetCharacterMovement()->bOrientRotationToMovement = bSavedOrientToMovement;
	Character->GetCharacterMovement()->bUseControllerDesiredRotation = bSavedUseDesiredRotation;
	ResetGestures();
}

void UActLockOnComponent::OnTargetLost()
{
	TWeakObjectPtr<AActor> Previous = LockedTarget.IsValid() ? LockedTarget->GetOwner() : nullptr;
	ClearLock();
	LostActor = Previous;
	bAcquireAfterLoss = true;
	SetComponentTickEnabled(true);
}

void UActLockOnComponent::SetMode(EActLockMode NewMode)
{
	Mode = NewMode;
	ResetGestures();
}

void UActLockOnComponent::ResetGestures()
{
	LookOffset = FVector2D::ZeroVector;
	bLookThisFrame = false;
	MouseTravel = 0.f;
	LastMouseMove = LastMouseSwitch = -DBL_MAX;
}

bool UActLockOnComponent::HandleLook(const FVector2D& Look, bool bGamepad)
{
	const bool bStickGesture = bGamepad && !bStickLatched && FMath::Abs(Look.X) >= StickSwitchThreshold;
	if (bGamepad)
	{
		if (FMath::Abs(Look.X) < StickSwitchThreshold * 0.5f) bStickLatched = false;
		else if (bStickGesture) bStickLatched = true;
	}
	if (!bTracking) return false;
	const auto* PC = Cast<APlayerController>(Character->GetController());
	if (!PC || PC->IsLookInputIgnored()) return true;
	if (Mode == EActLockMode::FreeLook)
	{
		if (!Look.IsNearlyZero())
		{
			FVector2D Scale(1, 1);
			if (GetDefault<UInputSettings>()->bEnableLegacyInputScales)
			{
				// Match AddControllerYaw/PitchInput in the project's free camera.
				PRAGMA_DISABLE_DEPRECATION_WARNINGS
				Scale = FVector2D(PC->GetDeprecatedInputYawScale(), PC->GetDeprecatedInputPitchScale());
				PRAGMA_ENABLE_DEPRECATION_WARNINGS
			}
			if (bGamepad)
			{
				Scale = FVector2D(FMath::Sign(Scale.X), FMath::Sign(Scale.Y)) * StickDegreesPerSecond * GetWorld()->GetDeltaSeconds();
			}
			LookOffset.X = FMath::Clamp(LookOffset.X + Look.X * Scale.X, -MaxLookOffset.X, MaxLookOffset.X);
			LookOffset.Y = FMath::Clamp(LookOffset.Y + Look.Y * Scale.Y, -MaxLookOffset.Y, MaxLookOffset.Y);
			bLookThisFrame = true;
		}
		return true;
	}

	if (bGamepad)
	{
		if (bStickGesture) SwitchSide(Look.X > 0 ? 1 : -1);
	}
	else if (!FMath::IsNearlyZero(Look.X))
	{
		const double Now = GetWorld()->GetTimeSeconds();
		// Accumulate one horizontal stroke across frames. Discard jitter, reversals and cooldown input.
		if (Now - LastMouseMove > 0.12 || MouseTravel * Look.X < 0) MouseTravel = 0.f;
		LastMouseMove = Now;
		if (Now - LastMouseSwitch >= MouseSwitchInterval)
		{
			MouseTravel += Look.X;
			if (FMath::Abs(MouseTravel) >= MouseSwitchDistance)
			{
				if (SwitchSide(MouseTravel > 0 ? 1 : -1)) LastMouseSwitch = Now;
				MouseTravel = 0.f;
			}
		}
	}
	return true;
}

void UActLockOnComponent::UpdateCameraOffsets(float DeltaTime)
{
	const FVector Socket = bTracking ? FVector::ZeroVector : SavedSocketOffset;
	const FVector Target = bTracking ? SavedTargetOffset + FVector::UpVector * LockCameraHeight : SavedTargetOffset;
	Boom->SocketOffset = FMath::VInterpTo(Boom->SocketOffset, Socket, DeltaTime, CameraSpeed);
	Boom->TargetOffset = FMath::VInterpTo(Boom->TargetOffset, Target, DeltaTime, CameraSpeed);
	if (bRestoringCamera && Boom->SocketOffset.Equals(Socket, 0.05) && Boom->TargetOffset.Equals(Target, 0.05))
	{
		Boom->SocketOffset = Socket;
		Boom->TargetOffset = Target;
		bRestoringCamera = false;
	}
}

void UActLockOnComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Character || !Character->IsLocallyControlled() || !Cast<APlayerController>(Character->GetController()))
	{
		ClearLock();
		if (bRestoringCamera) UpdateCameraOffsets(1.f / CameraSpeed);
		SetComponentTickEnabled(false);
		return;
	}
	if (bAcquireAfterLoss)
	{
		const FCandidate Candidate = FindCandidate(0, LostActor.Get());
		if (!Candidate.Point) { ClearLock(); return; }
		Select(Candidate);
	}
	if (bTracking || bRestoringCamera) UpdateCameraOffsets(DeltaTime);
	if (!bTracking)
	{
		SetComponentTickEnabled(bRestoringCamera);
		return;
	}
	if (!LockedPoint.IsValid() || !LockedPoint->IsRegistered() || !LockedTarget.IsValid() ||
		!LockedTarget->IsRegistered() || !LockedTarget->IsTargetable())
	{
		OnTargetLost();
		return;
	}

	const FVector Location = LockedPoint->GetComponentLocation();
	const FVector ToPoint = Location - Character->GetActorLocation();
	if (ToPoint.SizeSquared() > FMath::Square(LockRange))
	{
		OnTargetLost();
		return;
	}
	if (HasSightTo(*LockedPoint)) OccludedFor = 0.f;
	else if ((OccludedFor += DeltaTime) >= OcclusionGrace)
	{
		OnTargetLost();
		return;
	}

	Marker->SetWorldLocation(Location);
	const FVector FlatDirection(ToPoint.X, ToPoint.Y, 0);
	if (!FlatDirection.IsNearlyZero()) Character->SetActorRotation(FlatDirection.Rotation());
	if (!bLookThisFrame) LookOffset = FMath::Vector2DInterpTo(LookOffset, FVector2D::ZeroVector, DeltaTime, ReturnSpeed);
	bLookThisFrame = false;
	const FVector Pivot = Boom->GetComponentLocation() + Boom->TargetOffset;
	FRotator Aim = (Location - Pivot).Rotation();
	Aim.Yaw += LookOffset.X;
	Aim.Pitch = FMath::Clamp(Aim.Pitch + LookOffset.Y, -85.0, 85.0);
	AController* Controller = Character->GetController();
	Controller->SetControlRotation(FMath::RInterpTo(Controller->GetControlRotation(), Aim, DeltaTime, CameraSpeed));
}

void UActLockOnComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearLock();
	if (bRestoringCamera)
	{
		Boom->SocketOffset = SavedSocketOffset;
		Boom->TargetOffset = SavedTargetOffset;
		bRestoringCamera = false;
	}
	if (Marker)
	{
		Marker->DestroyComponent();
		Marker = nullptr;
	}
	Super::EndPlay(Reason);
}
