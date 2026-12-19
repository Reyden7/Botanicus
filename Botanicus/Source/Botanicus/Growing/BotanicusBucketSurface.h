#pragma once

class UMaterialInterface;
class UProceduralMeshComponent;
class UStaticMeshComponent;

namespace BotanicusBucketSurface
{
    UMaterialInterface* LoadMaterial();
    UProceduralMeshComponent* Create(UStaticMeshComponent& Bucket, UMaterialInterface& Material);
    void SetFill(UProceduralMeshComponent& Surface, float Fill);
}
