// Look of the tutorial panel: the Tutorlume palette, Nunito and rounded cards with chunky buttons.
#pragma once

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"

namespace TutorlumeTheme
{
inline FLinearColor Hex(const TCHAR* Value) { return FLinearColor(FColor::FromHex(Value)); }

inline FSlateFontInfo Font(const TCHAR* Weight, int32 Size)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("TutorlumeTutorial"));
	const FString File = Plugin.IsValid() ? Plugin->GetBaseDir() / TEXT("Resources/Fonts") / FString::Printf(TEXT("Nunito-%s.ttf"), Weight) : FString();
	return FPaths::FileExists(File) ? FSlateFontInfo(File, Size) : FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), Size);
}

struct FStyle
{
	const FLinearColor Background = Hex(TEXT("07171F")), Text = Hex(TEXT("EAFBFF")), Muted = Hex(TEXT("93A9B1")),
		Accent = Hex(TEXT("22D3C5")), OnAccent = Hex(TEXT("062A27")), Raised = Hex(TEXT("223946"));

	const FSlateRoundedBoxBrush Window{Hex(TEXT("07171F")), 0.f};
	const FSlateRoundedBoxBrush Card{Hex(TEXT("0C2330")), 10.f, Hex(TEXT("234D65")), 1.f};
	const FSlateRoundedBoxBrush HintCard{Hex(TEXT("223946")), 6.f};
	const FSlateRoundedBoxBrush HintBar{Hex(TEXT("22D3C5")), 1.5f};
	const FSlateRoundedBoxBrush AccentShadow{Hex(TEXT("12897F")), 10.f};
	const FSlateRoundedBoxBrush BorderShadow{Hex(TEXT("234D65")), 10.f};

	FButtonStyle Primary = Button(TEXT("22D3C5"), TEXT("52E0D5"), TEXT("22D3C5"));
	FButtonStyle Secondary = Button(TEXT("0C2330"), TEXT("223946"), TEXT("234D65"));
	FButtonStyle Field = Button(TEXT("223946"), TEXT("2C4A5A"), TEXT("234D65"));

	// The engine's bar image is blue and striped; a plain white one takes the accent colour.
	FProgressBarStyle Bar = FProgressBarStyle()
		.SetBackgroundImage(FSlateRoundedBoxBrush(Hex(TEXT("223946")), 3.f))
		.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White, 3.f))
		.SetMarqueeImage(FSlateRoundedBoxBrush(FLinearColor::White, 3.f))
		.SetEnableFillAnimation(false);

	static FButtonStyle Button(const TCHAR* Fill, const TCHAR* Hover, const TCHAR* Outline)
	{
		FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>(TEXT("Button"));
		Style.SetNormal(FSlateRoundedBoxBrush(Hex(Fill), 9.f, Hex(Outline), 1.f));
		Style.SetHovered(FSlateRoundedBoxBrush(Hex(Hover), 9.f, Hex(Outline), 1.f));
		Style.SetPressed(FSlateRoundedBoxBrush(Hex(Hover), 9.f, Hex(Outline), 1.f));
		Style.SetDisabled(FSlateRoundedBoxBrush(Hex(Fill).CopyWithNewOpacity(0.45f), 9.f));
		Style.SetNormalPadding(FMargin(12.f, 6.f));
		Style.SetPressedPadding(FMargin(12.f, 7.f, 12.f, 5.f));
		return Style;
	}

	static const FStyle& Get()
	{
		static const FStyle Instance;
		return Instance;
	}
};
}
