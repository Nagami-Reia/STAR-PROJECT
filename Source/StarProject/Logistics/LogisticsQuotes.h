#pragma once

#include "LogisticsSaveData.h"

class FJsonObject;

namespace LogisticsQuotes
{
    TSharedPtr<FJsonObject> Load();
    bool Build(const FJsonObject& Config, const FJsonObject& Definition, double DistanceKm, bool QuantumReachable,
        double MarketMultiplier, FDeliveryTerms& Terms, double TerminalFees = -1.);
}
