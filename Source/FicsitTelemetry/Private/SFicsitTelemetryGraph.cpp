#if !UE_SERVER

#include "SFicsitTelemetryGraph.h"

#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	const FLinearColor ColorGraphBg = FLinearColor::FromSRGBColor(FColor(18, 18, 20, 255));
	const FLinearColor ColorGraphBorder = FLinearColor::FromSRGBColor(FColor(74, 74, 78, 255));
	const FLinearColor ColorGridLine = FLinearColor::FromSRGBColor(FColor(44, 44, 48, 255));
	const FLinearColor ColorAxisText = FLinearColor::FromSRGBColor(FColor(168, 168, 174, 255));
	const FLinearColor ColorCrosshair = FLinearColor::FromSRGBColor(FColor(220, 220, 225, 140));
	const FLinearColor ColorTooltipBg = FLinearColor::FromSRGBColor(FColor(24, 24, 28, 242));
	const FLinearColor ColorTooltipBorder = FLinearColor::FromSRGBColor(FColor(115, 115, 122, 255));
	const FLinearColor ColorTooltipText = FLinearColor::FromSRGBColor(FColor(238, 238, 240, 255));
}

void SFicsitTelemetryGraph::Construct(const FArguments& InArgs)
{
}

void SFicsitTelemetryGraph::SetGraphData(
	TArray<FFicsitTelemetryGraphSeries> InSeries,
	int32 InBucketMinutes,
	int32 InTotalSlots,
	EFicsitTelemetryTab InTab)
{
	SeriesList = MoveTemp(InSeries);
	BucketMinutes = FMath::Max(1, InBucketMinutes);
	TotalSlots = FMath::Max(2, InTotalSlots);
	CurrentTab = InTab;
}

void SFicsitTelemetryGraph::SetSelectedIds(const TSet<FString>& InSelectedIds)
{
	SelectedIds = InSelectedIds;
}

FVector2D SFicsitTelemetryGraph::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(400.0, 255.0);
}

FReply SFicsitTelemetryGraph::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bIsHovered = true;
	LocalMousePos = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	return FReply::Handled();
}

void SFicsitTelemetryGraph::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	bIsHovered = false;
	SLeafWidget::OnMouseLeave(MouseEvent);
}

FString SFicsitTelemetryGraph::FormatCompactValue(float Value, EFicsitTelemetryTab Tab, bool bIsRate)
{
	const float AbsVal = FMath::Abs(Value);

	if (Tab == EFicsitTelemetryTab::Power)
	{
		const TCHAR* Unit = bIsRate ? TEXT("MW") : TEXT("MWh");
		const TCHAR* KiloUnit = bIsRate ? TEXT("GW") : TEXT("GWh");
		if (AbsVal >= 1000.0f)
		{
			return FString::Printf(TEXT("%.2f %s"), Value / 1000.0f, KiloUnit);
		}
		if (AbsVal >= 100.0f)
		{
			return FString::Printf(TEXT("%.0f %s"), Value, Unit);
		}
		return FString::Printf(TEXT("%.1f %s"), Value, Unit);
	}

	FString NumStr;
	if (AbsVal >= 1000000.0f)
	{
		NumStr = FString::Printf(TEXT("%.2fM"), Value / 1000000.0f);
	}
	else if (AbsVal >= 10000.0f)
	{
		NumStr = FString::Printf(TEXT("%.0fk"), Value / 1000.0f);
	}
	else if (AbsVal >= 1000.0f)
	{
		NumStr = FString::Printf(TEXT("%.1fk"), Value / 1000.0f);
	}
	else if (AbsVal >= 100.0f)
	{
		NumStr = FString::Printf(TEXT("%.0f"), Value);
	}
	else if (AbsVal >= 10.0f)
	{
		NumStr = FString::Printf(TEXT("%.1f"), Value);
	}
	else if (AbsVal > 0.005f)
	{
		NumStr = FString::Printf(TEXT("%.2f"), Value);
	}
	else
	{
		NumStr = TEXT("0");
	}

	if (Tab == EFicsitTelemetryTab::Fluids)
	{
		return bIsRate ? (NumStr + TEXT(" m³/m")) : (NumStr + TEXT(" m³"));
	}

	return bIsRate ? (NumStr + TEXT("/m")) : NumStr;
}

FString SFicsitTelemetryGraph::FormatTimeOffset(int32 MinutesAgo)
{
	if (MinutesAgo <= 0)
	{
		return TEXT("0");
	}
	if (MinutesAgo < 60)
	{
		return FString::Printf(TEXT("-%dm"), MinutesAgo);
	}
	const float Hours = static_cast<float>(MinutesAgo) / 60.0f;
	if (MinutesAgo % 60 == 0 || Hours >= 10.0f)
	{
		return FString::Printf(TEXT("-%.0fh"), Hours);
	}
	return FString::Printf(TEXT("-%.1fh"), Hours);
}

float SFicsitTelemetryGraph::ComputeNiceAxisMax(float RawMax)
{
	if (RawMax <= KINDA_SMALL_NUMBER)
	{
		return 10.0f;
	}

	const float Padded = RawMax * 1.12f;
	const float Exp = FMath::FloorToFloat(FMath::LogX(10.0f, Padded));
	const float Base = FMath::Pow(10.0f, Exp);
	const float Norm = Padded / Base;

	float NiceNorm = 10.0f;
	if (Norm <= 1.0f) { NiceNorm = 1.0f; }
	else if (Norm <= 1.5f) { NiceNorm = 1.5f; }
	else if (Norm <= 2.0f) { NiceNorm = 2.0f; }
	else if (Norm <= 2.5f) { NiceNorm = 2.5f; }
	else if (Norm <= 3.0f) { NiceNorm = 3.0f; }
	else if (Norm <= 4.0f) { NiceNorm = 4.0f; }
	else if (Norm <= 5.0f) { NiceNorm = 5.0f; }
	else if (Norm <= 6.0f) { NiceNorm = 6.0f; }
	else if (Norm <= 8.0f) { NiceNorm = 8.0f; }

	return NiceNorm * Base;
}

int32 SFicsitTelemetryGraph::OnPaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (LocalSize.X < 60.0 || LocalSize.Y < 60.0)
	{
		return LayerId;
	}

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo AxisFont = FCoreStyle::GetDefaultFontStyle("Regular", 8);
	const FSlateFontInfo TooltipFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	const FSlateFontInfo TooltipBoldFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);

	FSlateDrawElement::MakeBox(
		OutDrawElements,
		LayerId,
		AllottedGeometry.ToPaintGeometry(),
		WhiteBrush,
		ESlateDrawEffect::None,
		ColorGraphBg);
	++LayerId;

	const double PadLeft = 64.0;
	const double PadRight = 14.0;
	const double PadTop = 12.0;
	const double PadBottom = 24.0;
	const double PlotW = FMath::Max(10.0, LocalSize.X - PadLeft - PadRight);
	const double PlotH = FMath::Max(10.0, LocalSize.Y - PadTop - PadBottom);

	TArray<const FFicsitTelemetryGraphSeries*> PlottedSeries;
	const bool bHasSelection = SelectedIds.Num() > 0;
	for (const FFicsitTelemetryGraphSeries& Series : SeriesList)
	{
		if (bHasSelection)
		{
			if (SelectedIds.Contains(Series.EntryId))
			{
				PlottedSeries.Add(&Series);
			}
		}
		else if (PlottedSeries.Num() < 12)
		{
			PlottedSeries.Add(&Series);
		}
	}

	float RawMax = 0.0f;
	int32 MaxSamplesPresent = 0;
	for (const FFicsitTelemetryGraphSeries* Series : PlottedSeries)
	{
		MaxSamplesPresent = FMath::Max(MaxSamplesPresent, Series->Samples.Num());
		for (float V : Series->Samples)
		{
			RawMax = FMath::Max(RawMax, V);
		}
	}
	const float AxisMax = ComputeNiceAxisMax(RawMax);
	const int32 EffectiveSlots = FMath::Max(TotalSlots, MaxSamplesPresent);

	constexpr int32 NumYDivs = 5;
	for (int32 i = 0; i <= NumYDivs; ++i)
	{
		const double Frac = static_cast<double>(i) / static_cast<double>(NumYDivs);
		const double Y = PadTop + PlotH * (1.0 - Frac);
		const float Val = AxisMax * static_cast<float>(Frac);

		TArray<FVector2D> LinePts;
		LinePts.Add(FVector2D(PadLeft, Y));
		LinePts.Add(FVector2D(PadLeft + PlotW, Y));
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(),
			LinePts,
			ESlateDrawEffect::None,
			(i == 0) ? ColorGraphBorder : ColorGridLine,
			false,
			1.0f);

		const FString Label = FormatCompactValue(Val, CurrentTab, true);
		FSlateDrawElement::MakeText(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(
				FVector2f(static_cast<float>(PadLeft - 6.0), 14.0f),
				FSlateLayoutTransform(FVector2f(4.0f, static_cast<float>(Y - 7.0)))),
			Label,
			AxisFont,
			ESlateDrawEffect::None,
			ColorAxisText);
	}

	constexpr int32 NumXDivs = 5;
	for (int32 i = 0; i <= NumXDivs; ++i)
	{
		const double Frac = static_cast<double>(i) / static_cast<double>(NumXDivs);
		const double X = PadLeft + PlotW * Frac;

		TArray<FVector2D> LinePts;
		LinePts.Add(FVector2D(X, PadTop));
		LinePts.Add(FVector2D(X, PadTop + PlotH));
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(),
			LinePts,
			ESlateDrawEffect::None,
			(i == 0 || i == NumXDivs) ? ColorGraphBorder : ColorGridLine,
			false,
			1.0f);

		const int32 BucketsAgo = FMath::RoundToInt((1.0 - Frac) * static_cast<double>(EffectiveSlots - 1));
		const FString TimeLabel = FormatTimeOffset(BucketsAgo * BucketMinutes);
		const float LabelX = FMath::Clamp(static_cast<float>(X - 16.0), static_cast<float>(PadLeft), static_cast<float>(LocalSize.X - 36.0));
		FSlateDrawElement::MakeText(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(
				FVector2f(44.0f, 14.0f),
				FSlateLayoutTransform(FVector2f(LabelX, static_cast<float>(PadTop + PlotH + 5.0)))),
			TimeLabel,
			AxisFont,
			ESlateDrawEffect::None,
			ColorAxisText);
	}
	++LayerId;

	const double StepX = (EffectiveSlots > 1) ? (PlotW / static_cast<double>(EffectiveSlots - 1)) : PlotW;

	for (const FFicsitTelemetryGraphSeries* Series : PlottedSeries)
	{
		const int32 N = Series->Samples.Num();
		if (N <= 0)
		{
			continue;
		}

		const int32 StartSlot = EffectiveSlots - N;
		TArray<FVector2D> CurvePts;
		CurvePts.Reserve(FMath::Max(2, N));

		for (int32 i = 0; i < N; ++i)
		{
			const double X = PadLeft + static_cast<double>(StartSlot + i) * StepX;
			const double NormY = FMath::Clamp(static_cast<double>(Series->Samples[i]) / static_cast<double>(AxisMax), 0.0, 1.0);
			const double Y = PadTop + PlotH * (1.0 - NormY);
			CurvePts.Add(FVector2D(X, Y));
		}

		if (N == 1)
		{
			// Single preview point: draw a short visible horizontal bar at the right edge.
			const FVector2D Pt = CurvePts[0];
			CurvePts.Reset();
			CurvePts.Add(FVector2D(FMath::Max(PadLeft, Pt.X - 18.0), Pt.Y));
			CurvePts.Add(Pt);
		}

		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(),
			CurvePts,
			ESlateDrawEffect::None,
			Series->Color,
			true,
			bHasSelection ? 2.2f : 1.6f);
	}
	++LayerId;

	if (PlottedSeries.Num() == 0)
	{
		FSlateDrawElement::MakeText(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(
				FVector2f(static_cast<float>(PlotW), 20.0f),
				FSlateLayoutTransform(FVector2f(static_cast<float>(PadLeft + 12.0), static_cast<float>(PadTop + PlotH * 0.5 - 10.0)))),
			TEXT("No activity recorded in this time window yet."),
			TooltipFont,
			ESlateDrawEffect::None,
			ColorAxisText);
		return LayerId;
	}

	if (bIsHovered
		&& LocalMousePos.X >= PadLeft && LocalMousePos.X <= PadLeft + PlotW
		&& LocalMousePos.Y >= PadTop && LocalMousePos.Y <= PadTop + PlotH
		&& MaxSamplesPresent > 0)
	{
		const double RelX = (LocalMousePos.X - PadLeft) / PlotW;
		const int32 HoveredSlot = FMath::Clamp(
			FMath::RoundToInt(RelX * static_cast<double>(EffectiveSlots - 1)),
			0,
			EffectiveSlots - 1);
		const double CrossX = PadLeft + static_cast<double>(HoveredSlot) * StepX;

		TArray<FVector2D> CrossPts;
		CrossPts.Add(FVector2D(CrossX, PadTop));
		CrossPts.Add(FVector2D(CrossX, PadTop + PlotH));
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(),
			CrossPts,
			ESlateDrawEffect::None,
			ColorCrosshair,
			false,
			1.0f);

		struct FHoverRow
		{
			FString Name;
			FLinearColor Color;
			float Value = 0.0f;
		};
		TArray<FHoverRow> Rows;
		for (const FFicsitTelemetryGraphSeries* Series : PlottedSeries)
		{
			const int32 N = Series->Samples.Num();
			const int32 StartSlot = EffectiveSlots - N;
			const int32 SampleIdx = HoveredSlot - StartSlot;
			if (SampleIdx >= 0 && SampleIdx < N)
			{
				const float V = Series->Samples[SampleIdx];
				if (V > KINDA_SMALL_NUMBER || bHasSelection)
				{
					Rows.Add({ Series->DisplayName, Series->Color, V });

					const double NormY = FMath::Clamp(static_cast<double>(V) / static_cast<double>(AxisMax), 0.0, 1.0);
					const double DotY = PadTop + PlotH * (1.0 - NormY);
					FSlateDrawElement::MakeBox(
						OutDrawElements,
						LayerId + 1,
						AllottedGeometry.ToPaintGeometry(
							FVector2f(6.0f, 6.0f),
							FSlateLayoutTransform(FVector2f(static_cast<float>(CrossX - 3.0), static_cast<float>(DotY - 3.0)))),
						WhiteBrush,
						ESlateDrawEffect::None,
						Series->Color);
				}
			}
		}

		Rows.Sort([](const FHoverRow& A, const FHoverRow& B) { return A.Value > B.Value; });
		if (Rows.Num() > 7)
		{
			Rows.SetNum(7);
		}

		if (Rows.Num() > 0)
		{
			const int32 BucketsAgo = (EffectiveSlots - 1) - HoveredSlot;
			const FString HeaderStr = (BucketsAgo == 0)
				? TEXT("Latest bucket")
				: FString::Printf(TEXT("%s ago"), *FormatTimeOffset(BucketsAgo * BucketMinutes).RightChop(1));

			const float BoxW = 228.0f;
			const float RowH = 16.0f;
			const float BoxH = 26.0f + static_cast<float>(Rows.Num()) * RowH;
			const bool bPlaceLeft = (CrossX + 12.0 + BoxW > LocalSize.X - 6.0);
			const float BoxX = bPlaceLeft
				? FMath::Max(static_cast<float>(PadLeft + 4.0), static_cast<float>(CrossX - BoxW - 10.0))
				: static_cast<float>(CrossX + 10.0);
			const float BoxY = FMath::Clamp(
				static_cast<float>(LocalMousePos.Y - BoxH * 0.5f),
				static_cast<float>(PadTop + 4.0),
				static_cast<float>(PadTop + PlotH - BoxH - 4.0));

			LayerId += 2;
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(BoxW, BoxH), FSlateLayoutTransform(FVector2f(BoxX, BoxY))),
				WhiteBrush,
				ESlateDrawEffect::None,
				ColorTooltipBorder);

			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId + 1,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(BoxW - 2.0f, BoxH - 2.0f),
					FSlateLayoutTransform(FVector2f(BoxX + 1.0f, BoxY + 1.0f))),
				WhiteBrush,
				ESlateDrawEffect::None,
				ColorTooltipBg);

			FSlateDrawElement::MakeText(
				OutDrawElements,
				LayerId + 2,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(BoxW - 12.0f, 16.0f),
					FSlateLayoutTransform(FVector2f(BoxX + 7.0f, BoxY + 5.0f))),
				HeaderStr,
				TooltipBoldFont,
				ESlateDrawEffect::None,
				ColorTooltipText);

			for (int32 r = 0; r < Rows.Num(); ++r)
			{
				const float RY = BoxY + 23.0f + static_cast<float>(r) * RowH;
				FSlateDrawElement::MakeBox(
					OutDrawElements,
					LayerId + 2,
					AllottedGeometry.ToPaintGeometry(
						FVector2f(8.0f, 8.0f),
						FSlateLayoutTransform(FVector2f(BoxX + 7.0f, RY + 3.0f))),
					WhiteBrush,
					ESlateDrawEffect::None,
					Rows[r].Color);

				FString ShortName = Rows[r].Name;
				if (ShortName.Len() > 19)
				{
					ShortName = ShortName.Left(18) + TEXT("…");
				}
				const FString LineText = FString::Printf(
					TEXT("%s  %s"),
					*ShortName,
					*FormatCompactValue(Rows[r].Value, CurrentTab, true));

				FSlateDrawElement::MakeText(
					OutDrawElements,
					LayerId + 2,
					AllottedGeometry.ToPaintGeometry(
						FVector2f(BoxW - 24.0f, RowH),
						FSlateLayoutTransform(FVector2f(BoxX + 19.0f, RY))),
					LineText,
					TooltipFont,
					ESlateDrawEffect::None,
					ColorTooltipText);
			}
			LayerId += 3;
		}
	}

	return LayerId;
}

#endif
