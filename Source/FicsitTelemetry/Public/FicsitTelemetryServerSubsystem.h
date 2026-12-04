#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "FGSaveInterface.h"
#include "FicsitTelemetryTypes.h"
#include "ItemAmount.h"
#include "Subsystem/ModSubsystem.h"
#include "FicsitTelemetryServerSubsystem.generated.h"

class AActor;
class AFGCreature;
class AFGPlayerState;
class UFGItemDescriptor;
struct FActorBuiltData;

UCLASS()
class FICSITTELEMETRY_API AFicsitTelemetryServerSubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	AFicsitTelemetryServerSubsystem();

	static AFicsitTelemetryServerSubsystem* Get(UWorld* World);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }
	virtual bool ShouldSave_Implementation() const override { return true; }

	void BuildWindowResponse(
		int32 RequestId,
		EFicsitTelemetryTab Tab,
		EFicsitTelemetryTimeWindow Window,
		bool bIncludeSink,
		FFicsitTelemetryWindowHeader& OutHeader,
		TArray<FFicsitTelemetrySeriesEntry>& OutSeries) const;

	void RecordSinkItem_ThreadSafe(UClass* ItemClass);
	void RecordCreatureKilled(TSubclassOf<AFGCreature> CreatureClass, int32 NumKilled);

private:
	void InstallServerHooks();
	void UninstallServerHooks();
	void BindStatisticsDelegates();
	void UnbindStatisticsDelegates();

	void HandleSampleTick();
	void DrainPendingSinkItems();
	void SampleFactoryState();
	void CommitMinuteBucket();

	void HandleBuildingBuilt(AFGPlayerState* PlayerState, AActor* Actor, const FActorBuiltData& BuiltData);
	void HandleBuildingDismantled(AFGPlayerState* PlayerState, TSubclassOf<AActor> ActorClass, const FActorBuiltData& BuiltData);
	void HandleItemManuallyCrafted(AFGPlayerState* PlayerState, const FItemAmount& TotalAmountCrafted);

	FFicsitTelemetryStoredMetric& FindOrCreateItemMetric(TSubclassOf<UFGItemDescriptor> ItemClass);
	FFicsitTelemetryStoredMetric& FindOrCreateBuildingMetric(
		UClass* ActorClass,
		const FString& FallbackName,
		TSubclassOf<UFGItemDescriptor> ExplicitDescriptor = nullptr);
	FFicsitTelemetryStoredMetric& FindOrCreateCreatureMetric(TSubclassOf<AFGCreature> CreatureClass);
	FFicsitTelemetryStoredMetric& FindOrCreatePowerMetric(const FString& Key, const FString& DisplayName);

	void EnsureBuildDescriptorCachePopulated() const;
	FString ResolveBuildingDescriptorPath(
		UClass* ActorClass,
		TSubclassOf<UFGItemDescriptor> ExplicitDescriptor = nullptr) const;
	FString ResolveBuildingDescriptorPathByActorPath(const FString& ActorClassPath) const;

	static bool IsFluidOrGas(TSubclassOf<UFGItemDescriptor> ItemClass);
	static FString ResolveActorClassDisplayName(UClass* ActorClass, const FString& FallbackName);
	static FString ResolveCreatureDisplayName(TSubclassOf<AFGCreature> CreatureClass);

	UPROPERTY(SaveGame)
	int32 TotalMinutesRecorded = 0;

	UPROPERTY(SaveGame)
	TMap<FString, FFicsitTelemetryStoredMetric> Metrics;

	TMap<FString, float> CurrentMinProdSampleSum;
	TMap<FString, float> CurrentMinConsSampleSum;
	TMap<FString, float> CurrentMinMaxCapSampleSum;
	TMap<FString, float> CurrentMinEventProdCount;
	TMap<FString, float> CurrentMinEventConsCount;
	TMap<FString, float> CurrentMinSinkCount;

	int32 SamplesInCurrentMinute = 0;
	double LastSampleWorldTime = 0.0;

	TMap<FString, int32> LastManualCraftTotals;
	mutable TMap<FString, FString> BuildActorToDescriptorCache;
	mutable bool bBuildDescriptorCachePopulated = false;

	// Lock-free queue populated from AFGResourceSinkSubsystem::AddPoints_ThreadSafe
	TQueue<TWeakObjectPtr<UClass>, EQueueMode::Mpsc> PendingSunkItems;

	FTimerHandle SampleTimerHandle;
	FDelegateHandle BuildingBuiltHandle;
	FDelegateHandle BuildingDismantledHandle;
	FDelegateHandle ManualCraftHandle;
	FDelegateHandle SinkHookHandle;
	FDelegateHandle KillHookHandle;
	bool bHooksInstalled = false;
};
