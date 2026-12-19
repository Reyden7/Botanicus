#pragma once

#include "CoreMinimal.h"
#include "Hunting/BotanicusHuntingRifle.h"
#include "BotanicusSlingshot.generated.h"

class ABotanicusSlingshotStone;
class UCurveFloat;
class UInstancedStaticMeshComponent;
class USoundBase;
class USoundAttenuation;
class UAudioComponent;
class USplineMeshComponent;

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusSlingshot : public ABotanicusHuntingRifle
{
	GENERATED_BODY()

public:
	ABotanicusSlingshot();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void InitializeFirstPersonView();
	virtual FVector GetPlacementBoxExtent() const override;
	virtual float GetPlacementPivotToBottomOffset() const override;

	static UClass* ResolveItemClass();
	bool BuildLaunch(const FVector& Eye, const FRotator& Aim, const AActor& Shooter, float Charge,
		FVector& Start, FVector& Velocity) const;
	const ABotanicusSlingshotStone* GetProjectileDefaults() const;
	TSubclassOf<ABotanicusSlingshotStone> GetProjectileClass() const;
	float GetChargeFraction(double HeldSeconds) const;
	float GetShotPower(float Charge) const;
	void UpdateBand(float Charge, float DeltaSeconds, bool bReleased = false);
	void ShowTrajectory(const FVector& Eye, const FRotator& Aim, const AActor& Shooter, float Charge);
	void HideTrajectory();
	void UpdateStretchSound(double StartedAt, double Now);
	void StopStretchSound(bool bKeepCharge = false);
	FVector GetSoundLocation() const;
	void PlayReleaseSounds(UWorld& World, const FVector& Origin, float Power) const;

	float GetPredictionInterval() const { return PredictionInterval; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<UStaticMeshComponent> SlingshotBodyMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<USceneComponent> LeftBandAnchor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<USceneComponent> RightBandAnchor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<USceneComponent> BandPullPoint;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<UStaticMeshComponent> StonePouch;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<UStaticMeshComponent> LoadedStoneMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<USceneComponent> ProjectileSpawnPoint;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<USceneComponent> HoldingHandGrip;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<USceneComponent> PullingHandGrip;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<USplineMeshComponent> LeftBand;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slingshot")
	TObjectPtr<USplineMeshComponent> RightBand;

	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Band")
	FLinearColor BandColor = FLinearColor(.54f, .22f, .085f);
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Band", meta=(ClampMin="0.05", Units="cm"))
	float BandThickness = .52f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Band", meta=(ClampMin="0", Units="cm"))
	float RestPull = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Band", meta=(ClampMin="0", Units="cm"))
	float MaxStretch = 19.f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Band", meta=(ClampMin="1"))
	float ReturnSpeed = 23.f;

	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Shot", meta=(ClampMin="0.05", Units="s"))
	float MaxChargeTime = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Shot")
	TObjectPtr<UCurveFloat> PowerCurve;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Shot", meta=(ClampMin="1", Units="cm/s"))
	float MinimumSpeed = 800.f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Shot", meta=(ClampMin="1", Units="cm/s"))
	float MaximumSpeed = 3500.f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Shot")
	TSubclassOf<ABotanicusSlingshotStone> ProjectileClass;

	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Prediction")
	FLinearColor PredictionColor = FLinearColor(.12f, .70f, 1.f);
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Prediction", meta=(ClampMin="0", ClampMax="1"))
	float PredictionOpacity = .78f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Prediction", meta=(ClampMin="0.1", Units="cm"))
	float PredictionDotRadius = 2.3f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Prediction", meta=(ClampMin="10", Units="cm"))
	float PredictionDotSpacing = 65.f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Prediction", meta=(ClampMin="0.1", ClampMax="6", Units="s"))
	float PredictionDuration = 2.f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Prediction", meta=(ClampMin="0.01", Units="s"))
	float PredictionInterval = .033f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Prediction")
	bool bShowImpact = true;

	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio")
	TObjectPtr<USoundBase> StretchSound;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio")
	TObjectPtr<USoundBase> ReleaseSound;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio")
	TObjectPtr<USoundBase> StoneLaunchSound;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio")
	TObjectPtr<USoundAttenuation> SlingshotAttenuation;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio|Stretch", meta=(ClampMin="0"))
	float StretchVolume = .85f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio|Stretch", meta=(ClampMin="0.125", ClampMax="4"))
	float StretchPitch = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio|Stretch")
	bool bSyncStretchToCharge = true;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio|Stretch", meta=(ClampMin="0", ClampMax="0.15", Units="s"))
	float StretchFadeOut = .025f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio|Release", meta=(ClampMin="0"))
	float ReleaseVolume = .9f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio|Release", meta=(ClampMin="0.125", ClampMax="4"))
	float ReleasePitch = 1.f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio|Release", meta=(ClampMin="0", ClampMax="0.3"))
	float ReleaseVolumePowerVariation = .08f;
	UPROPERTY(EditDefaultsOnly, Category="Slingshot|Audio|Release", meta=(ClampMin="0", ClampMax="0.3"))
	float ReleasePitchPowerVariation = .045f;

private:
	TWeakObjectPtr<UAudioComponent> StretchVoice;
	double StretchStartedAt = -1.;
	void FadeStretchVoice();
	void ApplyBodyMaterials();
	void RefreshSightMesh();
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> OriginalBodyMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> OriginalBodyMaterials;
	UPROPERTY() TObjectPtr<UStaticMesh> SightBodyMesh;
	bool bOriginalBodyDisallowsNanite = false;
	void DrawBand(float Pull);

	UPROPERTY(VisibleAnywhere, Category="Slingshot|Prediction")
	TObjectPtr<UInstancedStaticMeshComponent> TrajectoryDots;

	FVector RestPoint = FVector::ZeroVector;
	float DisplayedCharge = 0.f;
	float RecoilTime = 1.f;
	bool bRestPointInitialized = false;
};
