#include "Gameplay/Monster/ActMonster.h"

#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gameplay/GAS/ActAttributeSet.h"
#include "Gameplay/LockOn/ActLockTargetComponent.h"
#include "Gameplay/Monster/ActMonsterComponent.h"

AActMonster::AActMonster()
{
	MonsterComponent = CreateDefaultSubobject<UActMonsterComponent>(TEXT("MonsterComponent"));

	// ASC 初始化时会将怪物设为 Owner 和 Avatar，并注册同一 Actor 下的属性集。
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	Attributes = CreateDefaultSubobject<UActAttributeSet>(TEXT("ActAttributes"));

	LockTargetComponent = CreateDefaultSubobject<UActLockTargetComponent>(TEXT("LockTargetComponent"));
	LockTargetComponent->SetupAttachment(GetRootComponent());
}

void AActMonster::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 从怪物自身的移动组件读取基础移速，保留蓝图和关卡实例的配置。
	if (HasAuthority())
	{
		Attributes->SetMoveSpeed(GetCharacterMovement()->MaxWalkSpeed);
	}
}

void AActMonster::BeginPlay()
{
	// 蓝图 BeginPlay 可能立即施加 GE，提前绑定并同步当前值。
	MoveSpeedChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UActAttributeSet::GetMoveSpeedAttribute()).AddUObject(this, &AActMonster::OnMoveSpeedChanged);
	GetCharacterMovement()->MaxWalkSpeed = Attributes->GetMoveSpeed();
	Super::BeginPlay();
}

void AActMonster::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UActAttributeSet::GetMoveSpeedAttribute()).Remove(MoveSpeedChangedHandle);
	Super::EndPlay(EndPlayReason);
}

void AActMonster::OnMoveSpeedChanged(const FOnAttributeChangeData& Change)
{
	GetCharacterMovement()->MaxWalkSpeed = Change.NewValue;
}

FActDamageResult AActMonster::ReceiveDamage_Implementation(const FActDamageInfo& DamageInfo)
{
	// 预留怪物受击结算入口。
	return {};
}
