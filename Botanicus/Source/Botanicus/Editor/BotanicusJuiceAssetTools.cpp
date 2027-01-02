#include "Editor/BotanicusJuiceAssetTools.h"
#if WITH_EDITOR
#include "NiagaraSystem.h"
#include "Gardening/BotanicusGardeningRobot.h"
#include "Gardening/BotanicusRobotContactSurface.h"
#include "Components/StaticMeshComponent.h"
#include "NiagaraEmitter.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraMeshRendererProperties.h"
#include "EdGraph/EdGraphPin.h"
#include "NiagaraParameterStore.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraNodeAssignment.h"
#include "NiagaraSpriteRendererProperties.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "UObject/SavePackage.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#endif
FString UBotanicusJuiceAssetTools::InspectNiagara(const FString& AssetPath)
{
	FString Out;
#if WITH_EDITOR
	UObject* Object=LoadObject<UObject>(nullptr,*AssetPath);
	if (!Object) return TEXT("NOT_FOUND");
	TArray<FVersionedNiagaraEmitter> Emitters;
	if(auto* System=Cast<UNiagaraSystem>(Object))
	{
		TArray<FNiagaraVariable> Parameters; System->GetExposedParameters().GetParameters(Parameters);
		for(const auto& P:Parameters) Out+=FString::Printf(TEXT("USER %s %s\n"),*P.GetType().GetName(),*P.GetName().ToString());
		for(auto& Handle:System->GetEmitterHandles()) Emitters.Add(Handle.GetInstance());
	}
	if(auto* Emitter=Cast<UNiagaraEmitter>(Object)) Emitters.Add(FVersionedNiagaraEmitter(Emitter,Emitter->GetExposedVersion().VersionGuid));
	for(auto& Emitter:Emitters)
	{
		auto* Data=Emitter.GetEmitterData(); if(!Data) continue;
		Out+=FString::Printf(TEXT("EMITTER %s Sim=%d Local=%d\n"),*Emitter.Emitter->GetName(),static_cast<int32>(Data->SimTarget),Data->bLocalSpace);
		for(auto* Renderer:Data->GetRenderers())
		{
			Out+=TEXT("RENDERER ")+Renderer->GetClass()->GetName()+TEXT("\n");
			if(auto* Mesh=Cast<UNiagaraMeshRendererProperties>(Renderer)) for(auto& M:Mesh->Meshes) if(M.Mesh) Out+=TEXT("MESH ")+M.Mesh->GetPathName()+TEXT("\n");
		}
		if(auto* Source=Cast<UNiagaraScriptSource>(Data->GraphSource))
			for(UEdGraphNode* Node:Source->NodeGraph->Nodes) if(auto* Function=Cast<UNiagaraNodeFunctionCall>(Node))
			{
				Out+=FString::Printf(TEXT("FUNCTION %s %s\n"),*Function->GetFunctionName(),Function->FunctionScript ? *Function->FunctionScript->GetPathName() : TEXT("none"));
				for(auto* Pin:Function->Pins) Out+=FString::Printf(TEXT(" PIN %s = %s\n"),*Pin->PinName.ToString(),*Pin->DefaultValue);
			}
		for(auto* Script:{Data->EmitterSpawnScriptProps.Script.Get(),Data->EmitterUpdateScriptProps.Script.Get(),Data->SpawnScriptProps.Script.Get(),Data->UpdateScriptProps.Script.Get()})
		{
			if(!Script) continue;
			Out+=TEXT("SCRIPT ")+Script->GetName()+TEXT("\n");
			TArray<FNiagaraVariable> Parameters;Script->RapidIterationParameters.GetParameters(Parameters);
			for(auto& P:Parameters)
			{
				Out+=FString::Printf(TEXT(" RI %s %s = "),*P.GetType().GetName(),*P.GetName().ToString());
				if(auto* Bytes=Script->RapidIterationParameters.GetParameterData(P)) {for(int32 I=0;I<P.GetSizeInBytes()/4;++I) Out+=FString::SanitizeFloat(reinterpret_cast<const float*>(Bytes)[I])+TEXT(",");}
				Out+=TEXT("\n");
			}
		}
	}
#endif
	return Out;
}

#if WITH_EDITOR
namespace
{
void BindJuiceInput(UNiagaraNodeFunctionCall* Node,const TCHAR* Input,const FNiagaraVariable& User,const TSet<FNiagaraVariableBase>& Known)
{
	const auto Handle=FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(FName(*FString::Printf(TEXT("Module.%s"),Input))),Node);
	auto& Pin=FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*Node,Handle,User.GetType(),FGuid(),FGuid());
	FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(Pin,User,Known);
}
void JuiceLiteral(UNiagaraNodeFunctionCall* Node,const TCHAR* PinName,const TCHAR* Value)
{
	for(auto* Pin:Node->Pins) if(Pin->Direction==EGPD_Input && Pin->PinName==PinName) {Pin->DefaultValue=Value;Node->MarkNodeRequiresSynchronization(TEXT("Juice static switch"),true);return;}
}
bool BuildJuiceSprite(const FString& Name,bool bStream)
{
	const FString PackageName=TEXT("/Game/Botanicus/VFX/Juice/")+Name;
	// Re-running the tool must never overwrite an artist's work.
	if(FPackageName::DoesPackageExist(PackageName)) return LoadObject<UNiagaraSystem>(nullptr,*(PackageName+TEXT(".")+Name))!=nullptr;
	UPackage* Package=CreatePackage(*PackageName);
	auto* System=NewObject<UNiagaraSystem>(Package,*Name,RF_Public|RF_Standalone|RF_Transactional);
	UNiagaraSystemFactoryNew::InitializeSystem(System,true);
	auto* Template=LoadObject<UNiagaraEmitter>(nullptr,TEXT("/Niagara/DefaultAssets/Templates/Emitters/SimpleSpriteBurst.SimpleSpriteBurst"));
	if(!Template) return false;
	FNiagaraEditorUtilities::AddEmitterToSystem(*System,*Template,Template->GetExposedVersion().VersionGuid,true);
	auto Instance=System->GetEmitterHandles()[0].GetInstance();auto* Data=Instance.GetEmitterData();
	Data->SimTarget=ENiagaraSimTarget::CPUSim;Data->bLocalSpace=false;
	UNiagaraGraph* Graph=CastChecked<UNiagaraScriptSource>(Data->GraphSource)->NodeGraph;
	UNiagaraNodeOutput *Spawn=nullptr,*Update=nullptr,*EmitterUpdate=nullptr;
	for(UEdGraphNode* N:Graph->Nodes) if(auto* Output=Cast<UNiagaraNodeOutput>(N))
	{
		if(Output->GetUsage()==ENiagaraScriptUsage::ParticleSpawnScript) Spawn=Output;
		if(Output->GetUsage()==ENiagaraScriptUsage::ParticleUpdateScript) Update=Output;
		if(Output->GetUsage()==ENiagaraScriptUsage::EmitterUpdateScript) EmitterUpdate=Output;
	}
	if(!Spawn || !Update || !EmitterUpdate) return false;
	FNiagaraVariable Life(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Lifetime"));
	FNiagaraVariable Size(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Size"));
	FNiagaraVariable Color(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.Tint"));
	FNiagaraVariable Velocity(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Velocity"));
	FNiagaraVariable Gravity(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Gravity"));
	FNiagaraVariable Count(FNiagaraTypeDefinition::GetIntDef(),TEXT("User.BurstCount"));
	FNiagaraVariable Rate(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.SpawnRate"));
	auto& Store=System->GetExposedParameters();
	Store.SetParameterValue(.4f,Life,true);Store.SetParameterValue(1.6f,Size,true);
	Store.SetParameterValue(FLinearColor(.15f,.65f,.85f,.8f),Color,true);
	Store.SetParameterValue(FVector3f(0,0,45),Velocity,true);Store.SetParameterValue(FVector3f(0,0,-180),Gravity,true);
	Store.SetParameterValue(bStream ? 0 : 8,Count,true);Store.SetParameterValue(bStream ? 65.f : 0.f,Rate,true);
	TSet<FNiagaraVariableBase> Known;for(const auto& Var:{Life,Size,Color,Velocity,Gravity,Count,Rate}) Known.Add(Var);
	TArray<UNiagaraNodeFunctionCall*> Modules;for(UEdGraphNode* N:Graph->Nodes) if(auto* F=Cast<UNiagaraNodeFunctionCall>(N)) Modules.Add(F);
	for(auto* Node:Modules)
	{
		const FString Function=Node->GetFunctionName();
		if(Function==TEXT("InitializeParticle")) {BindJuiceInput(Node,TEXT("Lifetime"),Life,Known);BindJuiceInput(Node,TEXT("Uniform Sprite Size"),Size,Known);BindJuiceInput(Node,TEXT("Color"),Color,Known);}
		if(Function==TEXT("SpawnBurst_Instantaneous")) BindJuiceInput(Node,TEXT("Spawn Count"),Count,Known);
		if(Function==TEXT("EmitterState")) JuiceLiteral(Node,TEXT("Loop Behavior"),bStream ? TEXT("NewEnumerator0") : TEXT("NewEnumerator1"));
	}
	// Set the initial velocity once; integration and fading remain in standard Niagara modules.
	auto* Assign=FNiagaraStackGraphUtilities::AddParameterModuleToStack({FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(),TEXT("Particles.Velocity"))},*Spawn,INDEX_NONE,{TEXT("0,0,45")});
	BindJuiceInput(Assign,TEXT("Particles.Velocity"),Velocity,Known);
	auto* GravityScript=LoadObject<UNiagaraScript>(nullptr,TEXT("/Niagara/Modules/Update/Forces/GravityForce.GravityForce"));
	if(!GravityScript) return false;
	auto* Force=FNiagaraStackGraphUtilities::AddScriptModuleToStack(GravityScript,*Update,0);
	BindJuiceInput(Force,TEXT("Gravity"),Gravity,Known);
	if(bStream)
	{
		auto* Script=LoadObject<UNiagaraScript>(nullptr,TEXT("/Niagara/Modules/Emitter/SpawnRate.SpawnRate"));
		auto* Node=FNiagaraStackGraphUtilities::AddScriptModuleToStack(Script,*EmitterUpdate,INDEX_NONE);
		BindJuiceInput(Node,TEXT("SpawnRate"),Rate,Known);
	}
	// A tiny spherical spawn region adds variation without collision, mesh renderers or a fluid grid.
	auto* ShapeScript=LoadObject<UNiagaraScript>(nullptr,TEXT("/Niagara/Modules/Spawn/Location/V2/ShapeLocation.ShapeLocation"));
	if(ShapeScript)
	{
		auto* Node=FNiagaraStackGraphUtilities::AddScriptModuleToStack(ShapeScript,*Spawn,INDEX_NONE);
		const FNiagaraVariable Radius(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Radius"));
		Store.SetParameterValue(bStream ? .7f : 4.f,Radius,true);Known.Add(Radius);
		BindJuiceInput(Node,TEXT("Sphere Radius"),Radius,Known);
	}
	System->SetWarmupTime(0);System->SetFixedBounds(FBox(FVector(-800),FVector(800)));
	static_cast<UEdGraph*>(Graph)->NotifyGraphChanged();System->RequestCompile(true);System->WaitForCompilationComplete(false,false);
	if(!System->IsReadyToRun()) return false;
	FAssetRegistryModule::AssetCreated(System);Package->MarkPackageDirty();
	FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
	return UPackage::SavePackage(Package,System,*FPackageName::LongPackageNameToFilename(PackageName,FPackageName::GetAssetPackageExtension()),Args);
}
}
#endif
bool UBotanicusJuiceAssetTools::BuildSpriteSystems()
{
#if WITH_EDITOR
	return BuildJuiceSprite(TEXT("NS_BotanicusWaterDrops"),true) && BuildJuiceSprite(TEXT("NS_BotanicusJuiceBurst"),false);
#else
	return false;
#endif
}

#if WITH_EDITOR
namespace
{
struct FPlantSpriteDefaults
{
	int32 Count;
	float Lifetime;
	float Size;
	float Radius;
	FLinearColor Tint;
	FVector3f Velocity;
	FVector3f Gravity;
};

bool BuildPlantSpriteSystem(const FString& Path, const TCHAR* MaterialPath, const FPlantSpriteDefaults& Defaults)
{
	const FString Name = FPackageName::GetLongPackageAssetName(Path);
	if (LoadObject<UNiagaraSystem>(nullptr, *(Path + TEXT(".") + Name)))
	{
		return true;
	}
	const auto* Source = LoadObject<UNiagaraSystem>(nullptr,
		TEXT("/Game/Botanicus/VFX/Noctiflore/NS_NoctifloreSpores.NS_NoctifloreSpores"));
	auto* Material = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (!Source || !Material)
	{
		return false;
	}
	UPackage* Package = CreatePackage(*Path);
	auto* System = DuplicateObject<UNiagaraSystem>(Source, Package, *Name);
	System->SetFlags(RF_Public | RF_Standalone);
	System->ClearFlags(RF_Transient);
	bool bFoundSprite = false;
	for (auto& Handle : System->GetEmitterHandles())
	{
		if (auto* Data = Handle.GetInstance().GetEmitterData())
		{
			for (auto* Renderer : Data->GetRenderers())
			{
				if (auto* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer))
				{
					Sprite->Material = Material;
					bFoundSprite = true;
				}
			}
		}
	}
	if (!bFoundSprite)
	{
		return false;
	}
	auto& Store = System->GetExposedParameters();
	Store.SetParameterValue(Defaults.Count, FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.BurstCount")), true);
	Store.SetParameterValue(Defaults.Lifetime, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Lifetime")), true);
	Store.SetParameterValue(Defaults.Size, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Size")), true);
	Store.SetParameterValue(Defaults.Radius, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Radius")), true);
	Store.SetParameterValue(Defaults.Tint, FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Tint")), true);
	Store.SetParameterValue(Defaults.Velocity, FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Velocity")), true);
	Store.SetParameterValue(Defaults.Gravity, FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Gravity")), true);
	System->SetFixedBounds(FBox(FVector(-160), FVector(160)));
	System->RequestCompile(true);
	System->WaitForCompilationComplete(false, false);
	if (!System->IsReadyToRun())
	{
		return false;
	}
	FAssetRegistryModule::AssetCreated(System);
	Package->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	return UPackage::SavePackage(Package, System, *FPackageName::LongPackageNameToFilename(
		Path, FPackageName::GetAssetPackageExtension()), Args);
}
}
#endif

bool UBotanicusJuiceAssetTools::BuildIcePlantSnowflakes()
{
#if WITH_EDITOR
	return BuildPlantSpriteSystem(TEXT("/Game/Botanicus/VFX/Ice/NS_IcePlantSnowflakes"),
		TEXT("/Game/Botanicus/VFX/Ice/M_IcePlantSnowflake.M_IcePlantSnowflake"),
		{6, 3.8f, 3.3f, 22.f, FLinearColor(0.74f, 0.88f, 1.f, 0.9f),
			FVector3f(2.9f, 1.6f, -2.8f), FVector3f(0, 0, -0.42f)});
#else
	return false;
#endif
}

bool UBotanicusJuiceAssetTools::BuildGroundPlacementDust()
{
#if WITH_EDITOR
	return BuildPlantSpriteSystem(TEXT("/Game/Botanicus/VFX/Juice/NS_GroundPlacementDust"),
		TEXT("/Game/Botanicus/VFX/Juice/M_GroundPlacementDust.M_GroundPlacementDust"),
		{10, .50f, 24.0f, 14.0f, FLinearColor::White,
			FVector3f(0.0f, 0.0f, 17.0f), FVector3f(0.0f, 0.0f, -18.0f)});
#else
	return false;
#endif
}

bool UBotanicusJuiceAssetTools::BuildDeadPlantAsh()
{
#if WITH_EDITOR
	return BuildPlantSpriteSystem(TEXT("/Game/Botanicus/VFX/DeadPlant/NS_DeadPlantAsh"),
		TEXT("/Game/Botanicus/VFX/DeadPlant/M_DeadPlantAsh.M_DeadPlantAsh"),
		{14, 0.76f, 14.0f, 11.0f, FLinearColor::White,
			FVector3f(9.0f, -5.0f, 43.0f), FVector3f(0.0f, 0.0f, -35.0f)});
#else
	return false;
#endif
}

bool UBotanicusJuiceAssetTools::BuildNormalPlantPollen()
{
#if WITH_EDITOR
	return BuildPlantSpriteSystem(TEXT("/Game/Botanicus/VFX/NormalPlants/NS_NormalPlantPollen"),
		TEXT("/Game/Botanicus/VFX/NormalPlants/M_NormalPlantPollen.M_NormalPlantPollen"),
		{4, 3.9f, 1.75f, 16.f, FLinearColor(1.f, 0.87f, 0.47f, 0.82f),
			FVector3f(2.4f, 0.9f, 2.5f), FVector3f(0, 0, -0.23f)});
#else
	return false;
#endif
}

bool UBotanicusJuiceAssetTools::BuildNoctifloreSpores(bool bResetPreviewDefaults)
{
#if WITH_EDITOR
    const FString Path=TEXT("/Game/Botanicus/VFX/Noctiflore/NS_NoctifloreSpores");
    auto* Existing=LoadObject<UNiagaraSystem>(nullptr,*(Path+TEXT(".NS_NoctifloreSpores")));
    if(Existing && !bResetPreviewDefaults) return true;
    auto* Original=LoadObject<UNiagaraSystem>(nullptr,TEXT("/Game/Botanicus/VFX/Juice/NS_BotanicusJuiceBurst.NS_BotanicusJuiceBurst"));
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Botanicus/Materials/Juice/Noctiflore/M_NoctifloreSpore.M_NoctifloreSpore"));
    if(!Original || !Material) return false;
    auto* Package=CreatePackage(*Path);
    auto* System=Existing ? Existing : DuplicateObject<UNiagaraSystem>(Original,Package,TEXT("NS_NoctifloreSpores"));
    System->SetFlags(RF_Public|RF_Standalone);System->ClearFlags(RF_Transient);
    for(auto& Handle:System->GetEmitterHandles()) if(auto* Data=Handle.GetInstance().GetEmitterData())
        for(auto* Renderer:Data->GetRenderers()) if(auto* Sprite=Cast<UNiagaraSpriteRendererProperties>(Renderer)) Sprite->Material=Material;
    // Match the calm in-game defaults when previewing this new asset in Niagara Editor.
    // Existing artist settings are preserved unless reset was explicitly requested.
    auto& Store=System->GetExposedParameters();
    Store.SetParameterValue(3,FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(),TEXT("User.BurstCount")),true);
    Store.SetParameterValue(3.2f,FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Lifetime")),true);
    Store.SetParameterValue(1.f,FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Size")),true);
    Store.SetParameterValue(12.f,FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Radius")),true);
    Store.SetParameterValue(FLinearColor(.40f,.34f,.68f,.40f),FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.Tint")),true);
    Store.SetParameterValue(FVector3f(0,0,4),FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Velocity")),true);
    Store.SetParameterValue(FVector3f::ZeroVector,FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Gravity")),true);
    System->SetFixedBounds(FBox(FVector(-150),FVector(150)));System->SetWarmupTime(0);
    System->RequestCompile(true);System->WaitForCompilationComplete(false,false);
    if(!System->IsReadyToRun()) return false;
    if(!Existing) FAssetRegistryModule::AssetCreated(System);Package->MarkPackageDirty();
    FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Package,System,*FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension()),Args);
#else
    return false;
#endif
}

bool UBotanicusJuiceAssetTools::BuildHuntingSystems()
{
#if WITH_EDITOR
	const auto* Source = LoadObject<UNiagaraSystem>(nullptr,
		TEXT("/Game/Botanicus/VFX/Juice/NS_BotanicusJuiceBurst.NS_BotanicusJuiceBurst"));
	auto* RandomVector = LoadObject<UNiagaraScript>(nullptr,
		TEXT("/Niagara/DynamicInputs/UniformRange/V2/RandomRangeVector.RandomRangeVector"));
	if (!Source || !RandomVector)
		return false;

	FString MinimumInput, MaximumInput;
	UNiagaraGraph* RangeGraph = CastChecked<UNiagaraScriptSource>(RandomVector->GetLatestSource())->NodeGraph;
	for (const UEdGraphNode* Node : RangeGraph->Nodes)
	{
		for (const auto* Pin : Node->Pins)
		{
			const FString Name = Pin->PinName.ToString();
			if (Name.StartsWith(TEXT("Module.")) && Name.Contains(TEXT("Min")))
				MinimumInput = Name.Mid(7);
			if (Name.StartsWith(TEXT("Module.")) && Name.Contains(TEXT("Max")))
				MaximumInput = Name.Mid(7);
		}
	}
	if (MinimumInput.IsEmpty() || MaximumInput.IsEmpty())
		return false;

	const auto BuildBurst = [&](const TCHAR* Name, const TCHAR* MaterialName, bool bFeathers)
	{
		const FString Folder = TEXT("/Game/Botanicus/Carnivores/Hunting/");
		const FString Path = Folder + Name;
		if (FPackageName::DoesPackageExist(Path))
			return true;

		const FString MaterialPath = Folder + MaterialName + TEXT(".") + MaterialName;
		auto* Material = LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
		if (!Material)
			return false;

		auto* Package = CreatePackage(*Path);
		auto* System = DuplicateObject<UNiagaraSystem>(Source, Package, FName(Name));
		System->SetFlags(RF_Public | RF_Standalone);
		System->ClearFlags(RF_Transient);
		auto& Store = System->GetExposedParameters();
		Store.SetParameterValue(bFeathers ? 20 : 10, FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.BurstCount")), true);
		Store.SetParameterValue(bFeathers ? 1.55f : .8f, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Lifetime")), true);
		Store.SetParameterValue(bFeathers ? 24.f : 135.f, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Size")), true);
		Store.SetParameterValue(bFeathers ? 24.f : 11.f, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Radius")), true);
		Store.SetParameterValue(bFeathers ? FLinearColor(.91f, .94f, 1.f, .94f) : FLinearColor(1.f, .96f, .86f, .9f),
			FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Tint")), true);
		Store.SetParameterValue(FVector3f(0, 0, bFeathers ? -100.f : -8.f),
			FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Gravity")), true);
		const FNiagaraVariable Min(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.VelocityMin"));
		const FNiagaraVariable Max(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.VelocityMax"));
		Store.SetParameterValue(bFeathers ? FVector3f(-95, -95, 10) : FVector3f(-45, -45, 28), Min, true);
		Store.SetParameterValue(bFeathers ? FVector3f(95, 95, 95) : FVector3f(45, 45, 66), Max, true);
		TSet<FNiagaraVariableBase> Parameters{Min, Max};

		for (const auto& Handle : System->GetEmitterHandles())
		{
			auto* Data = Handle.GetInstance().GetEmitterData();
			UNiagaraGraph* Graph = CastChecked<UNiagaraScriptSource>(Data->GraphSource)->NodeGraph;
			for (auto* Renderer : Data->GetRenderers())
			{
				if (auto* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer))
					Sprite->Material = Material;
			}

			UNiagaraNodeOutput* SpawnOutput = nullptr;
			for (UEdGraphNode* Node : Graph->Nodes)
				if (auto* Output = Cast<UNiagaraNodeOutput>(Node); Output && Output->GetUsage() == ENiagaraScriptUsage::ParticleSpawnScript)
					SpawnOutput = Output;
			if (!SpawnOutput)
				return false;

			const FNiagaraVariable Velocity(FNiagaraTypeDefinition::GetVec3Def(), TEXT("Particles.Velocity"));
			auto* Assignment = FNiagaraStackGraphUtilities::AddParameterModuleToStack({Velocity},
				*SpawnOutput, INDEX_NONE, {TEXT("0,0,0")});
			const auto VelocityHandle = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
				FNiagaraParameterHandle(TEXT("Module.Particles.Velocity")), Assignment);
			auto& Pin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
				*Assignment, VelocityHandle, Velocity.GetType(), FGuid(), FGuid());
			UNiagaraNodeFunctionCall* Range = nullptr;
			FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(Pin, RandomVector, Range);
			if (!Range)
				return false;
			BindJuiceInput(Range, *MinimumInput, Min, Parameters);
			BindJuiceInput(Range, *MaximumInput, Max, Parameters);
			Graph->NotifyGraphChanged();
		}

		System->SetFixedBounds(FBox(FVector(-340), FVector(340)));
		System->RequestCompile(true);
		System->WaitForCompilationComplete(false, false);
		if (!System->IsReadyToRun())
			return false;

		FAssetRegistryModule::AssetCreated(System);
		Package->MarkPackageDirty();
		FSavePackageArgs Save;
		Save.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Package, System, *FPackageName::LongPackageNameToFilename(Path,
			FPackageName::GetAssetPackageExtension()), Save);
	};

	return BuildBurst(TEXT("NS_Hunting_PigeonFeathers"), TEXT("M_HuntingFeather"), true) &&
		BuildBurst(TEXT("NS_Hunting_RoastedPigeonTransform"), TEXT("M_HuntingSmoke"), false);
#else
	return false;
#endif
}

bool UBotanicusJuiceAssetTools::BuildDeliverySmoke()
{
#if WITH_EDITOR
    const FString Path=TEXT("/Game/Botanicus/VFX/Delivery/NS_DeliverySmoke");
    if(FPackageName::DoesPackageExist(Path))return LoadObject<UNiagaraSystem>(nullptr,*(Path+TEXT(".NS_DeliverySmoke")))!=nullptr;
    auto* Original=LoadObject<UNiagaraSystem>(nullptr,TEXT("/Game/Botanicus/VFX/Juice/NS_BotanicusJuiceBurst.NS_BotanicusJuiceBurst"));
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Botanicus/VFX/Delivery/M_DeliverySmoke.M_DeliverySmoke"));
    if(!Original || !Material)return false;
    auto* Package=CreatePackage(*Path);
    auto* System=DuplicateObject<UNiagaraSystem>(Original,Package,TEXT("NS_DeliverySmoke"));
    System->SetFlags(RF_Public|RF_Standalone);System->ClearFlags(RF_Transient);
    for(auto& Handle:System->GetEmitterHandles())if(auto* Data=Handle.GetInstance().GetEmitterData())
    {
        Data->SimTarget=ENiagaraSimTarget::CPUSim;Data->bLocalSpace=false;
        for(auto* Renderer:Data->GetRenderers())if(auto* Sprite=Cast<UNiagaraSpriteRendererProperties>(Renderer))Sprite->Material=Material;
    }
    auto& Store=System->GetExposedParameters();
    Store.SetParameterValue(2,FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(),TEXT("User.BurstCount")),true);
    Store.SetParameterValue(2.2f,FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Lifetime")),true);
    Store.SetParameterValue(40.f,FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Size")),true);
    Store.SetParameterValue(10.f,FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Radius")),true);
    Store.SetParameterValue(FLinearColor(.6f,.58f,.54f,.3f),FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.Tint")),true);
    Store.SetParameterValue(FVector3f(-25,0,35),FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Velocity")),true);
    Store.SetParameterValue(FVector3f::ZeroVector,FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Gravity")),true);
    System->SetFixedBounds(FBox(FVector(-500),FVector(500)));System->SetWarmupTime(0);
    System->RequestCompile(true);System->WaitForCompilationComplete(false,false);
    if(!System->IsReadyToRun())return false;
    FAssetRegistryModule::AssetCreated(System);Package->MarkPackageDirty();
    FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Package,System,*FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension()),Args);
#else
    return false;
#endif
}

FString UBotanicusJuiceAssetTools::BuildRobotWhipImpact()
{
#if WITH_EDITOR
    const FString Folder=TEXT("/Game/Botanicus/Items/robot_aroseur/VFX/");
    const FString V2Folder = TEXT("/Game/Botanicus/Items/RobotAroseurV2/");
    const FString V2SurfacePath = V2Folder + TEXT("DA_RobotWhipContactSurfaceV2");
    if (!FPackageName::DoesPackageExist(V2SurfacePath))
    {
        auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *(V2Folder + TEXT("Robot.Robot")));
        auto* Package = CreatePackage(*V2SurfacePath);
        auto* Data = NewObject<UBotanicusRobotContactSurface>(Package, TEXT("DA_RobotWhipContactSurfaceV2"), RF_Public | RF_Standalone | RF_Transactional);
        if (!Data->Bake(Mesh, nullptr))
            return TEXT("V2_SURFACE_BAKE_FAILED");
        FAssetRegistryModule::AssetCreated(Data);
        Package->MarkPackageDirty();
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        if (!UPackage::SavePackage(Package, Data, *FPackageName::LongPackageNameToFilename(V2SurfacePath, FPackageName::GetAssetPackageExtension()), Args))
            return TEXT("V2_SURFACE_SAVE_FAILED");
    }
    const FString SurfacePath=Folder+TEXT("DA_RobotWhipContactSurface");
    if(!FPackageName::DoesPackageExist(SurfacePath))
    {
        UClass* Class=LoadClass<ABotanicusGardeningRobot>(nullptr,TEXT("/Game/Botanicus/blueprints/BP_Item_GardeningRobot_L1.BP_Item_GardeningRobot_L1_C"));
        auto* CDO=Class?Class->GetDefaultObject<ABotanicusGardeningRobot>():nullptr;if(!CDO)return TEXT("NO_ROBOT");
        auto* Package=CreatePackage(*SurfacePath);auto* Data=NewObject<UBotanicusRobotContactSurface>(Package,TEXT("DA_RobotWhipContactSurface"),RF_Public|RF_Standalone|RF_Transactional);
        if(!Data->Bake(CDO->RobotSkeletalMesh.LoadSynchronous(),CDO->Body->GetStaticMesh()))return TEXT("SURFACE_BAKE_FAILED");
        FAssetRegistryModule::AssetCreated(Data);Package->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
        if(!UPackage::SavePackage(Package,Data,*FPackageName::LongPackageNameToFilename(SurfacePath,FPackageName::GetAssetPackageExtension()),Args))return TEXT("SURFACE_SAVE_FAILED");
    }
    const FString Path=Folder+TEXT("NS_Robot_WhipImpact");
    if(FPackageName::DoesPackageExist(Path))return TEXT("EXISTS_PRESERVED");
    auto* Original=LoadObject<UNiagaraSystem>(nullptr,TEXT("/Game/Botanicus/VFX/Juice/NS_BotanicusJuiceBurst.NS_BotanicusJuiceBurst"));
    auto* Line=LoadObject<UMaterialInterface>(nullptr,*(Folder+TEXT("M_RobotElectricStreak.M_RobotElectricStreak")));
    auto* Flash=LoadObject<UMaterialInterface>(nullptr,*(Folder+TEXT("M_RobotElectricFlash.M_RobotElectricFlash")));
    auto* Range=LoadObject<UNiagaraScript>(nullptr,TEXT("/Niagara/DynamicInputs/UniformRange/V2/RandomRangeVector.RandomRangeVector"));
    if(!Original || !Line || !Flash || !Range)return TEXT("MISSING_SOURCE");
    auto* Package=CreatePackage(*Path);auto* System=DuplicateObject<UNiagaraSystem>(Original,Package,TEXT("NS_Robot_WhipImpact"));
    System->SetFlags(RF_Public|RF_Standalone);System->ClearFlags(RF_Transient);
    const auto Source=Original->GetEmitterHandles()[0].GetInstance();
    FNiagaraEditorUtilities::AddEmitterToSystem(*System,*Source.Emitter,Source.Version,true);
    FNiagaraEditorUtilities::AddEmitterToSystem(*System,*Source.Emitter,Source.Version,true);
    auto& Store=System->GetExposedParameters();
    auto Var=[](const FNiagaraTypeDefinition& Type,const TCHAR* Name){return FNiagaraVariable(Type,Name);};
    const auto Cyan=Var(FNiagaraTypeDefinition::GetIntDef(),TEXT("User.CyanCount")),Yellow=Var(FNiagaraTypeDefinition::GetIntDef(),TEXT("User.YellowCount")),One=Var(FNiagaraTypeDefinition::GetIntDef(),TEXT("User.FlashCount"));
    const auto CyanColor=Var(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.CyanColor")),YellowColor=Var(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.YellowColor")),FlashColor=Var(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.FlashColor"));
    const auto Min=Var(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.VelocityMin")),Max=Var(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.VelocityMax"));
    const auto FlashLife=Var(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.FlashLifetime")),FlashSize=Var(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.FlashSize"));
    Store.SetParameterValue(10,Cyan,true);Store.SetParameterValue(4,Yellow,true);Store.SetParameterValue(1,One,true);
    Store.SetParameterValue(FLinearColor(0,.8f,1),CyanColor,true);Store.SetParameterValue(FLinearColor(1,.72f,.035f),YellowColor,true);Store.SetParameterValue(FLinearColor(1,.95f,.7f),FlashColor,true);
    Store.SetParameterValue(FVector3f(-110,-110,-40),Min,true);Store.SetParameterValue(FVector3f(110,110,150),Max,true);
    Store.SetParameterValue(.065f,FlashLife,true);Store.SetParameterValue(7.f,FlashSize,true);
    Store.SetParameterValue(.3f,Var(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Lifetime")),true);
    Store.SetParameterValue(2.5f,Var(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Size")),true);
    Store.SetParameterValue(.6f,Var(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Radius")),true);
    Store.SetParameterValue(FVector3f(0,0,-200),Var(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Gravity")),true);
    Store.SetParameterValue(FVector3f::ZeroVector,Var(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Velocity")),true);
    TArray<FNiagaraVariable> All;Store.GetParameters(All);TSet<FNiagaraVariableBase> Known;for(const auto& V:All)Known.Add(V);
    auto Rebind=[](UNiagaraNodeFunctionCall* Node,const TCHAR* Input,const FNiagaraVariable& Variable,const TSet<FNiagaraVariableBase>& KnownVars)
    {
        const auto H=FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(FName(*FString::Printf(TEXT("Module.%s"),Input))),Node);
        auto& Pin=FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*Node,H,Variable.GetType(),FGuid(),FGuid());
        Pin.BreakAllPinLinks();
        FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(Pin,Variable,KnownVars);
    };
    int32 Index=0;
    for(auto& Handle:System->GetEmitterHandles())
    {
        const bool bFlash=Index==2;auto* Data=Handle.GetInstance().GetEmitterData();Data->bLocalSpace=false;Data->SimTarget=ENiagaraSimTarget::CPUSim;
        for(auto* Renderer:Data->GetRenderers())if(auto* Sprite=Cast<UNiagaraSpriteRendererProperties>(Renderer))
        {Sprite->Material=bFlash?Flash:Line;Sprite->Alignment=bFlash?ENiagaraSpriteAlignment::Unaligned:ENiagaraSpriteAlignment::VelocityAligned;}
        UNiagaraGraph* Graph=CastChecked<UNiagaraScriptSource>(Data->GraphSource)->NodeGraph;UNiagaraNodeOutput* Spawn=nullptr;
        TArray<UNiagaraNodeFunctionCall*> Modules;
        for(UEdGraphNode* N:Graph->Nodes)
        {
            if(auto* Output=Cast<UNiagaraNodeOutput>(N))if(Output->GetUsage()==ENiagaraScriptUsage::ParticleSpawnScript)Spawn=Output;
            if(auto* Node=Cast<UNiagaraNodeFunctionCall>(N))Modules.Add(Node);
        }
        for(auto* Node:Modules)
        {
            if(Node->GetFunctionName()==TEXT("SpawnBurst_Instantaneous"))Rebind(Node,TEXT("Spawn Count"),bFlash?One:Index==0?Cyan:Yellow,Known);
            if(Node->GetFunctionName()==TEXT("InitializeParticle"))
            {
                Rebind(Node,TEXT("Color"),bFlash?FlashColor:Index==0?CyanColor:YellowColor,Known);
                if(bFlash){Rebind(Node,TEXT("Lifetime"),FlashLife,Known);Rebind(Node,TEXT("Uniform Sprite Size"),FlashSize,Known);}
            }
        }
        if(!bFlash && Spawn)
        {
            auto* Assign=FNiagaraStackGraphUtilities::AddParameterModuleToStack({Var(FNiagaraTypeDefinition::GetVec3Def(),TEXT("Particles.Velocity"))},*Spawn,INDEX_NONE,{TEXT("0,0,0")});
            const auto H=FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(TEXT("Module.Particles.Velocity")),Assign);
            auto& Pin=FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*Assign,H,Min.GetType(),FGuid(),FGuid());
            UNiagaraNodeFunctionCall* Dynamic=nullptr;FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(Pin,Range,Dynamic);if(!Dynamic)return TEXT("NO_RANGE");
            FString MinName,MaxName;UNiagaraGraph* G=CastChecked<UNiagaraScriptSource>(Range->GetLatestSource())->NodeGraph;
            for(UEdGraphNode* N:G->Nodes)for(auto* P:N->Pins)
            {FString S=P->PinName.ToString();if(!S.StartsWith(TEXT("Module.")))continue;S.RightChopInline(7);if(S.Contains(TEXT("Min")))MinName=S;if(S.Contains(TEXT("Max")))MaxName=S;}
            if(MinName.IsEmpty() || MaxName.IsEmpty())return TEXT("BAD_RANGE");Rebind(Dynamic,*MinName,Min,Known);Rebind(Dynamic,*MaxName,Max,Known);
        }
        Graph->NotifyGraphChanged();++Index;
    }
    System->SetFixedBounds(FBox(FVector(-100),FVector(100)));System->SetWarmupTime(0);System->RequestCompile(true);System->WaitForCompilationComplete(false,false);
    if(!System->IsReadyToRun())
    {
        FString Errors=TEXT("NIAGARA_COMPILE_FAILED\n");TArray<UNiagaraScript*> Scripts;Scripts.Add(System->GetSystemSpawnScript());Scripts.Add(System->GetSystemUpdateScript());
        for(const auto& H:System->GetEmitterHandles())H.GetInstance().GetEmitterData()->GetScripts(Scripts,false);
        for(auto* Script:Scripts)if(Script){Errors+=Script->GetPathName()+FString::Printf(TEXT(" status %d\n"),int32(Script->GetLastCompileStatus()));for(const auto& Event:Script->GetVMExecutableData().LastCompileEvents)Errors+=Event.Message+TEXT("\n");}
        return Errors;
    }
    FAssetRegistryModule::AssetCreated(System);Package->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Package,System,*FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension()),Args)?TEXT("SAVED"):TEXT("SAVE_FAILED");
#else
    return TEXT("EDITOR_ONLY");
#endif
}

FString UBotanicusJuiceAssetTools::BuildSoilPour()
{
#if WITH_EDITOR
    auto* Original=LoadObject<UNiagaraSystem>(nullptr,TEXT("/Game/Botanicus/VFX/Juice/NS_BotanicusWaterDrops.NS_BotanicusWaterDrops"));
    auto* Range=LoadObject<UNiagaraScript>(nullptr,TEXT("/Niagara/DynamicInputs/UniformRange/V2/RandomRangeFloat.RandomRangeFloat"));
    if(!Original || !Range) return TEXT("MISSING_SOURCE");
    auto V=[](const FNiagaraTypeDefinition& T,const TCHAR* N){return FNiagaraVariable(T,N);};
    const auto Float=FNiagaraTypeDefinition::GetFloatDef();
    const auto Min=V(Float,TEXT("User.SizeMin")),Max=V(Float,TEXT("User.SizeMax"));
    auto Rebind=[](UNiagaraNodeFunctionCall* Node,const TCHAR* Name,const FNiagaraVariable& Value,const TSet<FNiagaraVariableBase>& Known)
    {
        const auto H=FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(FName(*FString::Printf(TEXT("Module.%s"),Name))),Node);
        auto& Pin=FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*Node,H,Value.GetType(),FGuid(),FGuid());
        Pin.BreakAllPinLinks();FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(Pin,Value,Known);
    };
    for (bool bContact:{false,true})
    {
        const FString Name=bContact?TEXT("NS_Botanicus_SoilContact"):TEXT("NS_Botanicus_SoilPour");
        const FString Path=TEXT("/Game/Botanicus/VFX/Soil/")+Name;
        if(FPackageName::DoesPackageExist(Path)) continue; // Never overwrite artist changes.
        auto* Package=CreatePackage(*Path);auto* System=DuplicateObject<UNiagaraSystem>(Original,Package,*Name);
        System->SetFlags(RF_Public|RF_Standalone);System->ClearFlags(RF_Transient);
        if(bContact)
        {
            const auto Source=Original->GetEmitterHandles()[0].GetInstance();
            FNiagaraEditorUtilities::AddEmitterToSystem(*System,*Source.Emitter,Source.Version,true);
        }
        auto& Store=System->GetExposedParameters();
        Store.SetParameterValue(bContact?18.f:180.f,V(Float,TEXT("User.SpawnRate")),true);
        Store.SetParameterValue(3.f,V(Float,TEXT("User.DustRate")),true);
        Store.SetParameterValue(bContact?.18f:.5f,V(Float,TEXT("User.Lifetime")),true);
        Store.SetParameterValue(.25f,V(Float,TEXT("User.DustLifetime")),true);
        Store.SetParameterValue(.4f,Min,true);Store.SetParameterValue(.9f,Max,true);
        Store.SetParameterValue(3.5f,V(Float,TEXT("User.DustSize")),true);
        Store.SetParameterValue(bContact?2.f:.5f,V(Float,TEXT("User.Radius")),true);
        Store.SetParameterValue(FLinearColor(.075f,.025f,.009f,1),V(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.Tint")),true);
        Store.SetParameterValue(FLinearColor(.12f,.065f,.03f,.06f),V(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.DustTint")),true);
        Store.SetParameterValue(FVector3f(0,0,bContact?55:-50),V(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Velocity")),true);
        Store.SetParameterValue(FVector3f(0,0,8),V(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.DustVelocity")),true);
        Store.SetParameterValue(FVector3f(0,0,bContact?-500:-700),V(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Gravity")),true);
        Store.SetParameterValue(FVector3f::ZeroVector,V(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.DustGravity")),true);
        TArray<FNiagaraVariable> Vars;Store.GetParameters(Vars);TSet<FNiagaraVariableBase> Known;for(const auto& Var:Vars)Known.Add(Var);
        int32 Index=0;
        for(auto& Handle:System->GetEmitterHandles())
        {
            const bool Dust=Index++==1;
            auto* Data=Handle.GetInstance().GetEmitterData();Data->SimTarget=ENiagaraSimTarget::CPUSim;Data->bLocalSpace=false;
            UNiagaraGraph* Graph=CastChecked<UNiagaraScriptSource>(Data->GraphSource)->NodeGraph;
            TArray<UNiagaraNodeFunctionCall*> Nodes;for(UEdGraphNode* N:Graph->Nodes)if(auto* F=Cast<UNiagaraNodeFunctionCall>(N))Nodes.Add(F);
            for(auto* Node:Nodes)
            {
                const FString Function=Node->GetFunctionName();
                if(Function==TEXT("InitializeParticle"))
                {
                    if(Dust)
                    {
                        Rebind(Node,TEXT("Lifetime"),V(Float,TEXT("User.DustLifetime")),Known);
                        Rebind(Node,TEXT("Uniform Sprite Size"),V(Float,TEXT("User.DustSize")),Known);
                        Rebind(Node,TEXT("Color"),V(FNiagaraTypeDefinition::GetColorDef(),TEXT("User.DustTint")),Known);
                    }
                    else
                    {
                        const auto H=FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(TEXT("Module.Uniform Sprite Size")),Node);
                        auto& Pin=FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*Node,H,Float,FGuid(),FGuid());
                        Pin.BreakAllPinLinks();UNiagaraNodeFunctionCall* Dynamic=nullptr;
                        FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(Pin,Range,Dynamic);
                        if(!Dynamic)return TEXT("NO_SIZE_RANGE");
                        FString MinName,MaxName;UNiagaraGraph* G=CastChecked<UNiagaraScriptSource>(Range->GetLatestSource())->NodeGraph;
                        for(UEdGraphNode* N:G->Nodes)for(auto* P:N->Pins)
                        {FString S=P->PinName.ToString();if(!S.StartsWith(TEXT("Module.")))continue;S.RightChopInline(7);if(S.Contains(TEXT("Min")))MinName=S;if(S.Contains(TEXT("Max")))MaxName=S;}
                        if(MinName.IsEmpty() || MaxName.IsEmpty())return TEXT("BAD_SIZE_RANGE");
                        Rebind(Dynamic,*MinName,Min,Known);Rebind(Dynamic,*MaxName,Max,Known);
                    }
                }
                if(Dust && Function==TEXT("SpawnRate"))Rebind(Node,TEXT("SpawnRate"),V(Float,TEXT("User.DustRate")),Known);
                if(Dust && Function==TEXT("GravityForce"))Rebind(Node,TEXT("Gravity"),V(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.DustGravity")),Known);
                if(Dust && Node->IsA<UNiagaraNodeAssignment>())
                    Rebind(Node,TEXT("Particles.Velocity"),V(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.DustVelocity")),Known);
            }
            Graph->NotifyGraphChanged();
        }
        System->SetFixedBounds(FBox(FVector(-600),FVector(600)));System->SetWarmupTime(0);
        System->RequestCompile(true);System->WaitForCompilationComplete(false,false);
        if(!System->IsReadyToRun())return TEXT("COMPILE_FAILED_")+Name;
        FAssetRegistryModule::AssetCreated(System);Package->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
        if(!UPackage::SavePackage(Package,System,*FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension()),Args))return TEXT("SAVE_FAILED_")+Name;
    }
    return TEXT("SAVED_OR_PRESERVED");
#else
    return TEXT("EDITOR_ONLY");
#endif
}
