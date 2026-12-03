#pragma once
#include "CoreMinimal.h"
#include "SurveyOrbitalFrame.h"
#include "UObject/ObjectPtr.h"
class AActor;
class UInstancedStaticMeshComponent;

// Pressurised boarding sleeve between the side-on berthed launch and Access Lock 01.
// Walking coordinates are station berth coordinates in centimetres, the same frame as
// FStationVisit::WalkerM*100, so the sleeve, the lock and saved gangway feet share one frame.
// The hull hatch is reached through SurveyOrbit::BerthM (ShipToStation / StationToShip).
namespace BerthGangway
{
    inline constexpr double HatchFloorZ=SurveyOrbit::BerthHeightM*100.-29.;
    inline constexpr double LockFloorZ=-195.;      // Access Lock 01 deck
    inline constexpr double CollarHullX=-717.;     // collar seal face on the hull (hull y 1.28 m)
    inline constexpr double CollarStroke=90.;      // telescoping travel of the collar
    inline constexpr double CollarSeatX=CollarHullX+CollarStroke;
    inline constexpr double RampTopX=-520.;
    inline constexpr double RampFootX=400.;
    inline constexpr double SleeveEndX=420.;       // berth wall face and start of the lock deck
    inline constexpr double LockEntryX=530.;       // gangway -> OuterLock once the boots are inside the chamber
    inline constexpr double LockReturnX=500.;      // OuterLock/ReturnLock -> gangway, below LockEntryX for hysteresis
    inline constexpr double HalfWidth=90.;         // clear half-width of the fixed sleeve
    inline constexpr double ClearHeight=215.;      // fixed sleeve, floor to roof underside normal to the floor

    void Install(AActor& Station,TArray<TObjectPtr<UInstancedStaticMeshComponent>>& OutCollar);
    void SetCollar(const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Collar,double Extension,bool bSolid);
    // Suit capsule contact for the sleeve, including the swung hull door when it is open.
    void ContactSurfaces(TArray<FTransform>& Out,bool bHatchOpen);

    FTransform BerthCm();
    FVector ShipToStation(const FVector& HullCm);
    FVector StationToShip(const FVector& StationCm);
    FVector ShipVectorToStation(const FVector& Hull);
    FVector StationVectorToShip(const FVector& Station);
    FTransform ShipToStation(const FTransform& HullBox);

    double FloorZ(double X);
    bool OnRoute(const FVector& Feet);
    // A v10 gangway save stored feet on the earlier bent walkway in this same frame.
    FVector RestoreLegacyFeet(const FVector& OldFeet);
    // Keep valid sleeve and lock positions, map the earlier walkway, and nudge anything else onto supported floor.
    FVector Settle(const FVector& Feet);
    // Standing place outside the swing of the outward-opening hull door.
    FVector HatchPocket();
    bool InHatchSwing(const FVector& Feet);
}
