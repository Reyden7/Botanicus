// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BotanicusVisitorCharacter.generated.h"

class ABotanicusSalesDisplayActor;
class ABotanicusSelfCheckoutActor;
class UStaticMeshComponent;
class UBoxComponent;
class UPrimitiveComponent;
struct FBotanicusCheckoutReceipt;
class UTextRenderComponent;
class UWidgetComponent;
class UMaterialInstanceDynamic;
class UAnimSequence;
class USkeletalMesh;
enum class EBotanicusVisitorAppearance : uint8;

UENUM()
enum class EBotanicusVisitorState : uint8
{
	Queued,
	FollowingRoute,
	Approaching,
	Inspecting,
	CheckoutQueue,
	Paying,
	SelfCheckout,
	Leaving
};

UENUM()
enum class EBotanicusVisitorExpression : uint8
{
	Neutral,
	Joy,
	Impatient,
	Disappointed
};

USTRUCT()
struct FBotanicusVisitorExpressionState
{
	GENERATED_BODY()

	UPROPERTY()
	EBotanicusVisitorExpression Expression = EBotanicusVisitorExpression::Neutral;

	UPROPERTY()
	double StartedAt = 0.0;
};

/** Casual nursery visitor: arrives, inspects, buys, then leaves. */
UCLASS()
class BOTANICUS_API ABotanicusVisitorCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ABotanicusVisitorCharacter(const FObjectInitializer& ObjectInitializer=FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void InitializeCircuit(
		const TArray<FVector>& InRoutePoints,
		int32 InCheckoutWaypointIndex);
	void InitializeQueuedCircuit(
		const TArray<FVector>& InRoutePoints,
		int32 InCheckoutWaypointIndex,
		const FVector& InQueueDestination,
		const TArray<FVector>& InArrivalRoute,
		const TArray<FVector>& InDirectReturnRoute);
	void SetOutsideAccess(const TArray<FVector>& InArrival, const TArray<FVector>& InBoarding,
		const FVector& ParkingFront, int32 FirstRoadPoint, bool bGroundAccess);
	bool HasOutsideAccess() const { return !OutsideExitRoute.IsEmpty(); }
	void SetQueueDestination(const FVector& InQueueDestination);
	FVector GetVariedQueueDestination(
		const FVector& BaseDestination,
		const FVector& QueueDirection) const;
	void AdmitFromQueue();
	bool IsQueued() const
	{
		return VisitorState == EBotanicusVisitorState::Queued;
	}
	bool OccupiesShopCapacity() const
	{
		return VisitorState == EBotanicusVisitorState::FollowingRoute ||
			VisitorState == EBotanicusVisitorState::Approaching ||
			VisitorState == EBotanicusVisitorState::Inspecting ||
			VisitorState == EBotanicusVisitorState::CheckoutQueue ||
			VisitorState == EBotanicusVisitorState::Paying ||
			VisitorState == EBotanicusVisitorState::SelfCheckout;
	}
	bool IsInCheckoutQueue() const
	{
		return !ManualCheckoutId.IsValid() && (VisitorState == EBotanicusVisitorState::CheckoutQueue ||
			VisitorState == EBotanicusVisitorState::Paying);
	}
	float GetCheckoutQueueArrivalTime() const
	{
		return CheckoutQueueArrivalTime;
	}
	void ConfigureCheckoutQueue(
		const FVector& InQueueDestination,
		bool bIsFront);
	bool CanUsePlayerCheckout() const
	{
		return !ManualCheckoutId.IsValid() && CheckoutStage==0 && VisitorState == EBotanicusVisitorState::Paying &&
			bCarryingPlant;
	}
    FGuid GetCheckoutCustomerId() const {return CheckoutCustomerId;}
    FName GetCarriedCheckoutPlantKey() const {return CarriedPlantItemKey;}
    FVector GetCheckoutPlantLocation() const;
    bool GetCheckoutPlantVisualBounds(FBox& OutBounds) const;
    float GetCheckoutPlantProjectedExtent(const FVector& WorldDirection) const;
    bool IsCheckoutPlantHit(const UPrimitiveComponent* Component) const;
    bool CommitManualCheckout(FBotanicusCheckoutReceipt& Out);
    void RecordManualCheckoutOutcome() {if(HasAuthority() && ManualCheckoutId.IsValid()) RecordVisitOutcome(true);}
	void HandlePlayerCheckoutAction();
	bool AssignSelfCheckout(
		ABotanicusSelfCheckoutActor* InSelfCheckout);
	ABotanicusSelfCheckoutActor* GetAssignedSelfCheckout() const
	{
		return AssignedSelfCheckout;
	}
	bool IsWaitingForCheckoutAssignment() const
	{
		return !ManualCheckoutId.IsValid() && (VisitorState ==
				EBotanicusVisitorState::CheckoutQueue ||
			(VisitorState == EBotanicusVisitorState::Paying &&
			 CheckoutStage == 0));
	}
	int32 GetCheckoutPrice() const;
	bool IsCheckoutPlantScanned() const
	{
		return CheckoutStage > 0;
	}
	void BeginDeparture(bool bKeepPurchasedPlant = false);
	void BeginShopClosureDeparture();

	UFUNCTION(BlueprintCallable, Category = "Visitor|Face")
	void SetMouthIndex(int32 MouthIndex);

private:
    friend class UBotanicusCashRegisterValidation;
    friend class UBotanicusSalesShelfValidation;
    friend class UBotanicusVisitorMeshComponent;
	friend class ABotanicusVisitorManager;
    UPROPERTY(Replicated) FVector_NetQuantize10 PresentationFocus=FVector::ZeroVector;
    void RefreshCheckoutScanTarget();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> CheckoutScanTarget;
    UPROPERTY(Replicated) FGuid CheckoutCustomerId;
    FGuid ManualCheckoutId;
	void MoveTowards(
		const FVector& Destination,
		float DeltaSeconds);
	void BeginInspection();
	void FinishInspection();
	bool TryFindAvailableDisplay();
	int32 CountBrowsableDisplays() const;
	int32 ScoreDisplayForPreferences(
		const ABotanicusSalesDisplayActor* Display) const;
	void ResetBrowsingState();
	void RecordVisitOutcome(bool bPurchasedPlant);
	void SetSpeechLine(const FString& NewSpeech);
	FString ChooseInspectionSpeech(
		const ABotanicusSalesDisplayActor* Display) const;
	FString ChooseFinalRefusalSpeech() const;
	void RefreshCarriedPlantVisuals();
	bool IsInsideSalesArea() const;
	void FollowRoute(float DeltaSeconds);
	void SwitchToDirectReturnRoute();
	void FinishDepartureRoute();
	void UpdateStuckDetection(float DeltaSeconds);
	void RefreshStatusText();
	void UpdateAlienLocomotion(float DeltaSeconds);
	void InitializeShopAppearance(EBotanicusVisitorAppearance Appearance);
	bool UsesSpriteFace() const { return bLavandeAppearance || bRoseAppearance; }

	UFUNCTION()
	void OnRep_SpriteVisitorAppearance();
	void SetVisitorExpression(EBotanicusVisitorExpression Expression);

	UPROPERTY(ReplicatedUsing=OnRep_SpriteVisitorAppearance)
	bool bLavandeAppearance = false;

	UPROPERTY(ReplicatedUsing=OnRep_SpriteVisitorAppearance)
	bool bRoseAppearance = false;

	UPROPERTY(Replicated)
	FBotanicusVisitorExpressionState VisitorExpression;

	UPROPERTY()
	TObjectPtr<USkeletalMesh> LavandeMesh;

	UPROPERTY()
	TObjectPtr<UAnimSequence> LavandeIdleAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> LavandeWalkAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> LavandeCarryIdleAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> LavandeCarryWalkAnimation;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> RoseMesh;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RoseIdleAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RoseWalkAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RoseCarryIdleAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RoseCarryWalkAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AlienIdleAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AlienWalkAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AlienStartWalkAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AlienCarryIdleAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AlienCarryWalkAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AlienCarryTurnLeftAnimation;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AlienCarryTurnRightAnimation;

	double PreviousAlienYaw = 0.0;
	bool bHasPreviousAlienYaw = false;
	bool bAlienLocomotionMoving = false;
	bool bAlienCarryTurnArmed = true;

	UFUNCTION()
	void OnRep_VisitorState();

	UFUNCTION()
	void OnRep_SpeechLine();

	UFUNCTION()
	void OnRep_CarriedPlant();

	UPROPERTY(Transient)
	TObjectPtr<ABotanicusSalesDisplayActor> TargetDisplay;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> StatusText;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UWidgetComponent> SpeechBubbleComponent;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> CarriedPotVisual;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> CarriedPlantVisual;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CarriedPlantMaterial;

	FVector EntranceLocation = FVector::ZeroVector;
	TArray<FVector> RoutePoints;
	TArray<FVector> PurchaseRoute;
	TArray<FVector> DirectReturnRoute;
	TArray<FVector> OutsideExitRoute;
	int32 GroundAccessWaypointCount = 0;
	bool bFollowingOutsideExit = false;
	int32 PurchaseCheckoutWaypointIndex = INDEX_NONE;
	int32 RouteWaypointIndex = 0;
	int32 CheckoutWaypointIndex = INDEX_NONE;
	bool bPlantSelected = false;
	bool bVisitOutcomeRecorded = false;
	bool bReturningToRoute = false;
	TArray<TWeakObjectPtr<ABotanicusSalesDisplayActor>>
		InspectedDisplays;
	int32 DesiredInspectionCount = 2;
	int32 CompletedInspections = 0;
	FName PreferredPlantColor = NAME_None;
	FName PreferredPlantType = NAME_None;
	int32 ShoppingBudget = 60;
	int32 MinimumAcceptableScore = 65;
	int32 CurrentInspectionScore = 0;
	TWeakObjectPtr<ABotanicusSalesDisplayActor> BestMatchingDisplay;
	int32 BestMatchingScore = TNumericLimits<int32>::Lowest();
	FVector RouteResumeLocation = FVector::ZeroVector;
	FVector QueueDestination = FVector::ZeroVector;
	FVector CheckoutQueueDestination = FVector::ZeroVector;
	float QueueLongitudinalOffset = 0.0f;
	float QueueLateralOffset = 0.0f;
	float CheckoutQueueArrivalTime = 0.0f;
	float CheckoutWaitDuration = 0.0f;
	UPROPERTY(ReplicatedUsing=OnRep_VisitorState)
	EBotanicusVisitorState VisitorState =
		EBotanicusVisitorState::FollowingRoute;
	UPROPERTY(ReplicatedUsing=OnRep_SpeechLine)
	FString SpeechLine;
	UPROPERTY(ReplicatedUsing=OnRep_CarriedPlant)
	bool bCarryingPlant = false;
	UPROPERTY(ReplicatedUsing=OnRep_CarriedPlant)
	FName CarriedPlantItemKey = NAME_None;
	UPROPERTY(ReplicatedUsing=OnRep_CarriedPlant)
	FName CarriedPotItemKey = NAME_None;
	UPROPERTY(ReplicatedUsing=OnRep_VisitorState)
	uint8 CheckoutStage = 0;
	UPROPERTY(ReplicatedUsing=OnRep_VisitorState)
	TObjectPtr<ABotanicusSelfCheckoutActor> AssignedSelfCheckout;
	float SelfCheckoutElapsed = 0.0f;
	float InspectionRemaining = 0.0f;
	float DisplaySearchRemaining = 0.0f;
	FVector LastMovementLocation = FVector::ZeroVector;
	float StuckDuration = 0.0f;
	float MovementSpeed = 180.0f;
	float AcceptanceRadius = 135.0f;
	float InspectionDuration = 3.0f;
};
