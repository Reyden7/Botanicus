#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UProceduralMeshComponent;
class USceneComponent;

namespace BotanicusBucketSurface
{
    UMaterialInterface* LoadMaterial();
    UProceduralMeshComponent* Create(USceneComponent& Parent, UMaterialInterface& Material,
        FName Name = TEXT("BucketWaterSurface"), bool bSquare = false);
    void SetFill(UProceduralMeshComponent& Surface, float Fill);
}
