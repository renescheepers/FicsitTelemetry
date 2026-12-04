#include "FicsitTelemetryWorldSubsystem.h"

#include "Engine/World.h"
#include "FicsitTelemetryModule.h"
#include "FicsitTelemetryServerSubsystem.h"
#include "ModLoading/PluginModuleLoader.h"
#include "Subsystem/SubsystemActorManager.h"

bool UFicsitTelemetryWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	UWorld* WorldOuter = Cast<UWorld>(Outer);
	return WorldOuter && FPluginModuleLoader::ShouldLoadModulesForWorld(WorldOuter);
}

void UFicsitTelemetryWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (FPluginModuleLoader::IsMainMenuWorld(&InWorld))
	{
		return;
	}

	if (USubsystemActorManager* SubsystemManager = InWorld.GetSubsystem<USubsystemActorManager>())
	{
		SubsystemManager->RegisterSubsystemActor(AFicsitTelemetryServerSubsystem::StaticClass());
		UE_LOG(LogFicsitTelemetry, Log, TEXT("Registered AFicsitTelemetryServerSubsystem for world %s"), *InWorld.GetName());
	}
}
