#pragma once

#if !UE_SERVER

#include "CoreMinimal.h"
#include "FicsitTelemetryTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class SEditableTextBox;
class SFicsitTelemetryGraph;
class SScrollBox;
class STextBlock;
class SVerticalBox;
class UFicsitTelemetryClientSubsystem;
class UTexture2D;

class SFicsitTelemetryWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SFicsitTelemetryWindow) {}
		SLATE_ARGUMENT(UFicsitTelemetryClientSubsystem*, Subsystem)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SFicsitTelemetryWindow() override;

	virtual bool SupportsKeyboardFocus() const override { return true; }

private:
	void HandleSnapshotUpdated(const FFicsitTelemetryWindowSnapshot& Snapshot);
	void HandleStatusChanged(const FString& StatusMessage);

	void RebuildPanels();
	void RebuildSideList(
		const TSharedPtr<SVerticalBox>& Container,
		const TArray<FFicsitTelemetrySeriesEntry>& Series,
		const TSet<FString>& SelectedIds,
		bool bIsConsumption);

	TSharedRef<SWidget> BuildSeriesCard(
		const FFicsitTelemetrySeriesEntry& Entry,
		float MaxRateInPanel,
		const FLinearColor& SeriesColor,
		bool bSelected,
		bool bIsConsumption);

	const FSlateBrush* GetOrLoadIconBrush(const FString& ClassPath);
	static FLinearColor GetColorForEntryId(const FString& EntryId);
	static FString FormatRecordedDuration(int32 TotalMinutes);
	static int32 GetSlotsForWindow(EFicsitTelemetryTimeWindow Window, int32 SampleCount);

	FSlateColor GetTabButtonColor(EFicsitTelemetryTab Tab) const;
	FSlateColor GetWindowButtonColor(EFicsitTelemetryTimeWindow Window) const;
	FSlateColor GetResetButtonColor(bool bIsConsumption) const;
	EVisibility GetSinkCheckboxVisibility() const;
	EVisibility GetRightColumnVisibility() const;
	FText GetLeftSectionTitle() const;
	FText GetRightSectionTitle() const;

	FReply OnTabClicked(EFicsitTelemetryTab Tab);
	FReply OnWindowClicked(EFicsitTelemetryTimeWindow Window);
	FReply OnRefreshClicked();
	FReply OnCloseClicked();
	FReply OnToggleEntrySelected(FString EntryId, bool bIsConsumption);
	FReply OnResetSelectionClicked(bool bIsConsumption);
	void OnSinkCheckboxChanged(ECheckBoxState NewState);
	void OnSearchTextChanged(const FText& NewText);

	TWeakObjectPtr<UFicsitTelemetryClientSubsystem> SubsystemPtr;
	FDelegateHandle SnapshotDelegateHandle;
	FDelegateHandle StatusDelegateHandle;

	FFicsitTelemetryWindowSnapshot CurrentSnapshot;
	FString SearchQuery;
	TSet<FString> SelectedProductionIds;
	TSet<FString> SelectedConsumptionIds;

	TSharedPtr<STextBlock> StatusTextBlock;
	TSharedPtr<SEditableTextBox> SearchBox;
	TSharedPtr<SFicsitTelemetryGraph> LeftGraph;
	TSharedPtr<SFicsitTelemetryGraph> RightGraph;
	TSharedPtr<SVerticalBox> LeftListBox;
	TSharedPtr<SVerticalBox> RightListBox;

	TMap<FString, TSharedPtr<FSlateBrush>> IconBrushCache;
	TArray<TStrongObjectPtr<UTexture2D>> PinnedTextures;
};

#endif
