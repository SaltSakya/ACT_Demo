#pragma once

#include "Components/ActorComponent.h"
#include "Components/WidgetComponent.h"
#include "ActLockOnComponent.generated.h"

class AActCharacter;
class UActLockMarkerWidget;
class UActLockTargetComponent;
class UCameraComponent;
class USpringArmComponent;

/** A 临时偏转镜头，B 在锥体内保留侧视构图，C 按屏幕方向切换锁定点。 */
UENUM(BlueprintType)
enum class EActLockMode : uint8
{
	FreeLook	 = 0	UMETA(DisplayName="A · 临时调整视角"),
	SwitchTarget = 1	UMETA(DisplayName="C · 视角输入切敌"),
	Cone		 = 2	UMETA(DisplayName="B · 锥形范围构图"),
};

/** 管理本地玩家的锁定点、角色朝向和弹簧臂镜头，协调锁定、接锁和镜头复位。 */
UCLASS(ClassGroup=(ACT))
class ACT_DEMO_API UActLockOnComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 组件按需启用 Tick，初始处于自由视角。 */
	UActLockOnComponent();
	/** 由角色在 BeginPlay 中传入相机和弹簧臂，并安排移动、锁定与镜头的更新顺序。 */
	void InitializeRig(UCameraComponent* InCamera, USpringArmComponent* InBoom);

	/** 首次锁定从屏幕中心选点。已锁定时，C 直接解锁，A、B 重新选点，选中原点或找不到候选时解锁。 */
	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void ToggleLock();

	/** 释放目标并取消待执行的接锁。角色立即恢复原转向设置，镜头偏移随后平滑复位。 */
	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void ClearLock();

	/** 返回当前跟踪的场景组件。未锁定或锁定点已销毁时返回 nullptr。 */
	UFUNCTION(BlueprintPure, Category="锁定机制")
	USceneComponent* GetLockedPoint() const { return LockedPoint.Get(); }

	/** Target 管理整个目标的可锁定状态，Point 给出本次瞄准的位置。同一目标可提供多个 Point。 */
	struct FCandidate
	{
		UActLockTargetComponent* Target = nullptr;
		USceneComponent* Point = nullptr;
	};

	/** 攻击优先使用当前锁定点，其次在移动方向、角色朝向的扇区中依次选敌。不会改变镜头锁定。 */
	FCandidate FindAttackTarget(const FVector& InputDirection, float HalfAngle, float SkillRange) const;

	/** 切换输入模式，清除临时视角偏转和鼠标累计量，继续跟踪当前点。 */
	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void SetMode(EActLockMode NewMode);

	/** 处理鼠标或手柄的视角输入。返回 true 表示锁定模式已接管输入，返回 false 时角色继续执行自由视角逻辑。 */
	bool HandleLook(const FVector2D& Look, bool bGamepad);

	/** 自由视角下，控制器已叠加本帧输入。范围收窄时只接受靠近范围的输入。 */
	double UpdateFreePitch(double Pitch, float DeltaTime);

	/** 弹簧臂滞后和 B 模式构图会使画面不同于控制旋转，按上一帧实际视角独立限幅。 */
	double LimitViewPitch(double Pitch);

	/** 角色取景前调用。此时弹簧臂已完成滞后和碰撞检测，B 可从本帧实际相机位置瞄准构图点。 */
	void UpdateCameraFocus();

protected:
	/** 检查锁定能否维持并更新朝向和镜头，同时处理丢锁后的接锁与解锁后的镜头复位。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** 结束跟踪，完成剩余的镜头复位，并销毁本地锁定标记。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	/** 决定锁定键再次按下和视角输入的行为。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="锁定机制", meta=(AllowPrivateAccess="true", DisplayName="锁定模式"))
	EActLockMode Mode = EActLockMode::FreeLook;
	/** 选点和维持锁定共用的最大距离，从角色原点量到锁定点，单位为厘米。 */
	UPROPERTY(EditAnywhere, Category="锁定机制", meta=(ClampMin="1", Units="cm", DisplayName="锁定范围"))
	float LockRange = 2000.f;
	/** 旋转看向目标的速度 */
	UPROPERTY(EditAnywhere, Category="锁定机制", meta=(ClampMin="0.01", DisplayName="看向目标速度"))
	float FaceToTargetSpeed = 10.f;
	/** 允许视线连续受阻的秒数，中途恢复可见会重新计时。 */
	UPROPERTY(EditAnywhere, Category="锁定机制", meta=(ClampMin="0", Units="s", DisplayName="遮挡脱锁超时", ToolTip="当锁定目标被遮挡时，经过该时间后将自动脱锁"))
	float OcclusionGrace = 0.6f;
	/** 控制旋转与弹簧臂位置偏移的插值速度。值越大，镜头越快就位。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|相机", meta=(ClampMin="0.1", DisplayName="相机插值速度"))
	float CameraSpeed = 12.f;
	/** 锁定时在原有弹簧臂起点偏移上，沿世界 Z 轴额外抬高的厘米数。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|相机", meta=(ClampMin="0", Units="cm", DisplayName="相机高度"))
	float LockCameraHeight = 65.f;
	/** A、B、C 共用的最低俯仰角，同时限制弹簧臂和最终视角。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="锁定机制|相机", meta=(AllowPrivateAccess="true", ClampMin="-89.9", ClampMax="89.9", Units="deg", DisplayName="锁定俯仰角下限"))
	float LockedPitchMin = -85.f;
	/** A、B、C 共用的最高俯仰角，同时限制弹簧臂和最终视角。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="锁定机制|相机", meta=(AllowPrivateAccess="true", ClampMin="-89.9", ClampMax="89.9", Units="deg", DisplayName="锁定俯仰角上限"))
	float LockedPitchMax = 85.f;
	/** X 为偏航角，Y 为俯仰角。B 的弹簧臂偏转和相机额外偏转共用此上限。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A和B", meta=(ClampMin="0", Units="deg", DisplayName="最大视角偏移"))
	FVector2D MaxLookOffset = FVector2D(65, 30);
	/** 从最后一次有效视角输入开始计时。A 回到正后方，B 只消除相机的额外偏转。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A和B", meta=(ClampMin="0", Units="s", DisplayName="视角回归延迟"))
	float ReturnDelay = 0.3f;
	/** 视角输入停止并经过延迟后的回归速度。B 用 2 / 速度 秒重新对准构图点。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A和B", meta=(ClampMin="0.1", DisplayName="视角回归速度"))
	float ReturnSpeed = 5.f;
	/** 按输入映射后的二维位移长度判断。微小抖动不偏转视角，也不刷新回归计时。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A和B", meta=(ClampMin="0", DisplayName="鼠标视角输入阈值"))
	float MouseLookThreshold = 0.01f;
	/** 映射后的摇杆偏移量低于该值视为松手。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A和B", meta=(ClampMin="0", ClampMax="1", DisplayName="摇杆视角输入阈值"))
	float StickLookThreshold = 0.1f;
	/** 摇杆满幅输入对应的角速度，单位为度/秒。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A和B", meta=(ClampMin="1", DisplayName="摇杆旋转速度"))
	float StickDegreesPerSecond = 120.f;
	/** 弹簧臂与枢轴指向锁定点的方向之间允许的最大夹角。越过锥面后只旋转相机。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式B", meta=(ClampMin="0", ClampMax="89", Units="deg", DisplayName="圆锥半角"))
	float ConeHalfAngle = 25.f;
	/** C 模式的水平摇杆触发阈值。回到该值的一半以内后才允许下一次拨动。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0.1", ClampMax="1", DisplayName="摇杆切换阈值"))
	float StickSwitchThreshold = 0.65f;
	/** C 模式一次同向横移需要累计的水平输入量，单位取决于视角输入映射。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0.01", DisplayName="鼠标切换距离"))
	float MouseSwitchDistance = 4.f;
	/** C 模式下鼠标成功切点后的冷却时间，单位为秒。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0", Units="s", DisplayName="鼠标切换间隔"))
	float MouseSwitchInterval = 0.3f;

	/** 选择继承 ActLockMarkerWidget 的 WBP。留空时隐藏标记，首次锁定时输出一次警告。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|标记", meta=(DisplayName="标记控件类"))
	TSubclassOf<UActLockMarkerWidget> MarkerWidgetClass;
	/** 屏幕空间标记叠加在视口上。世界空间标记朝向相机，可被场景物体遮挡。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|标记", meta=(DisplayName="显示空间"))
	EWidgetSpace MarkerSpace = EWidgetSpace::Screen;
	/** 屏幕空间缩放控件，世界空间缩放承载控件的平面。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|标记", meta=(ClampMin="0.01", DisplayName="标记缩放"))
	float MarkerScale = 1.f;
	/** 采用控件的期望尺寸。需要固定画布大小时，可关闭此项并设置绘制尺寸。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|标记", meta=(DisplayName="按控件期望尺寸绘制"))
	bool bMarkerDrawAtDesiredSize = true;
	UPROPERTY(EditAnywhere, Category="锁定机制|标记", meta=(EditCondition="!bMarkerDrawAtDesiredSize", ClampMin="1", DisplayName="绘制尺寸"))
	FIntPoint MarkerDrawSize = FIntPoint(64, 64);
	/** 相对锁定点的世界坐标偏移，单位为厘米。只移动标记，不影响角色和镜头的瞄准。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|标记", meta=(Units="cm", DisplayName="标记位置偏移"))
	FVector MarkerOffset = FVector::ZeroVector;

	/** 锁定与攻击共用目标有效性和部位枚举规则，分别按屏幕位置和攻击方向排序。 */
	void ForEachTargetPoint(TFunctionRef<void(UActLockTargetComponent*, USceneComponent*)> Visit, const AActor* Excluded = nullptr) const;
	/** Direction 为 0 时从屏幕中心选最近点，为 -1 或 +1 时从当前点的左侧或右侧选最近点。Excluded 排除整个 Actor。 */
	FCandidate FindCandidate(int32 Direction = 0, const AActor* Excluded = nullptr) const;
	/** 检查相机到锁定点的 Visibility 通道视线是否畅通。 */
	bool HasSightTo(const USceneComponent& Point) const;
	/** 开始跟踪已筛选的候选点，转移断锁事件订阅，并更新标记。 */
	void Select(const FCandidate& Candidate);
	/** 首次锁定时创建本地玩家的控件，切点时向同一控件传递新目标。 */
	void ShowMarker(USceneComponent* Point);
	/** 将标记放在瞄准点加偏移的位置，并让世界空间的标记面向相机。 */
	void UpdateMarkerTransform(const FVector& PointLocation);
	/** 处理目标主动断锁或维持条件失效，安排下一次 Tick 尝试接锁其他目标。 */
	void OnTargetLost();
	/** 尝试沿指定屏幕方向切点。成功返回 true，无候选时保持原锁定。 */
	bool SwitchSide(int32 Direction);
	/** 将弹簧臂偏移平滑过渡到锁定构图或保存的自由镜头位置。 */
	void UpdateCameraOffsets(float DeltaTime);
	/** 目标角始终限制在当前配置范围内。以水平为 0°，向上为正。 */
	double ClampCameraPitch(double Pitch) const;
	/** 起点在范围外时保留原有越界量，但不允许继续向外或越过另一侧边界。 */
	double LimitPitchStep(double Start, double Desired) const;
	/** 视角或控制旋转尚在回归时，舍弃使其进一步越界的输入。 */
	bool IsOutwardPitchInput(double ControlPitch, double Input) const;
	/** 在自动瞄准的俯仰角上叠加手动偏转，丢弃超出上下限的输入。 */
	double ApplyLookPitch(double BasePitch);
	/** B 模式下约束弹簧臂朝向。角色移动时跟随最近的锥面，手动越界时将剩余输入交给相机。 */
	FRotator UpdateConeArm(const FRotator& Current, const FRotator& Axis, float DeltaTime);
	/** 首次锁定或切敌的入锥过渡结束后，持续使用加权构图作为相机旋转基准。 */
	bool IsFramingTarget() const { return Mode == EActLockMode::Cone && ConeEntryRemaining == 0.f; }
	/** 离开 B 构图时将相机自身旋转恢复到接管前的值。 */
	void RestoreCameraRotation(float DeltaTime);
	/** 清除临时视角偏转、鼠标累计量和计时。摇杆需实际回中才会重新触发。 */
	void ResetGestures();

	UPROPERTY(Transient)
	TObjectPtr<AActCharacter> Character;
	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(Transient)
	TObjectPtr<USpringArmComponent> Boom;
	/** 承载标记 WBP 的组件，由本地玩家复用。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidgetComponent> Marker;
	/** 单独持有 WBP，确保角色退场时即便显示组件先释放了控件，仍可通知它解除目标订阅。 */
	UPROPERTY(Transient)
	TObjectPtr<UActLockMarkerWidget> MarkerWidget;
	// 接收目标的断锁通知，弱引用允许目标独立销毁。
	TWeakObjectPtr<UActLockTargetComponent> LockedTarget;
	// 镜头、角色朝向和标记实际跟踪的点，可以是目标组件自身或显式配置的部位。
	TWeakObjectPtr<USceneComponent> LockedPoint;
	// 自动接锁时临时排除刚丢失的 Actor，避免立即锁回它的其他部位。
	TWeakObjectPtr<AActor> LostActor;
	// 自由镜头的两项偏移快照，依次为弹簧臂末端局部偏移和起点世界空间偏移。
	FVector SavedSocketOffset = FVector::ZeroVector;
	FVector SavedTargetOffset = FVector::ZeroVector;
	// 仅在 B 接管相机自身旋转期间有效。镜头复位中重新锁定时继续使用原始快照。
	TOptional<FQuat> SavedCameraRotation;
	// 从进入锥体时的相机局部朝向平滑切入加权构图，完成后精确跟踪构图点。
	FQuat FocusStartRotation = FQuat::Identity;
	float FocusBlend = 0.f;
	// 首次锁定和切敌时，弹簧臂从锥外进入锥内的剩余时间比例。
	float ConeEntryRemaining = 1.f;
	// B 模式下，越界偏转回归构图点的剩余时间比例。
	float CameraReturnRemaining = 0.f;
	// A 叠加在弹簧臂上的偏转，或 B 超出锥面后叠加在相机上的偏转。依次为偏航角、俯仰角。
	FVector2D LookOffset = FVector2D::ZeroVector;
	// A、B 的输入先用于缩短越界距离，剩余部分再按各自的规则分配给弹簧臂和相机。
	FVector2D PendingLook = FVector2D::ZeroVector;
	// 切换锁定时保留这两个起点，避免把新范围直接应用到上一帧姿态上。
	TOptional<double> LastControlPitch;
	TOptional<double> LastViewPitch;
	// 记录上一帧画面是否已在回归，避免 B 模式每帧重启构图插值。
	bool bViewOutsideLimits = false;
	// A、B 共用最后一次超过设备阈值的输入时间。
	double LastLookTime = -DBL_MAX;
	// 鼠标上次成功切点和上次水平输入的游戏时间，分别用于冷却和区分两次横移。
	double LastMouseSwitch = -DBL_MAX;
	double LastMouseMove = -DBL_MAX;
	// 当前这次鼠标横移累计的带符号水平输入量。
	float MouseTravel = 0.f;
	// 当前锁定点连续被遮挡的时长，单位为秒。
	float OccludedFor = 0.f;
	// 已进入锁定并接管角色朝向。即使目标弱引用失效，仍需执行解锁清理。
	bool bTracking = false;
	// 锁定已解除，弹簧臂仍在向自由镜头位置复位。
	bool bRestoringCamera = false;
	// 下一次 Tick 执行一次自动接锁搜索。
	bool bAcquireAfterLoss = false;
	// 同一个锁定组件缺少标记配置时只警告一次。
	bool bWarnedMissingMarker = false;
	// 本次摇杆拨动已越过阈值，持续推住时屏蔽重复触发。
	bool bStickLatched = false;
	// 锁定前三项转向设置的快照，分别控制跟随控制器偏航、朝移动方向旋转和使用控制器期望旋转。
	bool bSavedUseControlYaw = false;
	bool bSavedOrientToMovement = false;
	bool bSavedUseDesiredRotation = false;
};
