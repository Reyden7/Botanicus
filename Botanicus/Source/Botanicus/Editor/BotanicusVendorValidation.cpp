#include "Editor/BotanicusVendorValidation.h"

#include "BotanicusPlayerController.h"
#include "Engine/World.h"
#include "Growing/BotanicusWaterReserveActor.h"
#include "Misc/Paths.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Progression/BotanicusUpgradeVendor.h"
#include "TimerManager.h"

#if WITH_EDITOR
namespace
{
	bool IsVendorValidation(const ABotanicusPlayerController* Controller)
	{
		return Controller && Controller->GetWorld() && Controller->GetWorld()->WorldType == EWorldType::PIE
			&& FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()).Contains(TEXT("/isolated_user/"))
			&& FParse::Param(FCommandLine::Get(), TEXT("BotanicusPlacementValidation"));
	}
}
#endif

void UBotanicusVendorValidation::Press(ABotanicusPlayerController* Controller, FName KeyName, bool bReleased)
{
#if WITH_EDITOR
	if (IsVendorValidation(Controller))
	{
		// Native game tick, outside the editor script execution guard that forces RPCs local.
		Controller->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Controller, [Controller, KeyName, bReleased]
		{
			const FInputKeyEventArgs Input(nullptr, INPUTDEVICEID_NONE, FKey(KeyName),
				bReleased ? IE_Released : IE_Pressed, uint64(0));
			Controller->InputKey(Input);
		}));
	}
#endif
}

void UBotanicusVendorValidation::Purchase(ABotanicusPlayerController* Controller, ABotanicusUpgradeVendor* Vendor,
	EBotanicusUpgradeTrack Track, int32 Level)
{
#if WITH_EDITOR
	if (IsVendorValidation(Controller) && IsValid(Vendor) && Vendor->GetWorld() == Controller->GetWorld())
	{
		const TWeakObjectPtr<ABotanicusUpgradeVendor> Target = Vendor;
		Controller->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Controller,
			[Controller, Target, Track, Level]
			{
				if (auto* LocalVendor = Target.Get())
					LocalVendor->RequestUpgrade(Controller, Track, Level);
			}));
	}
#endif
}

ABotanicusWaterReserveActor* UBotanicusVendorValidation::StageReserve(ABotanicusPlayerController* Controller,
	FVector Location, bool bLakeFed)
{
#if WITH_EDITOR
	if (IsVendorValidation(Controller) && Controller->HasAuthority())
	{
		auto* Reserve = Controller->GetWorld()->SpawnActor<ABotanicusWaterReserveActor>(Location, FRotator::ZeroRotator);
		if (Reserve)
		{
			Reserve->InitializePlacedItem(bLakeFed ? TEXT("LakeWaterReserve") : TEXT("WaterReserve"));
			if (!bLakeFed)
				Reserve->WithdrawStoredWater(4.f);
		}
		return Reserve;
	}
#endif
	return nullptr;
}

FVector UBotanicusVendorValidation::ReadReserve(const ABotanicusWaterReserveActor* Reserve)
{
#if WITH_EDITOR
	if (Reserve && Reserve->GetWorld() && Reserve->GetWorld()->WorldType == EWorldType::PIE)
		return FVector(Reserve->GetStoredWater(), Reserve->HasLakeHose() ? 1.f : 0.f, 0.f);
#endif
	return FVector::ZeroVector;
}
