#pragma once

#include "GameFramework/Actor.h"
#include "BotanicusProgressionCourier.generated.h"

class UMaterialInterface;
class UStaticMeshComponent;

UCLASS()
class ABotanicusProgressionCourier : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusProgressionCourier();
	void BeginRoute(uint8 InTier, const FVector& Position, const FRotator& Facing, float SecondsUntilDrop);
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION() void UpdateAppearance();

	UPROPERTY(ReplicatedUsing=UpdateAppearance) uint8 Tier = 0;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> CargoCabin;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Cab;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Engines;
	UPROPERTY() TObjectPtr<UMaterialInterface> OldPaint;
	UPROPERTY() TObjectPtr<UMaterialInterface> RepairedPaint;
	UPROPERTY() TObjectPtr<UMaterialInterface> StandardPaint;
	UPROPERTY() TObjectPtr<UMaterialInterface> FastPaint;
	UPROPERTY() TObjectPtr<UMaterialInterface> DronePaint;
	FVector Stop = FVector::ZeroVector;
	FVector Approach = FVector::ZeroVector;
	float ArrivalSeconds = 3.f;
	float Elapsed = 0.f;
};
