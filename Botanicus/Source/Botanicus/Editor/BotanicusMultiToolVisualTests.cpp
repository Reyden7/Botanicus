#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimSequence.h"
#include "Camera/CameraTypes.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/TextureCube.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "BotanicusCharacter.h"
#include "BotanicusGameState.h"
#include "BotanicusPlayerController.h"

#include "Components/BoxComponent.h"
#include "Delivery/BotanicusDeliveryParcelActor.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gardening/BotanicusGardeningRobot.h"
#include "Growing/BotanicusPlantPotActor.h"
#include "Misc/ScopeExit.h"
#include "QuickBar/BotanicusQuickBarComponent.h"
#include "Tools/BotanicusMultiToolComponent.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundWave.h"
#include "Tests/AutomationCommon.h"
#include "Tools/BotanicusMultiToolActor.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FAdvanceMultiToolFrames, UWorld*, World, int32, Frames);

bool FAdvanceMultiToolFrames::Update()
{
    World->Tick(LEVELTICK_All, 1.f / 60.f);
    return --Frames <= 0;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusMultiToolVisualTest, "Botanicus.MultiTool.Transformations",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusMultiToolVisualTest::RunTest(const FString& Parameters)
{
    UClass* Class = LoadClass<ABotanicusMultiToolActor>(
        nullptr, TEXT("/Game/Botanicus/blueprints/BP_Item_MultiTool_L1.BP_Item_MultiTool_L1_C"));
    if (!TestNotNull(TEXT("Existing MultiTool Blueprint"), Class))
        return false;

    if (UWorld* PreviewWorld = UWorld::CreateWorld(EWorldType::EditorPreview, false))
    {
        auto* Preview = PreviewWorld->SpawnActor<ABotanicusMultiToolActor>(Class);
        if (TestNotNull(TEXT("Blueprint viewport actor"), Preview))
        {
            const auto* Anchor = Preview->FirstPersonHandMount.Get();
            TestTrue(TEXT("Wrist anchor is editable on the Blueprint"), Anchor && Anchor->bEditableWhenInherited);
            const auto* Hand = Anchor && !Anchor->GetAttachChildren().IsEmpty()
                ? Cast<USkeletalMeshComponent>(Anchor->GetAttachChildren()[0]) : nullptr;
            TestTrue(TEXT("Authored hand visible in editor preview"), Hand && Hand->IsVisible() && Hand->GetSkeletalMeshAsset());
        }
        PreviewWorld->DestroyWorld(false);
    }

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Game world"), World))
        return false;
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    const auto Cleanup = [World]
    {
        World->BeginTearingDown();
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
        return true;
    };
    World->InitializeActorsForPlay(FURL());
    World->GetWorldSettings()->NotifyBeginPlay();
    ABotanicusMultiToolActor* Tool = World->SpawnActor<ABotanicusMultiToolActor>(Class);
    if (!TestNotNull(TEXT("Spawned Blueprint"), Tool))
    {
        Cleanup();
        return false;
    }

    const USoundWave* DeploySound = Cast<USoundWave>(Tool->DeploymentSound);
    const USoundWave* RetractSound = Cast<USoundWave>(Tool->RetractionSound);
    TestTrue(TEXT("Blueprint inherits separate deployment and retraction waves"),
        DeploySound && RetractSound && DeploySound != RetractSound &&
        DeploySound->GetFName() == TEXT("S_MultiToolTransformDeploy") &&
        RetractSound->GetFName() == TEXT("S_MultiToolTransformRetract"));
    TestTrue(TEXT("Both audio directions fit a 0.4 second transformation"),
        DeploySound && RetractSound && FMath::IsNearlyEqual(DeploySound->GetDuration(), .4f, .002f) &&
        FMath::IsNearlyEqual(RetractSound->GetDuration(), .4f, .002f));

    USkeletalMeshComponent* Mesh = Tool->MultiToolSkeletalMesh;
    UAnimSingleNodeInstance* Player = Mesh->GetSingleNodeInstance();
    if (!TestNotNull(TEXT("Single-node animation player"), Player))
    {
        Cleanup();
        return false;
    }

    using EMode = EBotanicusMultiToolMode;
    struct FClip { EMode Mode; const TCHAR* Clip; const TCHAR* Bone; };
    static const FClip Clips[] = {
        {EMode::Cutter, TEXT("Deploiement_Cutter"), TEXT("cutter")},
        {EMode::Shovel, TEXT("Deploiement_Pelle"), TEXT("pelle")},
        {EMode::ElectricWhip, TEXT("Deploiement_Fouet"), TEXT("Fouet")},
        {EMode::Scissors, TEXT("Deploiement_Ciseaux"), TEXT("Sciseau")},
        {EMode::Vacuum, TEXT("Deploiement_Aspirateur"), TEXT("Aspirateur")},
    };
    auto CheckPose = [this, Mesh](EMode Active)
    {
        for (const FClip& Clip : Clips)
        {
            const int32 Index = Mesh->GetBoneIndex(FName(Clip.Bone));
            if (TestTrue(FString::Printf(TEXT("Bone %s exists"), Clip.Bone), Index != INDEX_NONE))
                TestTrue(FString::Printf(TEXT("Visibility of %s"), Clip.Bone),
                    (Mesh->GetBoneTransform(Index).GetScale3D().GetMax() > .1f) == (Clip.Mode == Active));
        }
    };
    const FVector InitialScale = Mesh->GetRelativeScale3D();
    Tool->EnableHeldVisualTransforms();
    TestTrue(TEXT("Tool is reduced while held"), Mesh->GetRelativeScale3D().Equals(InitialScale * Tool->HeldScale));
    FMinimalViewInfo View;
    View.FOV = 90.f;
    TestTrue(TEXT("Applies first person pose"), Tool->PresentInView(View));
    const auto* Attached = Tool->FirstPersonHandMount->GetAttachChildren().FindByPredicate([](const USceneComponent* Component)
    {
        return Component->GetFName() == TEXT("MultiToolViewArm");
    });
    auto* Arm = Attached ? Cast<USkeletalMeshComponent>(*Attached) : nullptr;
    if (!TestNotNull(TEXT("Authored first person hand"), Arm))
    {
        Cleanup();
        return false;
    }
    TestTrue(TEXT("Hand uses the authored Blender grip mesh"),
        Arm->GetSkeletalMeshAsset() && Arm->GetSkeletalMeshAsset()->GetFName() == TEXT("SK_MultiOutil_MainFPS"));
    const FTransform HandInTool = Arm->GetComponentTransform().GetRelativeTransform(Mesh->GetComponentTransform());
    TestTrue(TEXT("Hand and tool share the authored bind coordinates"), HandInTool.Equals(FTransform::Identity));
    const FTransform WristMount = Tool->FirstPersonHandMount->GetRelativeTransform();
    const FTransform EditedMount(FRotator(2, 8, 4), WristMount.GetLocation() + FVector(0, 0, 2), FVector(1.15));
    Tool->FirstPersonHandMount->SetRelativeTransform(EditedMount);
    Tool->PresentInView(View);
    TestTrue(TEXT("Hand position, orientation and scale follow editor mount in play"),
        Arm->GetComponentTransform().Equals(Arm->GetRelativeTransform() * Tool->FirstPersonHandMount->GetComponentTransform()));
    Tool->FirstPersonHandMount->SetRelativeTransform(WristMount);

    const FVector DefaultGrip = Tool->FirstPersonGripOffset;
    const FRotator DefaultOrientation = Tool->FirstPersonOrientationOffset;
    const float DefaultHeldScale = Tool->HeldScale;
    const FTransform DefaultFraming = Mesh->GetComponentTransform();
    Tool->FirstPersonGripOffset += FVector(0, 3, 0);
    Tool->FirstPersonOrientationOffset.Yaw += 8.f;
    Tool->HeldScale *= .9f;
    Tool->PresentInView(View);
    TestTrue(TEXT("Ensemble framing follows position, orientation and scale defaults"),
        !DefaultFraming.GetLocation().Equals(Mesh->GetComponentLocation()) &&
        !DefaultFraming.GetRotation().Equals(Mesh->GetComponentQuat()) &&
        !DefaultFraming.GetScale3D().Equals(Mesh->GetComponentScale()));
    Tool->FirstPersonGripOffset = DefaultGrip;
    Tool->FirstPersonOrientationOffset = DefaultOrientation;
    Tool->HeldScale = DefaultHeldScale;
    Tool->PresentInView(View);
    TestTrue(TEXT("Wrist matches the Blender alignment marker"),
        Arm->GetBoneLocation(TEXT("r_hand"), EBoneSpaces::ComponentSpace).Equals(FVector(3.239, -4.185, 3.734), .15));
    const FVector Handle = Tool->AnimatedRightHandGrip->GetComponentLocation();
    TestTrue(TEXT("Grip in lower right"), Handle.X > 0 && Handle.Y / Handle.X > .24 && -Handle.Z / Handle.X > .24);
    TestTrue(TEXT("Authored grip framed towards the bottom right"),
        Handle.X > 0 && Handle.Y / Handle.X > .45 && -Handle.Z / Handle.X > .35);
    const int32 Thumb = Arm->GetBoneIndex(TEXT("r_thumb3"));
    UAnimSingleNodeInstance* HandPlayer = Arm->GetSingleNodeInstance();
    if (!TestTrue(TEXT("Thumb joint and animation player exist"), Thumb != INDEX_NONE && HandPlayer))
    {
        Cleanup();
        return false;
    }
    const FQuat RestThumb = Arm->GetBoneTransform(Thumb).GetRotation();
    for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* Material = Mesh->GetMaterial(Slot);
        TestTrue(FString::Printf(TEXT("Authored skeletal material %d"), Slot),
            Material && Material->GetPathName().Contains(TEXT("/MultiOutil/Materiaux/")) &&
            Material->CheckMaterialUsage_Concurrent(MATUSAGE_SkeletalMesh));
    }
    const auto Grip = MakeShared<FTransform>();
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 2));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Mesh, Tool, CheckPose, Grip]()
    {
        CheckPose(EMode::Neutral);
        *Grip = Mesh->GetBoneTransform(Mesh->GetBoneIndex(TEXT("Root")));
        TestTrue(TEXT("Skeletal mesh is visible"), Mesh->IsVisible());
        TestFalse(TEXT("Temporary cutter is hidden"), Tool->CutterMesh_Temporary->IsVisible());
        TestFalse(TEXT("Temporary shovel is hidden"), Tool->ShovelMesh_Temporary->IsVisible());
        return true;
    }));
    EMode Last = EMode::Neutral;
    for (const FClip& Clip : Clips)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Tool, Clip]()
        {
            Tool->SetMultiToolMode(Clip.Mode);
            return true;
        }));
        if (Last == EMode::Neutral)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 6));
            ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Arm, Thumb, RestThumb, HandPlayer]()
            {
                TestTrue(TEXT("Thumb presses at mode change"), HandPlayer->GetCurrentAsset() &&
                    HandPlayer->GetCurrentAsset()->GetFName() == TEXT("AN_MultiOutil_PressionPouce") &&
                    !RestThumb.Equals(Arm->GetBoneTransform(Thumb).GetRotation(), .005f));
                return true;
            }));
        }
        if (Last != EMode::Neutral)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 12));
            ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Player]()
            {
                TestTrue(TEXT("Retracts previous clip before switching"), Player->GetPlayRate() < 0.f);
                return true;
            }));
            ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 14));
        }
        ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 12));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Player, Clip]()
        {
            TestTrue(FString::Printf(TEXT("%s is playing"), Clip.Clip),
                Player->GetCurrentAsset() && Player->GetCurrentAsset()->GetName() == Clip.Clip &&
                Player->GetCurrentTime() > 0.f && Player->GetCurrentTime() < .4f);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 14));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Mesh, CheckPose, Clip, Grip]()
        {
            CheckPose(Clip.Mode);
            TestTrue(TEXT("Handle remains fixed"), Grip->Equals(Mesh->GetBoneTransform(Mesh->GetBoneIndex(TEXT("Root"))), .001f));
            return true;
        }));
        Last = Clip.Mode;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Tool]()
    {
        Tool->SetMultiToolMode(EMode::Neutral);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 26));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([CheckPose]()
    {
        CheckPose(EMode::Neutral);
        return true;
    }));
    TFunction<void(const TCHAR*)> CaptureGesture;
    FString CaptureDir;
    if (FParse::Value(FCommandLine::Get(), TEXT("MultiToolCaptureDir="), CaptureDir) && FApp::CanEverRender())
    {
        auto* Camera = World->SpawnActor<ASceneCapture2D>();
        auto* Capture = Camera->GetCaptureComponent2D();
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->FOVAngle = 90.f;
        Capture->CaptureSource = SCS_FinalColorLDR;
        Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
        Capture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
        Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
        Capture->PostProcessSettings.AutoExposureBias = 1.f;
        Capture->PostProcessSettings.AmbientCubemap = LoadObject<UTextureCube>(nullptr,
            TEXT("/Engine/EditorMaterials/AssetViewer/T_ClearSky.T_ClearSky"));
        Capture->PostProcessSettings.bOverride_AmbientCubemapIntensity = true;
        Capture->PostProcessSettings.AmbientCubemapIntensity = 1.2f;
        Capture->PostProcessBlendWeight = 1.f;
        auto* RenderTarget = NewObject<UTextureRenderTarget2D>(Camera);
        RenderTarget->RenderTargetFormat = RTF_RGBA8_SRGB;
        RenderTarget->InitAutoFormat(1280, 720);
        Capture->TextureTarget = RenderTarget;
        auto AddLight = [World](const FRotator& Rotation, float Intensity)
        {
            auto* Light = World->SpawnActor<ADirectionalLight>();
            auto* Component = Light->GetLightComponent();
            Component->SetMobility(EComponentMobility::Movable);
            Component->SetIntensity(Intensity);
            Light->SetActorRotation(Rotation);
        };
        AddLight(FRotator(-35, 155, 0), 6.f);
        AddLight(FRotator(-18, -50, 0), 3.f);
        AddLight(FRotator(24, 155, 0), 2.f);
        Capture->CaptureScene();
        auto Save = [this, World, Capture, RenderTarget, CaptureDir, Mesh](const TCHAR* Name, bool bExpectEffect)
        {
            if (bExpectEffect)
            {
                TestTrue(FString::Printf(TEXT("Niagara active during %s"), Name),
                    Mesh->GetAttachChildren().ContainsByPredicate([](const USceneComponent* Component)
                    {
                        const auto* Effect = Cast<UNiagaraComponent>(Component);
                        return Effect && Effect->IsActive();
                    }));
            }
            Capture->CaptureScene();
            UKismetRenderingLibrary::ExportRenderTarget(World, RenderTarget, CaptureDir, Name);
            return true;
        };
        CaptureGesture = [Save](const TCHAR* Name) { Save(Name, false); };
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Tool]()
        {
            Tool->SetMultiToolMode(EMode::Shovel);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 7));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Save]() { return Save(TEXT("01-deploiement.png"), true); }));
        ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 25));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Save]() { return Save(TEXT("02-pelle.png"), false); }));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Tool]()
        {
            Tool->SetMultiToolMode(EMode::Neutral);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 7));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Save]() { return Save(TEXT("03-retraction.png"), true); }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Tool]()
    {
        Tool->SetMultiToolMode(EMode::Shovel);
        Tool->PlayPlantUse(EMode::Shovel);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 52));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Tool, View]()
    {
        Tool->PresentInView(View);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 13));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Tool, View, Handle, CaptureGesture]()
    {
        Tool->PresentInView(View);
        const FVector DigGrip = Tool->AnimatedRightHandGrip->GetComponentLocation();
        TestTrue(TEXT("Shovel reaches forward and down"), DigGrip.X > Handle.X + 20.f && DigGrip.Z < Handle.Z - 5.f);
        if (CaptureGesture)
            CaptureGesture(TEXT("04-pelle-geste.png"));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 19));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Tool, View, Handle]()
    {
        Tool->PresentInView(View);
        TestTrue(TEXT("Shovel returns to the authored grip"), Tool->AnimatedRightHandGrip->GetComponentLocation().Equals(Handle, .1f));
        Tool->SetMultiToolMode(EMode::Scissors);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 52));
    const auto JawOpen = MakeShared<TArray<FQuat>>();
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Tool, Mesh, View, JawOpen]()
    {
        JawOpen->Add(Mesh->GetBoneQuaternion(TEXT("SciseauxGauche"), EBoneSpaces::WorldSpace));
        JawOpen->Add(Mesh->GetBoneQuaternion(TEXT("SciseauxDroit"), EBoneSpaces::WorldSpace));
        Tool->PlayPlantUse(EMode::Scissors);
        Tool->PresentInView(View);
        Tool->SetMultiToolMode(EMode::Neutral);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 9));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Mesh, Player, JawOpen, CaptureGesture]()
    {
        TestTrue(TEXT("Scissors play stroke after the target clears"), Player->GetCurrentAsset() &&
            Player->GetCurrentAsset()->GetFName() == TEXT("AN_MultiOutil_CoupeCiseaux"));
        TestTrue(TEXT("Both blades move in the cutting stroke"),
            !(*JawOpen)[0].Equals(Mesh->GetBoneQuaternion(TEXT("SciseauxGauche"), EBoneSpaces::WorldSpace), .04f) &&
            !(*JawOpen)[1].Equals(Mesh->GetBoneQuaternion(TEXT("SciseauxDroit"), EBoneSpaces::WorldSpace), .04f));
        if (CaptureGesture)
            CaptureGesture(TEXT("05-ciseaux-fermes.png"));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 12));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Tool, View]()
    {
        Tool->PresentInView(View);
        Tool->SetMultiToolMode(EMode::Cutter);
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 52));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Tool, Mesh, View, Handle, World, CaptureGesture]()
    {
        const FVector Tape(112, 16, -24);
        const FRotator ParcelRotation(0, 20, 0);
        const FTransform Contact(ParcelRotation, Tape);
        if (CaptureGesture)
        {
            auto* Parcel = World->SpawnActor<ABotanicusDeliveryParcelActor>(
                Tape - FVector(0, 0, 17.555), ParcelRotation);
            if (Parcel)
            {
                FBotanicusParcelPackaging Packaging;
                Packaging.Shape = EBotanicusParcelShape::Rectangular;
                Packaging.HalfExtent = Parcel->GetParcelHalfExtent();
                Packaging.MassKg = 1.f;
                Parcel->RestoreParcelState(TEXT("PottingSoil"), 1, 0, false, Packaging);
                Parcel->SetActorLocation(Tape - FVector(0, 0, Packaging.HalfExtent.Z + .055));
                TInlineComponentArray<UTextRenderComponent*> TextLabels(Parcel);
                for (auto* Label : TextLabels)
                    Label->SetVisibility(false);
            }
        }
        const FVector Tip(2.55, -50.63, -1.88);
        Tool->PresentInView(View, Contact, .2f);
        TestTrue(TEXT("Cutter tip aligns with tape"),
            Mesh->GetComponentTransform().TransformPosition(Tip).Equals(Tape + FVector(0, 0, 1.4), .1f));
        if (CaptureGesture)
            CaptureGesture(TEXT("06-cutter-sur-ruban.png"));
        const FVector Next = Tape + Contact.GetRotation().GetForwardVector() * 12.f;
        Tool->PresentInView(View, FTransform(ParcelRotation, Next), 1.f / 60.f);
        TestTrue(TEXT("Cutter follows the next tape sample"),
            Mesh->GetComponentTransform().TransformPosition(Tip).Equals(Next + FVector(0, 0, 1.4), .1f));
        Tool->PresentInView(View, {}, .2f);
        TestTrue(TEXT("Released cutter returns to the authored grip"),
            Tool->AnimatedRightHandGrip->GetComponentLocation().Equals(Handle, .1f));
        return true;
    }));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Cleanup));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBotanicusMultiToolContextTest, "Botanicus.MultiTool.Context",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBotanicusMultiToolContextTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
    Instance->InitializeStandalone();
    UWorld* World = Instance->GetWorld();
    World->InitializeActorsForPlay(FURL());
    World->GetWorldSettings()->NotifyBeginPlay();
    bool bQueued = false;
    const auto Cleanup = [World, Instance]()
    {
        World->BeginTearingDown();
        Instance->Shutdown();
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
        return true;
    };
    ON_SCOPE_EXIT { if (!bQueued) Cleanup(); };

    UClass* PlayerClass = LoadClass<ABotanicusPlayerController>(nullptr,
        TEXT("/Game/Botanicus/Building/BP_BotanicusPlayerController.BP_BotanicusPlayerController_C"));
    UClass* CharacterClass = LoadClass<ABotanicusCharacter>(nullptr,
        TEXT("/Game/Botanicus/Building/BP_BotanicusBuilderCharacter.BP_BotanicusBuilderCharacter_C"));
    if (!TestNotNull(TEXT("Player controller Blueprint"), PlayerClass) ||
        !TestNotNull(TEXT("Player character Blueprint"), CharacterClass))
        return false;
    auto* PC = World->SpawnActor<ABotanicusPlayerController>(PlayerClass);
    auto* Character = World->SpawnActor<ABotanicusCharacter>(CharacterClass);
    auto* State = World->SpawnActor<ABotanicusGameState>();
    if (!TestNotNull(TEXT("Controller"), PC) || !TestNotNull(TEXT("Character"), Character) ||
        !TestNotNull(TEXT("Game state"), State))
        return false;
    World->SetGameState(State);
    State->UnlockElectricWhip();
    PC->SetPlayer(NewObject<ULocalPlayer>(GEngine));
    PC->Possess(Character);
    Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
    if (!TestTrue(TEXT("Owns the multi-tool"), Character->GetQuickBarComponent()->SetSlotItem(0, TEXT("MultiTool_L1"))))
        return false;




    auto* Context = Character->FindComponentByClass<UBotanicusMultiToolComponent>();
    UClass* Class = Context ? Context->VisualClass.LoadSynchronous() : nullptr;
    auto* Tool = Class ? World->SpawnActor<ABotanicusMultiToolActor>(Class, FVector(0, 0, -200), FRotator::ZeroRotator) : nullptr;
    if (!TestNotNull(TEXT("Equipped visual class"), Tool))
        return false;
    auto* Player = Tool->MultiToolSkeletalMesh->GetSingleNodeInstance();
    if (!TestNotNull(TEXT("Blueprint animation player"), Player))
        return false;

    using EMode = EBotanicusMultiToolMode;
    struct FContext
    {
        EMode Mode;
        const TCHAR* Clip;
        FVector AimOffset;
        AActor* Target;
    };
    const FVector PotLocation(0, 155, 70);
    auto* Parcel = World->SpawnActor<ABotanicusDeliveryParcelActor>(FVector(155, 0, 50), FRotator::ZeroRotator);
    auto* Pot = World->SpawnActor<ABotanicusPlantPotActor>(PotLocation, FRotator::ZeroRotator);
    auto* Dead = World->SpawnActor<ABotanicusPlantPotActor>(-PotLocation + FVector(0, 0, 140), FRotator::ZeroRotator);
    auto* Robot = World->SpawnActor<ABotanicusGardeningRobot>(FVector(-155, 0, 70), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("Parcel"), Parcel) || !TestNotNull(TEXT("Live pot"), Pot) ||
        !TestNotNull(TEXT("Dead pot"), Dead) || !TestNotNull(TEXT("Robot"), Robot))
        return false;
    Pot->RestoreGrowingState(true, TEXT("AureliaSweet"), .5f, 1.f, .8f);
    Dead->RestoreGrowingState(true, TEXT("AureliaSweet"), .5f, 1.f, .8f, true);
    Robot->SetActorTickEnabled(false);
    Robot->GetCharacterMovement()->DisableMovement();
    Robot->GetCharacterMovement()->SetComponentTickEnabled(false);
    const FContext Contexts[] = {
        {EMode::Cutter, TEXT("Deploiement_Cutter"),
            FVector(0, 0, Parcel->GetParcelHalfExtent().Z + 10.f), Parcel},
        {EMode::Shovel, TEXT("Deploiement_Pelle"), FVector::ZeroVector, Pot},
        {EMode::Scissors, TEXT("Deploiement_Ciseaux"), FVector::ZeroVector, Dead},
        {EMode::ElectricWhip, TEXT("Deploiement_Fouet"), FVector::ZeroVector, Robot},
    };
    ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 2));
    for (const FContext& Target : Contexts)
    {
        // A visibility-only trace surface makes the fixture independent of render LODs.
        TInlineComponentArray<UPrimitiveComponent*> OriginalPrimitives(Target.Target);
        for (UPrimitiveComponent* Primitive : OriginalPrimitives)
            Primitive->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
        auto* Aim = NewObject<UBoxComponent>(Target.Target);
        Target.Target->AddInstanceComponent(Aim);
        Aim->SetupAttachment(Target.Target->GetRootComponent());
        Aim->SetBoxExtent(FVector(2));
        Aim->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Aim->SetCollisionResponseToAllChannels(ECR_Ignore);
        Aim->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Aim->RegisterComponent();
        Aim->SetWorldLocation(Target.Target->GetActorLocation() + Target.AimOffset);
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([PC, Target, Parcel, Pot, Dead, Robot]()
        {
            AActor* Actors[] = {Parcel, Pot, Dead, Robot};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Actors); ++Index)
            {
                AActor* Actor = Actors[Index];
                if (auto* Root = Cast<UPrimitiveComponent>(Actor->GetRootComponent()))
                    Root->SetSimulatePhysics(false);
                Actor->SetActorLocation(FVector(0, 1000 + Index * 100, 70), false, nullptr, ETeleportType::TeleportPhysics);
            }
            FVector Location;
            FRotator Rotation;
            PC->GetPlayerViewPoint(Location, Rotation);
            Target.Target->SetActorEnableCollision(true);
            Target.Target->SetActorLocation(Location + Rotation.Vector() * 155.f - Target.AimOffset,
                false, nullptr, ETeleportType::TeleportPhysics);
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 30));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, World, PC, Character, Context, Tool, Target]()
        {
            if (Context->GetMode() != Target.Mode)
            {
                FVector Location;
                FRotator Rotation;
                PC->GetPlayerViewPoint(Location, Rotation);
                FHitResult Hit;
                World->LineTraceSingleByChannel(Hit, Location, Location + Rotation.Vector() * 450.f,
                    ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(MultiToolTestAim), false, Character));
                AddInfo(FString::Printf(TEXT("%s: mode=%d, view=%s, hit=%s, visible=%d"),
                    Target.Clip, static_cast<int32>(Context->GetMode()), *Rotation.ToString(),
                    *GetNameSafe(Hit.GetActor()), Context->ShouldShowEquippedVisual()));
                AddInfo(FString::Printf(TEXT("Eye %s target %s hit %s valid %d"), *Location.ToString(), *Target.Target->GetActorLocation().ToString(), *Hit.ImpactPoint.ToString(), IsValid(Target.Target)));
            }
            TestEqual(FString::Printf(TEXT("Context for %s"), Target.Clip), Context->GetMode(), Target.Mode);
            TestEqual(FString::Printf(TEXT("Prepared actor for %s"), Target.Clip),
                Context->GetPreparedTarget(Target.Mode), Target.Target);
            Tool->SetMultiToolMode(Context->GetMode());
            return true;
        }));
        ADD_LATENT_AUTOMATION_COMMAND(FAdvanceMultiToolFrames(World, 52));
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Player, Target]()
        {
            TestTrue(FString::Printf(TEXT("Deployed %s"), Target.Clip),
                Player->GetCurrentAsset() && Player->GetCurrentAsset()->GetName() == Target.Clip &&
                FMath::IsNearlyEqual(Player->GetCurrentTime(), .4f, .01f));
            return true;
        }));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Cleanup));
    bQueued = true;
    return true;
}

#endif
