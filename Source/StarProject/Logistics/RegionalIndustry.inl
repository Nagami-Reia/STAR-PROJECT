const FJsonObject& FContractRuntime::IndustryProfile(const FLogisticsNode& Node) const
{
    return Section(Section(Section(*Config, TEXT("industry")), TEXT("profiles")), Node.Type == EFreightScale::Hub ?
        TEXT("Hub") : Node.Type == EFreightScale::Medium ? TEXT("Medium") : TEXT("Small"));
}

void FContractRuntime::PostGoods(const FString& Node, const FString& Cargo, const TCHAR* Flow, int32 Delta)
{
    State.Stock.FindOrAdd(Node + TEXT("/") + Cargo) += Delta;
    State.IndustryFlows.FindOrAdd(Node + TEXT("/") + Cargo + TEXT("/") + Flow) += FMath::Abs(Delta);
    if (Delta) NotifyMarketChange(Node);
}

void FContractRuntime::InitializeIndustry()
{
    IndustryNodes.Reset();
    Network.GetKeys(IndustryNodes);
    IndustryNodes.Sort();
    const double TickSeconds = FMath::Max(1., Number(Section(*Config, TEXT("industry")), TEXT("tickSeconds"), 300.));
    if (!State.IndustryInitialized)
    {
        State.IndustryInitialized = true;
        State.IndustryTick = FMath::FloorToInt(State.WorldSeconds / TickSeconds);
        for (const FString& Id : IndustryNodes)
        {
            const auto& Node = Network.FindChecked(Id);
            for (const auto& Entry : Section(IndustryProfile(Node), TEXT("seed")).Values)
            {
                const int32 Units = FMath::Clamp(FMath::FloorToInt(Number(Section(IndustryProfile(Node), TEXT("seed")),
                    *Entry.Key, 0.)), 0, static_cast<int32>(Node.StorageUnitsPerCargo));
                if (!State.Stock.Contains(Id + TEXT("/") + Entry.Key))
                    PostGoods(Id, FString(*Entry.Key), TEXT("initialSupply"), Units);
            }
        }
    }
    for (auto& Job : State.Contracts)
    {
        if (!Job.Legacy || Job.Stage() != Stage::Reserved || Job.StockReserved || !Network.Contains(Job.Terms.Origin)) continue;
        const auto& T = Job.Terms;
        const int32 Missing = FMath::Max(0, T.Units - State.Stock.FindRef(StockKey(T)));
        if (Missing) PostGoods(T.Origin, T.CargoId, TEXT("legacyReservedSupply"), Missing);
        State.Stock.FindChecked(StockKey(T)) -= T.Units;
        Job.StockReserved = true;
    }
    NextIndustryTime = (State.IndustryTick + 1.) * TickSeconds;
}

int32 FContractRuntime::FreeStorage(const FString& Id, const FString& Cargo) const
{
    const auto* Node = Network.Find(Id);
    if (!Node) return 0;
    int32 ReservedOnSite = 0;
    for (const auto& Job : State.Contracts)
    {
        if (!Job.Active() || Job.Terms.Origin != Id || Job.Terms.CargoId != Cargo) continue;
        if (Job.StockReserved)
            ReservedOnSite += Job.Terms.Units - UnitsAt(Job, PointId(Job.Terms.Destination, TEXT("DELIVERY")));
        else ReservedOnSite += UnitsAt(Job, Vessel);
    }
    return FMath::Max(0, static_cast<int32>(Node->StorageUnitsPerCargo) -
        State.Stock.FindRef(Id + TEXT("/") + Cargo) - ReservedOnSite);
}

int32 FContractRuntime::DemandRequested(const FString& Id, const FString& Cargo) const
{
    const auto* Node = Network.Find(Id);
    if (!Node) return 0;
    const auto& Profile = IndustryProfile(*Node);
    const int32 Target = static_cast<int32>(Number(Section(Profile, TEXT("targets")), *Cargo, 0.));
    return LogisticsEconomy::InventoryNeed(Target, State.Stock.FindRef(Id + TEXT("/") + Cargo), 0, FreeStorage(Id, Cargo));
}

int32 FContractRuntime::CommittedDemand(const FString& Id, const FString& Cargo, bool OffersOnly) const
{
    int32 Incoming = 0;
    if (!OffersOnly)
        for (const auto& Shipment : State.NpcShipments)
            if (Shipment.Destination == Id && Shipment.Cargo == Cargo) Incoming += Shipment.Units;
    const FString DeliveredHolder = PointId(Id, TEXT("DELIVERY"));
    for (const auto& Job : State.Contracts)
    {
        if (Job.Terms.Destination != Id || Job.Terms.CargoId != Cargo) continue;
        const bool Offered = Job.Stage() == Stage::Available &&
            (Job.OfferedUntil == 0. || Job.OfferedUntil > State.WorldSeconds);
        const bool Committed = Job.Active() && Job.Stage() != Stage::Returning;
        if (OffersOnly ? Offered : Committed) Incoming += Job.Terms.Units - UnitsAt(Job, DeliveredHolder);
    }
    return Incoming;
}

int32 FContractRuntime::DemandGap(const FString& Id, const FString& Cargo, bool CountOffers) const
{
    const int32 Requested = DemandRequested(Id, Cargo);
    if (!Requested) return 0;
    const int32 Reserved = CommittedDemand(Id, Cargo, false);
    const int32 Offered = CountOffers ? CommittedDemand(Id, Cargo, true) : 0;
    return FMath::Max(0, Requested - Reserved - Offered);
}

void FContractRuntime::AdvanceIndustry()
{
    const auto& Rules = Section(*Config, TEXT("industry"));
    const double TickSeconds = FMath::Max(1., Number(Rules, TEXT("tickSeconds"), 300.));
    // Bounded catch-up prevents a clock jump from blocking the game thread.
    for (int32 Steps = 0; State.WorldSeconds >= NextIndustryTime && Steps < 4; ++Steps)
    {
        const double Now = NextIndustryTime;
        ++State.IndustryTick;
        NextIndustryTime += TickSeconds;
        for (int32 I = State.NpcShipments.Num() - 1; I >= 0; --I)
        {
            const auto& Shipment = State.NpcShipments[I];
            if (Shipment.Arrival > Now || FreeStorage(Shipment.Destination, Shipment.Cargo) < Shipment.Units) continue;
            PostGoods(Shipment.Destination, Shipment.Cargo, TEXT("npcArrivals"), Shipment.Units);
            State.NpcShipments.RemoveAt(I);
        }
        for (const FString& Id : IndustryNodes)
        {
            const auto& Profile = IndustryProfile(Network.FindChecked(Id));
            for (const TCHAR* Kind : {TEXT("consumption"), TEXT("imports")})
            {
                const bool Consuming = FCString::Strcmp(Kind, TEXT("consumption")) == 0;
                const auto& Items = Section(Profile, Kind);
                for (const auto& Entry : Items.Values)
                {
                    const int32 Capacity = Consuming ? State.Stock.FindRef(Id + TEXT("/") + Entry.Key) : FreeStorage(Id, FString(*Entry.Key));
                    const int32 Amount = FMath::Clamp(static_cast<int32>(Number(Items, *Entry.Key, 0.)), 0, Capacity);
                    if (Amount > 0) PostGoods(Id, FString(*Entry.Key), Consuming ? TEXT("consumed") : TEXT("externalImports"), Consuming ? -Amount : Amount);
                }
            }
            for (const auto& Record : Array(Profile, TEXT("recipes")))
            {
                const auto Recipe = Record->AsObject();
                if (!Recipe.IsValid()) continue;
                const auto& Input = Section(*Recipe, TEXT("inputs"));
                const auto& Output = Section(*Recipe, TEXT("outputs"));
                if (Input.Values.IsEmpty() || Output.Values.IsEmpty()) continue;
                const int32 Duration = FMath::Max(1, static_cast<int32>(Number(*Recipe, TEXT("ticksPerCycle"), 1.)));
                if (State.IndustryTick % Duration != 0) continue;
                int32 Cycles = static_cast<int32>(Number(*Recipe, TEXT("cycles"), 1.));
                for (const auto& Row : Input.Values)
                {
                    const int32 Each = static_cast<int32>(Number(Input, *Row.Key, 0.));
                    if (Each <= 0) { Cycles = 0; break; }
                    Cycles = FMath::Min(Cycles, State.Stock.FindRef(Id + TEXT("/") + Row.Key) / Each);
                }
                for (const auto& Row : Output.Values)
                {
                    const int32 Each = static_cast<int32>(Number(Output, *Row.Key, 0.));
                    if (Each <= 0) { Cycles = 0; break; }
                    Cycles = FMath::Min(Cycles, FreeStorage(Id, FString(*Row.Key)) / Each);
                }
                if (!Cycles) continue;
                for (const auto& Row : Input.Values)
                    PostGoods(Id, FString(*Row.Key), TEXT("recipeInputs"), -Cycles * static_cast<int32>(Number(Input, *Row.Key, 0.)));
                for (const auto& Row : Output.Values)
                    PostGoods(Id, FString(*Row.Key), TEXT("produced"), Cycles * static_cast<int32>(Number(Output, *Row.Key, 0.)));
            }
        }
        const int32 Frequency = static_cast<int32>(Number(Rules, TEXT("npcEveryTicks"), 3.));
        if (Frequency < 1 || State.IndustryTick % Frequency || IndustryNodes.IsEmpty()) continue;
        const int32 Start = (State.IndustryTick / Frequency - 1) % IndustryNodes.Num();
        bool Dispatched = false;
        for (int32 I = 0; I < IndustryNodes.Num() && !Dispatched; ++I)
        {
            const FString& To = IndustryNodes[(Start + I) % IndustryNodes.Num()];
            const auto& Target = Section(IndustryProfile(Network.FindChecked(To)), TEXT("targets"));
            TArray<FString> CargoIds;
            CargoIds.Reserve(Target.Values.Num());
            for (const auto& Entry : Target.Values) CargoIds.Emplace(*Entry.Key);
            CargoIds.Sort();
            for (const auto& Cargo : CargoIds)
            {
                const int32 Need = DemandGap(To, Cargo, true);
                if (Need < 2) continue;
                for (const auto& From : IndustryNodes)
                {
                    if (From == To || Network.FindChecked(From).Region != Network.FindChecked(To).Region) continue;
                    const int32 Supply = State.Stock.FindRef(From + TEXT("/") + Cargo);
                    const int32 Units = FMath::Min3(Need / 2, Supply / 2, static_cast<int32>(Number(Rules, TEXT("npcUnits"), 2.)));
                    if (Units < 1) continue;
                    FLogisticsRoute Route;
                    if (!EstimateRoute(From, To, ELogisticsTransportMode::SurfaceQuantumFlight, Route) &&
                        !EstimateRoute(From, To, ELogisticsTransportMode::SurfaceManualFlight, Route)) continue;
                    auto& Shipment = State.NpcShipments.AddDefaulted_GetRef();
                    Shipment.Id = State.NextNpcShipmentId++;
                    Shipment.Origin = From;
                    Shipment.Destination = To;
                    Shipment.Cargo = Cargo;
                    Shipment.Units = Units;
                    Shipment.Departure = Now;
                    Shipment.Arrival = Now + Route.TravelSeconds + Route.HandlingSeconds;
                    PostGoods(From, Cargo, TEXT("npcDepartures"), -Units);
                    Dispatched = true;
                    break;
                }
                if (Dispatched) break;
            }
        }
    }
}
