#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Duel/DuelTypes.h"

class ADuelPlayerController;

/** Entire duel UI built in Slate (no UMG assets needed): lobby, hiding spot picker, HUD, result. */
class SDuelOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDuelOverlay) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ADuelPlayerController>, OwnerPC)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TWeakObjectPtr<ADuelPlayerController> PC;

	void DrawScope(FSlateWindowElementList& OutDrawElements, int32 Layer, const FGeometry& AllottedGeometry) const;
	void DrawBlackScreen(FSlateWindowElementList& OutDrawElements, int32 Layer, const FGeometry& AllottedGeometry, float Alpha) const;

	TAttribute<FText> TextAttr(FString (ADuelPlayerController::*Func)() const) const;
	TAttribute<EVisibility> VisAttr(bool (ADuelPlayerController::*Func)() const, EVisibility ShownAs = EVisibility::HitTestInvisible) const;
	TAttribute<bool> BoolAttr(bool (ADuelPlayerController::*Func)() const) const;
};