#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BotanicusCartoonWorldSubsystem.generated.h"

class AActor;
class APlayerCameraManager;
class UBotanicusLocalPlayer;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/** Local cartoon post-process for the scene. */
UCLASS()
class UBotanicusCartoonWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UBotanicusCartoonWorldSubsystem();

	void ApplyToCamera(APlayerCameraManager& Camera, const UBotanicusLocalPlayer& LocalPlayer,
		TObjectPtr<UMaterialInstanceDynamic>& CameraMaterial) const;

protected:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;

private:
    void MarkWorldUI(AActor* Actor) const;

    FDelegateHandle RegisteredComponentsHandle;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> CartoonMaterialAsset;
};
