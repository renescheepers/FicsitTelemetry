#pragma once

#include "CoreMinimal.h"
#include "FGRemoteCallObject.h"
#include "FicsitTelemetryTypes.h"
#include "FicsitTelemetryRCO.generated.h"

UCLASS()
class FICSITTELEMETRY_API UFicsitTelemetryRCO : public UFGRemoteCallObject
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(Server, Reliable)
	void Server_RequestWindow(int32 RequestId, uint8 Tab, uint8 TimeWindow, bool bIncludeSink);

	UFUNCTION(Client, Reliable)
	void Client_ReceiveWindowHeader(const FFicsitTelemetryWindowHeader& Header);

	UFUNCTION(Client, Reliable)
	void Client_ReceiveWindowSeriesChunk(
		int32 RequestId,
		const TArray<FFicsitTelemetrySeriesEntry>& Chunk,
		bool bIsFinal);

private:
	// Required so UE replicates this RCO to clients.
	UPROPERTY(Replicated)
	bool bForceNetField = false;
};
