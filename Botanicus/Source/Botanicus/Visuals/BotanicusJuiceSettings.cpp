#include "Visuals/BotanicusJuiceSettings.h"
UBotanicusJuiceSettings::UBotanicusJuiceSettings()
{
	MotionCatalog=TSoftObjectPtr<UBotanicusPlantMotionCatalog>(FSoftObjectPath(TEXT("/Game/Botanicus/Materials/Juice/Growth/DA_PlantMotion.DA_PlantMotion")));
	WaterSystem=TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Botanicus/VFX/Juice/NS_BotanicusWaterDrops.NS_BotanicusWaterDrops")));
	WaterStreamMaterial=TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/Botanicus/Materials/Effects/M_BotanicusWaterStreamStylized.M_BotanicusWaterStreamStylized")));
	WateringCanFlowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/Botanicus/Materials/Effects/M_BotanicusWateringCanFlow.M_BotanicusWateringCanFlow")));
	BurstSystem=TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Botanicus/VFX/Juice/NS_BotanicusJuiceBurst.NS_BotanicusJuiceBurst")));
	WateringCanClass=TSoftClassPtr<ABotanicusWateringCanActor>(FSoftObjectPath(TEXT("/Game/Botanicus/blueprints/BP_Item_WateringCan.BP_Item_WateringCan_C")));
}
