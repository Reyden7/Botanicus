#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Catalog/BotanicusItemCatalogSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Delivery/BotanicusPlaceableItemActor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusSeedPacketAppearanceTest, "Botanicus.Items.SeedPacketAppearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusSeedPacketAppearanceTest::RunTest(const FString& Parameters)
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
	const auto* Catalog = Instance->GetSubsystem<UBotanicusItemCatalogSubsystem>();
	auto* Item = World->SpawnActor<ABotanicusPlaceableItemActor>();
	if (!TestNotNull(TEXT("Item catalogue"), Catalog) || !TestNotNull(TEXT("Packet actor"), Item))
		return false;

	const struct FPacket
	{
		const TCHAR* Key;
		const TCHAR* Texture;
		bool bCarnivore = false;
	}
	Packets[] =
	{
		{TEXT("SeedPacket_AureliaSweet"), TEXT("SachetGraineVert")},
		{TEXT("SeedPacket_HydreaLagunaire"), TEXT("SachetGraineEau")},
		{TEXT("SeedPacket_MagmoraSpiral"), TEXT("SachetGraineFeu")},
		{TEXT("SeedPacket_GivrelanceAzure"), TEXT("SachetGraineGlace")},
		{TEXT("SeedPacket_Noctepine"), TEXT("SachetGraineTenebre")},
		{TEXT("SeedPacket_Dionea"), TEXT("SachetGraineCarnivoreNormal"), true},
	};

	for (const FPacket& Packet : Packets)
	{
		const auto* Definition = Catalog->FindItem(Packet.Key);
		if (!TestNotNull(Packet.Key, Definition))
			return false;
		Item->InitializePlacedItem(Packet.Key);
		auto* Mesh = Item->Mesh->GetStaticMesh().Get();
		if (!TestNotNull(TEXT("Packet has a mesh"), Mesh))
			continue;

		TestEqual(TEXT("Packet uses its authored shape"), Mesh->GetName(),
			FString(Packet.bCarnivore ? TEXT("sachetDeGraineCarnivore") : TEXT("sachetDeGraineNormal")));
		const double Height = Mesh->GetBoundingBox().GetSize().Z * Item->Mesh->GetRelativeScale3D().Z;
		TestTrue(TEXT("Packet keeps a handheld size"), Height > 23. && Height < 24.);
		TestEqual(TEXT("Packet has a centred pivot for existing placements"),
			Item->GetPlacementPivotToBottomOffset(), static_cast<float>(Height * .5), .1f);

		// Held items use the same actor with inspection presentation enabled.
		Item->ConfigureAsLocalInspection();
		auto* Material = Item->Mesh->GetMaterial(0);
		UTexture* Texture = nullptr;
		if (TestTrue(TEXT("Packet material resolves its diffuse texture"), Material &&
			Material->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("DiffuseColorMap")), Texture) && Texture))
		{
			TestEqual(Packet.Key, Texture->GetName(), FString(Packet.Texture));
		}
	}

	Item->InitializePlacedItem(TEXT("TreatmentElementNormal"));
	TestEqual(TEXT("Reusing the actor for a regular item clears the packet offset"),
		Item->Mesh->GetRelativeLocation(), FVector::ZeroVector);
	TestTrue(TEXT("Reusing the actor clears the seed packet material"),
		Item->Mesh->GetMaterial(0) == Item->Mesh->GetStaticMesh()->GetMaterial(0));
	return true;
}

#endif

