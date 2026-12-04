#pragma once

#include "CoreMinimal.h"
#include "FicsitTelemetryTypes.generated.h"

namespace FicsitTelemetryConstants
{
	inline constexpr int32 BucketsPerTier = 60;
	inline constexpr float SampleIntervalSeconds = 5.0f;
	inline constexpr int32 SamplesPerMinute = 12;
	inline constexpr int32 SeriesChunkSize = 12;

	inline constexpr int32 TierBucketMinutes[5] = { 1, 10, 50, 250, 1000 };
}

UENUM(BlueprintType)
enum class EFicsitTelemetryTab : uint8
{
	Items = 0,
	Fluids = 1,
	Power = 2,
	Buildings = 3,
	Kills = 4
};

UENUM(BlueprintType)
enum class EFicsitTelemetryTimeWindow : uint8
{
	TenMinutes = 0,
	OneHour = 1,
	TenHours = 2,
	FiftyHours = 3,
	TwoFiftyHours = 4,
	ThousandHours = 5,
	All = 6
};

// Persisted per-channel cascading ring buffers (values are average rate/min, or avg MW for Power).
USTRUCT()
struct FFicsitTelemetryChannel
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TArray<float> Tier1m;

	UPROPERTY(SaveGame)
	TArray<float> Tier10m;

	UPROPERTY(SaveGame)
	TArray<float> Tier50m;

	UPROPERTY(SaveGame)
	TArray<float> Tier250m;

	UPROPERTY(SaveGame)
	TArray<float> Tier1000m;

	UPROPERTY(SaveGame)
	float Accum10m = 0.0f;

	UPROPERTY(SaveGame)
	float Accum50m = 0.0f;

	UPROPERTY(SaveGame)
	float Accum250m = 0.0f;

	UPROPERTY(SaveGame)
	float Accum1000m = 0.0f;

	UPROPERTY(SaveGame)
	double LifetimeTotal = 0.0;

	UPROPERTY(SaveGame)
	float LastMaxCapacityPerMin = 0.0f;

	void EnsureAllocated()
	{
		if (Tier1m.Num() != FicsitTelemetryConstants::BucketsPerTier)
		{
			Tier1m.SetNumZeroed(FicsitTelemetryConstants::BucketsPerTier);
		}
		if (Tier10m.Num() != FicsitTelemetryConstants::BucketsPerTier)
		{
			Tier10m.SetNumZeroed(FicsitTelemetryConstants::BucketsPerTier);
		}
		if (Tier50m.Num() != FicsitTelemetryConstants::BucketsPerTier)
		{
			Tier50m.SetNumZeroed(FicsitTelemetryConstants::BucketsPerTier);
		}
		if (Tier250m.Num() != FicsitTelemetryConstants::BucketsPerTier)
		{
			Tier250m.SetNumZeroed(FicsitTelemetryConstants::BucketsPerTier);
		}
		if (Tier1000m.Num() != FicsitTelemetryConstants::BucketsPerTier)
		{
			Tier1000m.SetNumZeroed(FicsitTelemetryConstants::BucketsPerTier);
		}
	}

	void CommitMinute(int32 NewTotalMinutes, float MinuteRate, float MaxCapacityPerMin)
	{
		EnsureAllocated();

		const int32 Idx1m = (NewTotalMinutes - 1) % FicsitTelemetryConstants::BucketsPerTier;
		Tier1m[Idx1m] = MinuteRate;
		LifetimeTotal += static_cast<double>(MinuteRate);
		LastMaxCapacityPerMin = MaxCapacityPerMin;

		Accum10m += MinuteRate;
		if (NewTotalMinutes % 10 == 0)
		{
			const int32 Idx10m = ((NewTotalMinutes / 10) - 1) % FicsitTelemetryConstants::BucketsPerTier;
			Tier10m[Idx10m] = Accum10m / 10.0f;
			Accum10m = 0.0f;
		}

		Accum50m += MinuteRate;
		if (NewTotalMinutes % 50 == 0)
		{
			const int32 Idx50m = ((NewTotalMinutes / 50) - 1) % FicsitTelemetryConstants::BucketsPerTier;
			Tier50m[Idx50m] = Accum50m / 50.0f;
			Accum50m = 0.0f;
		}

		Accum250m += MinuteRate;
		if (NewTotalMinutes % 250 == 0)
		{
			const int32 Idx250m = ((NewTotalMinutes / 250) - 1) % FicsitTelemetryConstants::BucketsPerTier;
			Tier250m[Idx250m] = Accum250m / 250.0f;
			Accum250m = 0.0f;
		}

		Accum1000m += MinuteRate;
		if (NewTotalMinutes % 1000 == 0)
		{
			const int32 Idx1000m = ((NewTotalMinutes / 1000) - 1) % FicsitTelemetryConstants::BucketsPerTier;
			Tier1000m[Idx1000m] = Accum1000m / 1000.0f;
			Accum1000m = 0.0f;
		}
	}

	const TArray<float>& GetTierArray(int32 TierIndex) const
	{
		switch (TierIndex)
		{
		case 0: return Tier1m;
		case 1: return Tier10m;
		case 2: return Tier50m;
		case 3: return Tier250m;
		case 4:
		default:
			return Tier1000m;
		}
	}

	float GetTierAccum(int32 TierIndex) const
	{
		switch (TierIndex)
		{
		case 1: return Accum10m;
		case 2: return Accum50m;
		case 3: return Accum250m;
		case 4: return Accum1000m;
		default: return 0.0f;
		}
	}
};

USTRUCT()
struct FFicsitTelemetryStoredMetric
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	EFicsitTelemetryTab Tab = EFicsitTelemetryTab::Items;

	UPROPERTY(SaveGame)
	FString ClassPath;

	UPROPERTY(SaveGame)
	FString DisplayName;

	UPROPERTY(SaveGame)
	FFicsitTelemetryChannel Produced;

	UPROPERTY(SaveGame)
	FFicsitTelemetryChannel Consumed;

	UPROPERTY(SaveGame)
	FFicsitTelemetryChannel SinkConsumed;
};

USTRUCT()
struct FFicsitTelemetryWindowHeader
{
	GENERATED_BODY()

	UPROPERTY()
	int32 RequestId = 0;

	UPROPERTY()
	uint8 Tab = 0;

	UPROPERTY()
	uint8 TimeWindow = 0;

	UPROPERTY()
	bool bIncludeSink = true;

	UPROPERTY()
	int32 TotalMinutesRecorded = 0;

	UPROPERTY()
	int32 BucketMinutes = 1;

	UPROPERTY()
	int32 SampleCount = 0;

	UPROPERTY()
	float SecondsUntilNextBucket = 60.0f;

	UPROPERTY()
	bool bUsingPreviewSample = false;
};

USTRUCT()
struct FFicsitTelemetrySeriesEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FString EntryId;

	UPROPERTY()
	FString ClassPath;

	UPROPERTY()
	FString DisplayName;

	UPROPERTY()
	bool bIsConsumption = false;

	UPROPERTY()
	float AverageRatePerMin = 0.0f;

	UPROPERTY()
	float CurrentRatePerMin = 0.0f;

	UPROPERTY()
	float MaxCapacityPerMin = 0.0f;

	UPROPERTY()
	float WindowTotal = 0.0f;

	UPROPERTY()
	TArray<float> Samples;
};

struct FFicsitTelemetryWindowSnapshot
{
	FFicsitTelemetryWindowHeader Header;
	TArray<FFicsitTelemetrySeriesEntry> ProductionSeries;
	TArray<FFicsitTelemetrySeriesEntry> ConsumptionSeries;
	bool bFromServer = false;
};
