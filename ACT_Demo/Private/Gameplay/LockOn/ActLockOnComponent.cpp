#include "Gameplay/LockOn/ActLockOnComponent.h"

#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Gameplay/ActCharacter.h"
#include "Gameplay/LockOn/ActLockMarkerWidget.h"
#include "Gameplay/LockOn/ActLockTargetComponent.h"
#include "SceneView.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"

UActLockOnComponent::UActLockOnComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FClassFinder<UActLockMarkerWidget> DefaultMarker(TEXT("/Game/MyTest/UI/WBP_LockMarker"));
	MarkerWidgetClass = DefaultMarker.Class;
}

void UActLockOnComponent::InitializeRig(UCameraComponent* InCamera, USpringArmComponent* InBoom)
{
	Character = CastChecked<AActCharacter>(GetOwner());
	Camera = InCamera;
	Boom = InBoom;
	// 先让移动组件更新角色位置，再计算锁定朝向，最后由弹簧臂使用本帧的控制旋转。
	AddTickPrerequisiteComponent(Character->GetCharacterMovement());
	Boom->AddTickPrerequisiteComponent(this);
}

bool UActLockOnComponent::HasSightTo(const USceneComponent& Point) const
{
	// 视线从实际相机位置出发。忽略玩家和目标自身，避免胶囊或目标网格挡住位于身体内部的锁定点。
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
	// 默认以本地玩家视口中心为基准。左右切点时改用当前锁定点的屏幕位置，镜头尚在过渡时也按画面方向判断。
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
		// 用二维屏幕距离排序。只有可能胜过当前最佳点的候选才需要做遮挡检测。
		const double Score = Delta.SizeSquared();
		if (Score < BestScore && HasSightTo(*Point))
		{
			Best = {Target, Point};
			BestScore = Score;
		}
	};

	// 只在选点或接锁时枚举目标。跟踪期间每帧只检查当前锁定点。
	for (TObjectIterator<UActLockTargetComponent> It; It; ++It)
	{
		UActLockTargetComponent* Target = *It;
		if (!Target->IsRegistered() || Target->GetWorld() != GetWorld() || !Target->IsTargetable()) continue;
		AActor* Owner = Target->GetOwner();
		if (!IsValid(Owner) || Owner == Character || Owner == Excluded || Owner->IsActorBeingDestroyed()) continue;
		// 有显式部位时逐点参与筛选。未配置部位的目标使用目标组件自身的位置。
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
		// 锁定期间由 Tick 让角色面向目标，暂时关闭会同时写入角色朝向的移动和控制器设置。
		UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		bSavedOrientToMovement = Movement->bOrientRotationToMovement;
		bSavedUseDesiredRotation = Movement->bUseControllerDesiredRotation;
		bSavedUseControlYaw = Character->bUseControllerRotationYaw;
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
		Character->bUseControllerRotationYaw = false;

		// 复位途中再次锁定时沿用最初的自由镜头快照，避免把插值到一半的位置当作下次解锁的终点。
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

	ShowMarker(Candidate.Point);
}

void UActLockOnComponent::ShowMarker(USceneComponent* Point)
{
	if (!MarkerWidgetClass) return;
	APlayerController* PC = CastChecked<APlayerController>(Character->GetController());
	if (!Marker)
	{
		MarkerWidget = CreateWidget<UActLockMarkerWidget>(PC, MarkerWidgetClass);
		if (!MarkerWidget) return;

		Marker = NewObject<UWidgetComponent>(Character);
		Marker->SetWidgetSpace(MarkerSpace);
		Marker->SetOwnerPlayer(PC->GetLocalPlayer());
		Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Marker->SetGenerateOverlapEvents(false);
		Marker->SetDrawAtDesiredSize(bMarkerDrawAtDesiredSize);
		Marker->SetDrawSize(FVector2D(MarkerDrawSize));
		if (MarkerSpace == EWidgetSpace::World)
		{
			Marker->SetOnlyOwnerSee(true);
			Marker->SetCastShadow(false);
			Marker->SetBlendMode(EWidgetBlendMode::Transparent);
			Marker->SetWorldScale3D(FVector(MarkerScale));
		}
		else
		{
			// 屏幕空间使用视口布局，组件的世界缩放不会改变图标大小。
			MarkerWidget->SetRenderScale(MarkerWidget->GetRenderTransform().Scale * MarkerScale);
		}
		Marker->RegisterComponent();
		Marker->SetWidget(MarkerWidget);
	}
	if (MarkerWidget->GetOwningPlayer() != PC)
	{
		Marker->SetOwnerPlayer(PC->GetLocalPlayer());
		MarkerWidget->SetOwningPlayer(PC);
	}
	UpdateMarkerTransform(Point->GetComponentLocation());
	Marker->SetVisibility(true);
	MarkerWidget->SetLockTarget(Point);
}

void UActLockOnComponent::UpdateMarkerTransform(const FVector& PointLocation)
{
	if (!Marker) return;
	const FVector Location = PointLocation + MarkerOffset;
	if (Marker->GetWidgetSpace() == EWidgetSpace::World)
	{
		Marker->SetWorldLocationAndRotation(Location, (Camera->GetComponentLocation() - Location).Rotation());
	}
	else
	{
		Marker->SetWorldLocation(Location);
	}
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
	Character->bUseControllerRotationYaw = bSavedUseControlYaw;
	Character->GetCharacterMovement()->bOrientRotationToMovement = bSavedOrientToMovement;
	Character->GetCharacterMovement()->bUseControllerDesiredRotation = bSavedUseDesiredRotation;
	ResetGestures();
	if (Marker) Marker->SetVisibility(false);
	if (MarkerWidget) MarkerWidget->SetLockTarget(nullptr);
}

void UActLockOnComponent::OnTargetLost()
{
	// ClearLock 会清空当前目标，先记下原 Actor，供下一次搜索排除其全部锁定点。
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
	// 自由视角下也记录摇杆是否已越过阈值，这样按住摇杆进入锁定时不会额外切一次目标。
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
				// 沿用自由视角的控制器轴缩放，使锁定前后的输入方向一致。
				PRAGMA_DISABLE_DEPRECATION_WARNINGS
				Scale = FVector2D(PC->GetDeprecatedInputYawScale(), PC->GetDeprecatedInputPitchScale());
				PRAGMA_ENABLE_DEPRECATION_WARNINGS
			}
			if (bGamepad)
			{
				// 鼠标输入是本帧的位移量。摇杆给出持续偏转量，保留轴方向，并用角速度乘帧时间换算为本帧角度。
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
		// 停顿超过 0.12 秒或移动反向时开始新的横移。冷却期间的输入不计入下一次切点。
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
	// 插值进入容差后写回精确快照，否则微小残差会让复位状态和 Tick 持续下去。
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
		// 失去本地控制后即将停用 Tick。取插值速度的倒数作为步长，本次直接完成偏移复位。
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
	// 维持锁定只检查距离和遮挡。A 模式下玩家可以临时转开镜头，目标离开屏幕也能继续跟踪。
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

	UpdateMarkerTransform(Location);
	// 角色只在水平面上面向目标。镜头单独从弹簧臂枢轴瞄准锁定点，以便跟踪不同高度的部位。
	const FVector FlatDirection(ToPoint.X, ToPoint.Y, 0);
	if (!FlatDirection.IsNearlyZero()) Character->SetActorRotation(FlatDirection.Rotation());
	if (!bLookThisFrame) LookOffset = FMath::Vector2DInterpTo(LookOffset, FVector2D::ZeroVector, DeltaTime, ReturnSpeed);
	bLookThisFrame = false;
	const FVector Pivot = Boom->GetComponentLocation() + Boom->TargetOffset;
	FRotator Aim = (Location - Pivot).Rotation();
	Aim.Yaw += LookOffset.X;
	Aim.Pitch = FMath::Clamp(Aim.Pitch + LookOffset.Y, -85.0, 85.0);
	AController* Controller = Character->GetController();
	// A、C 模式都通过控制旋转驱动弹簧臂，A 的临时视角偏移已叠加到 Aim。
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
	MarkerWidget = nullptr;
	Super::EndPlay(Reason);
}
