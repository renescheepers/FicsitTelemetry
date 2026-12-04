#include "FicsitTelemetryRCO.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "FicsitTelemetryClientSubsystem.h"
#include "FicsitTelemetryServerSubsystem.h"
#include "Net/UnrealNetwork.h"

void UFicsitTelemetryRCO::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UFicsitTelemetryRCO, bForceNetField);
}

void UFicsitTelemetryRCO::Server_RequestWindow_Implementation(
	int32 RequestId,
	uint8 Tab,
	uint8 TimeWindow,
	bool bIncludeSink)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FFicsitTelemetryWindowHeader Header;
	Header.RequestId = RequestId;
	Header.Tab = Tab;
	Header.TimeWindow = TimeWindow;
	Header.bIncludeSink = bIncludeSink;

	TArray<FFicsitTelemetrySeriesEntry> AllSeries;
	if (AFicsitTelemetryServerSubsystem* ServerSub = AFicsitTelemetryServerSubsystem::Get(World))
	{
		const EFicsitTelemetryTab SafeTab = (Tab <= static_cast<uint8>(EFicsitTelemetryTab::Kills))
			? static_cast<EFicsitTelemetryTab>(Tab)
			: EFicsitTelemetryTab::Items;
		const EFicsitTelemetryTimeWindow SafeWindow = (TimeWindow <= static_cast<uint8>(EFicsitTelemetryTimeWindow::All))
			? static_cast<EFicsitTelemetryTimeWindow>(TimeWindow)
			: EFicsitTelemetryTimeWindow::OneHour;

		ServerSub->BuildWindowResponse(RequestId, SafeTab, SafeWindow, bIncludeSink, Header, AllSeries);
	}

	Client_ReceiveWindowHeader(Header);

	if (AllSeries.Num() == 0)
	{
		Client_ReceiveWindowSeriesChunk(RequestId, AllSeries, true);
		return;
	}

	constexpr int32 ChunkSize = FicsitTelemetryConstants::SeriesChunkSize;
	for (int32 Start = 0; Start < AllSeries.Num(); Start += ChunkSize)
	{
		const int32 Count = FMath::Min(ChunkSize, AllSeries.Num() - Start);
		TArray<FFicsitTelemetrySeriesEntry> Chunk;
		Chunk.Append(AllSeries.GetData() + Start, Count);
		const bool bIsFinal = (Start + Count >= AllSeries.Num());
		Client_ReceiveWindowSeriesChunk(RequestId, Chunk, bIsFinal);
	}
}

void UFicsitTelemetryRCO::Client_ReceiveWindowHeader_Implementation(const FFicsitTelemetryWindowHeader& Header)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (UFicsitTelemetryClientSubsystem* ClientSub = GI->GetSubsystem<UFicsitTelemetryClientSubsystem>())
		{
			ClientSub->HandleWindowHeader(Header);
		}
	}
}

void UFicsitTelemetryRCO::Client_ReceiveWindowSeriesChunk_Implementation(
	int32 RequestId,
	const TArray<FFicsitTelemetrySeriesEntry>& Chunk,
	bool bIsFinal)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UGameInstance* GI = World->GetGameInstance())
	{
		if (UFicsitTelemetryClientSubsystem* ClientSub = GI->GetSubsystem<UFicsitTelemetryClientSubsystem>())
		{
			ClientSub->HandleWindowSeriesChunk(RequestId, Chunk, bIsFinal);
		}
	}
}
