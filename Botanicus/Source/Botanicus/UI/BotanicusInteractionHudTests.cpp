#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Serialization/BufferArchive.h"
#include "Slate/WidgetRenderer.h"
#include "TextureCompiler.h"
#include "UI/BotanicusInteractionTargetWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusInteractionHudLayoutTest, "Botanicus.UI.InteractionHudLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusInteractionHudLayoutTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	auto* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		World->BeginTearingDown();
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	auto* Controller = World->SpawnActor<APlayerController>();
	Controller->SetPlayer(NewObject<ULocalPlayer>(GEngine));
	auto* WidgetClass = LoadClass<UBotanicusInteractionTargetWidget>(nullptr,
		TEXT("/Game/Botanicus/UI/HUD/Elements/WBP_HUD_Interaction.WBP_HUD_Interaction_C"));
	if (!TestNotNull(TEXT("Interaction UMG Blueprint"), WidgetClass))
	{
		return false;
	}
	auto* Widget = CreateWidget<UBotanicusInteractionTargetWidget>(Controller, WidgetClass);
	if (!TestNotNull(TEXT("Interaction widget"), Widget))
	{
		return false;
	}

	const TSharedRef<SWidget> SlateWidget = Widget->TakeWidget();
	const auto Find = [Widget](FName Name) { return Widget->WidgetTree->FindWidget(Name); };
	auto* Action = Cast<UTextBlock>(Find(TEXT("ActionLabel")));
	auto* Target = Cast<UTextBlock>(Find(TEXT("TargetNameText")));
	auto* Key = Cast<UImage>(Find(TEXT("KeyIcon")));
	const auto* Background = Cast<UImage>(Find(TEXT("ActionBackground")));
	const auto* KeySlot = Key ? Cast<UCanvasPanelSlot>(Key->Slot) : nullptr;
	const auto* BackgroundSlot = Background ? Cast<UCanvasPanelSlot>(Background->Slot) : nullptr;
	if (!TestTrue(TEXT("The real Blueprint supplies the text, key and background"),
		Action && Target && KeySlot && BackgroundSlot))
	{
		return false;
	}

	auto* Fill = Cast<UProgressBar>(Find(TEXT("KeyboardHoldFill")));
	const auto* Badge = Find(TEXT("KeyboardHoldBadge"));
	if (!TestTrue(TEXT("Keyboard progress is available"), Fill && Badge))
	{
		return false;
	}
	const auto* BadgeSlot = CastChecked<UCanvasPanelSlot>(Badge->Slot);
	TestTrue(TEXT("The keyboard fill is centred in the existing key plate"),
		BadgeSlot->GetAnchors().Minimum.Equals(KeySlot->GetAnchors().Minimum) &&
		BadgeSlot->GetAlignment().Equals(KeySlot->GetAlignment()) &&
		BadgeSlot->GetPosition().Equals(KeySlot->GetPosition()));
	TestEqual(TEXT("The key fills upward"), Fill->GetBarFillType(), EProgressBarFillType::BottomToTop);
	TestEqual(TEXT("The fill preserves the rounded key shape"), Fill->GetBarFillStyle(), EProgressBarFillStyle::Mask);

	const auto CountVisibleRingPieces = [&]()
	{
		int32 RingPieces = 0;
		const auto* Canvas = CastChecked<UCanvasPanel>(Key->GetParent());
		for (auto* Child : Canvas->GetAllChildren())
		{
			const auto* Slot = Cast<UCanvasPanelSlot>(Child->Slot);
			if (Child != Key && Child != Badge && Slot &&
				Slot->GetAnchors().Minimum.Equals(KeySlot->GetAnchors().Minimum) &&
				Child->GetVisibility() == ESlateVisibility::HitTestInvisible)
			{
				++RingPieces;
			}
		}
		return RingPieces;
	};

	FString CaptureDir;
	FParse::Value(FCommandLine::Get(), TEXT("BotanicusInteractionHudCapture="), CaptureDir);
	const auto CheckLayout = [&](const TCHAR* CaseName)
	{
		const FVector2D PanelSize = BackgroundSlot->GetSize();
		const auto* ActionSlot = CastChecked<UCanvasPanelSlot>(Action->Slot);
		const auto* TargetSlot = CastChecked<UCanvasPanelSlot>(Target->Slot);
		const FVector2D KeySize = KeySlot->GetSize();
		const FVector2D KeyCenter = KeySlot->GetAnchors().Minimum * PanelSize + KeySlot->GetPosition() +
			KeySize * (FVector2D(.5, .5) - KeySlot->GetAlignment());
		const FVector2D PlateCenter = FVector2D(219.0 / 1452.0, 300.0 / 519.0) * PanelSize;
		TestTrue(FString(CaseName) + TEXT(" centres the glyph on the plate"), KeyCenter.Equals(PlateCenter, .5));
		TestEqual(FString(CaseName) + TEXT(" keeps the icon square"), KeySize.X, KeySize.Y, .01);
		TestTrue(FString(CaseName) + TEXT(" keeps text clear of the white plate"),
			ActionSlot->GetPosition().X > PanelSize.X * 341.0 / 1452.0 + 8.0 &&
			FMath::IsNearlyEqual(ActionSlot->GetPosition().X, TargetSlot->GetPosition().X));
		TestTrue(FString(CaseName) + TEXT(" separates the action and object label"),
			ActionSlot->GetPosition().Y + ActionSlot->GetSize().Y < TargetSlot->GetPosition().Y &&
			TargetSlot->GetPosition().Y + TargetSlot->GetSize().Y < PanelSize.Y);

		if (!CaptureDir.IsEmpty())
		{
			UTexture* Textures[] =
			{
				Cast<UTexture2D>(Background->GetBrush().GetResourceObject()),
				Cast<UTexture2D>(Key->GetBrush().GetResourceObject())
			};
			if (!TestNotNull(TEXT("Panel artwork texture"), Textures[0]) ||
				!TestNotNull(TEXT("Input artwork texture"), Textures[1]))
			{
				return;
			}
			FTextureCompilingManager::Get().FinishCompilation(Textures);
			for (auto* Texture : Textures)
			{
				Texture->WaitForStreaming();
			}
			FlushRenderingCommands();

			const FVector2D DrawSize(FMath::CeilToInt(PanelSize.X * 2.0), FMath::CeilToInt(PanelSize.Y * 2.0));
			auto* Renderer = new FWidgetRenderer(true);
			auto* RenderTarget = FWidgetRenderer::CreateTargetFor(DrawSize, TF_Bilinear, true);
			Renderer->DrawWidget(RenderTarget, SlateWidget, 2.0f, DrawSize, 0.0f);
			FlushRenderingCommands();
			Renderer->DrawWidget(RenderTarget, SlateWidget, 2.0f, DrawSize, 0.0f);
			FlushRenderingCommands();
			FBufferArchive Bytes;
			const FString Output = FPaths::Combine(CaptureDir, FString(CaseName) + TEXT(".png"));
			TestTrue(TEXT("Offscreen capture"), FImageUtils::ExportRenderTarget2DAsPNG(RenderTarget, Bytes) &&
				FFileHelper::SaveArrayToFile(Bytes, *Output));
			BeginCleanup(Renderer);
		}
	};

	Widget->SetKeyboardPrompt(FText::FromString(TEXT("PRENDRE")), FText::FromString(TEXT("Sachet de graines")));
	CheckLayout(TEXT("court"));
	const FVector2D BaselineSize = BackgroundSlot->GetSize();
	Widget->SetKeyboardPrompt(FText::FromString(TEXT("MAINTENIR POUR REPRENDRE")),
		FText::FromString(TEXT("Graines de Bonza\u00efa Givr\u00e9")));
	CheckLayout(TEXT("interaction"));

	const FSlateFontInfo NormalFont = Action->GetFont();
	FSlateFontInfo LargeFont = NormalFont;
	LargeFont.Size = 28;
	Action->SetFont(LargeFont);
	Widget->SetKeyboardPrompt(FText::FromString(TEXT("MAINTENIR POUR REPRENDRE")),
		FText::FromString(TEXT("Graines de Bonza\u00efa Givr\u00e9")));
	CheckLayout(TEXT("grand"));
	TestTrue(TEXT("The long title expands the card"), BackgroundSlot->GetSize().X > BaselineSize.X);
	Action->SetFont(NormalFont);
	Widget->BeginLocalHoldProgress(1.0f);
	Widget->SetKeyboardPrompt(FText::FromString(TEXT("MAINTENIR POUR REPRENDRE")),
		FText::FromString(TEXT("Graines de Bonza\u00efa Givr\u00e9")));
	TestTrue(TEXT("The keyboard badge appears during a hold"),
		Badge->GetVisibility() == ESlateVisibility::HitTestInvisible);
	TestEqual(TEXT("A keyboard hold has no segmented ring"), CountVisibleRingPieces(), 0);
	Widget->EndLocalHoldProgress();

	// Offscreen draws use a zero time step. Capture explicit progress
	// without the local timer rewriting it during Slate paint.

	Widget->SetHoldProgress(.25f);
	TestEqual(TEXT("The key shows early progress"), Fill->GetPercent(), .25f);
	CheckLayout(TEXT("touche-e-25"));

	Widget->SetHoldProgress(.65f);
	TestEqual(TEXT("The key shows later progress"), Fill->GetPercent(), .65f);
	CheckLayout(TEXT("touche-e-65"));

	Widget->SetHoldProgress(1.0f);
	TestEqual(TEXT("The key can fill completely"), Fill->GetPercent(), 1.0f);
	Widget->EndLocalHoldProgress();
	TestTrue(TEXT("Release hides the fill"), Badge->GetVisibility() == ESlateVisibility::Collapsed);
	TestEqual(TEXT("Release resets fill progress"), Fill->GetPercent(), 0.0f);

	Action->SetFont(LargeFont);
	Widget->SetLeftMousePrompt(FText::FromString(TEXT("ARROSER")),
		FText::FromString(TEXT("Graines de Bonza\u00efa Givr\u00e9")), true);
	Widget->SetHoldProgress(.65f);
	CheckLayout(TEXT("maintien"));
	const UObject* MouseIcon = Key->GetBrush().GetResourceObject();
	TestEqual(TEXT("Mouse input keeps its authored icon"), MouseIcon ? MouseIcon->GetFName() : NAME_None,
		FName(TEXT("T_MouseLeftClick")));

	TestEqual(TEXT("Mouse hold ring shares the icon's anchor"), CountVisibleRingPieces(), 40);
	TestTrue(TEXT("Mouse hold leaves the keyboard badge hidden"),
		Badge->GetVisibility() == ESlateVisibility::Collapsed);
	return true;
}

#endif

