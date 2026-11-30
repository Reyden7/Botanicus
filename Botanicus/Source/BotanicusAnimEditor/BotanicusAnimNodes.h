#pragma once

#include "AnimGraphNode_Base.h"
#include "AnimGraphNode_SkeletalControlBase.h"
#include "Presentation/BotanicusRobotFingers.h"
#include "Presentation/BotanicusRobotGrounding.h"
#include "BotanicusAnimNodes.generated.h"

UCLASS()
class UBotanicusAnimGraphNode_Grounding : public UAnimGraphNode_SkeletalControlBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Settings")
	FAnimNode_BotanicusRobotGrounding Node;

	virtual const FAnimNode_SkeletalControlBase* GetNode() const override { return &Node; }
	virtual FText GetControllerDescription() const override;
	virtual FText GetNodeTitle(ENodeTitleType::Type) const override { return GetControllerDescription(); }
	virtual FText GetTooltipText() const override;
};

UCLASS()
class UBotanicusAnimGraphNode_Fingers : public UAnimGraphNode_Base
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Settings")
	FAnimNode_BotanicusRobotFingers Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type) const override;
	virtual FText GetTooltipText() const override;
	virtual FString GetNodeCategory() const override { return TEXT("Botanicus"); }
};
