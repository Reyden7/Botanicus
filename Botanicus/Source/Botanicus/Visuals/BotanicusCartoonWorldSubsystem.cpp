#include "Visuals/BotanicusCartoonWorldSubsystem.h"

#include "BotanicusLocalPlayer.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Scene.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	TAutoConsoleVariable<int32> CartoonStyle(
		TEXT("r.Botanicus.CartoonStyle"), 1, TEXT("Draw the Botanicus cartoon lighting and outlines."));
}

UBotanicusCartoonWorldSubsystem::UBotanicusCartoonWorldSubsystem()
{
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Material(
		TEXT("/Game/Botanicus/Materials/PostProcess/M_BotanicusObjectCartoon.M_BotanicusObjectCartoon"));
	CartoonMaterialAsset = Material.Get();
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

