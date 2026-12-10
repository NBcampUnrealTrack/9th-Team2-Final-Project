#pragma once

#include "CoreMinimal.h"

// Shared timing for UMG and MoviePlayer. Switch keys at each interval while fully faded out.
namespace LCOLoadingTips
{
	inline void Evaluate(double Elapsed, double RotateSeconds, int32 Count, int32 StartIndex, int32& OutIndex, float& OutOpacity)
	{
		OutIndex = Count > 0 ? StartIndex % Count : INDEX_NONE;
		OutOpacity = 1.f;
		if (Count <= 1) return;
		const double Interval = FMath::Max(0.3, RotateSeconds);
		const double Time = FMath::Max(0.0, Elapsed);
		constexpr double HalfFade = 0.15;
		const double Step = FMath::FloorToDouble(Time / Interval);
		OutIndex = (StartIndex + static_cast<int32>(FMath::Fmod(Step, static_cast<double>(Count)))) % Count;
		const double Phase = FMath::Fmod(Time, Interval);
		if (Step > 0.0 && Phase < HalfFade)
		{
			OutOpacity = FMath::SmoothStep(0.f, 1.f, static_cast<float>(Phase / HalfFade));
		}
		else if (Phase > Interval - HalfFade)
		{
			OutOpacity = 1.f - FMath::SmoothStep(0.f, 1.f, static_cast<float>((Phase - Interval + HalfFade) / HalfFade));
		}
	}
}
