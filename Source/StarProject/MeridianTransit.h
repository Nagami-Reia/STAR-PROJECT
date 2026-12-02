#pragma once
#include "CoreMinimal.h"

namespace MeridianTransit
{
    struct FLayer { const TCHAR* Name; const TCHAR* Asset; bool Walkable; };
    inline constexpr FLayer Layers[]={
        {TEXT("JadePlatforms"),TEXT("TransitPlatform"),true},
        {TEXT("IrisPlatforms"),TEXT("TransitPlatform"),true},
        {TEXT("BoardingSills"),TEXT("BoardingSill"),true},
        {TEXT("JadePortalBays"),TEXT("TransitBore"),false},
        {TEXT("IrisPortalBays"),TEXT("TransitBore"),false},
        {TEXT("RunningTunnelBays"),TEXT("TransitBore"),false},
        {TEXT("ObservationBays"),TEXT("TransitViaduct"),false},
        {TEXT("JadeExpressThroat"),TEXT("ExpressThroat"),false},
        {TEXT("IrisExpressThroat"),TEXT("ExpressThroat"),false},
        {TEXT("JadeDistrictThroats"),TEXT("DistrictThroat"),false},
        {TEXT("IrisDistrictThroats"),TEXT("DistrictThroat"),false},
        {TEXT("GuideRails"),TEXT("TransitGuideRail"),false},
        {TEXT("BufferStops"),TEXT("TransitBuffer"),false}
    };
}
