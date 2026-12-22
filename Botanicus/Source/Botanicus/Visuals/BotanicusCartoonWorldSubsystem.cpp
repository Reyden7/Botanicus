#include "Visuals/BotanicusCartoonWorldSubsystem.h"

#include "BotanicusLocalPlayer.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Scene.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    // Reserved for world-space UI. Matches M_BotanicusObjectCartoon.
    constexpr int32 WorldUIStencil = 250;
	TAutoConsoleVariable<int32> CartoonStyle(
		TEXT("r.Botanicus.CartoonStyle"), 1, TEXT("Draw the Botanicus cartoon lighting and outlines."));
}

UBotanicusCartoonWorldSubsystem::UBotanicusCartoonWorldSubsystem()
{
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Material(
		TEXT("/Game/Botanicus/Materials/PostProcess/M_BotanicusObjectCartoon.M_BotanicusObjectCartoon"));
	CartoonMaterialAsset = Material.Get();
}

void UBotanicusCartoonWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (GetWorld()->GetNetMode() != NM_DedicatedServer)
    {
        RegisteredComponentsHandle = GetWorld()->AddOnPostRegisterAllActorComponentsHandler(
            FOnPostRegisterAllActorComponents::FDelegate::CreateUObject(this, &ThisClass::MarkWorldUI));
    }
}

void UBotanicusCartoonWorldSubsystem::Deinitialize()
{
    if (RegisteredComponentsHandle.IsValid())
        GetWorld()->RemoveOnPostRegisterAllActorComponentsHandler(RegisteredComponentsHandle);
    Super::Deinitialize();
}

void UBotanicusCartoonWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (InWorld.GetNetMode() == NM_DedicatedServer)
        return;

    for (TActorIterator<AActor> Actor(&InWorld); Actor; ++Actor)
        MarkWorldUI(*Actor);
}

void UBotanicusCartoonWorldSubsystem::MarkWorldUI(AActor* Actor) const
{
    if (!IsValid(Actor) || Actor->GetNetMode() == NM_DedicatedServer)
        return;

    auto SetWorldUIStencil = [](UPrimitiveComponent& Component)
    {
        if (!Component.bRenderCustomDepth)
        {
            Component.SetCustomDepthStencilValue(WorldUIStencil);
            Component.SetRenderCustomDepth(true);
        }
    };
    Actor->ForEachComponent<UTextRenderComponent>(false, [&](UTextRenderComponent* Text)
    {
        SetWorldUIStencil(*Text);
    });
    Actor->ForEachComponent<UWidgetComponent>(false, [&](UWidgetComponent* Widget)
    {
        if (Widget->GetWidgetSpace() == EWidgetSpace::World)
            SetWorldUIStencil(*Widget);
    });
}

bool UBotanicusCartoonWorldSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
	return Type == EWorldType::Game || Type == EWorldType::PIE;
}

void UBotanicusCartoonWorldSubsystem::ApplyToCamera(APlayerCameraManager& Camera, const UBotanicusLocalPlayer& LocalPlayer,
	TObjectPtr<UMaterialInstanceDynamic>& CameraMaterial) const
{
	const float CelShading = LocalPlayer.GetCelShadingStrength();
	const float Outline = LocalPlayer.GetOutlineStrength();
	const float OutlineWidthMm = LocalPlayer.GetOutlineWidthMm();
	if ((!CelShading && (!Outline || !OutlineWidthMm)) || !CartoonMaterialAsset || CartoonStyle.GetValueOnGameThread() == 0)
		return;

	if (!CameraMaterial)
		CameraMaterial = UMaterialInstanceDynamic::Create(CartoonMaterialAsset, &Camera);

	static const FName CelAmountParameter(TEXT("CelAmount"));
	static const FName LineOpacityParameter(TEXT("LineOpacity"));
	static const FName OutlineWidthParameter(TEXT("OutlineWidthMm"));
	CameraMaterial->SetScalarParameterValue(CelAmountParameter, CelShading);
	CameraMaterial->SetScalarParameterValue(LineOpacityParameter, Outline);
	CameraMaterial->SetScalarParameterValue(OutlineWidthParameter, OutlineWidthMm);

	FPostProcessSettings Settings;
	Settings.AddBlendable(CameraMaterial, 1.f);
	Camera.AddCachedPPBlend(Settings, 1.f, VTBlendOrder_Override);
}

