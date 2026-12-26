#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "UObject/Interface.h"
#include "ActDamageable.generated.h"

UENUM(BlueprintType)
enum class EActDamageType : uint8
{
	Physical   UMETA(DisplayName="物理"),
	Magic      UMETA(DisplayName="魔法"),
	/** 只忽略防御力，仍然可以被格挡或免疫。 */
	TrueDamage UMETA(DisplayName="真实")
};

/** 一次命中的输入。以后增加穿甲、重击等信息时，只需扩展此结构体。 */
USTRUCT(BlueprintType)
struct ACT_DEMO_API FActDamageInfo
{
	GENERATED_BODY()

	/** 攻击方给出的伤害，尚未结算受击方的防御。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="伤害值", ClampMin="0"))
	float Damage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="伤害类型"))
	EActDamageType DamageType = EActDamageType::Physical;

	/** 世界空间中攻击传向受击者的单位方向。零向量表示无方向，例如持续灼烧。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="伤害传入方向"))
	FVector DamageDirection = FVector::ZeroVector;

	/** 攻击发起者，例如射箭的角色。环境伤害可以留空。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="攻击发起者"))
	TObjectPtr<AActor> Instigator = nullptr;

	/** 直接造成伤害的对象，例如箭矢、武器或陷阱。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="伤害来源"))
	TObjectPtr<AActor> DamageCauser = nullptr;

	/** 可选的命中位置、组件、骨骼等信息。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="命中结果"))
	FHitResult HitResult;
};

/** 由受击方返回，供攻击方判断命中反馈。默认值表示未造成伤害。 */
USTRUCT(BlueprintType)
struct ACT_DEMO_API FActDamageResult
{
	GENERATED_BODY()

	/** 实际扣除的生命值或耐久度，不包含溢出伤害。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="实际伤害", ClampMin="0"))
	float ActualDamage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="已格挡"))
	bool bBlocked = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="已免疫"))
	bool bImmune = false;

	/** 仅在本次攻击造成死亡或破坏时为真。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害", meta=(DisplayName="是否致死"))
	bool bKilled = false;
};

UINTERFACE(BlueprintType, Blueprintable)
class ACT_DEMO_API UActDamageable : public UInterface
{
	GENERATED_BODY()
};

/** 角色和可破坏物共用的受击入口。实现方自行管理生命值或耐久度，无需持有 ASC。 */
class ACT_DEMO_API IActDamageable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, BlueprintAuthorityOnly, Category="ACT|伤害", meta=(DisplayName="接收伤害"))
	FActDamageResult ReceiveDamage(const FActDamageInfo& DamageInfo);
};
