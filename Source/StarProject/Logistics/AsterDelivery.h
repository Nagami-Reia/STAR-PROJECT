#pragma once

#include "LogisticsSaveData.h"

class ASurveyFreight;
class FJsonObject;

// The caller supplies live terminal and vessel observations. The delivery owns
// the quote, the cargo custody record and the ledger it persists in the journal.
class FAsterDelivery
{
public:
    bool Initialize(const ASurveyFreight& Freight);
    bool Initialize(const FJsonObject& Config, double PhysicalKm, bool QuantumReachable);
    const FLogisticsSaveData& Get() const { return State; }
    void Restore(const FLogisticsSaveData& Saved) { State = Saved; VesselCapacityKg = 0.; }

    bool Accept(const FString& Node, FString& Message);
    bool Collect(const FString& Node, bool ParkedNearby, FString& Message);
    bool Deliver(const FString& Node, bool ParkedNearby, FString& Message);
    void Observe(double ElapsedSeconds, double FlightSeconds = 0., double ManualKm = 0.,
        int32 LocalJumps = 0, int32 InterplanetaryJumps = 0);
    double ServiceRadiusKm() const { return ServiceRadius; }
    double CapacityKg() const { return VesselCapacityKg; }
    double CapacityM3() const { return VesselCapacityM3; }
    FString Objective() const;
    FString ExportTelemetry() const;

private:
    FLogisticsSaveData State;
    FString VesselId;
    double VesselCapacityKg = 0.;
    double VesselCapacityM3 = 0.;
    double ServiceRadius = 0.;

    void Transfer(const FString& Holder);
    void Post(const FString& Key, int64 Amount);
};
