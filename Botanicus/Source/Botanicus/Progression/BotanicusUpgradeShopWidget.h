#pragma once

#include "Blueprint/UserWidget.h"
#include "BotanicusUpgradeShopWidget.generated.h"

class ABotanicusUpgradeVendor;

UCLASS()
class UBotanicusUpgradeShopWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void OpenFor(ABotanicusUpgradeVendor* InVendor);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	void Close();
	TWeakObjectPtr<ABotanicusUpgradeVendor> Vendor;
};
