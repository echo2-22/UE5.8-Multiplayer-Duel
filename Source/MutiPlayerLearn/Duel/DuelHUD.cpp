#include "Duel/DuelHUD.h"
#include "Duel/DuelPlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Input/Reply.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor PanelBg(0.02f, 0.03f, 0.05f, 0.82f);
	const FLinearColor AccentColor(1.0f, 0.82f, 0.25f, 1.0f);

}

TAttribute<FText> SDuelOverlay::TextAttr(FString (ADuelPlayerController::*Func)() const) const
{
	TWeakObjectPtr<ADuelPlayerController> WeakPC = PC;
	return TAttribute<FText>::CreateLambda([WeakPC, Func]()
	{
		if (const ADuelPlayerController* P = WeakPC.Get())
		{
			return FText::FromString((P->*Func)());
		}
		return FText::GetEmpty();
	});
}

TAttribute<EVisibility> SDuelOverlay::VisAttr(bool (ADuelPlayerController::*Func)() const, EVisibility ShownAs) const
{
	TWeakObjectPtr<ADuelPlayerController> WeakPC = PC;
	return TAttribute<EVisibility>::CreateLambda([WeakPC, Func, ShownAs]()
	{
		if (const ADuelPlayerController* P = WeakPC.Get())
		{
			return (P->*Func)() ? ShownAs : EVisibility::Collapsed;
		}
		return EVisibility::Collapsed;
	});
}

TAttribute<bool> SDuelOverlay::BoolAttr(bool (ADuelPlayerController::*Func)() const) const
{
	TWeakObjectPtr<ADuelPlayerController> WeakPC = PC;
	return TAttribute<bool>::CreateLambda([WeakPC, Func]()
	{
		if (const ADuelPlayerController* P = WeakPC.Get())
		{
			return (P->*Func)();
		}
		return false;
	});
}

void SDuelOverlay::Construct(const FArguments& InArgs)
{
	PC = InArgs._OwnerPC;
	TWeakObjectPtr<ADuelPlayerController> WeakPC = PC;

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		// ---- Top status bar (HP / role / phase) during a match ----
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 18.f, 0.f, 0.f))
		[
			SNew(SBorder)
			.BorderBackgroundColor(FSlateColor(PanelBg))
			.Padding(FMargin(18.f, 8.f))
			.Visibility(VisAttr(&ADuelPlayerController::IsInMatchHUD))
			[
				SNew(STextBlock)
				.Text(TextAttr(&ADuelPlayerController::GetStatusString))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
			]
		]

		// ---- Lobby panel ----
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderBackgroundColor(FSlateColor(PanelBg))
			.Padding(FMargin(28.f, 22.f))
			.Visibility(VisAttr(&ADuelPlayerController::IsLobbyPhase, EVisibility::Visible))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 8.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("1v1 GUESS-SNIPE DUEL")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 26))
					.ColorAndOpacity(FSlateColor(AccentColor))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 12.f))
				[
					SNew(STextBlock)
					.Text(TextAttr(&ADuelPlayerController::GetRoomCodeString))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 14.f))
				[
					SNew(STextBlock)
					.Text(TextAttr(&ADuelPlayerController::GetLobbyPlayersString))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.88f, 0.92f, 1.f, 1.f)))
					.Justification(ETextJustify::Center)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 12.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6.f, 0.f))
					[
						SNew(SButton)
						.ContentPadding(FMargin(20.f, 9.f))
						.IsEnabled(BoolAttr(&ADuelPlayerController::CanToggleReady))
						.Visibility(VisAttr(&ADuelPlayerController::CanToggleReady, EVisibility::Visible))
						.OnClicked_Lambda([WeakPC]()
						{
							if (ADuelPlayerController* P = WeakPC.Get())
							{
								P->RequestToggleReady();
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(TextAttr(&ADuelPlayerController::GetReadyButtonString))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6.f, 0.f))
					[
						SNew(SButton)
						.ContentPadding(FMargin(20.f, 9.f))
						.IsEnabled(BoolAttr(&ADuelPlayerController::CanStartGame))
						.Visibility(VisAttr(&ADuelPlayerController::IsLocalHost, EVisibility::Visible))
						.OnClicked_Lambda([WeakPC]()
						{
							if (ADuelPlayerController* P = WeakPC.Get())
							{
								P->RequestStartGame();
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("START GAME")))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(TextAttr(&ADuelPlayerController::GetLobbyHintString))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.75f, 0.8f, 1.f)))
					.Justification(ETextJustify::Center)
				]
			]
		]

		// ---- Aiming hint (bottom) ----
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 40.f))
		[
			SNew(STextBlock)
			.Text(TextAttr(&ADuelPlayerController::GetAimHintString))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
			.ColorAndOpacity(FSlateColor(FLinearColor::White))
			.ShadowOffset(FVector2D(1.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f))
			.Visibility(VisAttr(&ADuelPlayerController::IsMoveHintVisible))
		]

		// ---- Resolving result feedback ----
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderBackgroundColor(FSlateColor(PanelBg))
			.Padding(FMargin(26.f, 16.f))
			.Visibility(VisAttr(&ADuelPlayerController::IsResolvingPhase))
			[
				SNew(STextBlock)
				.Text(TextAttr(&ADuelPlayerController::GetResolveString))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
				.ColorAndOpacity(FSlateColor(AccentColor))
				.Justification(ETextJustify::Center)
			]
		]

		// ---- Game over ----
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderBackgroundColor(FSlateColor(PanelBg))
			.Padding(FMargin(30.f, 24.f))
			.Visibility(VisAttr(&ADuelPlayerController::IsGameOverPhase, EVisibility::Visible))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 14.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("MATCH OVER")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.75f, 0.8f, 1.f)))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 16.f))
				[
					SNew(STextBlock)
					.Text(TextAttr(&ADuelPlayerController::GetWinnerString))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 26))
					.ColorAndOpacity(FSlateColor(AccentColor))
					.Justification(ETextJustify::Center)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 8.f))
				[
					SNew(SButton)
					.ContentPadding(FMargin(22.f, 10.f))
					.IsEnabled(BoolAttr(&ADuelPlayerController::CanRestartToLobby))
					.Visibility(VisAttr(&ADuelPlayerController::IsLocalHost, EVisibility::Visible))
					.OnClicked_Lambda([WeakPC]()
					{
						if (ADuelPlayerController* P = WeakPC.Get())
						{
							P->RequestRestartToLobby();
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("PLAY AGAIN (BACK TO LOBBY)")))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
						.ColorAndOpacity(FSlateColor(FLinearColor::White))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(TextAttr(&ADuelPlayerController::GetGameOverHintString))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.75f, 0.8f, 1.f)))
				]
			]
		]

		// ---- Hide prep: hider countdown (world stays visible) ----
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 84.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(TextAttr(&ADuelPlayerController::GetHiderPrepString))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 44))
			.ColorAndOpacity(FSlateColor(AccentColor))
			.ShadowOffset(FVector2D(2.f, 2.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
			.Visibility(VisAttr(&ADuelPlayerController::IsHiderPrepCountdown))
		]

		// ---- Hide prep: shooter screen is completely black (drawn in OnPaint) with only the countdown ----
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			.Visibility(VisAttr(&ADuelPlayerController::IsShooterBlindPrep))
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(TextAttr(&ADuelPlayerController::GetPrepCountdownString))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 110))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.ShadowOffset(FVector2D(2.f, 2.f))
				.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 12.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("WAITING FOR HIDER TO HIDE ...")))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
				.ColorAndOpacity(FSlateColor(FLinearColor(0.8f, 0.8f, 0.8f, 1.f)))
			]
		]

		// ---- Host-left notice (always on top) ----
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderBackgroundColor(FSlateColor(FLinearColor(0.15f, 0.0f, 0.0f, 0.95f)))
			.Padding(FMargin(40.f, 40.f))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.Visibility(VisAttr(&ADuelPlayerController::IsHostLeftNotice, EVisibility::Visible))
			[
				SNew(STextBlock)
				.Text(TextAttr(&ADuelPlayerController::GetHostLeftString))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.Justification(ETextJustify::Center)
			]
		]
	];
}
int32 SDuelOverlay::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (const ADuelPlayerController* P = PC.Get())
	{
		if (P->IsShooterBlindPrep())
		{
			// Full-screen black behind the countdown text (children are painted on top). Alpha < 1 fades in.
			DrawBlackScreen(OutDrawElements, LayerId + 1, AllottedGeometry, P->GetPrepBlackAlpha());
		}
		else if (P->IsCrosshairVisible())
		{
			// Scope mask + reticle below the HUD texts (drawn first, children drawn at a higher layer).
			DrawScope(OutDrawElements, LayerId + 1, AllottedGeometry);
		}
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

void SDuelOverlay::DrawScope(FSlateWindowElementList& OutDrawElements, int32 Layer, const FGeometry& AllottedGeometry) const
{
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	const float W = (float)LocalSize.X;
	const float H = (float)LocalSize.Y;
	if (W <= 10.f || H <= 10.f)
	{
		return;
	}
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	if (!WhiteBrush)
	{
		return;
	}

	const float Cx = W * 0.5f;
	const float Cy = H * 0.5f;
	const float R = FMath::Min(W, H) * 0.42f;
	const FLinearColor Black(0.f, 0.f, 0.f, 1.f);
	const FLinearColor Red(1.f, 0.02f, 0.02f, 1.f);
	const FPaintGeometry FullPG = AllottedGeometry.ToPaintGeometry();

	auto DrawRect = [&](float X, float Y, float Wd, float Hd, const FLinearColor& Color)
	{
		if (Wd <= 0.f || Hd <= 0.f)
		{
			return;
		}
		const FPaintGeometry PG = AllottedGeometry.ToPaintGeometry(FVector2f(Wd, Hd), FSlateLayoutTransform(FVector2f(X, Y)));
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, PG, WhiteBrush, ESlateDrawEffect::None, Color);
	};

	// Black mask outside the circular scope: 4 outer rects + stepped corners inside the bounding square.
	DrawRect(0.f, 0.f, W, FMath::Max(0.f, Cy - R), Black);
	DrawRect(0.f, Cy + R, W, FMath::Max(0.f, H - (Cy + R)), Black);
	DrawRect(0.f, Cy - R, FMath::Max(0.f, Cx - R), 2.f * R, Black);
	DrawRect(Cx + R, Cy - R, FMath::Max(0.f, W - (Cx + R)), 2.f * R, Black);

	const int32 Slices = 160;
	const float SliceH = (2.f * R) / Slices;
	for (int32 i = 0; i < Slices; ++i)
	{
		const float Y0 = -R + i * SliceH;
		const float Y1 = Y0 + SliceH;
		const float MinAbsY = (Y0 < 0.f && Y1 > 0.f) ? 0.f : FMath::Min(FMath::Abs(Y0), FMath::Abs(Y1));
		const float HalfW = (MinAbsY < R) ? FMath::Sqrt(FMath::Max(0.f, R * R - MinAbsY * MinAbsY)) : 0.f;
		const float Side = R - HalfW;
		DrawRect(Cx - R, Cy + Y0, Side, SliceH + 0.5f, Black);
		DrawRect(Cx + HalfW, Cy + Y0, Side, SliceH + 0.5f, Black);
	}

	// Scope ring outline.
	const int32 RingSegments = 96;
	TArray<FVector2f> RingPoints;
	RingPoints.Reserve(RingSegments + 1);
	for (int32 i = 0; i <= RingSegments; ++i)
	{
		const float A = (2.f * PI * i) / RingSegments;
		RingPoints.Add(FVector2f(Cx + FMath::Cos(A) * R, Cy + FMath::Sin(A) * R));
	}
	FSlateDrawElement::MakeLines(OutDrawElements, Layer, FullPG, RingPoints, ESlateDrawEffect::None, Black, true, 8.f);

	// Black crosshair spanning the scope circle.
	TArray<FVector2f> HLine;
	HLine.Add(FVector2f(Cx - R, Cy));
	HLine.Add(FVector2f(Cx + R, Cy));
	TArray<FVector2f> VLine;
	VLine.Add(FVector2f(Cx, Cy - R));
	VLine.Add(FVector2f(Cx, Cy + R));
	FSlateDrawElement::MakeLines(OutDrawElements, Layer, FullPG, HLine, ESlateDrawEffect::None, Black, true, 2.5f);
	FSlateDrawElement::MakeLines(OutDrawElements, Layer, FullPG, VLine, ESlateDrawEffect::None, Black, true, 2.5f);

	// Red centre = reticle point (the aim laser converges here).
	DrawRect(Cx - 3.f, Cy - 3.f, 6.f, 6.f, Red);
	TArray<FVector2f> RH;
	RH.Add(FVector2f(Cx - 14.f, Cy));
	RH.Add(FVector2f(Cx + 14.f, Cy));
	TArray<FVector2f> RV;
	RV.Add(FVector2f(Cx, Cy - 14.f));
	RV.Add(FVector2f(Cx, Cy + 14.f));
	FSlateDrawElement::MakeLines(OutDrawElements, Layer, FullPG, RH, ESlateDrawEffect::None, Red, true, 3.f);
	FSlateDrawElement::MakeLines(OutDrawElements, Layer, FullPG, RV, ESlateDrawEffect::None, Red, true, 3.f);
}

void SDuelOverlay::DrawBlackScreen(FSlateWindowElementList& OutDrawElements, int32 Layer, const FGeometry& AllottedGeometry, float Alpha) const
{
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (LocalSize.X <= 0.f || LocalSize.Y <= 0.f)
	{
		return;
	}
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	if (!WhiteBrush)
	{
		return;
	}
	const float SafeAlpha = FMath::Clamp(Alpha, 0.f, 1.f);
	if (SafeAlpha <= 0.001f)
	{
		return;
	}
	const FPaintGeometry PG = AllottedGeometry.ToPaintGeometry(FVector2f((float)LocalSize.X, (float)LocalSize.Y), FSlateLayoutTransform(FVector2f(0.f, 0.f)));
	FSlateDrawElement::MakeBox(OutDrawElements, Layer, PG, WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, SafeAlpha));
}
