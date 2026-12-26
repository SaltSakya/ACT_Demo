#include "Gameplay/LockOn/ActLockOnComponent.h"

#include "ACT_Demo.h"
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
#include "UObject/UObjectIterator.h"

namespace
{
	// 在剩余时间内做二次缓出，返回本帧要消除的剩余偏差比例。到时精确归零。
	float AdvanceEaseOut(float& Remaining, float DeltaTime, float Speed)
	{
		const float Step = DeltaTime * Speed * 0.5f;
		if (Remaining <= Step)
		{
			Remaining = 0.f;
			return 1.f;
		}
		const float Alpha = FMath::InterpEaseOut(0.f, 1.f, Step / Remaining, 2.f);
		Remaining -= Step;
		return Alpha;
	}
}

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

	ForEachTargetPoint(Consider, Excluded);
	return Best;
}

void UActLockOnComponent::ForEachTargetPoint(TFunctionRef<void(UActLockTargetComponent*, USceneComponent*)> Visit, const AActor* Excluded) const
{
	for (TObjectIterator<UActLockTargetComponent> It; It; ++It)
	{
		UActLockTargetComponent* Target = *It;
		if (!Target->IsRegistered() || Target->GetWorld() != GetWorld() || !Target->IsTargetable()) continue;
		AActor* Owner = Target->GetOwner();
		if (!IsValid(Owner) || Owner == Character || Owner == Excluded || Owner->IsActorBeingDestroyed()) continue;
		// 有显式部位时逐点参与筛选。未配置部位的目标使用目标组件自身的位置。
		TInlineComponentArray<UActLockPointComponent*> Points(Owner);
		if (Points.IsEmpty()) Visit(Target, Target);
		for (UActLockPointComponent* Point : Points)
		{
			if (Point->IsRegistered()) Visit(Target, Point);
		}
	}
}

UActLockOnComponent::FCandidate UActLockOnComponent::FindAttackTarget(const FVector& InputDirection, float HalfAngle, float SkillRange) const
{
	if (!Character) return {};
	if (LockedPoint.IsValid() && LockedPoint->IsRegistered() && LockedTarget.IsValid() &&
		LockedTarget->IsRegistered() && LockedTarget->IsTargetable())
	{
		return {LockedTarget.Get(), LockedPoint.Get()};
	}

	const FVector Origin = Character->GetActorLocation();
	const FVector Facing = Character->GetActorForwardVector().GetSafeNormal2D();
	const double MinDot = FMath::Cos(FMath::DegreesToRadians(HalfAngle));
	// 索敌可以选中技能范围外的敌人。实际位移目标由角色按本招上限截断。
	const double SearchRangeSq = FMath::Square(FMath::Max(LockRange, SkillRange));
	FCandidate Best;
	double BestDistanceSq = TNumericLimits<double>::Max();
	bool bBestInInput = false;
	ForEachTargetPoint([&](UActLockTargetComponent* Target, USceneComponent* Point)
	{
		const FVector ToPoint = Point->GetComponentLocation() - Origin;
		const double DistanceSq = ToPoint.SizeSquared();
		if (DistanceSq > SearchRangeSq || ToPoint.IsNearlyZero()) return;

		// 先比较方向优先级，同一扇区选最近的可见部位。视线从角色出发，侧视镜头不会改变判定。
		const FVector Direction = ToPoint.GetSafeNormal2D();
		const bool bInInput = !InputDirection.IsNearlyZero() && InputDirection.Dot(Direction) >= MinDot;
		if (!bInInput && (bBestInInput || Facing.Dot(Direction) < MinDot)) return;
		if (bInInput == bBestInInput && DistanceSq >= BestDistanceSq) return;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ActAttackSight), false, Character);
		Params.AddIgnoredActor(Point->GetOwner());
		if (GetWorld()->LineTraceTestByChannel(Origin, Point->GetComponentLocation(), ECC_Visibility, Params)) return;

		Best = {Target, Point};
		BestDistanceSq = DistanceSq;
		bBestInInput = bInInput;
	});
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
	}
	bTracking = true;
	bAcquireAfterLoss = false;
	LockedTarget = Candidate.Target;
	LockedPoint = Candidate.Point;
	LockedTarget->OnLocksBroken.AddUObject(this, &UActLockOnComponent::OnTargetLost);
	// A、B 重新选点后清除上一目标的手动偏转。C 连续切点时保留鼠标冷却和摇杆状态。
	if (Mode != EActLockMode::SwitchTarget) ResetGestures();
	OccludedFor = 0.f;
	SetComponentTickEnabled(true);

	ShowMarker(Candidate.Point);
}

void UActLockOnComponent::ShowMarker(USceneComponent* Point)
{
	if (!MarkerWidgetClass)
	{
		if (!bWarnedMissingMarker)
		{
			UE_LOG(LogACT_Demo, Warning, TEXT("%s: MarkerWidgetClass is unset. Lock-on marker hidden."), *GetPathName());
			bWarnedMissingMarker = true;
		}
		return;
	}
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
	PendingLook = FVector2D::ZeroVector;
	LastLookTime = -DBL_MAX;
	ConeEntryRemaining = 1.f;
	CameraReturnRemaining = 0.f;
	FocusBlend = 0.f;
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
	if (Mode != EActLockMode::SwitchTarget)
	{
		const float Threshold = bGamepad ? StickLookThreshold : MouseLookThreshold;
		if (Look.IsNearlyZero() || Look.SizeSquared() < FMath::Square(Threshold)) return true;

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
		// 按缩放后的世界角度判断输入方向。只屏蔽俯仰分量，无效输入也不推迟回正。
		FVector2D Input = Look * Scale;
		if (IsOutwardPitchInput(FRotator::NormalizeAxis(PC->GetControlRotation().Pitch), Input.Y)) Input.Y = 0.0;
		if (Input.IsNearlyZero()) return true;
		LastLookTime = GetWorld()->GetTimeSeconds();
		PendingLook += Input;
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

double UActLockOnComponent::ClampCameraPitch(double Pitch) const
{
	// 首次取景可能早于 BeginPlay，此时 InitializeRig 尚未缓存角色。
	const AActCharacter* OwnerCharacter = Character ? Character.Get() : CastChecked<AActCharacter>(GetOwner());
	const FVector2f Limits = bTracking ? FVector2f(LockedPitchMin, LockedPitchMax) : OwnerCharacter->GetFreePitchLimits();
	// 蓝图运行时赋值不受编辑器元数据约束。容许上下限填反，避免镜头翻过竖直方向。
	const float Lower = FMath::Clamp(Limits.X, -89.9f, 89.9f);
	const float Upper = FMath::Clamp(Limits.Y, -89.9f, 89.9f);
	return FMath::Clamp(Pitch, FMath::Min(Lower, Upper), FMath::Max(Lower, Upper));
}

double UActLockOnComponent::LimitPitchStep(double Start, double Desired) const
{
	// 如果起点已经越界，只把同侧边界临时放宽到起点。回到范围后立即恢复严格限制。
	const double Limit = ClampCameraPitch(Desired);
	// 控制器会忽略小于 0.001° 的逐帧变化，接近边界时收掉残差，避免一直处于越界状态。
	if (FMath::IsNearlyEqual(Desired, Limit, 0.05)) return Limit;
	return FMath::Clamp(Desired, FMath::Min(Start, Limit), FMath::Max(Start, Limit));
}

bool UActLockOnComponent::IsOutwardPitchInput(double ControlPitch, double Input) const
{
	const double ViewPitch = LastViewPitch.Get(ControlPitch);
	return (ControlPitch - ClampCameraPitch(ControlPitch)) * Input > 0.0 ||
		(ViewPitch - ClampCameraPitch(ViewPitch)) * Input > 0.0;
}

double UActLockOnComponent::UpdateFreePitch(double Pitch, float DeltaTime)
{
	const double Previous = LastControlPitch.Get(Pitch);
	const double Input = IsOutwardPitchInput(Previous, Pitch - Previous) ? 0.0 : Pitch - Previous;
	const double Boundary = ClampCameraPitch(Previous);
	const double Returning = FMath::FInterpTo(Previous, Boundary, DeltaTime, CameraSpeed);
	const double Next = LimitPitchStep(Returning, Returning + Input);
	LastControlPitch = Next;
	return Next;
}

double UActLockOnComponent::LimitViewPitch(double Pitch)
{
	// 弹簧臂和相机已各自插值。这里跟随实际运动，不给画面再叠加一层延迟。
	const double Next = LastViewPitch.IsSet() ? LimitPitchStep(LastViewPitch.GetValue(), Pitch) : ClampCameraPitch(Pitch);
	LastViewPitch = Next;
	bViewOutsideLimits = Next != ClampCameraPitch(Next);
	return Next;
}

double UActLockOnComponent::ApplyLookPitch(double BasePitch)
{
	// 目标本身超出范围时也从边界开始计算偏转，反推视角即可离开边界。
	BasePitch = ClampCameraPitch(BasePitch);
	const double Pitch = ClampCameraPitch(BasePitch + LookOffset.Y);
	LookOffset.Y = Pitch - BasePitch;
	return Pitch;
}

FRotator UActLockOnComponent::UpdateConeArm(const FRotator& Current, const FRotator& Axis, float DeltaTime)
{
	const FVector2D Input = PendingLook;
	FRotator Arm = Current;
	Arm.Roll = 0;

	const FVector Forward = Axis.Vector();
	const double HalfAngle = FMath::DegreesToRadians(ConeHalfAngle);
	const double CosLimit = FMath::Cos(HalfAngle);
	const auto InCone = [&](const FRotator& Rotation)
	{
		return Forward.Dot(Rotation.Vector()) >= CosLimit - UE_DOUBLE_SMALL_NUMBER;
	};

	// 锥轴随角色和目标移动。选点时平滑入锥，移动越界则直接跟随最近的锥面。
	if (!InCone(Arm))
	{
		const FVector Direction = Arm.Vector();
		FVector Side = Direction - Forward * Forward.Dot(Direction);
		if (!Side.Normalize()) Side = FRotationMatrix(Axis).GetUnitAxis(EAxis::Y);
		FRotator Boundary = (Forward * CosLimit + Side * FMath::Sin(HalfAngle)).Rotation();
		Boundary.Pitch = ClampCameraPitch(Boundary.Pitch);
		if (ConeEntryRemaining > 0.f && Input.IsNearlyZero())
		{
			const float Alpha = AdvanceEaseOut(ConeEntryRemaining, DeltaTime, CameraSpeed);
			return Arm + (Boundary - Arm).GetNormalized() * Alpha;
		}
		Arm = Boundary;
	}
	ConeEntryRemaining = 0.f;

	if (Input.IsNearlyZero())
	{
		// 松手后仅将相机拉回加权构图点，保留弹簧臂的侧视角度。
		if (CameraReturnRemaining > 0.f && GetWorld()->GetTimeSeconds() - LastLookTime > ReturnDelay)
		{
			LookOffset *= 1.f - AdvanceEaseOut(CameraReturnRemaining, DeltaTime, ReturnSpeed);
		}
		return Arm;
	}

	// 反向输入先抵消相机偏转。弹簧臂与相机共用偏航和俯仰上限。
	const FRotator ArmOffset = (Arm - Axis).GetNormalized();
	const FVector2D Requested = LookOffset + Input;
	FRotator Delta = FRotator::ZeroRotator;
	Delta.Yaw = FMath::Clamp(ArmOffset.Yaw + Requested.X, -MaxLookOffset.X, MaxLookOffset.X) - ArmOffset.Yaw;
	Delta.Pitch = FMath::Clamp(ArmOffset.Pitch + Requested.Y, -MaxLookOffset.Y, MaxLookOffset.Y) - ArmOffset.Pitch;
	// 相机的构图俯仰角可能与弹簧臂不同。保留原始偏转量，越过锥面后按实际取景方向限幅。
	const FVector2D Extra(Delta.Yaw, Delta.Pitch);
	Delta.Pitch = ClampCameraPitch(Arm.Pitch + Delta.Pitch) - Arm.Pitch;
	const bool bStillDeflected = !LookOffset.IsNearlyZero() && LookOffset.Dot(Extra) > 0.0;
	if (InCone(Arm + Delta))
	{
		// 沿另一方向进入锥体时，相机可能仍有横向或纵向偏转。从此刻的朝向平滑接回构图。
		if (bStillDeflected) FocusBlend = 0.f;
		LookOffset = FVector2D::ZeroVector;
		CameraReturnRemaining = 0.f;
		return Arm + Delta;
	}

	CameraReturnRemaining = 1.f;
	if (bStillDeflected)
	{
		// 已经越界时固定弹簧臂，改变输入方向也不会沿锥面滑动。
		LookOffset = Extra;
		return Arm;
	}

	// 首次越界或单帧反推到对侧时，沿偏航、俯仰输入路径找到交点，只把越界部分交给相机。
	double Inside = 0.0;
	double Outside = 1.0;
	for (int32 Step = 0; Step < 16; ++Step)
	{
		const double Mid = (Inside + Outside) * 0.5;
		if (InCone(Arm + Delta * Mid)) Inside = Mid;
		else Outside = Mid;
	}
	LookOffset = Extra * (1.0 - Inside);
	return Arm + Delta * Inside;
}

void UActLockOnComponent::UpdateCameraFocus()
{
	if (!IsFramingTarget() || !LockedTarget.IsValid() || !LockedPoint.IsValid()) return;
	const FVector Focus = FMath::Lerp(Character->GetActorLocation(), LockedPoint->GetComponentLocation(),
		LockedTarget->GetCameraFocusWeight());
	const FVector ToFocus = Focus - Camera->GetComponentLocation();
	if (ToFocus.IsNearlyZero()) return;

	// 在本帧实际构图朝向上叠加越界量，避免交接时相机突然转向弹簧臂的正前方。
	FRotator View = ToFocus.Rotation();
	View.Yaw += LookOffset.X;
	View.Pitch = ApplyLookPitch(View.Pitch);
	const FQuat Socket = Boom->GetSocketQuaternion(USpringArmComponent::SocketName);
	const FQuat Desired = Socket.Inverse() * View.Quaternion();
	Camera->SetRelativeRotation(FQuat::Slerp(FocusStartRotation, Desired, FocusBlend));
}

void UActLockOnComponent::RestoreCameraRotation(float DeltaTime)
{
	if (!SavedCameraRotation.IsSet()) return;
	const FQuat Current = Camera->GetRelativeRotation().Quaternion();
	const FQuat Next = FMath::QInterpTo(Current, SavedCameraRotation.GetValue(), DeltaTime, CameraSpeed);
	if (Next.Equals(SavedCameraRotation.GetValue(), 0.0001))
	{
		Camera->SetRelativeRotation(SavedCameraRotation.GetValue());
		SavedCameraRotation.Reset();
	}
	else
	{
		Camera->SetRelativeRotation(Next);
	}
}

void UActLockOnComponent::UpdateCameraOffsets(float DeltaTime)
{
	const FVector Socket = bTracking ? FVector::ZeroVector : SavedSocketOffset;
	const FVector Target = bTracking ? SavedTargetOffset + FVector::UpVector * LockCameraHeight : SavedTargetOffset;
	Boom->SocketOffset = FMath::VInterpTo(Boom->SocketOffset, Socket, DeltaTime, CameraSpeed);
	Boom->TargetOffset = FMath::VInterpTo(Boom->TargetOffset, Target, DeltaTime, CameraSpeed);
	// 插值进入容差后写回精确快照，否则微小残差会让复位状态和 Tick 持续下去。
	if (bRestoringCamera) RestoreCameraRotation(DeltaTime);
	if (bRestoringCamera && !SavedCameraRotation.IsSet() &&
		Boom->SocketOffset.Equals(Socket, 0.05) && Boom->TargetOffset.Equals(Target, 0.05))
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
	// 维持锁定只检查距离和遮挡。A、B 模式下玩家可以临时转开镜头，目标离开屏幕也能继续跟踪。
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
	const FVector CharacterForward = Character->GetActorForwardVector();
	const FVector CharacterForwardXY(CharacterForward.X, CharacterForward.Y, 0);
	if (!FlatDirection.IsNearlyZero()) Character->SetActorRotation(FVector::SlerpVectorToDirection(CharacterForwardXY, FlatDirection, FaceToTargetSpeed * DeltaTime).Rotation());
	//if (!FlatDirection.IsNearlyZero()) Character->SetActorRotation(FlatDirection.Rotation());
	const FVector Pivot = Boom->GetComponentLocation() + Boom->TargetOffset;
	FRotator Aim = (Location - Pivot).Rotation();
	AController* Controller = Character->GetController();
	FRotator Current = Controller->GetControlRotation().GetNormalized();
	// 优先用朝内的输入缩短越界距离，跨过边界的剩余输入仍可正常调节视角。
	const double ToRange = ClampCameraPitch(Current.Pitch) - Current.Pitch;
	const double Inward = FMath::Clamp(PendingLook.Y, FMath::Min(0.0, ToRange), FMath::Max(0.0, ToRange));
	Current.Pitch += Inward;
	PendingLook.Y -= Inward;
	FRotator Next;
	if (Mode == EActLockMode::Cone)
	{
		// 锥面求交使用合法角度，实际弹簧臂仍从原俯仰角平滑靠近解出的角度。
		Aim.Pitch = ClampCameraPitch(Aim.Pitch);
		FRotator Arm = Current;
		Arm.Pitch = ClampCameraPitch(Arm.Pitch);
		Next = UpdateConeArm(Arm, Aim, DeltaTime);
		if (Arm.Pitch != Current.Pitch)
		{
			Next.Pitch = FMath::FInterpTo(Current.Pitch, Next.Pitch, DeltaTime, CameraSpeed);
		}
	}
	else
	{
		LookOffset.X = FMath::Clamp(LookOffset.X + PendingLook.X, -MaxLookOffset.X, MaxLookOffset.X);
		LookOffset.Y = FMath::Clamp(LookOffset.Y + PendingLook.Y, -MaxLookOffset.Y, MaxLookOffset.Y);
		if (Mode == EActLockMode::FreeLook && GetWorld()->GetTimeSeconds() - LastLookTime > ReturnDelay)
		{
			LookOffset = FMath::Vector2DInterpTo(LookOffset, FVector2D::ZeroVector, DeltaTime, ReturnSpeed);
		}
		Aim.Yaw += LookOffset.X;
		Aim.Pitch = ApplyLookPitch(Aim.Pitch);
		Next = FMath::RInterpTo(Current, Aim, DeltaTime, CameraSpeed);
	}
	PendingLook = FVector2D::ZeroVector;
	Next.Pitch = LimitPitchStep(Current.Pitch, Next.Pitch);
	Controller->SetControlRotation(Next);
	LastControlPitch = Next.Pitch;

	if (IsFramingTarget())
	{
		// B 构图期间收窄范围时，只有刚越界的那一帧需要从当前相机朝向重新开始过渡。
		if (!bViewOutsideLimits && LastViewPitch.IsSet() && LastViewPitch.GetValue() != ClampCameraPitch(LastViewPitch.GetValue()))
		{
			FocusBlend = 0.f;
		}
		if (FocusBlend == 0.f)
		{
			FocusStartRotation = Camera->GetRelativeRotation().Quaternion();
			if (!SavedCameraRotation.IsSet()) SavedCameraRotation = FocusStartRotation;
		}
		FocusBlend = FMath::FInterpTo(FocusBlend, 1.f, DeltaTime, CameraSpeed);
	}
	else
	{
		FocusBlend = 0.f;
		RestoreCameraRotation(DeltaTime);
	}
}

void UActLockOnComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearLock();
	if (bRestoringCamera)
	{
		Boom->SocketOffset = SavedSocketOffset;
		Boom->TargetOffset = SavedTargetOffset;
		if (SavedCameraRotation.IsSet()) Camera->SetRelativeRotation(SavedCameraRotation.GetValue());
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
