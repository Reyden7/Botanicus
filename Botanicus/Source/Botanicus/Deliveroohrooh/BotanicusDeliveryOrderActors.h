#pragma once

#include "Deliveroohrooh/BotanicusDeliveryOrderTypes.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "BotanicusDeliveryOrderActors.generated.h"

class UBoxComponent;
class UAudioComponent;
class UPointLightComponent;
class USoundBase;
class USoundAttenuation;
class UMaterialInstanceDynamic;
class ABotanicusDeliveryDrone;
class UCurveFloat;
class UTextRenderComponent;
class UWidgetComponent;
struct FBotanicusQuickBarSlot;
class UInstancedStaticMeshComponent;
class UBotanicusDeliveryOrderPaperWidget;
class ABotanicusDeliveryOrderBoard;
class ABotanicusCharacter;
class ABotanicusDeliveryOrderManager;
class ABotanicusDeliveryOrderPaper;

UCLASS()
class BOTANICUS_API ABotanicusDeliveryOrderFlightRoute : public AActor
{
	GENERATED_BODY()

public:
	ABotanicusDeliveryOrderFlightRoute();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Vol") TObjectPtr<USceneComponent> Start;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Vol") TObjectPtr<USceneComponent> HoverGround;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Vol") TObjectPtr<USceneComponent> Exit;

	/** Ordered intermediate points in the local space of this route actor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vol|Arrivée", meta=(MakeEditWidget))
	TArray<FVector> ArrivalWaypoints;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vol|Départ", meta=(MakeEditWidget))
	TArray<FVector> DepartureWaypoints;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vol|Stationnaire")
	bool bUseHoverPointYaw = false;
};

UENUM(BlueprintType)
enum class EBotanicusDeliveryPigeonState : uint8 { Approaching, Hovering, Delivering, Departing, Destroyed };

USTRUCT()
struct FBotanicusDeliveryPigeonFlight
{
	GENERATED_BODY()

	UPROPERTY() EBotanicusDeliveryPigeonState State = EBotanicusDeliveryPigeonState::Approaching;
	UPROPERTY() double StartedAt = 0.;
	UPROPERTY() float Duration = 0.f;
	UPROPERTY() float EaseExponent = 1.f;
	UPROPERTY() TArray<FVector> Points;
	UPROPERTY() TArray<double> Distances;
	UPROPERTY() double ResumeDistance = 0.;
	UPROPERTY() FRotator StartRotation = FRotator::ZeroRotator;
	UPROPERTY() FRotator EndRotation = FRotator::ZeroRotator;
	UPROPERTY() bool bInitialized = false;
};

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusDeliveryOrderPigeon : public ABotanicusInteractableActor
{
	GENERATED_BODY()

public:
	ABotanicusDeliveryOrderPigeon();
	void BeginPlay() override;
	void Tick(float DeltaSeconds) override;
	void EndPlay(const EEndPlayReason::Type Reason) override;
	bool CanInteract_Implementation(AActor* Interactor) const override;
	FBotanicusInteractionPrompt GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	void Interact_Implementation(AActor* Interactor) override;

	bool BeginCourierFlight(ABotanicusDeliveryOrderManager& InManager, FGuid InOrderId,
		const ABotanicusDeliveryOrderFlightRoute& Route, ABotanicusDeliveryOrderPaper& InPaper);
	bool ResumeCourierDeparture(ABotanicusDeliveryOrderManager& InManager, const FBotanicusDeliveryOrder& Order,
		const ABotanicusDeliveryOrderFlightRoute& Route);
	bool IsShotVolumeHit(FVector Start, FVector End) const;

	UFUNCTION(BlueprintPure, Category="Vol")
	EBotanicusDeliveryPigeonState GetFlightState() const { return Flight.State; }
	void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants", meta=(DisplayName="OrderPaperAnchor"))
	TObjectPtr<USceneComponent> PaperSocket;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Apparence")
	TObjectPtr<USceneComponent> FlightVisual;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Apparence")
	TObjectPtr<USceneComponent> LeftWing;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Apparence")
	TObjectPtr<USceneComponent> RightWing;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Apparence")
	TObjectPtr<UMaterialInterface> BlockoutPalette;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Apparence")
	FLinearColor BodyTint{.45f, .52f, .62f};
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Apparence")
	FLinearColor WingTint{.24f, .29f, .39f};
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Apparence", meta=(Units="Hz", ClampMin="0.1"))
	float WingbeatFrequency = 4.1f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Apparence", meta=(Units="s", ClampMin="0"))
	float GlideDuration = 1.6f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants")
	TObjectPtr<UBoxComponent> BodyCollision;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants")
	TObjectPtr<UBoxComponent> InteractionVolume;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants")
	TObjectPtr<UBoxComponent> ShotVolume;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(Units="cm")) FVector StartOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(Units="cm")) FVector ArrivalOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(Units="cm")) FVector ExitOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="1")) float FlightSpeed = 800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="1")) float DepartureSpeed = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="1", ClampMax="4")) float ApproachDeceleration = 1.65f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="1", ClampMax="4")) float DepartureAcceleration = 1.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="1", Units="cm")) float HoverHeight = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="0", Units="cm")) float HoverAmplitude = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="0", Units="cm")) float HoverHorizontalAmplitude = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol") float HoverFrequency = .7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction") float InteractionDistance = 250.f;
	UPROPERTY(Replicated, BlueprintReadWrite, Category="Commande") FGuid OrderId;
	UPROPERTY(Replicated, BlueprintReadWrite, Category="Commande") FGuid CarrierId;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Commande")
	bool NotifyShot();

private:
	UPROPERTY(ReplicatedUsing=OnRep_Flight)
	FBotanicusDeliveryPigeonFlight Flight;
	UFUNCTION()
	void OnRep_Flight();

	void ReadDepartureRoute(const ABotanicusDeliveryOrderFlightRoute& Route);
	void BeginDeparture(bool bRestoring = false);
	void SetFlightPoints(const TArray<FVector>& Points);
	FVector EvaluateFlight(double Distance, FVector* OutTangent = nullptr) const;
	double FindNearbyFlightDistance(FVector Location) const;
	void UpdateFlightPose(double Now);
	void AnimateWings(double Now, float DeltaSeconds);
	double FlightNow() const;
	TWeakObjectPtr<ABotanicusDeliveryOrderManager> Manager;
	TWeakObjectPtr<ABotanicusDeliveryOrderPaper> Paper;
	TArray<FVector> DeparturePath;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BlockoutParts;
	float WingAngle = 0.f;
};

UENUM(BlueprintType)
enum class EBotanicusDeliveryPaperState : uint8 { Rolled, Unrolled, OnBoard };

USTRUCT()
struct FBotanicusDeliveryPaperReading
{
	GENERATED_BODY()

	UPROPERTY() EBotanicusDeliveryPaperState State = EBotanicusDeliveryPaperState::Rolled;
	UPROPERTY() double StartedAt = 0.;
	UPROPERTY() bool bAnimated = false;
	UPROPERTY() float StartAlpha = 0.f;
};

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusDeliveryOrderPaper : public ABotanicusPlaceableItemActor
{
	GENERATED_BODY()

public:
	ABotanicusDeliveryOrderPaper();
	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type Reason) override;
	void Tick(float DeltaSeconds) override;
	void OnRep_AttachmentReplication() override;
	void ToggleReading(const ABotanicusCharacter& Reader);
	void PrepareForBoard(const ABotanicusCharacter& Reader);
	bool IsReadyForBoard() const;
	bool MountOnBoard(ABotanicusDeliveryOrderBoard& Board, int32 Slot);
	FBotanicusHeldItemPose GetReadingGrip() const;
	bool CanInteract_Implementation(AActor* Interactor) const override;
	void Interact_Implementation(AActor* Interactor) override;
	bool CarryWithPigeon(ABotanicusDeliveryOrderPigeon& Pigeon);
	bool GiveTo(ABotanicusCharacter& Character);
	void PutDown(ABotanicusCharacter& Character);
	void ReleaseForDisconnect(ABotanicusCharacter& Character);
	bool RestoreToHand(ABotanicusCharacter& Character, bool bUnrolled);
	void RestoreOnGround(const FTransform& Transform);
	FTransform GetRecoveryTransform(const AActor& Carrier) const;
	void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants")
	TObjectPtr<USceneComponent> PaperVisual;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants")
	TObjectPtr<UStaticMeshComponent> UnrolledMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants")
	TObjectPtr<UWidgetComponent> ContentSurface;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants")
	TObjectPtr<UBoxComponent> GroundPickupVolume;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Présentation", meta=(DisplayName="Prise roulée"))
	FTransform InHandTransform;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Présentation")
	FTransform OnPigeonTransform;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Présentation")
	FTransform UnrolledFirstPersonTransform = FTransform(FRotator(-8., 0., 0.), FVector(54., 0., -6.));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Présentation")
	FTransform UnrolledWorldTransform = FTransform(FRotator(-13., 0., 0.), FVector(33., 0., 23.));
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Présentation", meta=(ClampMin=".05", Units="s"))
	float OpenSeconds = .25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Présentation", meta=(ClampMin=".05", Units="s"))
	float CloseSeconds = .25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Présentation") FTransform BoardTransform;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction") float InteractionDistance = 250.f;
	UPROPERTY(Replicated, BlueprintReadOnly, Category="Commande") FGuid OrderId;
	UPROPERTY(Replicated, BlueprintReadOnly, Category="Commande") FGuid PaperId;
	UPROPERTY(Transient, BlueprintReadOnly, Category="Présentation")
	EBotanicusDeliveryPaperState Presentation = EBotanicusDeliveryPaperState::Rolled;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Commande")
	bool BindOrder(FGuid Id);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Présentation")
	void SetPresentation(EBotanicusDeliveryPaperState State);
	UFUNCTION(BlueprintPure, Category="Commande")
	bool ReadOrder(FBotanicusDeliveryOrder& OutOrder) const;
	UFUNCTION(BlueprintPure, Category="Commande")
	FText GetTimer(FLinearColor& Color) const;

protected:
	UFUNCTION(BlueprintImplementableEvent, Category="Présentation")
	void OnPaperPresentationChanged(EBotanicusDeliveryPaperState NewState);

private:
	double GetPaperServerTime() const;
	float GetTransitionDuration() const;
	float GetUnrollAlpha() const;
	void ApplyReadingVisuals();
	void SetPoseReader(ABotanicusCharacter* Reader);
	void ChangePresentation(EBotanicusDeliveryPaperState State, bool bAnimate);
	void FinishPutDown(ABotanicusCharacter& Character);

	UPROPERTY(ReplicatedUsing=OnRep_Presentation)
	FBotanicusDeliveryPaperReading Reading;
	TWeakObjectPtr<ABotanicusCharacter> PoseReader;
	TWeakObjectPtr<ABotanicusDeliveryOrderManager> ContentManager;
	TWeakObjectPtr<ABotanicusCharacter> PendingPlacement;
	FVector UnrolledMeshScale = FVector::OneVector;

	UFUNCTION()
	void OnRep_Presentation();
	UFUNCTION()
	void OnRep_OnGround();
	UFUNCTION()
	void OnCarrierDestroyed(AActor* FormerCarrier);
	UPROPERTY(ReplicatedUsing=OnRep_OnGround)
	bool bOnGround = false;
};

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusDeliveryPickupZone : public ABotanicusInteractableActor
{
	GENERATED_BODY()

public:
	ABotanicusDeliveryPickupZone();
	void OnConstruction(const FTransform& Transform) override;
	void Tick(float DeltaSeconds) override;
	void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Properties) const override;
	int32 ResolveSlot(FVector HitLocation) const;
	int32 GetSlotCount() const { return FMath::Max(1, Rows) * FMath::Max(1, Columns); }
	bool ContainsSlot(int32 Slot) const { return Slot >= 0 && Slot < GetSlotCount(); }
	ABotanicusPlaceableItemActor* GetOccupant(int32 Slot) const;
	FTransform GetDepositTransform(int32 Slot, float RequestedYaw, const ABotanicusPlaceableItemActor& Item) const;
	static EBotanicusDeliveryDepositResult InspectItem(const ABotanicusPlaceableItemActor& Item,
		FName& Plant, EBotanicusOrderPackagingRequirement& Packaging);
	static EBotanicusDeliveryDepositResult InspectSlot(const UObject* Context, const FBotanicusQuickBarSlot& Item,
		FName& Plant, EBotanicusOrderPackagingRequirement& Packaging);
	static FText GetDepositMessage(EBotanicusDeliveryDepositResult Result);
	ABotanicusDeliveryOrderManager* GetOrderManager() const;
	bool TryOccupy(int32 Slot, ABotanicusPlaceableItemActor& Item, FGuid Id);
	bool HasClearFootprint(const ABotanicusPlaceableItemActor& Item) const;
	void ReleaseOccupant(int32 Slot);
	FText GetStatusText() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme", meta=(ClampMin="1", ClampMax="12")) int32 Rows = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme", meta=(ClampMin="1", ClampMax="12")) int32 Columns = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme") FVector2D Spacing = FVector2D(75., 75.);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme") FVector2D SlotSize = FVector2D(69., 69.);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme") FVector SlotOrigin = FVector(-187.5, -187.5, 6.);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme") FTransform HarvestedOffset;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme") FTransform SalePotOffset;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme", meta=(ClampMin="50", ClampMax="700", Units="cm"))
	float InteractionDistance = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme", meta=(ClampMin="50", Units="cm"))
	float ConsultationDistance = 650.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Plateforme") TObjectPtr<UBoxComponent> PlacementSurface;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Plateforme") TObjectPtr<USceneComponent> DepositAnchors;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Plateforme") TObjectPtr<UInstancedStaticMeshComponent> SlotMarkers;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Plateforme") TObjectPtr<UTextRenderComponent> ContextPanel;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme|Hologramme") TObjectPtr<UMaterialInterface> ValidPreviewMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Plateforme|Hologramme") TObjectPtr<UMaterialInterface> InvalidPreviewMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Expédition") FName ZoneId = TEXT("Expedition");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Expédition") bool bOverrideDroneDelay = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Expédition", meta=(ClampMin=".1", Units="s", EditCondition="bOverrideDroneDelay"))
	float DroneDelaySeconds = 5.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TObjectPtr<UBoxComponent> DepositVolume;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TObjectPtr<USceneComponent> PickupPoint;
	/** Existing approach marker. The remaining flight markers are siblings in the platform Blueprint. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Trajectoire", meta=(DisplayName="DroneApproachPoint")) TObjectPtr<USceneComponent> ApproachPoint;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Trajectoire") TObjectPtr<USceneComponent> DroneSpawnPoint;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Trajectoire") TObjectPtr<USceneComponent> DroneHoverPoint;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Trajectoire") TObjectPtr<USceneComponent> DroneDeparturePoint;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Trajectoire") TObjectPtr<USceneComponent> DroneDespawnPoint;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trajectoire") TSubclassOf<ABotanicusDeliveryDrone> DroneClass;
	const ABotanicusDeliveryDrone* GetActiveDrone() const;
	void DroneRemoved(const ABotanicusDeliveryDrone& Drone);
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TObjectPtr<UTextRenderComponent> Indicator;

	UFUNCTION(BlueprintPure, Category="Expédition")
	TArray<AActor*> GetDepositedActors() const;
	UFUNCTION(BlueprintPure, Category="Expédition")
	TArray<FBotanicusDeliveryOrder> GetAssociatedOrders(bool bReadyOnly) const;

	UFUNCTION(BlueprintPure, Category="Expédition")
	TArray<AActor*> GetPendingPickupActors() const;

private:
	FVector GetLocalSlot(int32 Slot) const;
	UPROPERTY(Replicated)
	TArray<TObjectPtr<ABotanicusPlaceableItemActor>> Occupants;
	UPROPERTY(Replicated) TObjectPtr<ABotanicusDeliveryDrone> ActiveDrone;
	mutable TWeakObjectPtr<ABotanicusDeliveryOrderManager> OrderManager;
};

UENUM(BlueprintType)
enum class EBotanicusDeliveryDronePhase : uint8
{
	Inactive, Incoming, Approaching, Hovering, Scanning, Loading, Departing, Completed, Aborted
};

USTRUCT()
struct FBotanicusDeliveryDroneFlight
{
	GENERATED_BODY()

	UPROPERTY() EBotanicusDeliveryDronePhase Phase = EBotanicusDeliveryDronePhase::Inactive;
	UPROPERTY() double Started = 0.;
	UPROPERTY() double Duration = 0.;
	UPROPERTY() FVector Start = FVector::ZeroVector;
	UPROPERTY() FVector Waypoint = FVector::ZeroVector;
	UPROPERTY() FVector End = FVector::ZeroVector;
};

USTRUCT()
struct FBotanicusDeliveryDroneCargo
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ABotanicusPlaceableItemActor> Item;
	UPROPERTY() FGuid ItemId;
	UPROPERTY() FTransform Origin;
	UPROPERTY() double LiftTime = 0.;
};

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusDeliveryDrone : public ABotanicusInteractableActor
{
	GENERATED_BODY()

public:
	ABotanicusDeliveryDrone();
	void Tick(float DeltaSeconds) override;
	void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	bool StartPickup(ABotanicusDeliveryPickupZone& PickupZone);
	UFUNCTION(BlueprintPure, Category="Expédition")
	EBotanicusDeliveryDronePhase GetPhase() const { return Flight.Phase; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TArray<TObjectPtr<UStaticMeshComponent>> Propellers;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TObjectPtr<UStaticMeshComponent> CargoBay;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants", meta=(DisplayName="CargoAnchor")) TObjectPtr<USceneComponent> CargoRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TArray<TObjectPtr<USceneComponent>> CargoPoints;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TObjectPtr<USceneComponent> CollectionBeamOrigin;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TObjectPtr<UStaticMeshComponent> CollectionBeamEffect;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TObjectPtr<UPointLightComponent> DroneLights;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Composants") TObjectPtr<UAudioComponent> DroneAudio;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="1", Units="cm/s")) float ApproachSpeed = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="1", Units="cm/s")) float DepartureSpeed = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="0", ClampMax="1")) float ApproachDeceleration = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="0", ClampMax="1")) float DepartureAcceleration = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="0", Units="cm")) float HoverOscillation = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="0", Units="s")) float HoverSettleSeconds = .3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol", meta=(ClampMin="0")) float PropellerSpeed = 1440.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vol") TObjectPtr<UCurveFloat> FlightCurve;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Récupération", meta=(ClampMin="0", Units="s")) float ScanSeconds = .6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Récupération", meta=(ClampMin=".1", Units="s")) float LiftSeconds = .6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Récupération", meta=(ClampMin="0", Units="s")) float LiftInterval = .15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Récupération", meta=(ClampMin="1", Units="cm")) float BeamRadius = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Récupération", meta=(ClampMin="0")) float BeamIntensity = .9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Récupération", meta=(ClampMin="0", ClampMax="1")) float BeamOpacity = .28f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Récupération") FLinearColor BeamColor{.04f, .9f, .84f};
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son") TObjectPtr<USoundBase> ArrivalSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son") TObjectPtr<USoundBase> PropellerLoop;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son") TObjectPtr<USoundBase> BeamSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son") TObjectPtr<USoundBase> CollectionSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son") TObjectPtr<USoundBase> LoadedSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son") TObjectPtr<USoundBase> DepartureSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son") TObjectPtr<USoundAttenuation> Attenuation;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son", meta=(ClampMin="0", Units="cm")) float AudioInnerRadius = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Son", meta=(ClampMin="1", Units="cm")) float AudioFalloff = 2000.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="Commande") FGuid ShipmentId;
	UPROPERTY(Replicated, BlueprintReadOnly, Category="Commande") TArray<FGuid> CarriedOrders;

private:
	void SetFlight(EBotanicusDeliveryDronePhase Phase, const FVector& Start, const FVector& Waypoint,
		const FVector& End, double Duration, double Now);
	void SetStationaryPhase(EBotanicusDeliveryDronePhase Phase, double Duration, double Now);
	void Advance(double Now);
	void UpdatePose(double Now, float DeltaSeconds);
	void UpdateCargo(double Now);
	void UpdatePresentation(double Now, float DeltaSeconds);
	void PlayCue(USoundBase* Cue);
	void AbortPickup();
	bool HasIntactCargo() const;
	FVector GetTravelPosition(double Elapsed) const;
	double ServerNow() const;

	UPROPERTY(Replicated) TObjectPtr<ABotanicusDeliveryPickupZone> Zone;
	UPROPERTY(Replicated) FBotanicusDeliveryDroneFlight Flight;
	UPROPERTY(Replicated) TArray<FBotanicusDeliveryDroneCargo> Cargo;
	UPROPERTY(Replicated) double HoverStarted = 0.;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> RuntimeAttenuation;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamMaterial;
	TWeakObjectPtr<ABotanicusDeliveryOrderManager> Manager;
	EBotanicusDeliveryDronePhase PresentedPhase = EBotanicusDeliveryDronePhase::Inactive;
	int32 PresentedCargo = 0;
};

UCLASS(Blueprintable)
class BOTANICUS_API ABotanicusDeliveryOrderBoard : public ABotanicusInteractableActor
{
	GENERATED_BODY()

public:
	ABotanicusDeliveryOrderBoard();
	void OnConstruction(const FTransform& Transform) override;
	void Tick(float DeltaSeconds) override;
	bool CanInteract_Implementation(AActor* Interactor) const override { return false; }
	int32 ResolveSlot(FVector HitLocation) const;
	bool CanReach(FVector Eye, FVector Hit, bool bPlacement) const;
	FVector GetDetailLocation(int32 Slot) const;
	ABotanicusDeliveryOrderManager* GetOrderManager() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Tableau")
	TObjectPtr<UBoxComponent> DisplaySurface;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Tableau")
	TObjectPtr<UBoxComponent> PlayerVolume;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Tableau")
	TObjectPtr<USceneComponent> PaperAnchors;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Tableau")
	TObjectPtr<UInstancedStaticMeshComponent> SlotMarkers;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Tableau", meta=(DisplayName="Identifiant permanent"))
	FName BoardId = TEXT("MainShop");
	static const FName MainShopBoardId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau", meta=(ClampMin="1")) int32 Columns = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau") FVector2D Spacing = FVector2D(38., 44.);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau") FVector SlotOrigin = FVector(-6.5, -57., 22.);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau") FVector2D SlotSize = FVector2D(30., 38.);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau") FRotator PaperRotation = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau") FVector PaperScale = FVector::OneVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau", meta=(ClampMin="50", ClampMax="1000", Units="cm"))
	float PlacementDistance = 270.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau", meta=(ClampMin="50", ClampMax="1000", Units="cm"))
	float ConsultationDistance = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau")
	FVector DetailOffset = FVector(-12., -26., 0.);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Lecture", meta=(ClampMin="1", ClampMax="1000", Units="cm"))
	float NotePromptDistance = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Lecture", meta=(ClampMin=".1", Units="s"))
	float NoteHoldDuration = .5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Lecture", meta=(ClampMin="1", ClampMax="1000", Units="cm"))
	float NoteOpenDistance = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Lecture", meta=(ClampMin="1", Units="cm"))
	float NoteCloseDistance = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Lecture")
	FVector2D DetailSize = FVector2D(560., 690.);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Lecture")
	TSubclassOf<UBotanicusDeliveryOrderPaperWidget> DetailsWidgetClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Hologramme")
	TObjectPtr<UStaticMesh> PreviewMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Hologramme")
	TObjectPtr<UMaterialInterface> ValidPreviewMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tableau|Hologramme")
	TObjectPtr<UMaterialInterface> InvalidPreviewMaterial;

	UFUNCTION(BlueprintPure, Category="Tableau")
	int32 GetSlotCount() const;

	UFUNCTION(BlueprintPure, Category="Tableau")
	FTransform GetSlotTransform(int32 Slot) const;
	UFUNCTION(BlueprintPure, Category="Tableau")
	bool GetDisplayedOrder(int32 Slot, FBotanicusDeliveryOrder& Order) const;

private:
	FTransform GetLocalSlotTransform(int32 Slot) const;
	void RefreshMarkers(int32 Count);
	mutable TWeakObjectPtr<ABotanicusDeliveryOrderManager> OrderManager;
	int32 RenderedSlots = INDEX_NONE;
};

