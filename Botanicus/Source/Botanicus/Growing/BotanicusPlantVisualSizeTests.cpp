// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusPlantVisualSizeTest,
	"Botanicus.Growing.VisualSize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBotanicusPlantVisualSizeTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	World->InitializeActorsForPlay(FURL());
	ON_SCOPE_EXIT
	{
		World->BeginTearingDown();
		Instance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	auto* Pot = World->SpawnActor<ABotanicusPlantPotActor>();
	if (!TestNotNull(TEXT("Test cultivation pot"), Pot))
	{
		return false;
	}
	const FName Plant(TEXT("AureliaSweet"));
	Pot->RestoreGrowingState(true, Plant, 0.5f, 0.30f, 0.5f);
	const float Sample = Pot->GetPlantVisualSize();
	TestTrue(TEXT("A plant without a saved size receives a bounded sample"), Sample >= 0.88f && Sample <= 1.12f);
	Pot->RestoreGrowingState(true, Plant, 0.5f, 0.70f, 0.5f);
	TestEqual(TEXT("Changing the growth stage preserves the size sample"), Pot->GetPlantVisualSize(), Sample);

	TArray<UStaticMeshComponent*> Meshes;
	Pot->GetComponents(Meshes);
	UStaticMeshComponent** Foliage = Meshes.FindByPredicate([](const UStaticMeshComponent* Mesh)
	{
		return Mesh->GetFName() == TEXT("Foliage");
	});
	if (!TestTrue(TEXT("Plant foliage component exists"), Foliage != nullptr) ||
		!TestTrue(TEXT("Mature flower mesh exists"), (*Foliage)->GetStaticMesh() != nullptr))
	{
		return false;
	}
	const double SampleYaw = (*Foliage)->GetRelativeRotation().Yaw;
	Pot->RestoreGrowingState(true, Plant, 0.5f, 1.0f, 0.5f);
	TestTrue(TEXT("A plant keeps its yaw when its growth stage changes"),
		FMath::Abs(FMath::FindDeltaAngleDegrees(SampleYaw, (*Foliage)->GetRelativeRotation().Yaw)) < 0.01);

	Pot->RestoreGrowingState(true, Plant, 0.5f, 1.0f, 0.5f, false, {}, {}, 0.9f);
	const double SmallScale = (*Foliage)->GetRelativeScale3D().Z;
	const double SmallYaw = (*Foliage)->GetRelativeRotation().Yaw;
	Pot->RestoreGrowingState(true, Plant, 0.5f, 1.0f, 0.5f, false, {}, {}, 1.1f);
	TestTrue(TEXT("Distinct plant samples have distinct orientations"),
		FMath::Abs(FMath::FindDeltaAngleDegrees(SmallYaw, (*Foliage)->GetRelativeRotation().Yaw)) > 0.01);
	TestEqual(TEXT("An explicit saved size is restored"), Pot->GetPlantVisualSize(), 1.1f);
	TestTrue(TEXT("The actual mesh scales in proportion to the stored size"),
		FMath::IsNearlyEqual((*Foliage)->GetRelativeScale3D().Z * 0.9, SmallScale * 1.1, 0.001));
	Pot->RestoreGrowingState(true, Plant, 0.5f, 1.0f, 0.5f, false, {}, {}, 0.9f);
	TestTrue(TEXT("Restoring a plant sample restores its yaw"),
		FMath::Abs(FMath::FindDeltaAngleDegrees(SmallYaw, (*Foliage)->GetRelativeRotation().Yaw)) < 0.01);
	const auto FindEruption = [&]()
	{
		for (USceneComponent* Child : (*Foliage)->GetAttachChildren())
		{
			if (auto* Effect = Cast<UNiagaraComponent>(Child);
				IsValid(Effect) && Effect->ComponentHasTag(TEXT("BotanicusMaturePlantEffect")))
			{
				return Effect;
			}
		}
		return static_cast<UNiagaraComponent*>(nullptr);
	};

	Pot->RestoreGrowingState(true, Plant, 0.5f, 1.0f, 0.5f);
	TestNull(TEXT("A mature Aurélia has no eruption"), FindEruption());

	const FName Volcania(TEXT("VolcaniaBasiera"));
	Pot->RestoreGrowingState(true, Volcania, 0.5f, 0.999f, 0.5f);
	TestNull(TEXT("Stage three Vulcania has no eruption"), FindEruption());
	Pot->RestoreGrowingState(true, Volcania, 0.5f, 1.0f, 0.5f);
	auto* Eruption = FindEruption();
	if (TestNotNull(TEXT("Stage four Vulcania has an eruption"), Eruption))
	{
		const FName SocketName(TEXT("MatureEffect"));
		TestEqual(TEXT("The eruption attaches to the summit socket"), Eruption->GetAttachSocketName(), SocketName);
		TestTrue(TEXT("The eruption starts at the summit"),
			Eruption->GetComponentLocation().Equals((*Foliage)->GetSocketLocation(SocketName)));
		Pot->RestoreGrowingState(true, Volcania, 0.5f, 1.0f, 0.5f);
		TestTrue(TEXT("Refreshing the plant retains its eruption"), FindEruption() == Eruption);
	}
	Pot->RestoreGrowingState(true, NAME_None, 0.5f, 0.0f, 0.0f);
	TestNull(TEXT("Removing the plant removes the eruption"), FindEruption());
	return true;
}

#endif
