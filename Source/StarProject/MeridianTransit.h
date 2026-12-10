#pragma once
#include "CoreMinimal.h"

namespace MeridianTransit
{
    // Only blend the tangent. Keep the car centre on its surveyed segment,
    // and meet the next segment with exactly the same passenger orientation.
    inline FVector Tangent(FVector In,FVector Axis,FVector Out,double T)
    {
        return T<.5?FMath::Lerp((In+Axis)*.5,Axis,FMath::SmoothStep(0.,.5,T)):
            FMath::Lerp(Axis,(Axis+Out)*.5,FMath::SmoothStep(.5,1.,T));
    }
    struct FLayer { const TCHAR* Name; const TCHAR* Asset; bool Walkable; };
    inline constexpr FLayer Layers[]={
        {TEXT("JadePlatforms"),TEXT("TransitPlatform"),true},
        {TEXT("IrisPlatforms"),TEXT("TransitPlatform"),true},
        {TEXT("BoardingSills"),TEXT("BoardingSill"),true},
        {TEXT("IrisPortalBays"),TEXT("TransitBore"),false},
        {TEXT("ObservationBays"),TEXT("TransitViaduct"),false},
        {TEXT("IrisExpressThroat"),TEXT("ExpressThroat"),false},
        {TEXT("IrisDistrictThroats"),TEXT("DistrictThroat"),false},
        {TEXT("GuideRails"),TEXT("TransitGuideRail"),false},
        {TEXT("BufferStops"),TEXT("TransitBuffer"),false}
    };
}
