#include "UI/LCOUIDebug.h"

#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "Types/ReflectionMetadata.h"
#include "Widgets/SWidget.h"

DEFINE_LOG_CATEGORY(LogLCOUIDebug);

namespace LCOUIDebug
{
	FString DescribeKeyboardFocus()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return TEXT("(Slate not initialized)");
		}

		const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
		if (!Focused.IsValid())
		{
			return TEXT("None");
		}

		return FString::Printf(TEXT("%s (%s)"), *FReflectionMetaData::GetWidgetDebugInfo(Focused.Get()), *Focused->GetTypeAsString());
	}

	void LogFocusNowAndNextFrame(const FString& Context)
	{
		UE_LOG(LogLCOUIDebug, Log, TEXT("[%s] keyboard focus (now): %s"), *Context, *DescribeKeyboardFocus());

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Context](float)
		{
			UE_LOG(LogLCOUIDebug, Log, TEXT("[%s] keyboard focus (next frame): %s"), *Context, *DescribeKeyboardFocus());
			return false;
		}));
	}
}
