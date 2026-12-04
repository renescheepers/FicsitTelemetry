#pragma once

#if !UE_SERVER

#include "CoreMinimal.h"
#include "FicsitTelemetryTypes.h"
#include "Widgets/SLeafWidget.h"

struct FFicsitTelemetryGraphSeries
{
	FString EntryId;
	FString DisplayName;
	FLinearColor Color = FLinearColor::White;
	TArray<float> Samples;
};

class SFicsitTelemetryGraph : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SFicsitTelemetryGraph) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void SetGraphData(
		TArray<FFicsitTelemetryGraphSeries> InSeries,
		int32 InBucketMinutes,
		int32 InTotalSlots,
		EFicsitTelemetryTab InTab);

	void SetSelectedIds(const TSet<FString>& InSelectedIds);

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;

	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

	static FString FormatCompactValue(float Value, EFicsitTelemetryTab Tab, bool bIsRate);
	static FString FormatTimeOffset(int32 MinutesAgo);

private:
	static float ComputeNiceAxisMax(float RawMax);

	TArray<FFicsitTelemetryGraphSeries> SeriesList;
	TSet<FString> SelectedIds;
	int32 BucketMinutes = 1;
	int32 TotalSlots = 60;
	EFicsitTelemetryTab CurrentTab = EFicsitTelemetryTab::Items;

	bool bIsHovered = false;
	FVector2D LocalMousePos = FVector2D::ZeroVector;
};

#endif
