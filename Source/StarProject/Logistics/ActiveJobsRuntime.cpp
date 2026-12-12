#include "ContractRuntime.h"
#include "ActiveJobObjectives.h"
#include "ActiveJobPlanning.h"
#include "Containers/StringConv.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using Stage = EContractStage;

std::string Narrow(const FString& Text) { return TCHAR_TO_UTF8(*Text); }
FString Wide(const std::string& Text) { return UTF8_TO_TCHAR(Text.c_str()); }

FString HandoverPoint(const FDeliveryTerms& Terms, bool Pickup)
{
    const FString& Point = Pickup ? Terms.PickupPointId : Terms.DeliveryPointId;
    if (!Point.IsEmpty()) return Point;
    return Pickup ? Terms.Origin + TEXT("/PICKUP/01") : Terms.Destination + TEXT("/DELIVERY/01");
}

ActiveJobs::Stage ProjectStage(Stage Value)
{
    switch (Value)
    {
        case Stage::Returning: case Stage::Rejected: return ActiveJobs::Stage::Returning;
        case Stage::PickedUp: case Stage::InTransit: return ActiveJobs::Stage::InTransit;
        case Stage::Delivered: return ActiveJobs::Stage::Delivered;
        case Stage::Inspected: return ActiveJobs::Stage::Inspected;
        case Stage::Settled: return ActiveJobs::Stage::Settled;
        case Stage::Cancelled: return ActiveJobs::Stage::Cancelled;
        case Stage::Failed: return ActiveJobs::Stage::Failed;
        default: return ActiveJobs::Stage::Reserved;
    }
}

bool IsJob(const FContractInstance& Job) { return Job.History.Contains(Stage::Accepted); }

ActiveJobs::JobEvidence Evidence(const FContractInstance& Job, const FString& Vessel, const FString& At, double Now)
{
    const auto& T = Job.Terms;
    const FString Pickup = HandoverPoint(T, true);
    const FString Delivery = HandoverPoint(T, false);
    ActiveJobs::JobEvidence Result;
    Result.id = Narrow(T.Id);
    Result.origin = Narrow(T.Origin);
    Result.destination = Narrow(T.Destination);
    Result.pickupPoint = Narrow(Pickup);
    Result.deliveryPoint = Narrow(Delivery);
    Result.stage = ProjectStage(Job.Stage());
    Result.total = T.Units;
    Result.atPickup = At == T.Origin;
    Result.atDelivery = At == T.Destination;
    Result.partial = Job.PartialDelivery;
    Result.now = Now;
    Result.deliveryDeadline = Job.AcceptedAt + T.AllowedSeconds;
    Result.earliestDelivery = Job.AcceptedAt + T.EarliestSeconds;
    if (!Job.RejectionReason.IsEmpty()) Result.returnReason = "InspectionRejected";
    if (Job.Stage() == Stage::Settled || Job.Stage() == Stage::Failed)
        Result.settlementReference = Narrow(T.Id + TEXT("/settlement"));
    for (const auto& Cargo : Job.Cargo)
    {
        if (Cargo.Holder == Pickup && Job.StockReserved && Job.Stage() != Stage::Returning)
        {
            Result.waiting += Cargo.Units;
            Result.waitingCargo.push_back(Narrow(Cargo.Id));
        }
        else if (Cargo.Holder == Vessel)
        {
            Result.aboard += Cargo.Units;
            Result.aboardCargo.push_back(Narrow(Cargo.Id));
        }
        else if (Cargo.Holder == Delivery)
        {
            Result.delivered += Cargo.Units;
            Result.deliveredCargo.push_back(Narrow(Cargo.Id));
        }
        const bool PickedUp = Cargo.Holder == Vessel || Cargo.Holder == Delivery || Cargo.Custody.ContainsByPredicate([&](const auto& Entry)
            { return Entry.PreviousHolder == Pickup && Entry.NewHolder == Vessel; });
        if (PickedUp)
        {
            Result.pickedUp += Cargo.Units;
            if (Cargo.Holder == Pickup && !Job.StockReserved)
            {
                Result.returned += Cargo.Units;
                Result.returnedCargo.push_back(Narrow(Cargo.Id));
            }
        }
    }
    // Old pre-reservation saves kept accepted packages at pickup with no reservation flag.
    if (Job.Legacy && !Job.StockReserved && Job.Stage() == Stage::Reserved)
        for (const auto& Cargo : Job.Cargo)
            if (Cargo.Holder == Pickup)
            {
                Result.waiting += Cargo.Units;
                Result.waitingCargo.push_back(Narrow(Cargo.Id));
            }
    return Result;
}

void SetOperationalAccess(ActiveJobs::JobEvidence& Facts, const FContractRuntime& Runtime, const FString& At, const FDeliveryTerms& Terms)
{
    Facts.vehicleAvailable = !Runtime.VesselId().IsEmpty();
    if (At.IsEmpty()) return;
    FLogisticsRoute Route;
    const auto Reachable = [&](const FString& Target)
    {
        return At == Target || Runtime.EstimateRoute(At, Target, ELogisticsTransportMode::SurfaceQuantumFlight, Route) ||
            Runtime.EstimateRoute(At, Target, ELogisticsTransportMode::SurfaceManualFlight, Route);
    };
    Facts.pickupRouteAvailable = Reachable(Terms.Origin);
    Facts.deliveryRouteAvailable = Reachable(Terms.Destination);
}

const TCHAR* RiskCode(ActiveJobs::DeadlineRisk Risk)
{
    switch (Risk)
    {
        case ActiveJobs::DeadlineRisk::OnSchedule: return TEXT("OnSchedule");
        case ActiveJobs::DeadlineRisk::TightSchedule: return TEXT("TightSchedule");
        case ActiveJobs::DeadlineRisk::AtRisk: return TEXT("AtRisk");
        case ActiveJobs::DeadlineRisk::PredictedLate: return TEXT("PredictedLate");
        case ActiveJobs::DeadlineRisk::Overdue: return TEXT("Overdue");
        default: return TEXT("Unknown");
    }
}

void SetOptional(FJsonObject& Value, const TCHAR* Key, double Number)
{
    if (Number > 0.) Value.SetNumberField(Key, Number);
}

template<class T> TArray<TSharedPtr<FJsonValue>> ToStrings(const T& Values)
{
    TArray<TSharedPtr<FJsonValue>> Result;
    for (const auto& Value : Values) Result.Add(MakeShared<FJsonValueString>(Wide(Value)));
    return Result;
}

TArray<TSharedPtr<FJsonValue>> ToStrings(const TArray<FString>& Values)
{
    TArray<TSharedPtr<FJsonValue>> Result;
    for (const auto& Value : Values) Result.Add(MakeShared<FJsonValueString>(Value));
    return Result;
}

TSharedPtr<FJsonObject> JobEvent(const FActiveJobEventSave& Event)
{
    auto Row = MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("id"), Event.ContractId + FString::Printf(TEXT("/EVENT/%lld"), Event.Sequence));
    Row->SetNumberField(TEXT("sequence"), Event.Sequence);
    Row->SetNumberField(TEXT("time"), Event.WorldTime);
    Row->SetStringField(TEXT("jobId"), Event.ContractId);
    Row->SetStringField(TEXT("kind"), Event.Kind);
    Row->SetStringField(TEXT("reason"), Event.Reason);
    Row->SetArrayField(TEXT("cargoIds"), ToStrings(Event.CargoIds));
    return Row;
}

ActiveJobs::ActionType ActionType(const FString& Kind)
{
    if (Kind == TEXT("return")) return ActiveJobs::ActionType::Return;
    if (Kind == TEXT("deliver")) return ActiveJobs::ActionType::Deliver;
    return ActiveJobs::ActionType::Pickup;
}

FString ActionKind(ActiveJobs::ActionType Type)
{
    if (Type == ActiveJobs::ActionType::Return) return TEXT("return");
    if (Type == ActiveJobs::ActionType::Deliver) return TEXT("deliver");
    return TEXT("pickup");
}

ActiveJobs::PlanAction PlanAction(const FContractInstance& Job, ActiveJobs::ActionType Type, int32 Units, double AcceptedAt)
{
    ActiveJobs::PlanAction Result;
    const auto& T = Job.Terms;
    const bool PickupSide = Type != ActiveJobs::ActionType::Deliver;
    Result.jobId = Narrow(T.Id);
    Result.node = Narrow(PickupSide ? T.Origin : T.Destination);
    Result.point = Narrow(HandoverPoint(T, PickupSide));
    Result.type = Type;
    Result.units = Units;
    if (!PickupSide)
    {
        Result.earliest = AcceptedAt + T.EarliestSeconds;
        Result.deadline = AcceptedAt + T.AllowedSeconds;
    }
    return Result;
}

std::vector<ActiveJobs::PlanAction> SuggestedActions(const FContractInstance& Job, const ActiveJobs::JobEvidence& Current,
    double MaxKg, double MaxM3, double AcceptedAt)
{
    using Action = ActiveJobs::ActionType;
    std::vector<ActiveJobs::PlanAction> Result;
    const auto Add = [&](Action Kind, int32 Units) { if (Units > 0) Result.push_back(PlanAction(Job, Kind, Units, AcceptedAt)); };
    if (Job.Stage() == Stage::Returning)
    {
        Add(Action::Return, Current.aboard);
        return Result;
    }
    if (!Job.PartialDelivery)
    {
        Add(Action::Pickup, Current.waiting);
        Add(Action::Deliver, Current.waiting + Current.aboard);
        return Result;
    }

    Add(Action::Deliver, Current.aboard);
    const auto& T = Job.Terms;
    int32 Batch = T.Units;
    if (T.MassKg > 0.) Batch = FMath::Min(Batch,
        static_cast<int32>(FMath::Clamp((MaxKg + 1.e-6) * T.Units / T.MassKg, 0., static_cast<double>(T.Units))));
    if (T.VolumeM3 > 0.) Batch = FMath::Min(Batch,
        static_cast<int32>(FMath::Clamp((MaxM3 + 1.e-6) * T.Units / T.VolumeM3, 0., static_cast<double>(T.Units))));
    // If even one package cannot fit, preserve the infeasible actions so evaluation can explain why.
    Batch = FMath::Max(1, Batch);
    for (int32 Waiting = Current.waiting; Waiting > 0; Waiting -= Batch)
    {
        const int32 Count = FMath::Min(Waiting, Batch);
        Add(Action::Pickup, Count);
        Add(Action::Deliver, Count);
    }
    return Result;
}

auto RouteProvider(const FContractRuntime& Runtime)
{
    return [Ptr = &Runtime](std::string_view From, std::string_view To)
    {
        ActiveJobs::RouteEstimate Result;
        FLogisticsRoute Route;
        const FString Start = Wide(std::string(From)), End = Wide(std::string(To));
        bool Quantum = Ptr->EstimateRoute(Start, End, ELogisticsTransportMode::SurfaceQuantumFlight, Route);
        if (!Quantum && !Ptr->EstimateRoute(Start, End, ELogisticsTransportMode::SurfaceManualFlight, Route))
        {
            Result.status = Ptr->Nodes().Contains(Start) && Ptr->Nodes().Contains(End) ?
                ActiveJobs::RouteStatus::Unreachable : ActiveJobs::RouteStatus::Unknown;
            return Result;
        }
        Result.status = ActiveJobs::RouteStatus::Reachable;
        Result.distanceKm = Route.PhysicalKm;
        Result.manualKm = Route.ManualKm;
        Result.travelSeconds = Route.TravelSeconds;
        Result.handlingSeconds = Route.HandlingSeconds;
        Result.costCents = Route.OperatingCost;
        Result.mode = Quantum ? "SurfaceQuantumFlight" : "SurfaceManualFlight";
        Result.reference = Narrow(Start + TEXT("/") + End);
        return Result;
    };
}

TSharedPtr<FJsonObject> PlanJson(const FActiveJobPlanSave& Saved, const ActiveJobs::PlanResult& Result)
{
    auto Plan = MakeShared<FJsonObject>();
    Plan->SetStringField(TEXT("id"), Saved.Id);
    Plan->SetStringField(TEXT("vehicleId"), Saved.VehicleId);
    Plan->SetNumberField(TEXT("revision"), Saved.Revision);
    Plan->SetBoolField(TEXT("feasible"), Result.feasible);
    Plan->SetBoolField(TEXT("complete"), Result.complete);
    Plan->SetNumberField(TEXT("distanceKm"), Result.distanceKm);
    Plan->SetNumberField(TEXT("emptyDistanceKm"), Result.emptyDistanceKm);
    Plan->SetNumberField(TEXT("loadedDistanceKm"), Result.loadedDistanceKm);
    Plan->SetNumberField(TEXT("peakUtilization"), Result.peakUtilization);
    Plan->SetNumberField(TEXT("lateJobs"), static_cast<double>(Result.lateJobs));
    Plan->SetNumberField(TEXT("costCents"), static_cast<double>(Result.costCents));
    Plan->SetNumberField(TEXT("completionTime"), Result.completionTime);
    TArray<TSharedPtr<FJsonValue>> Stops, Warnings;
    for (const auto& Stop : Result.stops)
    {
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("jobId"), Wide(Stop.action.jobId));
        Row->SetStringField(TEXT("node"), Wide(Stop.action.node));
        Row->SetStringField(TEXT("point"), Wide(Stop.action.point));
        Row->SetStringField(TEXT("kind"), ActionKind(Stop.action.type));
        Row->SetNumberField(TEXT("units"), Stop.action.units);
        Row->SetNumberField(TEXT("arrival"), Stop.arrival);
        Row->SetNumberField(TEXT("departure"), Stop.departure);
        Row->SetNumberField(TEXT("waitingSeconds"), Stop.waitingSeconds);
        Row->SetNumberField(TEXT("kgBefore"), Stop.kgBefore);
        Row->SetNumberField(TEXT("kgAfter"), Stop.kgAfter);
        Row->SetNumberField(TEXT("m3Before"), Stop.m3Before);
        Row->SetNumberField(TEXT("m3After"), Stop.m3After);
        Row->SetNumberField(TEXT("remainingKg"), Stop.remainingKg);
        Row->SetNumberField(TEXT("remainingM3"), Stop.remainingM3);
        Row->SetNumberField(TEXT("distanceKm"), Stop.route.distanceKm);
        Row->SetNumberField(TEXT("travelSeconds"), Stop.route.travelSeconds);
        Row->SetNumberField(TEXT("handlingSeconds"), Stop.route.handlingSeconds + Stop.action.handlingSeconds);
        Row->SetNumberField(TEXT("costCents"), static_cast<double>(Stop.route.costCents));
        Row->SetStringField(TEXT("mode"), Wide(Stop.route.mode));
        Row->SetStringField(TEXT("routeRef"), Wide(Stop.route.reference));
        if (Stop.action.deadline > 0.)
        {
            Row->SetNumberField(TEXT("slackSeconds"), Stop.slack);
            Row->SetStringField(TEXT("risk"), RiskCode(Stop.risk));
        }
        Stops.Add(MakeShared<FJsonValueObject>(Row));
    }
    for (const auto& Issue : Result.issues)
    {
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("jobId"), Wide(Issue.jobId));
        Row->SetStringField(TEXT("code"), Wide(Issue.code));
        Row->SetNumberField(TEXT("actionIndex"), static_cast<double>(Issue.actionIndex));
        Warnings.Add(MakeShared<FJsonValueObject>(Row));
    }
    Plan->SetArrayField(TEXT("stops"), MoveTemp(Stops));
    Plan->SetArrayField(TEXT("warnings"), MoveTemp(Warnings));
    return Plan;
}
}

void FContractRuntime::RecordJobEvent(FFreightEconomySave& Target, const FString& ContractId, const TCHAR* Kind,
    const TCHAR* Reason, const TArray<FString>& CargoIds)
{
    auto& Jobs = Target.Jobs;
    if (Jobs.NextEventSequence == MAX_int64) return;
    if (Jobs.Events.Num() == 128) Jobs.Events.RemoveAt(0);
    auto& Event = Jobs.Events.AddDefaulted_GetRef();
    Event.Sequence = Jobs.NextEventSequence++;
    Event.ContractId = ContractId;
    Event.Kind = Kind;
    Event.Reason = Reason;
    Event.WorldTime = Target.WorldSeconds;
    Event.CargoIds = CargoIds;
}

void FContractRuntime::AdvancePlannedAction(const FString& ContractId, const TCHAR* Kind, int32 Units)
{
    auto& Plan = State.Jobs.Plan;
    if (Plan.Actions.IsEmpty() || Plan.Revision == MAX_int32) return;
    auto& First = Plan.Actions[0];
    if (First.ContractId != ContractId || First.Kind != Kind) return;
    if (First.Quantity <= Units) Plan.Actions.RemoveAt(0);
    else First.Quantity -= Units;
    ++Plan.Revision;
}

ActiveJobs::JobView FContractRuntime::GetJobObjectives(const FContractInstance& Job, const FString& AtNode) const
{
    auto Facts = Evidence(Job, Vessel, AtNode, State.WorldSeconds);
    SetOperationalAccess(Facts, *this, AtNode, Job.Terms);
    return ActiveJobs::ProjectJob(Facts);
}

TSharedPtr<FJsonObject> FContractRuntime::GetJob(const FString& ContractId, const FString& AtNode) const
{
    const auto* Job = Find(ContractId);
    if (!Job || !IsJob(*Job)) return nullptr;
    const auto& T = Job->Terms;
    auto Facts = Evidence(*Job, Vessel, AtNode, State.WorldSeconds);
    SetOperationalAccess(Facts, *this, AtNode, T);
    const auto View = ActiveJobs::ProjectJob(Facts);
    const auto* Receipt = State.AcceptanceRecords.FindByPredicate([&](const auto& Item) { return Item.ContractId == ContractId; });
    auto Row = MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("id"), ContractId);
    Row->SetStringField(TEXT("title"), T.Title);
    Row->SetStringField(TEXT("cargo"), T.CargoName);
    Row->SetStringField(TEXT("service"), T.Service);
    Row->SetStringField(TEXT("contractId"), ContractId);
    if (Receipt) Row->SetStringField(TEXT("assignmentId"), Receipt->AssignmentId);
    Row->SetStringField(TEXT("vehicleId"), Receipt ? Receipt->VehicleId : Vessel);
    Row->SetStringField(TEXT("carrierId"), Receipt ? Receipt->CarrierId : TEXT("player"));
    Row->SetStringField(TEXT("origin"), T.Origin);
    Row->SetStringField(TEXT("destination"), T.Destination);
    Row->SetStringField(TEXT("lifecycle"), UTF8_TO_TCHAR(ActiveJobs::MachineCode(View.lifecycle)));
    Row->SetNumberField(TEXT("priority"), State.Jobs.Priorities.FindRef(ContractId));
    Row->SetNumberField(TEXT("acceptedAt"), Job->AcceptedAt);
    Row->SetBoolField(TEXT("archived"), State.Jobs.Archived.Contains(ContractId));
    SetOptional(*Row, TEXT("pickupDeadline"), Facts.pickupDeadline);
    SetOptional(*Row, TEXT("deliveryDeadline"), Facts.deliveryDeadline);
    SetOptional(*Row, TEXT("earliestDelivery"), Facts.earliestDelivery);
    auto Progress = MakeShared<FJsonObject>();
    Progress->SetNumberField(TEXT("total"), Facts.total);
    Progress->SetNumberField(TEXT("waiting"), Facts.waiting);
    Progress->SetNumberField(TEXT("aboard"), Facts.aboard);
    Progress->SetNumberField(TEXT("delivered"), Facts.delivered);
    Progress->SetNumberField(TEXT("pickedUp"), Facts.pickedUp);
    Progress->SetNumberField(TEXT("returned"), Facts.returned);
    Row->SetObjectField(TEXT("progress"), Progress);

    TArray<TSharedPtr<FJsonValue>> Objectives, Available, Events, History;
    for (Stage StateValue : Job->History)
        History.Add(MakeShared<FJsonValueString>(StaticEnum<EContractStage>()->GetNameStringByValue(static_cast<int64>(StateValue))));
    Row->SetArrayField(TEXT("history"), MoveTemp(History));
    for (const auto& Objective : View.objectives)
    {
        auto Value = MakeShared<FJsonObject>();
        Value->SetStringField(TEXT("id"), Wide(Objective.id));
        Value->SetStringField(TEXT("type"), UTF8_TO_TCHAR(ActiveJobs::MachineCode(Objective.type)));
        Value->SetStringField(TEXT("status"), UTF8_TO_TCHAR(ActiveJobs::MachineCode(Objective.status)));
        Value->SetStringField(TEXT("targetNode"), Wide(Objective.targetNode));
        Value->SetStringField(TEXT("targetPoint"), Wide(Objective.targetPoint));
        Value->SetNumberField(TEXT("required"), Objective.required);
        Value->SetNumberField(TEXT("completed"), Objective.completed);
        SetOptional(*Value, TEXT("earliestStart"), Objective.earliestStart);
        SetOptional(*Value, TEXT("deadline"), Objective.deadline);
        Value->SetArrayField(TEXT("prerequisites"), ToStrings(Objective.prerequisites));
        TArray<TSharedPtr<FJsonValue>> Minimums;
        for (const int Count : Objective.prerequisiteMinimums) Minimums.Add(MakeShared<FJsonValueNumber>(Count));
        Value->SetArrayField(TEXT("prerequisiteMinimums"), MoveTemp(Minimums));
        Value->SetArrayField(TEXT("cargoReferences"), ToStrings(Objective.cargoReferences));
        Value->SetArrayField(TEXT("completionReferences"), ToStrings(Objective.completionReferences));
        Value->SetStringField(TEXT("evidence"), Wide(Objective.evidence));
        Value->SetStringField(TEXT("reason"), Wide(Objective.reason));
        Objectives.Add(MakeShared<FJsonValueObject>(Value));
        if (ActiveJobs::IsActionable(Objective, View.objectives))
            Available.Add(MakeShared<FJsonValueString>(Wide(Objective.id)));
    }
    for (const auto& Event : State.Jobs.Events)
        if (Event.ContractId == ContractId)
            Events.Add(MakeShared<FJsonValueObject>(JobEvent(Event)));
    Row->SetArrayField(TEXT("objectives"), MoveTemp(Objectives));
    Row->SetArrayField(TEXT("availableObjectives"), MoveTemp(Available));
    Row->SetArrayField(TEXT("events"), MoveTemp(Events));
    Row->SetNumberField(TEXT("revision"), State.Jobs.NextEventSequence - 1);
    if (View.nextAction)
    {
        const auto& Next = *View.nextAction;
        auto Value = MakeShared<FJsonObject>();
        Value->SetStringField(TEXT("objectiveId"), Wide(Next.objectiveId));
        Value->SetStringField(TEXT("type"), UTF8_TO_TCHAR(ActiveJobs::MachineCode(Next.type)));
        Value->SetStringField(TEXT("targetNode"), Wide(Next.targetNode));
        Value->SetStringField(TEXT("targetPoint"), Wide(Next.targetPoint));
        Value->SetStringField(TEXT("descriptionKey"), Wide(Next.descriptionKey));
        Value->SetStringField(TEXT("interaction"), Wide(Next.interaction));
        if (const auto* Node = Network.Find(Wide(Next.targetNode)))
        {
            Value->SetNumberField(TEXT("longitude"), FMath::RadiansToDegrees(FMath::Atan2(Node->Up.Y, Node->Up.X)));
            Value->SetNumberField(TEXT("latitude"), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Node->Up.Z, -1., 1.))));
        }
        SetOptional(*Value, TEXT("earliestStart"), Next.earliestStart);
        SetOptional(*Value, TEXT("deadline"), Next.deadline);
        Value->SetArrayField(TEXT("blocking"), ToStrings(Next.blocking));
        Value->SetArrayField(TEXT("warnings"), ToStrings(Next.warnings));
        Row->SetObjectField(TEXT("nextAction"), Value);
    }
    return Row;
}

TSharedPtr<FJsonObject> FContractRuntime::GetJobsPage(const FString& AtNode, const FString& Facility,
    const FString& Status, const FString& Vehicle, int32 Offset, int32 Limit, bool IncludeClosed) const
{
    TArray<const FContractInstance*> Matches;
    for (const auto& Job : State.Contracts)
    {
        if ((!IncludeClosed && !Job.Active()) || !IsJob(Job) || State.Jobs.Archived.Contains(Job.Terms.Id)) continue;
        if (!Facility.IsEmpty() && Job.Terms.Origin != Facility && Job.Terms.Destination != Facility) continue;
        Matches.Add(&Job);
    }
    Matches.Sort([&](const FContractInstance& A, const FContractInstance& B)
    {
        const int32 PriorityA = State.Jobs.Priorities.FindRef(A.Terms.Id), PriorityB = State.Jobs.Priorities.FindRef(B.Terms.Id);
        if (PriorityA != PriorityB) return PriorityA > PriorityB;
        const double DeadlineA = A.AcceptedAt + A.Terms.AllowedSeconds, DeadlineB = B.AcceptedAt + B.Terms.AllowedSeconds;
        if (DeadlineA != DeadlineB) return DeadlineA < DeadlineB;
        return A.Terms.Id < B.Terms.Id;
    });
    TArray<TSharedPtr<FJsonValue>> Rows;
    int32 Count = 0;
    Offset = FMath::Max(0, Offset);
    Limit = FMath::Clamp(Limit, 1, 200);
    for (const auto* Job : Matches)
    {
        if (!Status.IsEmpty() && Status != UTF8_TO_TCHAR(ActiveJobs::MachineCode(GetJobObjectives(*Job, AtNode).lifecycle))) continue;
        if (!Vehicle.IsEmpty())
        {
            const auto* Receipt = State.AcceptanceRecords.FindByPredicate([&](const auto& Item) { return Item.ContractId == Job->Terms.Id; });
            if (Vehicle != (Receipt ? Receipt->VehicleId : Vessel)) continue;
        }
        if (Count >= Offset && Rows.Num() < Limit)
            Rows.Add(MakeShared<FJsonValueObject>(GetJob(Job->Terms.Id, AtNode)));
        ++Count;
    }
    auto Result = MakeShared<FJsonObject>();
    Result->SetNumberField(TEXT("total"), Count);
    Result->SetNumberField(TEXT("offset"), Offset);
    Result->SetNumberField(TEXT("limit"), Limit);
    Result->SetArrayField(TEXT("jobs"), MoveTemp(Rows));
    return Result;
}

ActiveJobs::PlanInput FContractRuntime::BuildActiveJobPlanInput(const FString& Start, const FActiveJobPlanSave& Plan,
    const FContractInstance* Candidate) const
{
    ActiveJobs::PlanInput Input;
    Input.startNode = Narrow(Start);
    Input.now = State.WorldSeconds;
    Input.maxKg = MaxKg;
    Input.maxM3 = MaxM3;
    const auto Register = [&](const FContractInstance& Job, bool Preview)
    {
        const auto& T = Job.Terms;
        const auto Facts = Evidence(Job, Vessel, Start, State.WorldSeconds);
        ActiveJobs::CargoSpec Item;
        Item.jobId = Narrow(T.Id);
        Item.pickupNode = Narrow(T.Origin);
        Item.deliveryNode = Narrow(T.Destination);
        Item.waitingUnits = Preview ? T.Units : Facts.waiting;
        Item.aboardUnits = Facts.aboard;
        Item.unitKg = T.MassKg / T.Units;
        Item.unitM3 = T.VolumeM3 / T.Units;
        Item.partial = Job.PartialDelivery;
        Item.dedicated = T.Service == TEXT("Dedicated");
        Item.returning = Job.Stage() == Stage::Returning;
        Item.compatible = Eligible(T);
        Input.cargos.push_back(MoveTemp(Item));
    };
    for (const auto& Job : State.Contracts)
        if (Job.Active()) Register(Job, false);
    if (Candidate) Register(*Candidate, true);
    for (const auto& Item : Plan.Actions)
    {
        const auto* Job = Find(Item.ContractId);
        if (Job && (Item.Kind == TEXT("pickup") || Item.Kind == TEXT("deliver") || Item.Kind == TEXT("return")))
            Input.actions.push_back(PlanAction(*Job, ActionType(Item.Kind), Item.Quantity, Job->AcceptedAt));
        else
        {
            ActiveJobs::PlanAction Invalid;
            Invalid.jobId = Narrow(Item.ContractId);
            Input.actions.push_back(MoveTemp(Invalid));
        }
    }
    return Input;
}

ActiveJobs::PlanResult FContractRuntime::EvaluateActiveJobPlan(const FString& Start, const FActiveJobPlanSave& Plan) const
{
    ActiveJobs::DeadlineThresholds Thresholds;
    const TSharedPtr<FJsonObject>* Settings = nullptr;
    if (Config.IsValid() && Config->TryGetObjectField(TEXT("activeJobs"), Settings) && Settings && Settings->IsValid())
    {
        double Value = 0.;
        if ((*Settings)->TryGetNumberField(TEXT("tightSeconds"), Value) && FMath::IsFinite(Value))
            Thresholds.tightSeconds = FMath::Clamp(Value, 0., 86400.);
        if ((*Settings)->TryGetNumberField(TEXT("atRiskSeconds"), Value) && FMath::IsFinite(Value))
            Thresholds.atRiskSeconds = FMath::Clamp(Value, 0., Thresholds.tightSeconds);
    }
    return ActiveJobs::EvaluatePlan(BuildActiveJobPlanInput(Start, Plan), RouteProvider(*this), Thresholds);
}

FActiveJobPlanSave FContractRuntime::SuggestActiveJobPlan(const FString& Start) const
{
    FActiveJobPlanSave Result;
    Result.Id = TEXT("FreightPlan/") + Vessel;
    Result.VehicleId = Vessel;
    Result.CreatedAt = State.WorldSeconds;
    Result.Revision = State.Jobs.Plan.Revision;
    TArray<const FContractInstance*> Active;
    for (const auto& Job : State.Contracts)
        if (Job.Active()) Active.Add(&Job);
    Active.Sort([&](const FContractInstance& A, const FContractInstance& B)
    {
        if ((A.Stage() == Stage::Returning) != (B.Stage() == Stage::Returning)) return A.Stage() == Stage::Returning;
        const int32 PriorityA = State.Jobs.Priorities.FindRef(A.Terms.Id), PriorityB = State.Jobs.Priorities.FindRef(B.Terms.Id);
        if (PriorityA != PriorityB) return PriorityA > PriorityB;
        const double DeadlineA = A.AcceptedAt + A.Terms.AllowedSeconds, DeadlineB = B.AcceptedAt + B.Terms.AllowedSeconds;
        return DeadlineA != DeadlineB ? DeadlineA < DeadlineB : A.Terms.Id < B.Terms.Id;
    });
    // Clear existing loads before planning any new pickups across jobs.
    using Action = ActiveJobs::ActionType;
    const auto Add = [&](const ActiveJobs::PlanAction& Item)
    {
        if (Result.Actions.Num() >= 512) return;
        auto& Value = Result.Actions.AddDefaulted_GetRef();
        Value.Kind = ActionKind(Item.type);
        Value.ContractId = Wide(Item.jobId);
        Value.Quantity = Item.units;
    };
    for (const auto* Job : Active)
    {
        const auto Facts = Evidence(*Job, Vessel, Start, State.WorldSeconds);
        if (!Facts.aboard) continue;
        if (Job->Stage() == Stage::Returning) Add(PlanAction(*Job, Action::Return, Facts.aboard, Job->AcceptedAt));
        else if (Job->PartialDelivery || !Facts.waiting) Add(PlanAction(*Job, Action::Deliver, Facts.aboard, Job->AcceptedAt));
    }
    std::vector<std::vector<ActiveJobs::PlanAction>> Candidates;
    for (const auto* Job : Active)
    {
        auto Facts = Evidence(*Job, Vessel, Start, State.WorldSeconds);
        if (Job->Stage() == Stage::Returning || !Facts.waiting) continue;
        if (Job->PartialDelivery) Facts.aboard = 0;
        Candidates.push_back(SuggestedActions(*Job, Facts, MaxKg, MaxM3, Job->AcceptedAt));
    }
    if (Candidates.size() > 1)
    {
        const auto Alternative = ActiveJobs::GreedyPlan(BuildActiveJobPlanInput(Start, Result), Candidates,
            RouteProvider(*this), ActiveJobs::Strategy::DeadlinePriority, 600);
        if (Alternative.found && Alternative.plan.actions.size() <= 512)
        {
            Result.Actions.Reset();
            for (const auto& Item : Alternative.plan.actions) Add(Item);
            return Result;
        }
    }
    for (const auto& Steps : Candidates)
        for (const auto& Item : Steps) Add(Item);
    return Result;
}

ActiveJobs::InsertionResult FContractRuntime::EvaluateJobInsertion(const FString& Start, const FString& CandidateContract) const
{
    const auto* Candidate = Find(CandidateContract);
    if (!Candidate || Candidate->Stage() != Stage::Available || !Network.Contains(Start) ||
        (Candidate->OfferedUntil > 0. && State.WorldSeconds >= Candidate->OfferedUntil)) return {};
    const auto Preview = PreviewAcceptance(MakeAcceptanceRequest(CandidateContract), Candidate->Terms.Origin);
    if (!Preview.CanAccept()) return {};
    const auto Baseline = State.Jobs.Plan.Revision > 0 ? State.Jobs.Plan : SuggestActiveJobPlan(Start);
    auto Facts = Evidence(*Candidate, Vessel, Start, State.WorldSeconds);
    Facts.waiting = Candidate->Terms.Units;
    auto Insertion = ActiveJobs::FindInsertion(BuildActiveJobPlanInput(Start, Baseline, Candidate),
        SuggestedActions(*Candidate, Facts, MaxKg, MaxM3, State.WorldSeconds), RouteProvider(*this),
        ActiveJobs::Strategy::Balanced, 250);
    const auto Original = EvaluateActiveJobPlan(Start, Baseline);
    Insertion.comparable = Insertion.found && Insertion.result.complete && Original.feasible && Original.complete;
    if (Insertion.comparable)
    {
        Insertion.additionalDistanceKm = Insertion.result.distanceKm - Original.distanceKm;
        Insertion.additionalSeconds = Insertion.result.completionTime - Original.completionTime;
        Insertion.additionalCostCents = Insertion.result.costCents - Original.costCents;
    }
    Insertion.found = Insertion.found && Insertion.result.complete;
    return Insertion;
}

bool FContractRuntime::UpdateActiveJobPlan(const FString& Start, const FActiveJobPlanSave& Plan, int32 ExpectedRevision, FString& Message)
{
    check(IsInGameThread());
    if (ExpectedRevision != State.Jobs.Plan.Revision || ExpectedRevision == MAX_int32)
    {
        Message = TEXT("Plan changed. Refresh its current revision.");
        return false;
    }
    if (!Network.Contains(Start) || Plan.Actions.Num() > 512 || (!Plan.VehicleId.IsEmpty() && Plan.VehicleId != Vessel))
    {
        Message = TEXT("Plan origin, vessel or size is invalid.");
        return false;
    }
    for (const auto& Item : Plan.Actions)
    {
        const auto* Job = Find(Item.ContractId);
        if (!Job || !Job->Active() || Item.Quantity < 1 || Item.Quantity > Job->Terms.Units ||
            (Item.Kind != TEXT("pickup") && Item.Kind != TEXT("deliver") && Item.Kind != TEXT("return")))
        {
            Message = TEXT("Plan contains an invalid cargo action.");
            return false;
        }
    }
    const auto Evaluation = EvaluateActiveJobPlan(Start, Plan);
    if (!Plan.Actions.IsEmpty() && (!Evaluation.feasible || !Evaluation.complete))
    {
        Message = TEXT("Plan has a capacity, route, order or deadline conflict.");
        if (!Evaluation.issues.empty()) Message += TEXT(" ") + Wide(Evaluation.issues.front().code);
        return false;
    }
    FActiveJobPlanSave Next = Plan;
    Next.Id = TEXT("FreightPlan/") + Vessel;
    Next.VehicleId = Vessel;
    Next.CreatedAt = State.WorldSeconds;
    Next.Revision = ExpectedRevision + 1;
    State.Jobs.Plan = MoveTemp(Next);
    TSet<FString> Notified;
    for (const auto& Item : State.Jobs.Plan.Actions)
        if (!Notified.Contains(Item.ContractId))
        {
            Notified.Add(Item.ContractId);
            RecordJobEvent(State, Item.ContractId, TEXT("planChanged"));
        }
    Message = TEXT("Operational plan saved. Actual pickup and delivery still require a terminal handover.");
    return true;
}

bool FContractRuntime::SetActiveJobPriority(const FString& ContractId, int32 Priority)
{
    check(IsInGameThread());
    const auto* Job = Find(ContractId);
    if (!Job || !Job->Active() || Priority < 0 || Priority > 2) return false;
    if (State.Jobs.Priorities.FindRef(ContractId) == Priority) return true;
    if (Priority == 0) State.Jobs.Priorities.Remove(ContractId);
    else State.Jobs.Priorities.Add(ContractId, Priority);
    RecordJobEvent(State, ContractId, TEXT("priorityChanged"));
    return true;
}

bool FContractRuntime::ArchiveActiveJob(const FString& ContractId)
{
    check(IsInGameThread());
    const auto* Job = Find(ContractId);
    if (!Job || !IsJob(*Job) || (Job->Stage() != Stage::Settled && Job->Stage() != Stage::Cancelled && Job->Stage() != Stage::Failed))
        return false;
    if (!State.Jobs.Archived.Contains(ContractId))
    {
        State.Jobs.Archived.Add(ContractId);
        RecordJobEvent(State, ContractId, TEXT("archived"));
    }
    return true;
}

FString FContractRuntime::CheckActiveJobReassignment(const FString& ContractId, const FString& VehicleId) const
{
    const auto* Job = Find(ContractId);
    if (!Job || !Job->Active()) return TEXT("JobUnavailable");
    if (VehicleId.IsEmpty()) return TEXT("VehicleUnavailable");
    if (VehicleId == Vessel) return Eligible(Job->Terms) ? TEXT("CurrentVessel") : TEXT("VehicleIncompatible");
    if (Job->Stage() != Stage::Reserved) return TEXT("CargoTransferUnsupported");
    return TEXT("FleetReassignmentUnsupported");
}

TSharedPtr<FJsonObject> FContractRuntime::GetActiveJobsSnapshot(const FString& AtNode) const
{
    auto Result = GetJobsPage(AtNode, FString(), FString(), FString(), 0, 200);
    Result->SetNumberField(TEXT("schemaVersion"), 1);
    Result->SetStringField(TEXT("source"), TEXT("snapshot"));
    Result->SetStringField(TEXT("currentFacility"), AtNode);
    Result->SetNumberField(TEXT("worldTime"), State.WorldSeconds);
    Result->SetNumberField(TEXT("eventSequence"), State.Jobs.NextEventSequence - 1);
    Result->SetStringField(TEXT("vehicleId"), Vessel);
    Result->SetNumberField(TEXT("loadedKg"), LoadedKg());
    Result->SetNumberField(TEXT("loadedM3"), LoadedM3());
    Result->SetNumberField(TEXT("maxKg"), MaxKg);
    Result->SetNumberField(TEXT("maxM3"), MaxM3);
    TArray<TSharedPtr<FJsonValue>> Events;
    for (const auto& Event : State.Jobs.Events) Events.Add(MakeShared<FJsonValueObject>(JobEvent(Event)));
    Result->SetArrayField(TEXT("events"), MoveTemp(Events));
    if (Network.Contains(AtNode))
    {
        const bool Saved = State.Jobs.Plan.Revision > 0;
        const auto Plan = Saved ? State.Jobs.Plan : SuggestActiveJobPlan(AtNode);
        const auto Evaluation = EvaluateActiveJobPlan(AtNode, Plan);
        auto Value = PlanJson(Plan, Evaluation);
        Value->SetBoolField(TEXT("saved"), Saved);
        Result->SetObjectField(TEXT("plan"), Value);
        TMap<FString, const ActiveJobs::PlanStop*> LastStops;
        for (const auto& Stop : Evaluation.stops)
            if (Stop.action.type == ActiveJobs::ActionType::Deliver && Stop.action.deadline > 0.)
                LastStops.Add(Wide(Stop.action.jobId), &Stop);
        for (const auto& JobValue : Result->GetArrayField(TEXT("jobs")))
        {
            const auto Job = JobValue->AsObject();
            double Deadline = 0.;
            Job->TryGetNumberField(TEXT("deliveryDeadline"), Deadline);
            const auto* Stop = LastStops.FindRef(Job->GetStringField(TEXT("id")));
            Job->SetStringField(TEXT("deadlineRisk"), Stop ? RiskCode(Stop->risk) :
                Deadline > 0. && State.WorldSeconds > Deadline ? TEXT("Overdue") : TEXT("Unknown"));
            if (Stop)
            {
                Job->SetNumberField(TEXT("completionEstimate"), Stop->departure);
                Job->SetNumberField(TEXT("slackSeconds"), Stop->slack);
            }
        }
    }
    return Result;
}

FString FContractRuntime::ExportActiveJobs(const FString& AtNode) const
{
    const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logistics"));
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString Path = FPaths::Combine(Directory, TEXT("active-jobs.json"));
    FString Text;
    const auto Writer = TJsonWriterFactory<>::Create(&Text);
    if (!FJsonSerializer::Serialize(GetActiveJobsSnapshot(AtNode).ToSharedRef(), Writer)) return {};
    return FFileHelper::SaveStringToFile(Text, *Path) ? Path : FString();
}
