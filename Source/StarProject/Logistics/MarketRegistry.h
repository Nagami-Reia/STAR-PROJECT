#pragma once

#include <limits>
#include <string>

namespace LogisticsMarket
{
inline std::string PublishedOfferId(long long Serial)
{
    return "FMR/" + std::to_string(Serial);
}

template <typename Counter>
bool AllocatePublishedSerial(Counter& NextSerial, Counter& Allocated)
{
    if (NextSerial < 1 || NextSerial == std::numeric_limits<Counter>::max()) return false;
    Allocated = NextSerial++;
    return true;
}

inline bool NeedsMarketReview(int LastEpoch, int CurrentEpoch, bool Dirty)
{
    return LastEpoch < CurrentEpoch || Dirty;
}
}
