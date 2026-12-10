//
// Created by nutta on 7/30/2025.
//

#include "nexus/time/StandardTimeSource.h"
#include <SDL3/SDL.h>

USING_NAMESPACE_NXS;

double StandardTimeSource::Now()
{
    // SDL_GetPerformanceCounter provides microsecond-level precision on modern systems
    // which is significantly better than SDL_GetTicks(). Both are monotonic and suitable
    // for timing measurements. Using performance counter ensures better accuracy across
    // platforms without sacrificing compatibility.
    return CAST<double>(SDL_GetPerformanceCounter()) / CAST<double>(SDL_GetPerformanceFrequency());
}

double StandardTimeSource::NowMs()
{
    return CAST<double>(SDL_GetPerformanceCounter()) / CAST<double>(SDL_GetPerformanceFrequency()) * 1000.0;
}
