#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "FicsitTelemetryTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "FicsitTelemetryClientSubsystem.generated.h"

class UWorld;

#if !UE_SERVER
#include "InputCoreTypes.h"
struct FKeyEvent;
class FFicsitTelemetryInputProcessor;
class SFicsitTelemetryWindow;
#endif

DECLARE_MULTICAST_DELEGATE_OneParam(
	FOnFicsitTelemetrySnapshotUpdated,
	const FFicsitTelemetryWindowSnapshot&);

DECLARE_MULTICAST_DELEGATE_OneParam(
	FOnFicsitTelemetryStatusChanged,
	const FString&);

UCLASS()
class FICSITTELEMETRY_API UFicsitTelemetryClientSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void HandleWindowHeader(const FFicsitTelemetryWindowHeader& Header);
	void HandleWindowSeriesChunk(
		int32 RequestId,
		const TArray<FFicsitTelemetrySeriesEntry>& Chunk,
		bool bIsFinal);

#if !UE_SERVER
	void ToggleWindow();
	void OpenWindow(UWorld* World);
	void CloseWindow();
	bool IsWindowOpen() const;

	void SetSelectedTab(EFicsitTelemetryTab NewTab);
	void SetSelectedWindow(EFicsitTelemetryTimeWindow NewWindow);
	void SetIncludeSink(bool bEnable);
	void RequestCurrentWindow();

	EFicsitTelemetryTab GetSelectedTab() const { return SelectedTab; }
	EFicsitTelemetryTimeWindow GetSelectedWindow() const { return SelectedWindow; }
	bool GetIncludeSink() const { return bIncludeSink; }
	const FFicsitTelemetryWindowSnapshot& GetLatestSnapshot() const { return LatestSnapshot; }
	FString GetHotkeyDisplayLabel() const;

	bool DoesKeyEventMatchHotkey(const FKeyEvent& KeyEvent) const;
	bool CanOpenWindowInCurrentWorld(UWorld*& OutWorld) const;

	FOnFicsitTelemetrySnapshotUpdated OnSnapshotUpdated;
	FOnFicsitTelemetryStatusChanged OnStatusChanged;
#endif

private:
#if !UE_SERVER
	void LoadOrCreateConfig();
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandleRequestTimeout();
	void HandleAutoRefreshTick();

	TSharedPtr<FFicsitTelemetryInputProcessor> InputProcessor;
	TSharedPtr<SFicsitTelemetryWindow> ActiveWindow;
	TWeakObjectPtr<UWorld> ActiveWorld;
	FDelegateHandle WorldCleanupHandle;

	FTimerHandle RequestTimeoutHandle;
	FTimerHandle AutoRefreshHandle;

	FKey ConfiguredKey = EKeys::F9;
	bool bRequireShift = false;
	bool bRequireCtrl = false;
	bool bRequireAlt = false;
	bool bPreviousShowMouseCursor = false;
#endif

	EFicsitTelemetryTab SelectedTab = EFicsitTelemetryTab::Items;
	EFicsitTelemetryTimeWindow SelectedWindow = EFicsitTelemetryTimeWindow::OneHour;
	bool bIncludeSink = true;

	int32 LastRequestId = 0;
	FFicsitTelemetryWindowSnapshot PendingSnapshot;
	FFicsitTelemetryWindowSnapshot LatestSnapshot;
};
