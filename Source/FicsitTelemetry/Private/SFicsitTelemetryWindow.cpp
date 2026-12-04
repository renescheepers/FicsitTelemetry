#if !UE_SERVER

#include "SFicsitTelemetryWindow.h"

#include "Engine/Texture2D.h"
#include "FicsitTelemetryClientSubsystem.h"
#include "GameFramework/Actor.h"
#include "Resources/FGBuildDescriptor.h"
#include "Resources/FGItemDescriptor.h"
#include "SFicsitTelemetryGraph.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor ColorBackdrop = FLinearColor::FromSRGBColor(FColor(0, 0, 0, 150));
	const FLinearColor ColorWindowBorder = FLinearColor::FromSRGBColor(FColor(92, 92, 96, 255));
	const FLinearColor ColorWindowBg = FLinearColor::FromSRGBColor(FColor(34, 34, 36, 250));
	const FLinearColor ColorHeaderBg = FLinearColor::FromSRGBColor(FColor(52, 52, 56, 255));
	const FLinearColor ColorSectionBg = FLinearColor::FromSRGBColor(FColor(44, 44, 48, 255));
	const FLinearColor ColorButtonNeutral = FLinearColor::FromSRGBColor(FColor(72, 72, 76, 255));
	const FLinearColor ColorCardBg = FLinearColor::FromSRGBColor(FColor(46, 46, 50, 255));
	const FLinearColor ColorCardSelectedBg = FLinearColor::FromSRGBColor(FColor(68, 56, 44, 255));
	const FLinearColor ColorBarTrack = FLinearColor::FromSRGBColor(FColor(24, 24, 26, 255));
	const FLinearColor ColorAccentOrange = FLinearColor::FromSRGBColor(FColor(229, 147, 68, 255));
	const FLinearColor ColorDangerRed = FLinearColor::FromSRGBColor(FColor(186, 62, 56, 255));
	const FLinearColor ColorTextPrimary = FLinearColor::FromSRGBColor(FColor(238, 238, 240, 255));
	const FLinearColor ColorTextMuted = FLinearColor::FromSRGBColor(FColor(178, 178, 184, 255));

	const FButtonStyle& GetFlatButtonStyle()
	{
		static FButtonStyle Style = []()
		{
			FButtonStyle S = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			S.Normal = *White;
			S.Normal.TintColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
			S.Hovered = *White;
			S.Hovered.TintColor = FLinearColor(1.16f, 1.16f, 1.16f, 1.0f);
			S.Pressed = *White;
			S.Pressed.TintColor = FLinearColor(0.86f, 0.86f, 0.86f, 1.0f);
			S.NormalPadding = FMargin(0.0f);
			S.PressedPadding = FMargin(0.0f);
			return S;
		}();
		return Style;
	}

	const FEditableTextBoxStyle& GetSearchBoxStyle()
	{
		static FEditableTextBoxStyle Style = []()
		{
			FEditableTextBoxStyle S = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			S.BackgroundImageNormal = *White;
			S.BackgroundImageNormal.TintColor = FLinearColor::FromSRGBColor(FColor(62, 62, 66, 255));
			S.BackgroundImageHovered = *White;
			S.BackgroundImageHovered.TintColor = FLinearColor::FromSRGBColor(FColor(74, 74, 78, 255));
			S.BackgroundImageFocused = *White;
			S.BackgroundImageFocused.TintColor = FLinearColor::FromSRGBColor(FColor(52, 52, 56, 255));
			S.BackgroundImageReadOnly = *White;
			S.BackgroundImageReadOnly.TintColor = FLinearColor::FromSRGBColor(FColor(62, 62, 66, 255));
			S.ForegroundColor = ColorTextPrimary;
			S.FocusedForegroundColor = FLinearColor::White;
			S.Padding = FMargin(8.0f, 4.0f);
			return S;
		}();
		return Style;
	}
}

void SFicsitTelemetryWindow::Construct(const FArguments& InArgs)
{
	SubsystemPtr = InArgs._Subsystem;

	if (UFicsitTelemetryClientSubsystem* Sub = SubsystemPtr.Get())
	{
		SnapshotDelegateHandle = Sub->OnSnapshotUpdated.AddSP(
			this, &SFicsitTelemetryWindow::HandleSnapshotUpdated);
		StatusDelegateHandle = Sub->OnStatusChanged.AddSP(
			this, &SFicsitTelemetryWindow::HandleStatusChanged);
		CurrentSnapshot = Sub->GetLatestSnapshot();
	}

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	const FSlateFontInfo TabFont = FCoreStyle::GetDefaultFontStyle("Bold", 10);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);

	const FString HotkeyHint = SubsystemPtr.IsValid()
		? FString::Printf(TEXT("  [%s / Esc]"), *SubsystemPtr->GetHotkeyDisplayLabel())
		: TEXT("  [F9 / Esc]");

	auto MakeTabButton = [&](const FString& Label, EFicsitTelemetryTab Tab) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&GetFlatButtonStyle())
			.ButtonColorAndOpacity(this, &SFicsitTelemetryWindow::GetTabButtonColor, Tab)
			.ContentPadding(FMargin(16.0f, 7.0f))
			.OnClicked(this, &SFicsitTelemetryWindow::OnTabClicked, Tab)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(TabFont)
				.ColorAndOpacity(ColorTextPrimary)
			];
	};

	auto MakeWindowButton = [&](const FString& Label, EFicsitTelemetryTimeWindow Window) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&GetFlatButtonStyle())
			.ButtonColorAndOpacity(this, &SFicsitTelemetryWindow::GetWindowButtonColor, Window)
			.ContentPadding(FMargin(10.0f, 5.0f))
			.OnClicked(this, &SFicsitTelemetryWindow::OnWindowClicked, Window)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(TabFont)
				.Justification(ETextJustify::Center)
				.ColorAndOpacity(ColorTextPrimary)
			];
	};

	const bool bInitialSink = SubsystemPtr.IsValid() ? SubsystemPtr->GetIncludeSink() : true;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(ColorBackdrop)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Padding(FMargin(28.0f))
		[
			SNew(SBox)
			.WidthOverride(1380.0f)
			.HeightOverride(860.0f)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(ColorWindowBorder)
				.Padding(FMargin(1.5f))
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(ColorWindowBg)
					.Padding(FMargin(0.0f))
					[
						SNew(SVerticalBox)

						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(SBorder)
							.BorderImage(WhiteBrush)
							.BorderBackgroundColor(ColorHeaderBg)
							.Padding(FMargin(14.0f, 9.0f))
							[
								SNew(SHorizontalBox)

								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("FICSIT TELEMETRY")))
									.Font(TitleFont)
									.ColorAndOpacity(ColorAccentOrange)
								]

								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								[
									SNew(STextBlock)
									.Text(FText::FromString(HotkeyHint))
									.Font(SmallFont)
									.ColorAndOpacity(ColorTextMuted)
								]

								+ SHorizontalBox::Slot()
								.FillWidth(1.0f)
								.VAlign(VAlign_Center)
								.Padding(FMargin(18.0f, 0.0f))
								[
									SAssignNew(StatusTextBlock, STextBlock)
									.Text(FText::FromString(TEXT("Loading telemetry from server...")))
									.Font(SmallFont)
									.ColorAndOpacity(ColorTextMuted)
								]

								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								.Padding(FMargin(0.0f, 0.0f, 12.0f, 0.0f))
								[
									SNew(SCheckBox)
									.Visibility(this, &SFicsitTelemetryWindow::GetSinkCheckboxVisibility)
									.IsChecked(bInitialSink ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
									.OnCheckStateChanged(this, &SFicsitTelemetryWindow::OnSinkCheckboxChanged)
									[
										SNew(STextBlock)
										.Text(FText::FromString(TEXT("Include AWESOME Sink")))
										.Font(SmallFont)
										.ColorAndOpacity(ColorTextPrimary)
									]
								]

								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								.Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))
								[
									SNew(SBox)
									.WidthOverride(200.0f)
									[
										SAssignNew(SearchBox, SEditableTextBox)
										.Style(&GetSearchBoxStyle())
										.HintText(FText::FromString(TEXT("Filter items...")))
										.OnTextChanged(this, &SFicsitTelemetryWindow::OnSearchTextChanged)
									]
								]

								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								.Padding(FMargin(0.0f, 0.0f, 6.0f, 0.0f))
								[
									SNew(SButton)
									.ButtonStyle(&GetFlatButtonStyle())
									.ButtonColorAndOpacity(ColorButtonNeutral)
									.ContentPadding(FMargin(10.0f, 5.0f))
									.OnClicked(this, &SFicsitTelemetryWindow::OnRefreshClicked)
									[
										SNew(STextBlock)
										.Text(FText::FromString(TEXT("Refresh")))
										.Font(SmallFont)
										.ColorAndOpacity(ColorTextPrimary)
									]
								]

								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								[
									SNew(SButton)
									.ButtonStyle(&GetFlatButtonStyle())
									.ButtonColorAndOpacity(ColorDangerRed)
									.ContentPadding(FMargin(10.0f, 5.0f))
									.OnClicked(this, &SFicsitTelemetryWindow::OnCloseClicked)
									[
										SNew(STextBlock)
										.Text(FText::FromString(TEXT("X")))
										.Font(TabFont)
										.ColorAndOpacity(FLinearColor::White)
									]
								]
							]
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(12.0f, 10.0f, 12.0f, 4.0f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 4.0f, 0.0f))
							[ MakeTabButton(TEXT("Items"), EFicsitTelemetryTab::Items) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 4.0f, 0.0f))
							[ MakeTabButton(TEXT("Fluids"), EFicsitTelemetryTab::Fluids) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 4.0f, 0.0f))
							[ MakeTabButton(TEXT("Power"), EFicsitTelemetryTab::Power) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.0f, 0.0f, 4.0f, 0.0f))
							[ MakeTabButton(TEXT("Buildings"), EFicsitTelemetryTab::Buildings) ]
							+ SHorizontalBox::Slot().AutoWidth()
							[ MakeTabButton(TEXT("Kills"), EFicsitTelemetryTab::Kills) ]
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(12.0f, 4.0f, 12.0f, 10.0f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(0.0f, 0.0f, 3.0f, 0.0f))
							[ MakeWindowButton(TEXT("10m"), EFicsitTelemetryTimeWindow::TenMinutes) ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(0.0f, 0.0f, 3.0f, 0.0f))
							[ MakeWindowButton(TEXT("1h"), EFicsitTelemetryTimeWindow::OneHour) ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(0.0f, 0.0f, 3.0f, 0.0f))
							[ MakeWindowButton(TEXT("10h"), EFicsitTelemetryTimeWindow::TenHours) ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(0.0f, 0.0f, 3.0f, 0.0f))
							[ MakeWindowButton(TEXT("50h"), EFicsitTelemetryTimeWindow::FiftyHours) ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(0.0f, 0.0f, 3.0f, 0.0f))
							[ MakeWindowButton(TEXT("250h"), EFicsitTelemetryTimeWindow::TwoFiftyHours) ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(FMargin(0.0f, 0.0f, 3.0f, 0.0f))
							[ MakeWindowButton(TEXT("1000h"), EFicsitTelemetryTimeWindow::ThousandHours) ]
							+ SHorizontalBox::Slot().FillWidth(1.0f)
							[ MakeWindowButton(TEXT("All"), EFicsitTelemetryTimeWindow::All) ]
						]

						+ SVerticalBox::Slot()
						.FillHeight(1.0f)
						.Padding(FMargin(12.0f, 0.0f, 12.0f, 12.0f))
						[
							SNew(SHorizontalBox)

							+ SHorizontalBox::Slot()
							.FillWidth(1.0f)
							.Padding(FMargin(0.0f, 0.0f, 6.0f, 0.0f))
							[
								SNew(SBorder)
								.BorderImage(WhiteBrush)
								.BorderBackgroundColor(ColorSectionBg)
								.Padding(FMargin(8.0f))
								[
									SNew(SVerticalBox)

									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(FMargin(0.0f, 0.0f, 0.0f, 6.0f))
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot()
										.FillWidth(1.0f)
										.VAlign(VAlign_Center)
										[
											SNew(STextBlock)
											.Text(this, &SFicsitTelemetryWindow::GetLeftSectionTitle)
											.Font(TabFont)
											.ColorAndOpacity(ColorTextPrimary)
										]
										+ SHorizontalBox::Slot()
										.AutoWidth()
										[
											SNew(SButton)
											.ButtonStyle(&GetFlatButtonStyle())
											.ButtonColorAndOpacity(this, &SFicsitTelemetryWindow::GetResetButtonColor, false)
											.ContentPadding(FMargin(8.0f, 3.0f))
											.ToolTipText(FText::FromString(TEXT("Clear graph item filter")))
											.OnClicked(this, &SFicsitTelemetryWindow::OnResetSelectionClicked, false)
											[
												SNew(STextBlock)
												.Text(FText::FromString(TEXT("Show All")))
												.Font(SmallFont)
												.ColorAndOpacity(ColorTextPrimary)
											]
										]
									]

									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(FMargin(0.0f, 0.0f, 0.0f, 8.0f))
									[
										SNew(SBox)
										.HeightOverride(255.0f)
										[
											SAssignNew(LeftGraph, SFicsitTelemetryGraph)
										]
									]

									+ SVerticalBox::Slot()
									.FillHeight(1.0f)
									[
										SNew(SScrollBox)
										+ SScrollBox::Slot()
										[
											SAssignNew(LeftListBox, SVerticalBox)
										]
									]
								]
							]

							+ SHorizontalBox::Slot()
							.FillWidth(1.0f)
							.Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
							[
								SNew(SBorder)
								.Visibility(this, &SFicsitTelemetryWindow::GetRightColumnVisibility)
								.BorderImage(WhiteBrush)
								.BorderBackgroundColor(ColorSectionBg)
								.Padding(FMargin(8.0f))
								[
									SNew(SVerticalBox)

									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(FMargin(0.0f, 0.0f, 0.0f, 6.0f))
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot()
										.FillWidth(1.0f)
										.VAlign(VAlign_Center)
										[
											SNew(STextBlock)
											.Text(this, &SFicsitTelemetryWindow::GetRightSectionTitle)
											.Font(TabFont)
											.ColorAndOpacity(ColorTextPrimary)
										]
										+ SHorizontalBox::Slot()
										.AutoWidth()
										[
											SNew(SButton)
											.ButtonStyle(&GetFlatButtonStyle())
											.ButtonColorAndOpacity(this, &SFicsitTelemetryWindow::GetResetButtonColor, true)
											.ContentPadding(FMargin(8.0f, 3.0f))
											.ToolTipText(FText::FromString(TEXT("Clear graph item filter")))
											.OnClicked(this, &SFicsitTelemetryWindow::OnResetSelectionClicked, true)
											[
												SNew(STextBlock)
												.Text(FText::FromString(TEXT("Show All")))
												.Font(SmallFont)
												.ColorAndOpacity(ColorTextPrimary)
											]
										]
									]

									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(FMargin(0.0f, 0.0f, 0.0f, 8.0f))
									[
										SNew(SBox)
										.HeightOverride(255.0f)
										[
											SAssignNew(RightGraph, SFicsitTelemetryGraph)
										]
									]

									+ SVerticalBox::Slot()
									.FillHeight(1.0f)
									[
										SNew(SScrollBox)
										+ SScrollBox::Slot()
										[
											SAssignNew(RightListBox, SVerticalBox)
										]
									]
								]
							]
						]
					]
				]
			]
		]
	];

	if (CurrentSnapshot.bFromServer)
	{
		RebuildPanels();
	}
}

SFicsitTelemetryWindow::~SFicsitTelemetryWindow()
{
	if (UFicsitTelemetryClientSubsystem* Sub = SubsystemPtr.Get())
	{
		if (SnapshotDelegateHandle.IsValid())
		{
			Sub->OnSnapshotUpdated.Remove(SnapshotDelegateHandle);
		}
		if (StatusDelegateHandle.IsValid())
		{
			Sub->OnStatusChanged.Remove(StatusDelegateHandle);
		}
	}
}

void SFicsitTelemetryWindow::HandleSnapshotUpdated(const FFicsitTelemetryWindowSnapshot& Snapshot)
{
	CurrentSnapshot = Snapshot;

	if (StatusTextBlock.IsValid())
	{
		const FFicsitTelemetryWindowHeader& H = CurrentSnapshot.Header;
		if (H.bUsingPreviewSample)
		{
			StatusTextBlock->SetText(FText::FromString(FString::Printf(
				TEXT("Live preview (collecting first minute — %ds remaining)"),
				FMath::CeilToInt(H.SecondsUntilNextBucket))));
		}
		else
		{
			StatusTextBlock->SetText(FText::FromString(FString::Printf(
				TEXT("Recorded: %s  ·  Bucket: %dm  ·  Next commit in %ds"),
				*FormatRecordedDuration(H.TotalMinutesRecorded),
				H.BucketMinutes,
				FMath::CeilToInt(H.SecondsUntilNextBucket))));
		}
	}

	RebuildPanels();
}

void SFicsitTelemetryWindow::HandleStatusChanged(const FString& StatusMessage)
{
	if (StatusTextBlock.IsValid())
	{
		StatusTextBlock->SetText(FText::FromString(StatusMessage));
	}
}

void SFicsitTelemetryWindow::RebuildPanels()
{
	const EFicsitTelemetryTab Tab = static_cast<EFicsitTelemetryTab>(CurrentSnapshot.Header.Tab);
	const EFicsitTelemetryTimeWindow Window = static_cast<EFicsitTelemetryTimeWindow>(CurrentSnapshot.Header.TimeWindow);
	const int32 BucketMins = FMath::Max(1, CurrentSnapshot.Header.BucketMinutes);
	const int32 Slots = GetSlotsForWindow(Window, CurrentSnapshot.Header.SampleCount);

	const FString TrimmedQuery = SearchQuery.TrimStartAndEnd();
	auto FilterList = [&TrimmedQuery](const TArray<FFicsitTelemetrySeriesEntry>& In) -> TArray<FFicsitTelemetrySeriesEntry>
	{
		if (TrimmedQuery.IsEmpty())
		{
			return In;
		}
		TArray<FFicsitTelemetrySeriesEntry> Out;
		for (const FFicsitTelemetrySeriesEntry& E : In)
		{
			if (E.DisplayName.Contains(TrimmedQuery, ESearchCase::IgnoreCase))
			{
				Out.Add(E);
			}
		}
		return Out;
	};

	const TArray<FFicsitTelemetrySeriesEntry> FilteredProd = FilterList(CurrentSnapshot.ProductionSeries);
	const TArray<FFicsitTelemetrySeriesEntry> FilteredCons = FilterList(CurrentSnapshot.ConsumptionSeries);

	auto BuildGraphData = [](const TArray<FFicsitTelemetrySeriesEntry>& Entries) -> TArray<FFicsitTelemetryGraphSeries>
	{
		TArray<FFicsitTelemetryGraphSeries> Out;
		Out.Reserve(Entries.Num());
		for (const FFicsitTelemetrySeriesEntry& E : Entries)
		{
			FFicsitTelemetryGraphSeries GS;
			GS.EntryId = E.EntryId;
			GS.DisplayName = E.DisplayName;
			GS.Color = GetColorForEntryId(E.EntryId);
			GS.Samples = E.Samples;
			Out.Add(MoveTemp(GS));
		}
		return Out;
	};

	if (LeftGraph.IsValid())
	{
		LeftGraph->SetGraphData(BuildGraphData(FilteredProd), BucketMins, Slots, Tab);
		LeftGraph->SetSelectedIds(SelectedProductionIds);
	}
	if (RightGraph.IsValid())
	{
		RightGraph->SetGraphData(BuildGraphData(FilteredCons), BucketMins, Slots, Tab);
		RightGraph->SetSelectedIds(SelectedConsumptionIds);
	}

	RebuildSideList(LeftListBox, FilteredProd, SelectedProductionIds, false);
	RebuildSideList(RightListBox, FilteredCons, SelectedConsumptionIds, true);
}

void SFicsitTelemetryWindow::RebuildSideList(
	const TSharedPtr<SVerticalBox>& Container,
	const TArray<FFicsitTelemetrySeriesEntry>& Series,
	const TSet<FString>& SelectedIds,
	bool bIsConsumption)
{
	if (!Container.IsValid())
	{
		return;
	}

	Container->ClearChildren();

	if (Series.Num() == 0)
	{
		Container->AddSlot()
			.AutoHeight()
			.Padding(FMargin(6.0f, 12.0f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("No entries recorded.")))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				.ColorAndOpacity(ColorTextMuted)
			];
		return;
	}

	float MaxRate = 0.0f;
	for (const FFicsitTelemetrySeriesEntry& Entry : Series)
	{
		MaxRate = FMath::Max(MaxRate, Entry.AverageRatePerMin);
	}
	if (MaxRate <= KINDA_SMALL_NUMBER)
	{
		MaxRate = 1.0f;
	}

	for (int32 i = 0; i < Series.Num(); i += 2)
	{
		TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox);

		const FFicsitTelemetrySeriesEntry& LeftEntry = Series[i];
		RowBox->AddSlot()
			.FillWidth(1.0f)
			.Padding(FMargin(0.0f, 0.0f, 3.0f, 4.0f))
			[
				BuildSeriesCard(
					LeftEntry,
					MaxRate,
					GetColorForEntryId(LeftEntry.EntryId),
					SelectedIds.Contains(LeftEntry.EntryId),
					bIsConsumption)
			];

		if (i + 1 < Series.Num())
		{
			const FFicsitTelemetrySeriesEntry& RightEntry = Series[i + 1];
			RowBox->AddSlot()
				.FillWidth(1.0f)
				.Padding(FMargin(3.0f, 0.0f, 0.0f, 4.0f))
				[
					BuildSeriesCard(
						RightEntry,
						MaxRate,
						GetColorForEntryId(RightEntry.EntryId),
						SelectedIds.Contains(RightEntry.EntryId),
						bIsConsumption)
				];
		}
		else
		{
			RowBox->AddSlot()
				.FillWidth(1.0f)
				.Padding(FMargin(3.0f, 0.0f, 0.0f, 4.0f))
				[
					SNew(SSpacer)
				];
		}

		Container->AddSlot()
			.AutoHeight()
			[
				RowBox
			];
	}
}

TSharedRef<SWidget> SFicsitTelemetryWindow::BuildSeriesCard(
	const FFicsitTelemetrySeriesEntry& Entry,
	float MaxRateInPanel,
	const FLinearColor& SeriesColor,
	bool bSelected,
	bool bIsConsumption)
{
	const EFicsitTelemetryTab Tab = static_cast<EFicsitTelemetryTab>(CurrentSnapshot.Header.Tab);
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateBrush* IconBrush = GetOrLoadIconBrush(Entry.ClassPath);
	const float BarFraction = FMath::Clamp(Entry.AverageRatePerMin / FMath::Max(KINDA_SMALL_NUMBER, MaxRateInPanel), 0.01f, 1.0f);

	const FString TotalStr = SFicsitTelemetryGraph::FormatCompactValue(Entry.WindowTotal, Tab, false);
	const FString RateStr = SFicsitTelemetryGraph::FormatCompactValue(Entry.AverageRatePerMin, Tab, true);
	const FString LatestStr = SFicsitTelemetryGraph::FormatCompactValue(Entry.CurrentRatePerMin, Tab, true);

	FString TooltipStr = FString::Printf(
		TEXT("%s\nAverage: %s\nLatest bucket: %s\nWindow total: %s"),
		*Entry.DisplayName,
		*RateStr,
		*LatestStr,
		*TotalStr);

	if (Entry.MaxCapacityPerMin > KINDA_SMALL_NUMBER)
	{
		const float UtilPct = FMath::Clamp((Entry.AverageRatePerMin / Entry.MaxCapacityPerMin) * 100.0f, 0.0f, 999.0f);
		TooltipStr += FString::Printf(
			TEXT("\nMax capacity: %s (%.0f%% utilization)"),
			*SFicsitTelemetryGraph::FormatCompactValue(Entry.MaxCapacityPerMin, Tab, true),
			UtilPct);
	}
	TooltipStr += TEXT("\n\nClick to filter this item on the graph.");

	TSharedRef<SWidget> IconWidget = IconBrush
		? StaticCastSharedRef<SWidget>(
			SNew(SImage)
			.Image(IconBrush))
		: StaticCastSharedRef<SWidget>(
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(SeriesColor));

	return SNew(SButton)
		.ButtonStyle(&GetFlatButtonStyle())
		.ButtonColorAndOpacity(bSelected ? ColorCardSelectedBg : ColorCardBg)
		.ContentPadding(FMargin(6.0f, 5.0f))
		.ToolTipText(FText::FromString(TooltipStr))
		.OnClicked(this, &SFicsitTelemetryWindow::OnToggleEntrySelected, Entry.EntryId, bIsConsumption)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(26.0f)
					.HeightOverride(26.0f)
					[
						IconWidget
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(FMargin(0.0f, 1.0f, 0.0f, 0.0f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TotalStr))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(ColorTextMuted)
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 0.0f, 0.0f, 4.0f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Entry.DisplayName))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(bSelected ? ColorAccentOrange : ColorTextPrimary)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(7.0f)
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(ColorBarTrack)
						.Padding(FMargin(0.0f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							.FillWidth(BarFraction)
							[
								SNew(SBorder)
								.BorderImage(WhiteBrush)
								.BorderBackgroundColor(SeriesColor)
							]
							+ SHorizontalBox::Slot()
							.FillWidth(FMath::Max(0.0f, 1.0f - BarFraction))
							[
								SNew(SSpacer)
							]
						]
					]
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(RateStr))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				.ColorAndOpacity(ColorTextPrimary)
			]
		];
}

const FSlateBrush* SFicsitTelemetryWindow::GetOrLoadIconBrush(const FString& ClassPath)
{
	if (ClassPath.IsEmpty())
	{
		return nullptr;
	}

	if (const TSharedPtr<FSlateBrush>* Cached = IconBrushCache.Find(ClassPath))
	{
		return Cached->Get();
	}

	TSubclassOf<UFGItemDescriptor> DescClass = LoadClass<UFGItemDescriptor>(nullptr, *ClassPath);
	if (!DescClass)
	{
		if (UClass* ActorClass = LoadClass<AActor>(nullptr, *ClassPath))
		{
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
				TSubclassOf<UFGBuildDescriptor> BuildDesc(Candidate);
				if (UFGBuildDescriptor::GetBuildClass(BuildDesc) == ActorClass)
				{
					DescClass = BuildDesc;
					break;
				}
			}
		}
	}

	UTexture2D* IconTex = nullptr;
	if (DescClass)
	{
		IconTex = UFGItemDescriptor::GetSmallIcon(DescClass);
		if (!IconTex)
		{
			IconTex = UFGItemDescriptor::GetBigIcon(DescClass);
		}
	}
	if (!IconTex)
	{
		IconBrushCache.Add(ClassPath, nullptr);
		return nullptr;
	}

	PinnedTextures.Add(TStrongObjectPtr<UTexture2D>(IconTex));
	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(IconTex);
	Brush->ImageSize = FVector2D(26.0, 26.0);
	Brush->DrawAs = ESlateBrushDrawType::Image;
	IconBrushCache.Add(ClassPath, Brush);
	return Brush.Get();
}

FLinearColor SFicsitTelemetryWindow::GetColorForEntryId(const FString& EntryId)
{
	if (EntryId == TEXT("Power:Produced"))   { return FLinearColor::FromSRGBColor(FColor(98, 212, 118, 255)); }
	if (EntryId == TEXT("Power:Capacity"))   { return FLinearColor::FromSRGBColor(FColor(140, 145, 160, 255)); }
	if (EntryId == TEXT("Power:Boost"))      { return FLinearColor::FromSRGBColor(FColor(196, 112, 245, 255)); }
	if (EntryId == TEXT("Power:BatteryOut")) { return FLinearColor::FromSRGBColor(FColor(82, 198, 245, 255)); }
	if (EntryId == TEXT("Power:Consumed"))   { return FLinearColor::FromSRGBColor(FColor(238, 152, 68, 255)); }
	if (EntryId == TEXT("Power:MaxCons"))    { return FLinearColor::FromSRGBColor(FColor(96, 168, 242, 255)); }
	if (EntryId == TEXT("Power:BatteryIn"))  { return FLinearColor::FromSRGBColor(FColor(242, 214, 78, 255)); }

	static const FColor Palette[] = {
		FColor(238, 152, 68, 255),
		FColor(74, 196, 232, 255),
		FColor(106, 214, 112, 255),
		FColor(232, 92, 112, 255),
		FColor(242, 214, 78, 255),
		FColor(178, 116, 242, 255),
		FColor(78, 148, 242, 255),
		FColor(242, 128, 78, 255),
		FColor(92, 224, 184, 255),
		FColor(238, 116, 196, 255),
		FColor(168, 224, 88, 255),
		FColor(124, 168, 245, 255),
		FColor(245, 178, 112, 255),
		FColor(138, 218, 242, 255),
		FColor(214, 142, 245, 255),
		FColor(242, 148, 148, 255)
	};

	const uint32 Hash = GetTypeHash(EntryId);
	return FLinearColor::FromSRGBColor(Palette[Hash % UE_ARRAY_COUNT(Palette)]);
}

FString SFicsitTelemetryWindow::FormatRecordedDuration(int32 TotalMinutes)
{
	if (TotalMinutes <= 0)
	{
		return TEXT("< 1m");
	}
	if (TotalMinutes < 60)
	{
		return FString::Printf(TEXT("%dm"), TotalMinutes);
	}
	const int32 Hours = TotalMinutes / 60;
	const int32 Mins = TotalMinutes % 60;
	return FString::Printf(TEXT("%dh %dm"), Hours, Mins);
}

int32 SFicsitTelemetryWindow::GetSlotsForWindow(EFicsitTelemetryTimeWindow Window, int32 SampleCount)
{
	switch (Window)
	{
	case EFicsitTelemetryTimeWindow::TenMinutes:
		return 10;
	case EFicsitTelemetryTimeWindow::All:
		return FMath::Clamp(SampleCount, 10, 60);
	default:
		return 60;
	}
}

FSlateColor SFicsitTelemetryWindow::GetTabButtonColor(EFicsitTelemetryTab Tab) const
{
	const bool bActive = SubsystemPtr.IsValid() && SubsystemPtr->GetSelectedTab() == Tab;
	return bActive ? FSlateColor(ColorAccentOrange) : FSlateColor(ColorButtonNeutral);
}

FSlateColor SFicsitTelemetryWindow::GetWindowButtonColor(EFicsitTelemetryTimeWindow Window) const
{
	const bool bActive = SubsystemPtr.IsValid() && SubsystemPtr->GetSelectedWindow() == Window;
	return bActive ? FSlateColor(ColorAccentOrange) : FSlateColor(ColorButtonNeutral);
}

FSlateColor SFicsitTelemetryWindow::GetResetButtonColor(bool bIsConsumption) const
{
	const bool bHasSel = bIsConsumption ? (SelectedConsumptionIds.Num() > 0) : (SelectedProductionIds.Num() > 0);
	return bHasSel ? FSlateColor(ColorAccentOrange) : FSlateColor(ColorButtonNeutral);
}

EVisibility SFicsitTelemetryWindow::GetSinkCheckboxVisibility() const
{
	const bool bIsItems = !SubsystemPtr.IsValid() || SubsystemPtr->GetSelectedTab() == EFicsitTelemetryTab::Items;
	return bIsItems ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFicsitTelemetryWindow::GetRightColumnVisibility() const
{
	const bool bIsKills = SubsystemPtr.IsValid() && SubsystemPtr->GetSelectedTab() == EFicsitTelemetryTab::Kills;
	return bIsKills ? EVisibility::Collapsed : EVisibility::Visible;
}

FText SFicsitTelemetryWindow::GetLeftSectionTitle() const
{
	const EFicsitTelemetryTab Tab = SubsystemPtr.IsValid() ? SubsystemPtr->GetSelectedTab() : EFicsitTelemetryTab::Items;
	switch (Tab)
	{
	case EFicsitTelemetryTab::Power:     return FText::FromString(TEXT("Power Production (MW)"));
	case EFicsitTelemetryTab::Buildings: return FText::FromString(TEXT("Built"));
	case EFicsitTelemetryTab::Kills:     return FText::FromString(TEXT("Creatures Killed"));
	default:                             return FText::FromString(TEXT("Production"));
	}
}

FText SFicsitTelemetryWindow::GetRightSectionTitle() const
{
	const EFicsitTelemetryTab Tab = SubsystemPtr.IsValid() ? SubsystemPtr->GetSelectedTab() : EFicsitTelemetryTab::Items;
	switch (Tab)
	{
	case EFicsitTelemetryTab::Power:     return FText::FromString(TEXT("Power Consumption (MW)"));
	case EFicsitTelemetryTab::Buildings: return FText::FromString(TEXT("Dismantled"));
	default:                             return FText::FromString(TEXT("Consumption"));
	}
}

FReply SFicsitTelemetryWindow::OnTabClicked(EFicsitTelemetryTab Tab)
{
	SelectedProductionIds.Reset();
	SelectedConsumptionIds.Reset();
	if (UFicsitTelemetryClientSubsystem* Sub = SubsystemPtr.Get())
	{
		Sub->SetSelectedTab(Tab);
	}
	return FReply::Handled();
}

FReply SFicsitTelemetryWindow::OnWindowClicked(EFicsitTelemetryTimeWindow Window)
{
	if (UFicsitTelemetryClientSubsystem* Sub = SubsystemPtr.Get())
	{
		Sub->SetSelectedWindow(Window);
	}
	return FReply::Handled();
}

FReply SFicsitTelemetryWindow::OnRefreshClicked()
{
	if (UFicsitTelemetryClientSubsystem* Sub = SubsystemPtr.Get())
	{
		Sub->RequestCurrentWindow();
	}
	return FReply::Handled();
}

FReply SFicsitTelemetryWindow::OnCloseClicked()
{
	if (UFicsitTelemetryClientSubsystem* Sub = SubsystemPtr.Get())
	{
		Sub->CloseWindow();
	}
	return FReply::Handled();
}

FReply SFicsitTelemetryWindow::OnToggleEntrySelected(FString EntryId, bool bIsConsumption)
{
	TSet<FString>& TargetSet = bIsConsumption ? SelectedConsumptionIds : SelectedProductionIds;
	if (TargetSet.Contains(EntryId))
	{
		TargetSet.Remove(EntryId);
	}
	else
	{
		TargetSet.Add(EntryId);
	}
	RebuildPanels();
	return FReply::Handled();
}

FReply SFicsitTelemetryWindow::OnResetSelectionClicked(bool bIsConsumption)
{
	if (bIsConsumption)
	{
		SelectedConsumptionIds.Reset();
	}
	else
	{
		SelectedProductionIds.Reset();
	}
	RebuildPanels();
	return FReply::Handled();
}

void SFicsitTelemetryWindow::OnSinkCheckboxChanged(ECheckBoxState NewState)
{
	if (UFicsitTelemetryClientSubsystem* Sub = SubsystemPtr.Get())
	{
		Sub->SetIncludeSink(NewState == ECheckBoxState::Checked);
	}
}

void SFicsitTelemetryWindow::OnSearchTextChanged(const FText& NewText)
{
	SearchQuery = NewText.ToString();
	RebuildPanels();
}

#endif
