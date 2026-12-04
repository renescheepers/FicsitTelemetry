#include "FicsitTelemetryClientSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "FicsitTelemetryModule.h"
#include "FicsitTelemetryRCO.h"
#include "Registry/RemoteCallObjectRegistry.h"

#if !UE_SERVER
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "FGPlayerController.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Input/Events.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ModLoading/PluginModuleLoader.h"
#include "SFicsitTelemetryWindow.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TimerManager.h"
#include "UI/FGGameUI.h"
#endif

#if !UE_SERVER
class FFicsitTelemetryInputProcessor : public IInputProcessor
{
public:
	explicit FFicsitTelemetryInputProcessor(UFicsitTelemetryClientSubsystem* InOwner)
		: Owner(InOwner)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (InKeyEvent.IsRepeat())
		{
			return false;
		}

		UFicsitTelemetryClientSubsystem* Sub = Owner.Get();
		if (!Sub)
		{
			return false;
		}

		if (Sub->IsWindowOpen())
		{
			if (InKeyEvent.GetKey() == EKeys::Escape || Sub->DoesKeyEventMatchHotkey(InKeyEvent))
			{
				Sub->CloseWindow();
				return true;
			}
			return false;
		}

		if (!Sub->DoesKeyEventMatchHotkey(InKeyEvent))
		{
			return false;
		}

		// Do not steal keystrokes while typing in chat or any editable text box.
		if (TSharedPtr<SWidget> FocusedWidget = SlateApp.GetKeyboardFocusedWidget())
		{
			const FName WidgetType = FocusedWidget->GetType();
			if (WidgetType == TEXT("SEditableText")
				|| WidgetType == TEXT("SEditableTextBox")
				|| WidgetType == TEXT("SMultiLineEditableText")
				|| WidgetType == TEXT("SMultiLineEditableTextBox"))
			{
				return false;
			}
		}

		UWorld* World = nullptr;
		if (Sub->CanOpenWindowInCurrentWorld(World))
		{
			Sub->OpenWindow(World);
			return true;
		}
		return false;
	}

private:
	TWeakObjectPtr<UFicsitTelemetryClientSubsystem> Owner;
};
#endif

void UFicsitTelemetryClientSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<URemoteCallObjectRegistry>();
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URemoteCallObjectRegistry* RCORegistry = GI->GetSubsystem<URemoteCallObjectRegistry>())
		{
			RCORegistry->RegisterRemoteCallObject(UFicsitTelemetryRCO::StaticClass());
		}
	}

#if !UE_SERVER
	if (!IsRunningDedicatedServer())
	{
		LoadOrCreateConfig();
		WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(
			this, &UFicsitTelemetryClientSubsystem::HandleWorldCleanup);

		if (FSlateApplication::IsInitialized())
		{
			InputProcessor = MakeShared<FFicsitTelemetryInputProcessor>(this);
			FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0);
		}
	}
#endif
}

void UFicsitTelemetryClientSubsystem::Deinitialize()
{
#if !UE_SERVER
	CloseWindow();

	if (WorldCleanupHandle.IsValid())
	{
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		WorldCleanupHandle.Reset();
	}

	if (InputProcessor.IsValid())
	{
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
		}
		InputProcessor.Reset();
	}
#endif

	Super::Deinitialize();
}

void UFicsitTelemetryClientSubsystem::HandleWindowHeader(const FFicsitTelemetryWindowHeader& Header)
{
	if (Header.RequestId != LastRequestId)
	{
		return;
	}

	PendingSnapshot = FFicsitTelemetryWindowSnapshot{};
	PendingSnapshot.Header = Header;
	PendingSnapshot.bFromServer = true;
}

void UFicsitTelemetryClientSubsystem::HandleWindowSeriesChunk(
	int32 RequestId,
	const TArray<FFicsitTelemetrySeriesEntry>& Chunk,
	bool bIsFinal)
{
	if (RequestId != LastRequestId)
	{
		return;
	}

	for (const FFicsitTelemetrySeriesEntry& Entry : Chunk)
	{
		if (Entry.bIsConsumption)
		{
			PendingSnapshot.ConsumptionSeries.Add(Entry);
		}
		else
		{
			PendingSnapshot.ProductionSeries.Add(Entry);
		}
	}

	if (!bIsFinal)
	{
		return;
	}

#if !UE_SERVER
	if (UWorld* World = ActiveWorld.Get())
	{
		World->GetTimerManager().ClearTimer(RequestTimeoutHandle);
	}
#endif

	LatestSnapshot = MoveTemp(PendingSnapshot);
	PendingSnapshot = FFicsitTelemetryWindowSnapshot{};

#if !UE_SERVER
	OnSnapshotUpdated.Broadcast(LatestSnapshot);
#endif
}

#if !UE_SERVER
void UFicsitTelemetryClientSubsystem::LoadOrCreateConfig()
{
	const FString ConfigDir = FPaths::ProjectSavedDir() / TEXT("Config");
	const FString ConfigPath = ConfigDir / TEXT("FicsitTelemetry.json");

	FString FileText;
	if (FFileHelper::LoadFileToString(FileText, *ConfigPath))
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(FileText);
		if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid())
		{
			FString KeyName;
			if (Root->TryGetStringField(TEXT("Hotkey"), KeyName) && !KeyName.IsEmpty())
			{
				const FKey ParsedKey(*KeyName);
				if (ParsedKey.IsValid())
				{
					ConfiguredKey = ParsedKey;
				}
			}
			Root->TryGetBoolField(TEXT("RequireShift"), bRequireShift);
			Root->TryGetBoolField(TEXT("RequireCtrl"), bRequireCtrl);
			Root->TryGetBoolField(TEXT("RequireAlt"), bRequireAlt);
			Root->TryGetBoolField(TEXT("IncludeSinkByDefault"), bIncludeSink);
			return;
		}
	}

	TSharedRef<FJsonObject> DefaultObj = MakeShared<FJsonObject>();
	DefaultObj->SetStringField(TEXT("Hotkey"), ConfiguredKey.GetFName().ToString());
	DefaultObj->SetBoolField(TEXT("RequireShift"), bRequireShift);
	DefaultObj->SetBoolField(TEXT("RequireCtrl"), bRequireCtrl);
	DefaultObj->SetBoolField(TEXT("RequireAlt"), bRequireAlt);
	DefaultObj->SetBoolField(TEXT("IncludeSinkByDefault"), bIncludeSink);

	FString OutputText;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputText);
	if (FJsonSerializer::Serialize(DefaultObj, Writer))
	{
		IFileManager::Get().MakeDirectory(*ConfigDir, true);
		FFileHelper::SaveStringToFile(OutputText, *ConfigPath);
	}
}

bool UFicsitTelemetryClientSubsystem::DoesKeyEventMatchHotkey(const FKeyEvent& KeyEvent) const
{
	return KeyEvent.GetKey() == ConfiguredKey
		&& KeyEvent.IsShiftDown() == bRequireShift
		&& KeyEvent.IsControlDown() == bRequireCtrl
		&& KeyEvent.IsAltDown() == bRequireAlt;
}

FString UFicsitTelemetryClientSubsystem::GetHotkeyDisplayLabel() const
{
	FString Label;
	if (bRequireCtrl) { Label += TEXT("Ctrl+"); }
	if (bRequireAlt) { Label += TEXT("Alt+"); }
	if (bRequireShift) { Label += TEXT("Shift+"); }
	Label += ConfiguredKey.GetDisplayName().ToString();
	return Label;
}

bool UFicsitTelemetryClientSubsystem::CanOpenWindowInCurrentWorld(UWorld*& OutWorld) const
{
	OutWorld = nullptr;
	UGameInstance* GI = GetGameInstance();
	if (!GI)
	{
		return false;
	}

	UWorld* World = GI->GetWorld();
	if (!World || !World->GetGameViewport() || FPluginModuleLoader::IsMainMenuWorld(World))
	{
		return false;
	}

	AFGPlayerController* PC = Cast<AFGPlayerController>(World->GetFirstPlayerController());
	if (!PC || !PC->IsLocalController())
	{
		return false;
	}

	if (UFGGameUI* GameUI = PC->GetGameUI())
	{
		if (GameUI->IsPauseMenuOpen())
		{
			return false;
		}
	}

	OutWorld = World;
	return true;
}

void UFicsitTelemetryClientSubsystem::ToggleWindow()
{
	if (IsWindowOpen())
	{
		CloseWindow();
		return;
	}

	UWorld* World = nullptr;
	if (CanOpenWindowInCurrentWorld(World))
	{
		OpenWindow(World);
	}
}

void UFicsitTelemetryClientSubsystem::OpenWindow(UWorld* World)
{
	if (!World || !World->GetGameViewport())
	{
		return;
	}

	CloseWindow();

	ActiveWorld = World;
	ActiveWindow = SNew(SFicsitTelemetryWindow)
		.Subsystem(this);

	World->GetGameViewport()->AddViewportWidgetContent(ActiveWindow.ToSharedRef(), 120);

	if (AFGPlayerController* PC = Cast<AFGPlayerController>(World->GetFirstPlayerController()))
	{
		bPreviousShowMouseCursor = PC->bShowMouseCursor;
		PC->bShowMouseCursor = true;

		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(ActiveWindow);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
	}

	World->GetTimerManager().SetTimer(
		AutoRefreshHandle,
		this,
		&UFicsitTelemetryClientSubsystem::HandleAutoRefreshTick,
		60.0f,
		true);

	RequestCurrentWindow();
}

void UFicsitTelemetryClientSubsystem::CloseWindow()
{
	if (UWorld* World = ActiveWorld.Get())
	{
		World->GetTimerManager().ClearTimer(RequestTimeoutHandle);
		World->GetTimerManager().ClearTimer(AutoRefreshHandle);

		if (ActiveWindow.IsValid() && World->GetGameViewport())
		{
			World->GetGameViewport()->RemoveViewportWidgetContent(ActiveWindow.ToSharedRef());
		}

		if (AFGPlayerController* PC = Cast<AFGPlayerController>(World->GetFirstPlayerController()))
		{
			PC->bShowMouseCursor = bPreviousShowMouseCursor;
			if (!bPreviousShowMouseCursor)
			{
				FInputModeGameOnly GameOnly;
				PC->SetInputMode(GameOnly);
			}
		}
	}

	ActiveWindow.Reset();
	ActiveWorld.Reset();
}

bool UFicsitTelemetryClientSubsystem::IsWindowOpen() const
{
	return ActiveWindow.IsValid();
}

void UFicsitTelemetryClientSubsystem::SetSelectedTab(EFicsitTelemetryTab NewTab)
{
	if (SelectedTab != NewTab)
	{
		SelectedTab = NewTab;
		RequestCurrentWindow();
	}
}

void UFicsitTelemetryClientSubsystem::SetSelectedWindow(EFicsitTelemetryTimeWindow NewWindow)
{
	if (SelectedWindow != NewWindow)
	{
		SelectedWindow = NewWindow;
		RequestCurrentWindow();
	}
}

void UFicsitTelemetryClientSubsystem::SetIncludeSink(bool bEnable)
{
	if (bIncludeSink != bEnable)
	{
		bIncludeSink = bEnable;
		if (SelectedTab == EFicsitTelemetryTab::Items)
		{
			RequestCurrentWindow();
		}
	}
}

void UFicsitTelemetryClientSubsystem::RequestCurrentWindow()
{
	UWorld* World = ActiveWorld.Get();
	if (!World)
	{
		return;
	}

	const int32 RequestId = ++LastRequestId;
	OnStatusChanged.Broadcast(TEXT("Loading telemetry from server..."));

	if (AFGPlayerController* PC = Cast<AFGPlayerController>(World->GetFirstPlayerController()))
	{
		if (UFicsitTelemetryRCO* RCO = PC->GetRemoteCallObjectOfClass<UFicsitTelemetryRCO>())
		{
			World->GetTimerManager().SetTimer(
				RequestTimeoutHandle,
				this,
				&UFicsitTelemetryClientSubsystem::HandleRequestTimeout,
				3.5f,
				false);

			RCO->Server_RequestWindow(
				RequestId,
				static_cast<uint8>(SelectedTab),
				static_cast<uint8>(SelectedWindow),
				bIncludeSink);
			return;
		}
	}

	OnStatusChanged.Broadcast(TEXT("Server mod not detected — install FICSIT Telemetry on the server."));
}

void UFicsitTelemetryClientSubsystem::HandleRequestTimeout()
{
	OnStatusChanged.Broadcast(TEXT("No response from server — ensure FICSIT Telemetry is installed on the server."));
}

void UFicsitTelemetryClientSubsystem::HandleAutoRefreshTick()
{
	if (IsWindowOpen())
	{
		RequestCurrentWindow();
	}
}

void UFicsitTelemetryClientSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (ActiveWorld.Get() == World)
	{
		CloseWindow();
	}
}
#endif
