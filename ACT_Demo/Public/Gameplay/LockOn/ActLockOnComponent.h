#pragma once

#include "Components/ActorComponent.h"
#include "Components/WidgetComponent.h"
#include "ActLockOnComponent.generated.h"

class AActCharacter;
class UActLockMarkerWidget;
class UActLockTargetComponent;
class UCameraComponent;
class USpringArmComponent;

/** 锁定时视角输入的用途。A 临时偏转镜头，C 按屏幕方向切换锁定点。 */
UENUM(BlueprintType)
enum class EActLockMode : uint8
{
	FreeLook UMETA(DisplayName="A · 临时调整视角"),
	SwitchTarget UMETA(DisplayName="C · 视角输入切敌")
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

	/** 首次按下锁定键时从屏幕中心选点。已锁定时，C 直接解锁，A 重新选点，选中原点或找不到候选时解锁。 */
	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void ToggleLock();

	/** 释放目标并取消待执行的接锁。角色立即恢复原转向设置，镜头偏移随后平滑复位。 */
	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void ClearLock();

	/** 返回当前跟踪的场景组件。未锁定或锁定点已销毁时返回 nullptr。 */
	UFUNCTION(BlueprintPure, Category="锁定机制")
	USceneComponent* GetLockedPoint() const { return LockedPoint.Get(); }

	/** 切换输入模式，清除临时视角偏转和鼠标累计量，继续跟踪当前点。 */
	UFUNCTION(BlueprintCallable, Category="锁定机制")
	void SetMode(EActLockMode NewMode);

	/** 处理鼠标或手柄的视角输入。返回 true 表示锁定模式已接管输入，返回 false 时角色继续执行自由视角逻辑。 */
	bool HandleLook(const FVector2D& Look, bool bGamepad);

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
	/** 允许视线连续受阻的秒数，中途恢复可见会重新计时。 */
	UPROPERTY(EditAnywhere, Category="锁定机制", meta=(ClampMin="0", Units="s", DisplayName="遮挡脱锁超时", ToolTip="当锁定目标被遮挡时，经过该时间后将自动脱锁"))
	float OcclusionGrace = 0.6f;
	/** 控制旋转与弹簧臂位置偏移的插值速度。值越大，镜头越快就位。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|相机", meta=(ClampMin="0.1", DisplayName="相机插值速度"))
	float CameraSpeed = 12.f;
	/** 锁定时在原有弹簧臂起点偏移上，沿世界 Z 轴额外抬高的厘米数。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|相机", meta=(ClampMin="0", Units="cm", DisplayName="相机高度"))
	float LockCameraHeight = 65.f;
	/** A 模式相对默认瞄准方向的偏转上限。X 为偏航角，Y 为俯仰角，单位为度。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A", meta=(Units="deg", DisplayName="最大视角偏移"))
	FVector2D MaxLookOffset = FVector2D(65, 30);
	/** A 模式停止视角输入后，临时偏转角衰减到零的插值速度。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A", meta=(ClampMin="0.1", DisplayName="视角回归速度"))
	float ReturnSpeed = 5.f;
	/** A 模式下摇杆满幅输入对应的角速度，单位为度/秒。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式A", meta=(ClampMin="1", DisplayName="摇杆旋转速度"))
	float StickDegreesPerSecond = 120.f;
	/** C 模式的水平摇杆触发阈值。回到该值的一半以内后才允许下一次拨动。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0.1", ClampMax="1", DisplayName="摇杆切换阈值"))
	float StickSwitchThreshold = 0.65f;
	/** C 模式一次同向横移需要累计的水平输入量，单位取决于视角输入映射。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0.01", DisplayName="鼠标切换距离"))
	float MouseSwitchDistance = 4.f;
	/** C 模式下鼠标成功切点后的冷却时间，单位为秒。 */
	UPROPERTY(EditAnywhere, Category="锁定机制|模式C", meta=(ClampMin="0", Units="s", DisplayName="鼠标切换间隔"))
	float MouseSwitchInterval = 0.3f;

	/** 可替换为继承 ActLockMarkerWidget 的 WBP。留空时只执行锁定逻辑。 */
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

	/** Target 管理整个目标的可锁定状态，Point 给出本次瞄准的位置。同一目标可提供多个 Point。 */
	struct FCandidate
	{
		UActLockTargetComponent* Target = nullptr;
		USceneComponent* Point = nullptr;
	};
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
	// A 模式目前叠加的偏航角和俯仰角，单位为度。
	FVector2D LookOffset = FVector2D::ZeroVector;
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
	// 本帧 A 模式收到过非零视角输入，本次镜头更新跳过回正。
	bool bLookThisFrame = false;
	// 本次摇杆拨动已越过阈值，持续推住时屏蔽重复触发。
	bool bStickLatched = false;
	// 锁定前三项转向设置的快照，分别控制跟随控制器偏航、朝移动方向旋转和使用控制器期望旋转。
	bool bSavedUseControlYaw = false;
	bool bSavedOrientToMovement = false;
	bool bSavedUseDesiredRotation = false;
};
