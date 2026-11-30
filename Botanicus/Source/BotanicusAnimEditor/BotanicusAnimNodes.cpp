#include "BotanicusAnimNodes.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, BotanicusAnimEditor)

#define LOCTEXT_NAMESPACE "BotanicusAnimNodes"

FText UBotanicusAnimGraphNode_Grounding::GetControllerDescription() const
{
	return LOCTEXT("Grounding", "Robot Foot IK and Body Lean");
}

FText UBotanicusAnimGraphNode_Grounding::GetTooltipText() const
{
	return LOCTEXT("GroundingTooltip", "Adapts the feet to the ground and bends the torso before hand IK.");
}

FText UBotanicusAnimGraphNode_Fingers::GetNodeTitle(ENodeTitleType::Type) const
{
	return LOCTEXT("Fingers", "Robot Finger Grip");
}

FText UBotanicusAnimGraphNode_Fingers::GetTooltipText() const
{
	return LOCTEXT("FingersTooltip", "Poses the fingers based on the equipped item's grip profile.");
}

#undef LOCTEXT_NAMESPACE
