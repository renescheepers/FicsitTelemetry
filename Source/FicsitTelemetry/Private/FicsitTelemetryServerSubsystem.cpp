#include "FicsitTelemetryServerSubsystem.h"

#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableGeneratorNuclear.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Creature/FGCreature.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGPlayerState.h"
#include "FGPowerCircuit.h"
#include "FGPowerInfoComponent.h"
#include "FGRecipe.h"
#include "FGRecipeManager.h"
#include "FGResourceSinkSubsystem.h"
#include "FGStatisticsSubsystem.h"
#include "FicsitTelemetryModule.h"
#include "ModLoading/PluginModuleLoader.h"
#include "Patching/NativeHookManager.h"
#include "Resources/FGBuildDescriptor.h"
#include "Resources/FGExtractableResourceInterface.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGItemDescriptorNuclearFuel.h"
#include "Resources/FGResourceDescriptor.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace
{
	TWeakObjectPtr<AFicsitTelemetryServerSubsystem> GActiveServerSubsystem;

	FString CleanUnrealClassName(const FString& RawName)
	{
		FString Name = RawName;
		Name.RemoveFromEnd(TEXT("_C"));
		Name.RemoveFromStart(TEXT("Build_"));
		Name.RemoveFromStart(TEXT("Char_"));
		Name.RemoveFromStart(TEXT("BP_"));
		Name.RemoveFromStart(TEXT("Desc_"));
		Name.ReplaceInline(TEXT("_"), TEXT(" "));
		return Name.TrimStartAndEnd();
	}

	void ResolveWindowParams(
		EFicsitTelemetryTimeWindow Window,
		int32 TotalMinutes,
		int32& OutTierIndex,
		int32& OutMaxBuckets,
		int32& OutBucketMinutes)
	{
		switch (Window)
		{
		case EFicsitTelemetryTimeWindow::TenMinutes:
			OutTierIndex = 0;
			OutMaxBuckets = 10;
			OutBucketMinutes = 1;
			return;
		case EFicsitTelemetryTimeWindow::OneHour:
			OutTierIndex = 0;
			OutMaxBuckets = 60;
			OutBucketMinutes = 1;
			return;
		case EFicsitTelemetryTimeWindow::TenHours:
			OutTierIndex = 1;
			OutMaxBuckets = 60;
			OutBucketMinutes = 10;
			return;
		case EFicsitTelemetryTimeWindow::FiftyHours:
			OutTierIndex = 2;
			OutMaxBuckets = 60;
			OutBucketMinutes = 50;
			return;
		case EFicsitTelemetryTimeWindow::TwoFiftyHours:
			OutTierIndex = 3;
			OutMaxBuckets = 60;
			OutBucketMinutes = 250;
			return;
		case EFicsitTelemetryTimeWindow::ThousandHours:
			OutTierIndex = 4;
			OutMaxBuckets = 60;
			OutBucketMinutes = 1000;
			return;
		case EFicsitTelemetryTimeWindow::All:
		default:
			// Pick the finest tier that spans the entire recorded history.
			for (int32 Tier = 0; Tier < 5; ++Tier)
			{
				const int32 SpanMinutes = FicsitTelemetryConstants::TierBucketMinutes[Tier] * FicsitTelemetryConstants::BucketsPerTier;
				if (TotalMinutes <= SpanMinutes || Tier == 4)
				{
					OutTierIndex = Tier;
					OutMaxBuckets = FicsitTelemetryConstants::BucketsPerTier;
					OutBucketMinutes = FicsitTelemetryConstants::TierBucketMinutes[Tier];
					return;
				}
			}
			OutTierIndex = 4;
			OutMaxBuckets = 60;
			OutBucketMinutes = 1000;
			return;
		}
	}

	void ExtractChannelSamples(
		const FFicsitTelemetryChannel& Channel,
		int32 TotalMinutes,
		int32 TierIndex,
		int32 MaxBuckets,
		int32 BucketMinutes,
		TArray<float>& OutSamples,
		float& OutWindowTotal,
		float& OutAverageRate)
	{
		OutSamples.Reset();
		OutWindowTotal = 0.0f;
		OutAverageRate = 0.0f;

		if (TotalMinutes <= 0)
		{
			return;
		}

		const TArray<float>& TierArray = Channel.GetTierArray(TierIndex);
		const int32 CompletedBuckets = TotalMinutes / BucketMinutes;
		const int32 PartialMinutes = (TierIndex > 0) ? (TotalMinutes % BucketMinutes) : 0;
		const bool bHasPartial = (PartialMinutes > 0);

		const int32 CompletedToRead = FMath::Min(CompletedBuckets, bHasPartial ? (MaxBuckets - 1) : MaxBuckets);
		const int32 TotalPoints = CompletedToRead + (bHasPartial ? 1 : 0);
		if (TotalPoints <= 0)
		{
			return;
		}

		OutSamples.Reserve(TotalPoints);

		double WeightedTotal = 0.0;
		double TotalSpanMinutes = 0.0;

		if (TierArray.Num() == FicsitTelemetryConstants::BucketsPerTier)
		{
			const int32 StartBucket = CompletedBuckets - CompletedToRead;
			for (int32 Bucket = StartBucket; Bucket < CompletedBuckets; ++Bucket)
			{
				const int32 RingIdx = Bucket % FicsitTelemetryConstants::BucketsPerTier;
				const float Rate = TierArray[RingIdx];
				OutSamples.Add(Rate);
				WeightedTotal += static_cast<double>(Rate) * static_cast<double>(BucketMinutes);
				TotalSpanMinutes += static_cast<double>(BucketMinutes);
			}
		}

		if (bHasPartial)
		{
			const float PartialRate = Channel.GetTierAccum(TierIndex) / static_cast<float>(PartialMinutes);
			OutSamples.Add(PartialRate);
			WeightedTotal += static_cast<double>(PartialRate) * static_cast<double>(PartialMinutes);
			TotalSpanMinutes += static_cast<double>(PartialMinutes);
		}

		OutWindowTotal = static_cast<float>(WeightedTotal);
		OutAverageRate = (TotalSpanMinutes > 0.0) ? static_cast<float>(WeightedTotal / TotalSpanMinutes) : 0.0f;
	}
}

AFicsitTelemetryServerSubsystem::AFicsitTelemetryServerSubsystem()
{
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer;
	PrimaryActorTick.bCanEverTick = false;
}

AFicsitTelemetryServerSubsystem* AFicsitTelemetryServerSubsystem::Get(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	if (USubsystemActorManager* SubsystemManager = World->GetSubsystem<USubsystemActorManager>())
	{
		return SubsystemManager->GetSubsystemActor<AFicsitTelemetryServerSubsystem>();
	}
	return nullptr;
}

void AFicsitTelemetryServerSubsystem::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	for (TPair<FString, FFicsitTelemetryStoredMetric>& Pair : Metrics)
	{
		Pair.Value.Produced.EnsureAllocated();
		Pair.Value.Consumed.EnsureAllocated();
		Pair.Value.SinkConsumed.EnsureAllocated();
	}
}

void AFicsitTelemetryServerSubsystem::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || FPluginModuleLoader::IsMainMenuWorld(World))
	{
		return;
	}

	GActiveServerSubsystem = this;
	LastSampleWorldTime = World->GetTimeSeconds();

	InstallServerHooks();
	BindStatisticsDelegates();

	World->GetTimerManager().SetTimer(
		SampleTimerHandle,
		this,
		&AFicsitTelemetryServerSubsystem::HandleSampleTick,
		FicsitTelemetryConstants::SampleIntervalSeconds,
		true,
		1.0f);

	UE_LOG(LogFicsitTelemetry, Log, TEXT("FicsitTelemetry server subsystem active (TotalMinutesRecorded=%d, Metrics=%d)"),
		TotalMinutesRecorded, Metrics.Num());
}

void AFicsitTelemetryServerSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SampleTimerHandle);
	}

	UnbindStatisticsDelegates();
	UninstallServerHooks();

	if (GActiveServerSubsystem.Get() == this)
	{
		GActiveServerSubsystem.Reset();
	}

	Super::EndPlay(EndPlayReason);
}

void AFicsitTelemetryServerSubsystem::InstallServerHooks()
{
	if (bHooksInstalled)
	{
		return;
	}
	bHooksInstalled = true;

	SinkHookHandle = SUBSCRIBE_METHOD_AFTER(
		AFGResourceSinkSubsystem::AddPoints_ThreadSafe,
		[](const bool& bSunk, AFGResourceSinkSubsystem* Self, TSubclassOf<UFGItemDescriptor> ItemClass)
		{
			if (!bSunk || !ItemClass)
			{
				return;
			}
			if (AFicsitTelemetryServerSubsystem* Sub = GActiveServerSubsystem.Get())
			{
				Sub->RecordSinkItem_ThreadSafe(ItemClass.Get());
			}
		});

	KillHookHandle = SUBSCRIBE_METHOD_AFTER(
		AFGStatisticsSubsystem::Stat_CreatureKilled,
		[](AFGStatisticsSubsystem* Self, TSubclassOf<AFGCreature> CreatureClass, int32 NumKilled)
		{
			if (!CreatureClass || NumKilled <= 0)
			{
				return;
			}
			if (AFicsitTelemetryServerSubsystem* Sub = GActiveServerSubsystem.Get())
			{
				if (Self && Self->GetWorld() == Sub->GetWorld())
				{
					Sub->RecordCreatureKilled(CreatureClass, NumKilled);
				}
			}
		});
}

void AFicsitTelemetryServerSubsystem::UninstallServerHooks()
{
	if (!bHooksInstalled)
	{
		return;
	}
	bHooksInstalled = false;

	if (SinkHookHandle.IsValid())
	{
		UNSUBSCRIBE_METHOD(AFGResourceSinkSubsystem::AddPoints_ThreadSafe, SinkHookHandle);
		SinkHookHandle.Reset();
	}
	if (KillHookHandle.IsValid())
	{
		UNSUBSCRIBE_METHOD(AFGStatisticsSubsystem::Stat_CreatureKilled, KillHookHandle);
		KillHookHandle.Reset();
	}
}

void AFicsitTelemetryServerSubsystem::BindStatisticsDelegates()
{
	UWorld* World = GetWorld();
	AFGStatisticsSubsystem* StatsSub = AFGStatisticsSubsystem::Get(World);
	if (!StatsSub)
	{
		return;
	}

	BuildingBuiltHandle = StatsSub->mOnBuildingBuilt.AddUObject(
		this, &AFicsitTelemetryServerSubsystem::HandleBuildingBuilt);
	BuildingDismantledHandle = StatsSub->mOnBuildingDismantled.AddUObject(
		this, &AFicsitTelemetryServerSubsystem::HandleBuildingDismantled);
	ManualCraftHandle = StatsSub->mOnItemManuallyCrafted.AddUObject(
		this, &AFicsitTelemetryServerSubsystem::HandleItemManuallyCrafted);
}

void AFicsitTelemetryServerSubsystem::UnbindStatisticsDelegates()
{
	UWorld* World = GetWorld();
	AFGStatisticsSubsystem* StatsSub = AFGStatisticsSubsystem::Get(World);
	if (!StatsSub)
	{
		return;
	}

	if (BuildingBuiltHandle.IsValid())
	{
		StatsSub->mOnBuildingBuilt.Remove(BuildingBuiltHandle);
		BuildingBuiltHandle.Reset();
	}
	if (BuildingDismantledHandle.IsValid())
	{
		StatsSub->mOnBuildingDismantled.Remove(BuildingDismantledHandle);
		BuildingDismantledHandle.Reset();
	}
	if (ManualCraftHandle.IsValid())
	{
		StatsSub->mOnItemManuallyCrafted.Remove(ManualCraftHandle);
		ManualCraftHandle.Reset();
	}
}

void AFicsitTelemetryServerSubsystem::RecordSinkItem_ThreadSafe(UClass* ItemClass)
{
	if (ItemClass)
	{
		PendingSunkItems.Enqueue(TWeakObjectPtr<UClass>(ItemClass));
	}
}

void AFicsitTelemetryServerSubsystem::RecordCreatureKilled(TSubclassOf<AFGCreature> CreatureClass, int32 NumKilled)
{
	if (!CreatureClass || NumKilled <= 0)
	{
		return;
	}

	const FString Key = FString::Printf(TEXT("Kill:%s"), *CreatureClass->GetPathName());
	FindOrCreateCreatureMetric(CreatureClass);
	CurrentMinEventProdCount.FindOrAdd(Key) += static_cast<float>(NumKilled);
}

void AFicsitTelemetryServerSubsystem::HandleBuildingBuilt(
	AFGPlayerState* PlayerState,
	AActor* Actor,
	const FActorBuiltData& BuiltData)
{
	if (!Actor || !Actor->GetClass())
	{
		return;
	}

	UClass* ActorClass = Actor->GetClass();
	FString FallbackName;
	TSubclassOf<UFGItemDescriptor> BuiltDesc = nullptr;
	if (const AFGBuildable* Buildable = Cast<AFGBuildable>(Actor))
	{
		FallbackName = Buildable->mDisplayName.ToString();
		BuiltDesc = Buildable->GetBuiltWithDescriptor();
	}

	const FString Key = FString::Printf(TEXT("Building:%s"), *ActorClass->GetPathName());
	FindOrCreateBuildingMetric(ActorClass, FallbackName, BuiltDesc);
	CurrentMinEventProdCount.FindOrAdd(Key) += 1.0f;
}

void AFicsitTelemetryServerSubsystem::HandleBuildingDismantled(
	AFGPlayerState* PlayerState,
	TSubclassOf<AActor> ActorClass,
	const FActorBuiltData& BuiltData)
{
	if (!ActorClass)
	{
		return;
	}

	const FString Key = FString::Printf(TEXT("Building:%s"), *ActorClass->GetPathName());
	FindOrCreateBuildingMetric(ActorClass.Get(), FString());
	CurrentMinEventConsCount.FindOrAdd(Key) += 1.0f;
}

void AFicsitTelemetryServerSubsystem::HandleItemManuallyCrafted(
	AFGPlayerState* PlayerState,
	const FItemAmount& TotalAmountCrafted)
{
	if (!TotalAmountCrafted.ItemClass)
	{
		return;
	}

	const FString PlayerKey = PlayerState ? PlayerState->GetName() : TEXT("Global");
	const FString CraftMapKey = FString::Printf(TEXT("%s|%s"), *PlayerKey, *TotalAmountCrafted.ItemClass->GetPathName());

	int32 Delta = 1;
	if (int32* PreviousTotal = LastManualCraftTotals.Find(CraftMapKey))
	{
		Delta = FMath::Max(1, TotalAmountCrafted.Amount - *PreviousTotal);
		*PreviousTotal = TotalAmountCrafted.Amount;
	}
	else
	{
		LastManualCraftTotals.Add(CraftMapKey, TotalAmountCrafted.Amount);
		Delta = (TotalAmountCrafted.Amount > 0 && TotalAmountCrafted.Amount <= 10) ? TotalAmountCrafted.Amount : 1;
	}

	const float Scale = IsFluidOrGas(TotalAmountCrafted.ItemClass) ? 0.001f : 1.0f;
	const FString Prefix = IsFluidOrGas(TotalAmountCrafted.ItemClass) ? TEXT("Fluid:") : TEXT("Item:");
	const FString Key = Prefix + TotalAmountCrafted.ItemClass->GetPathName();

	FindOrCreateItemMetric(TotalAmountCrafted.ItemClass);
	CurrentMinEventProdCount.FindOrAdd(Key) += static_cast<float>(Delta) * Scale;
}

void AFicsitTelemetryServerSubsystem::DrainPendingSinkItems()
{
	TWeakObjectPtr<UClass> WeakClass;
	while (PendingSunkItems.Dequeue(WeakClass))
	{
		UClass* RawClass = WeakClass.Get();
		if (!RawClass || !RawClass->IsChildOf(UFGItemDescriptor::StaticClass()))
		{
			continue;
		}

		TSubclassOf<UFGItemDescriptor> ItemClass = RawClass;
		const bool bIsFluid = IsFluidOrGas(ItemClass);
		const float Scale = bIsFluid ? 0.001f : 1.0f;
		const FString Key = (bIsFluid ? TEXT("Fluid:") : TEXT("Item:")) + ItemClass->GetPathName();

		FindOrCreateItemMetric(ItemClass);
		CurrentMinSinkCount.FindOrAdd(Key) += Scale;
	}
}

void AFicsitTelemetryServerSubsystem::HandleSampleTick()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	LastSampleWorldTime = World->GetTimeSeconds();
	DrainPendingSinkItems();
	SampleFactoryState();

	SamplesInCurrentMinute += 1;
	if (SamplesInCurrentMinute >= FicsitTelemetryConstants::SamplesPerMinute)
	{
		CommitMinuteBucket();
	}
}

void AFicsitTelemetryServerSubsystem::SampleFactoryState()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (AFGBuildableSubsystem* BuildableSubsystem = AFGBuildableSubsystem::Get(World))
	{
		TArray<AFGBuildableManufacturer*> Manufacturers;
		BuildableSubsystem->GetTypedBuildable<AFGBuildableManufacturer>(Manufacturers);
		for (AFGBuildableManufacturer* Manufacturer : Manufacturers)
		{
			if (!IsValid(Manufacturer))
			{
				continue;
			}

			TSubclassOf<UFGRecipe> RecipeClass = Manufacturer->GetCurrentRecipe();
			if (!RecipeClass)
			{
				continue;
			}

			const float CycleTime = Manufacturer->GetProductionCycleTime();
			if (CycleTime <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			const float CyclesPerMin = 60.0f / CycleTime;
			const float ProductionBoost = FMath::Max(1.0f, Manufacturer->GetCurrentProductionBoost());
			const bool bIsProducing = Manufacturer->IsProducing();
			const bool bIsConfigured = Manufacturer->IsConfigured() && !Manufacturer->IsProductionPaused();

			if (!bIsProducing && !bIsConfigured)
			{
				continue;
			}

			const TArray<FItemAmount> Products = UFGRecipe::GetProducts(RecipeClass);
			for (const FItemAmount& Product : Products)
			{
				if (!Product.ItemClass || Product.Amount <= 0)
				{
					continue;
				}
				const bool bIsFluid = IsFluidOrGas(Product.ItemClass);
				const float Scale = bIsFluid ? 0.001f : 1.0f;
				const float RatePerMin = static_cast<float>(Product.Amount) * Scale * CyclesPerMin * ProductionBoost;
				const FString Key = (bIsFluid ? TEXT("Fluid:") : TEXT("Item:")) + Product.ItemClass->GetPathName();

				FindOrCreateItemMetric(Product.ItemClass);
				if (bIsProducing)
				{
					CurrentMinProdSampleSum.FindOrAdd(Key) += RatePerMin;
				}
				if (bIsConfigured)
				{
					CurrentMinMaxCapSampleSum.FindOrAdd(Key) += RatePerMin;
				}
			}

			if (bIsProducing)
			{
				const TArray<FItemAmount> Ingredients = UFGRecipe::GetIngredients(World, RecipeClass);
				for (const FItemAmount& Ingredient : Ingredients)
				{
					if (!Ingredient.ItemClass || Ingredient.Amount <= 0)
					{
						continue;
					}
					const bool bIsFluid = IsFluidOrGas(Ingredient.ItemClass);
					const float Scale = bIsFluid ? 0.001f : 1.0f;
					const float RatePerMin = static_cast<float>(Ingredient.Amount) * Scale * CyclesPerMin;
					const FString Key = (bIsFluid ? TEXT("Fluid:") : TEXT("Item:")) + Ingredient.ItemClass->GetPathName();

					FindOrCreateItemMetric(Ingredient.ItemClass);
					CurrentMinConsSampleSum.FindOrAdd(Key) += RatePerMin;
				}
			}
		}

		TArray<AFGBuildableResourceExtractor*> Extractors;
		BuildableSubsystem->GetTypedBuildable<AFGBuildableResourceExtractor>(Extractors);
		for (AFGBuildableResourceExtractor* Extractor : Extractors)
		{
			if (!IsValid(Extractor))
			{
				continue;
			}

			TScriptInterface<IFGExtractableResourceInterface> Resource = Extractor->GetExtractableResource();
			if (!Resource.GetInterface())
			{
				continue;
			}

			TSubclassOf<UFGResourceDescriptor> ResourceClass = Resource->GetResourceClass();
			if (!ResourceClass)
			{
				continue;
			}

			const float NominalPerMin = Extractor->GetExtractionPerMinute();
			if (NominalPerMin <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			const bool bIsFluid = IsFluidOrGas(ResourceClass);
			const bool bIsProducing = Extractor->IsProducing();
			const bool bIsConfigured = !Extractor->IsProductionPaused();
			const FString Key = (bIsFluid ? TEXT("Fluid:") : TEXT("Item:")) + ResourceClass->GetPathName();

			FindOrCreateItemMetric(ResourceClass);
			if (bIsProducing)
			{
				float ActualRate = NominalPerMin;
				if (bIsFluid)
				{
					const float SmoothedM3PerMin = Extractor->GetFlowRateSmoothed() * 60.0f;
					if (SmoothedM3PerMin > KINDA_SMALL_NUMBER)
					{
						ActualRate = FMath::Min(SmoothedM3PerMin, NominalPerMin);
					}
				}
				CurrentMinProdSampleSum.FindOrAdd(Key) += ActualRate;
			}
			if (bIsConfigured)
			{
				CurrentMinMaxCapSampleSum.FindOrAdd(Key) += NominalPerMin;
			}
		}

		TArray<AFGBuildableGeneratorFuel*> FuelGenerators;
		BuildableSubsystem->GetTypedBuildable<AFGBuildableGeneratorFuel>(FuelGenerators);
		for (AFGBuildableGeneratorFuel* Generator : FuelGenerators)
		{
			if (!IsValid(Generator) || !Generator->IsProducing())
			{
				continue;
			}

			UFGPowerInfoComponent* PowerInfo = Generator->GetPowerInfo();
			const float ActualPowerMW = PowerInfo
				? (PowerInfo->GetBaseProduction() + PowerInfo->GetRegulatedDynamicProduction())
				: (Generator->GetPowerProductionCapacity() * FMath::Clamp(Generator->GetLoadPercentage(), 0.0f, 1.0f));

			if (ActualPowerMW <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			if (TSubclassOf<UFGItemDescriptor> FuelClass = Generator->GetCurrentFuelClass())
			{
				const float EnergyMJ = UFGItemDescriptor::GetEnergyValue(FuelClass);
				if (EnergyMJ > KINDA_SMALL_NUMBER)
				{
					const bool bIsFluid = IsFluidOrGas(FuelClass);
					const float Scale = bIsFluid ? 0.001f : 1.0f;
					const float RawUnitsPerMin = (ActualPowerMW * 60.0f) / EnergyMJ;
					const float FuelRatePerMin = RawUnitsPerMin * Scale;
					const FString Key = (bIsFluid ? TEXT("Fluid:") : TEXT("Item:")) + FuelClass->GetPathName();

					FindOrCreateItemMetric(FuelClass);
					CurrentMinConsSampleSum.FindOrAdd(Key) += FuelRatePerMin;

					if (Cast<AFGBuildableGeneratorNuclear>(Generator) && FuelClass->IsChildOf(UFGItemDescriptorNuclearFuel::StaticClass()))
					{
						TSubclassOf<UFGItemDescriptorNuclearFuel> NuclearFuelClass = FuelClass.Get();
						TSubclassOf<UFGItemDescriptor> WasteClass = UFGItemDescriptorNuclearFuel::GetSpentFuelClass(NuclearFuelClass);
						const int32 WastePerFuel = UFGItemDescriptorNuclearFuel::GetAmountWasteCreated(NuclearFuelClass);
						if (WasteClass && WastePerFuel > 0)
						{
							const bool bWasteFluid = IsFluidOrGas(WasteClass);
							const float WasteScale = bWasteFluid ? 0.001f : 1.0f;
							const FString WasteKey = (bWasteFluid ? TEXT("Fluid:") : TEXT("Item:")) + WasteClass->GetPathName();
							FindOrCreateItemMetric(WasteClass);
							CurrentMinProdSampleSum.FindOrAdd(WasteKey) += RawUnitsPerMin * static_cast<float>(WastePerFuel) * WasteScale;
						}
					}
				}
			}

			if (Generator->GetRequiresSupplementalResource())
			{
				TSubclassOf<UFGItemDescriptor> SuppClass = Generator->GetSupplementalResourceClass();
				const float SuppM3PerMin = Generator->GetSupplementalConsumptionRateCurrent() * 60.0f;
				if (SuppClass && SuppM3PerMin > KINDA_SMALL_NUMBER)
				{
					const bool bIsFluid = IsFluidOrGas(SuppClass);
					const FString Key = (bIsFluid ? TEXT("Fluid:") : TEXT("Item:")) + SuppClass->GetPathName();
					FindOrCreateItemMetric(SuppClass);
					CurrentMinConsSampleSum.FindOrAdd(Key) += SuppM3PerMin;
				}
			}
		}
	}

	float TotalProducedMW = 0.0f;
	float TotalCapacityMW = 0.0f;
	float TotalBoostMW = 0.0f;
	float TotalConsumedMW = 0.0f;
	float TotalMaxConsumptionMW = 0.0f;
	float TotalBatteryChargeMW = 0.0f;
	float TotalBatteryDischargeMW = 0.0f;

	for (TObjectIterator<UFGPowerCircuit> It; It; ++It)
	{
		UFGPowerCircuit* Circuit = *It;
		if (!IsValid(Circuit) || Circuit->IsTemplate() || Circuit->GetWorld() != World)
		{
			continue;
		}

		FPowerCircuitStats Stats;
		Circuit->GetStats(Stats);

		TotalProducedMW += FMath::Max(0.0f, Stats.PowerProduced);
		TotalCapacityMW += FMath::Max(0.0f, Stats.PowerProductionCapacity);
		TotalBoostMW += FMath::Max(0.0f, Stats.BoostProduced);
		TotalConsumedMW += FMath::Max(0.0f, Stats.PowerConsumed);
		TotalMaxConsumptionMW += FMath::Max(0.0f, Stats.MaximumPowerConsumption);

		if (Stats.BatteryPowerInput > 0.0f)
		{
			TotalBatteryChargeMW += Stats.BatteryPowerInput;
		}
		else if (Stats.BatteryPowerInput < 0.0f)
		{
			TotalBatteryDischargeMW += -Stats.BatteryPowerInput;
		}
	}

	FindOrCreatePowerMetric(TEXT("Power:Produced"), TEXT("Power Produced"));
	FindOrCreatePowerMetric(TEXT("Power:Capacity"), TEXT("Production Capacity"));
	FindOrCreatePowerMetric(TEXT("Power:Boost"), TEXT("Augmenter Boost"));
	FindOrCreatePowerMetric(TEXT("Power:BatteryOut"), TEXT("Battery Discharge"));
	FindOrCreatePowerMetric(TEXT("Power:Consumed"), TEXT("Power Consumed"));
	FindOrCreatePowerMetric(TEXT("Power:MaxCons"), TEXT("Max Consumption"));
	FindOrCreatePowerMetric(TEXT("Power:BatteryIn"), TEXT("Battery Charge"));

	CurrentMinProdSampleSum.FindOrAdd(TEXT("Power:Produced")) += TotalProducedMW;
	CurrentMinProdSampleSum.FindOrAdd(TEXT("Power:Capacity")) += TotalCapacityMW;
	CurrentMinProdSampleSum.FindOrAdd(TEXT("Power:Boost")) += TotalBoostMW;
	CurrentMinProdSampleSum.FindOrAdd(TEXT("Power:BatteryOut")) += TotalBatteryDischargeMW;

	CurrentMinConsSampleSum.FindOrAdd(TEXT("Power:Consumed")) += TotalConsumedMW;
	CurrentMinConsSampleSum.FindOrAdd(TEXT("Power:MaxCons")) += TotalMaxConsumptionMW;
	CurrentMinConsSampleSum.FindOrAdd(TEXT("Power:BatteryIn")) += TotalBatteryChargeMW;
}

void AFicsitTelemetryServerSubsystem::CommitMinuteBucket()
{
	const float SampleDivisor = static_cast<float>(FMath::Max(1, SamplesInCurrentMinute));
	TotalMinutesRecorded += 1;

	for (TPair<FString, FFicsitTelemetryStoredMetric>& Pair : Metrics)
	{
		const FString& Key = Pair.Key;
		FFicsitTelemetryStoredMetric& Metric = Pair.Value;

		const float SampledProd = CurrentMinProdSampleSum.FindRef(Key) / SampleDivisor;
		const float EventProd = CurrentMinEventProdCount.FindRef(Key);
		const float MaxCap = CurrentMinMaxCapSampleSum.FindRef(Key) / SampleDivisor;

		const float SampledCons = CurrentMinConsSampleSum.FindRef(Key) / SampleDivisor;
		const float EventCons = CurrentMinEventConsCount.FindRef(Key);
		const float SinkCons = CurrentMinSinkCount.FindRef(Key);

		Metric.Produced.CommitMinute(TotalMinutesRecorded, SampledProd + EventProd, MaxCap);
		Metric.Consumed.CommitMinute(TotalMinutesRecorded, SampledCons + EventCons, 0.0f);
		Metric.SinkConsumed.CommitMinute(TotalMinutesRecorded, SinkCons, 0.0f);
	}

	CurrentMinProdSampleSum.Reset();
	CurrentMinConsSampleSum.Reset();
	CurrentMinMaxCapSampleSum.Reset();
	CurrentMinEventProdCount.Reset();
	CurrentMinEventConsCount.Reset();
	CurrentMinSinkCount.Reset();
	SamplesInCurrentMinute = 0;
}

void AFicsitTelemetryServerSubsystem::BuildWindowResponse(
	int32 RequestId,
	EFicsitTelemetryTab Tab,
	EFicsitTelemetryTimeWindow Window,
	bool bIncludeSink,
	FFicsitTelemetryWindowHeader& OutHeader,
	TArray<FFicsitTelemetrySeriesEntry>& OutSeries) const
{
	OutSeries.Reset();

	int32 TierIndex = 0;
	int32 MaxBuckets = 60;
	int32 BucketMinutes = 1;
	ResolveWindowParams(Window, TotalMinutesRecorded, TierIndex, MaxBuckets, BucketMinutes);

	const bool bPreviewOnly = (TotalMinutesRecorded == 0 && SamplesInCurrentMinute > 0);
	const float RemainingSeconds = FMath::Max(
		0.0f,
		static_cast<float>(FicsitTelemetryConstants::SamplesPerMinute - SamplesInCurrentMinute)
			* FicsitTelemetryConstants::SampleIntervalSeconds);

	OutHeader.RequestId = RequestId;
	OutHeader.Tab = static_cast<uint8>(Tab);
	OutHeader.TimeWindow = static_cast<uint8>(Window);
	OutHeader.bIncludeSink = bIncludeSink;
	OutHeader.TotalMinutesRecorded = TotalMinutesRecorded;
	OutHeader.BucketMinutes = BucketMinutes;
	OutHeader.SecondsUntilNextBucket = RemainingSeconds;
	OutHeader.bUsingPreviewSample = bPreviewOnly;
	OutHeader.SampleCount = 0;

	const float PreviewDivisor = static_cast<float>(FMath::Max(1, SamplesInCurrentMinute));

	for (const TPair<FString, FFicsitTelemetryStoredMetric>& Pair : Metrics)
	{
		const FString& Key = Pair.Key;
		const FFicsitTelemetryStoredMetric& Metric = Pair.Value;
		if (Metric.Tab != Tab)
		{
			continue;
		}

		FString EffectiveClassPath = Metric.ClassPath;
		if (Tab == EFicsitTelemetryTab::Buildings && EffectiveClassPath.IsEmpty() && Key.StartsWith(TEXT("Building:")))
		{
			EffectiveClassPath = ResolveBuildingDescriptorPathByActorPath(Key.RightChop(9));
		}

		{
			FFicsitTelemetrySeriesEntry Entry;
			Entry.EntryId = Key;
			Entry.ClassPath = EffectiveClassPath;
			Entry.DisplayName = Metric.DisplayName;
			Entry.bIsConsumption = false;

			if (bPreviewOnly)
			{
				const float Rate = (CurrentMinProdSampleSum.FindRef(Key) / PreviewDivisor) + CurrentMinEventProdCount.FindRef(Key);
				const float Cap = CurrentMinMaxCapSampleSum.FindRef(Key) / PreviewDivisor;
				if (Rate > KINDA_SMALL_NUMBER)
				{
					Entry.Samples.Add(Rate);
					Entry.AverageRatePerMin = Rate;
					Entry.CurrentRatePerMin = Rate;
					Entry.MaxCapacityPerMin = Cap;
					const float PreviewTotal = Rate * (static_cast<float>(SamplesInCurrentMinute) / static_cast<float>(FicsitTelemetryConstants::SamplesPerMinute));
					Entry.WindowTotal = (Tab == EFicsitTelemetryTab::Power) ? (PreviewTotal / 60.0f) : PreviewTotal;
					OutHeader.SampleCount = FMath::Max(OutHeader.SampleCount, Entry.Samples.Num());
					OutSeries.Add(MoveTemp(Entry));
				}
			}
			else
			{
				float WindowTotal = 0.0f;
				float AvgRate = 0.0f;
				ExtractChannelSamples(
					Metric.Produced,
					TotalMinutesRecorded,
					TierIndex,
					MaxBuckets,
					BucketMinutes,
					Entry.Samples,
					WindowTotal,
					AvgRate);

				if (Window == EFicsitTelemetryTimeWindow::All)
				{
					WindowTotal = static_cast<float>(Metric.Produced.LifetimeTotal);
					AvgRate = TotalMinutesRecorded > 0
						? static_cast<float>(Metric.Produced.LifetimeTotal / static_cast<double>(TotalMinutesRecorded))
						: 0.0f;
				}

				const float LiveCap = SamplesInCurrentMinute > 0
					? (CurrentMinMaxCapSampleSum.FindRef(Key) / PreviewDivisor)
					: Metric.Produced.LastMaxCapacityPerMin;

				if (WindowTotal > KINDA_SMALL_NUMBER || AvgRate > KINDA_SMALL_NUMBER)
				{
					Entry.AverageRatePerMin = AvgRate;
					Entry.CurrentRatePerMin = Entry.Samples.Num() > 0 ? Entry.Samples.Last() : 0.0f;
					Entry.MaxCapacityPerMin = LiveCap;
					Entry.WindowTotal = (Tab == EFicsitTelemetryTab::Power) ? (WindowTotal / 60.0f) : WindowTotal;
					OutHeader.SampleCount = FMath::Max(OutHeader.SampleCount, Entry.Samples.Num());
					OutSeries.Add(MoveTemp(Entry));
				}
			}
		}

		if (Tab != EFicsitTelemetryTab::Kills)
		{
			FFicsitTelemetrySeriesEntry Entry;
			Entry.EntryId = Key;
			Entry.ClassPath = EffectiveClassPath;
			Entry.DisplayName = Metric.DisplayName;
			Entry.bIsConsumption = true;

			if (bPreviewOnly)
			{
				float Rate = (CurrentMinConsSampleSum.FindRef(Key) / PreviewDivisor) + CurrentMinEventConsCount.FindRef(Key);
				if (bIncludeSink && Tab == EFicsitTelemetryTab::Items)
				{
					Rate += CurrentMinSinkCount.FindRef(Key);
				}
				if (Rate > KINDA_SMALL_NUMBER)
				{
					Entry.Samples.Add(Rate);
					Entry.AverageRatePerMin = Rate;
					Entry.CurrentRatePerMin = Rate;
					const float PreviewTotal = Rate * (static_cast<float>(SamplesInCurrentMinute) / static_cast<float>(FicsitTelemetryConstants::SamplesPerMinute));
					Entry.WindowTotal = (Tab == EFicsitTelemetryTab::Power) ? (PreviewTotal / 60.0f) : PreviewTotal;
					OutHeader.SampleCount = FMath::Max(OutHeader.SampleCount, Entry.Samples.Num());
					OutSeries.Add(MoveTemp(Entry));
				}
			}
			else
			{
				float WindowTotal = 0.0f;
				float AvgRate = 0.0f;
				ExtractChannelSamples(
					Metric.Consumed,
					TotalMinutesRecorded,
					TierIndex,
					MaxBuckets,
					BucketMinutes,
					Entry.Samples,
					WindowTotal,
					AvgRate);

				if (bIncludeSink && Tab == EFicsitTelemetryTab::Items)
				{
					TArray<float> SinkSamples;
					float SinkTotal = 0.0f;
					float SinkAvg = 0.0f;
					ExtractChannelSamples(
						Metric.SinkConsumed,
						TotalMinutesRecorded,
						TierIndex,
						MaxBuckets,
						BucketMinutes,
						SinkSamples,
						SinkTotal,
						SinkAvg);

					const int32 CombinedNum = FMath::Max(Entry.Samples.Num(), SinkSamples.Num());
					if (Entry.Samples.Num() < CombinedNum)
					{
						Entry.Samples.SetNumZeroed(CombinedNum);
					}
					for (int32 i = 0; i < SinkSamples.Num(); ++i)
					{
						Entry.Samples[i] += SinkSamples[i];
					}
					WindowTotal += SinkTotal;
					AvgRate += SinkAvg;
				}

				if (Window == EFicsitTelemetryTimeWindow::All)
				{
					double Lifetime = Metric.Consumed.LifetimeTotal;
					if (bIncludeSink && Tab == EFicsitTelemetryTab::Items)
					{
						Lifetime += Metric.SinkConsumed.LifetimeTotal;
					}
					WindowTotal = static_cast<float>(Lifetime);
					AvgRate = TotalMinutesRecorded > 0
						? static_cast<float>(Lifetime / static_cast<double>(TotalMinutesRecorded))
						: 0.0f;
				}

				if (WindowTotal > KINDA_SMALL_NUMBER || AvgRate > KINDA_SMALL_NUMBER)
				{
					Entry.AverageRatePerMin = AvgRate;
					Entry.CurrentRatePerMin = Entry.Samples.Num() > 0 ? Entry.Samples.Last() : 0.0f;
					Entry.WindowTotal = (Tab == EFicsitTelemetryTab::Power) ? (WindowTotal / 60.0f) : WindowTotal;
					OutHeader.SampleCount = FMath::Max(OutHeader.SampleCount, Entry.Samples.Num());
					OutSeries.Add(MoveTemp(Entry));
				}
			}
		}
	}

	OutSeries.Sort([](const FFicsitTelemetrySeriesEntry& A, const FFicsitTelemetrySeriesEntry& B)
	{
		if (A.bIsConsumption != B.bIsConsumption)
		{
			return !A.bIsConsumption;
		}
		if (!FMath::IsNearlyEqual(A.AverageRatePerMin, B.AverageRatePerMin))
		{
			return A.AverageRatePerMin > B.AverageRatePerMin;
		}
		return A.DisplayName < B.DisplayName;
	});
}

FFicsitTelemetryStoredMetric& AFicsitTelemetryServerSubsystem::FindOrCreateItemMetric(TSubclassOf<UFGItemDescriptor> ItemClass)
{
	const bool bIsFluid = IsFluidOrGas(ItemClass);
	const FString Key = (bIsFluid ? TEXT("Fluid:") : TEXT("Item:")) + ItemClass->GetPathName();

	if (FFicsitTelemetryStoredMetric* Existing = Metrics.Find(Key))
	{
		return *Existing;
	}

	FFicsitTelemetryStoredMetric& NewMetric = Metrics.Add(Key);
	NewMetric.Tab = bIsFluid ? EFicsitTelemetryTab::Fluids : EFicsitTelemetryTab::Items;
	NewMetric.ClassPath = ItemClass->GetPathName();
	NewMetric.DisplayName = UFGItemDescriptor::GetItemName(ItemClass).ToString();
	if (NewMetric.DisplayName.IsEmpty())
	{
		NewMetric.DisplayName = CleanUnrealClassName(ItemClass->GetName());
	}
	NewMetric.Produced.EnsureAllocated();
	NewMetric.Consumed.EnsureAllocated();
	NewMetric.SinkConsumed.EnsureAllocated();
	return NewMetric;
}

void AFicsitTelemetryServerSubsystem::EnsureBuildDescriptorCachePopulated() const
{
	if (bBuildDescriptorCachePopulated)
	{
		return;
	}
	bBuildDescriptorCachePopulated = true;

	auto RegisterDescriptor = [this](TSubclassOf<UFGBuildDescriptor> BuildDesc)
	{
		if (!BuildDesc)
		{
			return;
		}
		if (TSubclassOf<AActor> BuildActorClass = UFGBuildDescriptor::GetBuildClass(BuildDesc))
		{
			const FString ActorPath = BuildActorClass->GetPathName();
			if (!BuildActorToDescriptorCache.Contains(ActorPath))
			{
				BuildActorToDescriptorCache.Add(ActorPath, BuildDesc->GetPathName());
			}
		}
	};

	if (UWorld* World = GetWorld())
	{
		if (AFGRecipeManager* RecipeManager = AFGRecipeManager::Get(World))
		{
			auto ScanRecipes = [&](const TArray<TSubclassOf<UFGRecipe>>& Recipes)
			{
				for (const TSubclassOf<UFGRecipe>& RecipeClass : Recipes)
				{
					if (!RecipeClass)
					{
						continue;
					}
					const TArray<FItemAmount> Products = UFGRecipe::GetProducts(RecipeClass);
					for (const FItemAmount& Product : Products)
					{
						if (Product.ItemClass && Product.ItemClass->IsChildOf(UFGBuildDescriptor::StaticClass()))
						{
							RegisterDescriptor(TSubclassOf<UFGBuildDescriptor>(Product.ItemClass));
						}
					}
				}
			};

			ScanRecipes(RecipeManager->GetAllRecipes());
			ScanRecipes(RecipeManager->GetAllAvailableRecipes());
		}
	}

	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Candidate = *It;
		if (!Candidate
			|| !Candidate->IsChildOf(UFGBuildDescriptor::StaticClass())
			|| Candidate->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)
			|| Candidate->GetName().StartsWith(TEXT("SKEL_"))
			|| Candidate->GetName().StartsWith(TEXT("REINST_")))
		{
			continue;
		}
		RegisterDescriptor(TSubclassOf<UFGBuildDescriptor>(Candidate));
	}
}

FString AFicsitTelemetryServerSubsystem::ResolveBuildingDescriptorPath(
	UClass* ActorClass,
	TSubclassOf<UFGItemDescriptor> ExplicitDescriptor) const
{
	const FString ActorPath = ActorClass ? ActorClass->GetPathName() : FString();

	if (ExplicitDescriptor)
	{
		const FString DescPath = ExplicitDescriptor->GetPathName();
		if (!ActorPath.IsEmpty())
		{
			BuildActorToDescriptorCache.Add(ActorPath, DescPath);
		}
		return DescPath;
	}

	if (ActorClass)
	{
		if (const AFGBuildable* BuildableCDO = Cast<AFGBuildable>(ActorClass->GetDefaultObject()))
		{
			if (TSubclassOf<UFGItemDescriptor> Desc = BuildableCDO->GetBuiltWithDescriptor())
			{
				const FString DescPath = Desc->GetPathName();
				BuildActorToDescriptorCache.Add(ActorPath, DescPath);
				return DescPath;
			}
		}
	}

	return ResolveBuildingDescriptorPathByActorPath(ActorPath);
}

FString AFicsitTelemetryServerSubsystem::ResolveBuildingDescriptorPathByActorPath(const FString& ActorClassPath) const
{
	if (ActorClassPath.IsEmpty())
	{
		return FString();
	}

	if (const FString* Cached = BuildActorToDescriptorCache.Find(ActorClassPath))
	{
		return *Cached;
	}

	EnsureBuildDescriptorCachePopulated();

	if (const FString* Cached = BuildActorToDescriptorCache.Find(ActorClassPath))
	{
		return *Cached;
	}

	// Fallback: return the actor class path so client-side icon lookup can also try resolving it.
	return ActorClassPath;
}

FFicsitTelemetryStoredMetric& AFicsitTelemetryServerSubsystem::FindOrCreateBuildingMetric(
	UClass* ActorClass,
	const FString& FallbackName,
	TSubclassOf<UFGItemDescriptor> ExplicitDescriptor)
{
	const FString Key = FString::Printf(TEXT("Building:%s"), *ActorClass->GetPathName());
	if (FFicsitTelemetryStoredMetric* Existing = Metrics.Find(Key))
	{
		if (Existing->ClassPath.IsEmpty())
		{
			Existing->ClassPath = ResolveBuildingDescriptorPath(ActorClass, ExplicitDescriptor);
		}
		return *Existing;
	}

	FFicsitTelemetryStoredMetric& NewMetric = Metrics.Add(Key);
	NewMetric.Tab = EFicsitTelemetryTab::Buildings;
	NewMetric.DisplayName = ResolveActorClassDisplayName(ActorClass, FallbackName);
	NewMetric.ClassPath = ResolveBuildingDescriptorPath(ActorClass, ExplicitDescriptor);

	NewMetric.Produced.EnsureAllocated();
	NewMetric.Consumed.EnsureAllocated();
	NewMetric.SinkConsumed.EnsureAllocated();
	return NewMetric;
}

FFicsitTelemetryStoredMetric& AFicsitTelemetryServerSubsystem::FindOrCreateCreatureMetric(TSubclassOf<AFGCreature> CreatureClass)
{
	const FString Key = FString::Printf(TEXT("Kill:%s"), *CreatureClass->GetPathName());
	if (FFicsitTelemetryStoredMetric* Existing = Metrics.Find(Key))
	{
		return *Existing;
	}

	FFicsitTelemetryStoredMetric& NewMetric = Metrics.Add(Key);
	NewMetric.Tab = EFicsitTelemetryTab::Kills;
	NewMetric.ClassPath = CreatureClass->GetPathName();
	NewMetric.DisplayName = ResolveCreatureDisplayName(CreatureClass);
	NewMetric.Produced.EnsureAllocated();
	NewMetric.Consumed.EnsureAllocated();
	NewMetric.SinkConsumed.EnsureAllocated();
	return NewMetric;
}

FFicsitTelemetryStoredMetric& AFicsitTelemetryServerSubsystem::FindOrCreatePowerMetric(const FString& Key, const FString& DisplayName)
{
	if (FFicsitTelemetryStoredMetric* Existing = Metrics.Find(Key))
	{
		return *Existing;
	}

	FFicsitTelemetryStoredMetric& NewMetric = Metrics.Add(Key);
	NewMetric.Tab = EFicsitTelemetryTab::Power;
	NewMetric.DisplayName = DisplayName;
	NewMetric.Produced.EnsureAllocated();
	NewMetric.Consumed.EnsureAllocated();
	NewMetric.SinkConsumed.EnsureAllocated();
	return NewMetric;
}

bool AFicsitTelemetryServerSubsystem::IsFluidOrGas(TSubclassOf<UFGItemDescriptor> ItemClass)
{
	if (!ItemClass)
	{
		return false;
	}
	const EResourceForm Form = UFGItemDescriptor::GetForm(ItemClass);
	return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
}

FString AFicsitTelemetryServerSubsystem::ResolveActorClassDisplayName(UClass* ActorClass, const FString& FallbackName)
{
	if (!FallbackName.IsEmpty())
	{
		return FallbackName;
	}
	if (ActorClass)
	{
		if (const AFGBuildable* BuildableCDO = Cast<AFGBuildable>(ActorClass->GetDefaultObject()))
		{
			if (!BuildableCDO->mDisplayName.IsEmpty())
			{
				return BuildableCDO->mDisplayName.ToString();
			}
			if (TSubclassOf<UFGItemDescriptor> Desc = BuildableCDO->GetBuiltWithDescriptor())
			{
				const FString DescName = UFGItemDescriptor::GetItemName(Desc).ToString();
				if (!DescName.IsEmpty())
				{
					return DescName;
				}
			}
		}
		return CleanUnrealClassName(ActorClass->GetName());
	}
	return TEXT("Building");
}

FString AFicsitTelemetryServerSubsystem::ResolveCreatureDisplayName(TSubclassOf<AFGCreature> CreatureClass)
{
	if (!CreatureClass)
	{
		return TEXT("Creature");
	}
	return CleanUnrealClassName(CreatureClass->GetName());
}
