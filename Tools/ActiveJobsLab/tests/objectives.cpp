#include "../../../Source/StarProject/Logistics/ActiveJobObjectives.h"

#include <cassert>
#include <iostream>

using namespace ActiveJobs;

int main()
{
    JobEvidence job;
    job.id = "job-01";
    job.origin = "Aster";
    job.destination = "Mine";
    job.pickupPoint = "Aster/PICKUP";
    job.deliveryPoint = "Mine/DELIVERY";
    job.total = job.waiting = 3;

    const auto project = [&]()
    {
        auto result = ProjectJob(job);
        assert(IsValidObjectiveGraph(result.objectives));
        return result;
    };
    auto view = project();
    assert(view.lifecycle == Lifecycle::AwaitingPickup);
    assert(view.nextAction && view.nextAction->type == ObjectiveType::TravelToPickup);
    job.atPickup = true;
    view = project();
    assert(view.nextAction->type == ObjectiveType::PickUpCargo);
    assert(view.objectives[0].evidence == "VerifiedFacilityArrival");
    assert(view.objectives[1].completed == 0);

    job.stage = Stage::InTransit;
    job.waiting = 2;
    job.aboard = job.pickedUp = 1;
    job.partial = false;
    view = project();
    assert(view.nextAction->type == ObjectiveType::PickUpCargo);
    assert(view.objectives[2].status == ObjectiveStatus::Locked);
    job.partial = true;
    view = project();
    assert(view.lifecycle == Lifecycle::PartiallyPickedUp);
    assert(view.nextAction->type == ObjectiveType::TravelToDestination);
    assert(IsActionable(view.objectives[1], view.objectives));
    assert(IsActionable(view.objectives[2], view.objectives));

    job.atPickup = false;
    job.atDelivery = true;
    job.earliestDelivery = 100;
    view = project();
    assert(view.objectives[3].status == ObjectiveStatus::Blocked);
    assert(view.objectives[3].completed == 0);
    assert(view.nextAction->type == ObjectiveType::TravelToPickup);
    job.now = 150;
    job.deliveryDeadline = 120;
    view = project();
    assert(view.nextAction->type == ObjectiveType::DeliverCargo);
    assert(view.nextAction->warnings[0] == "Overdue");
    assert(view.objectives[3].completed == 0);

    job.delivered = 1;
    job.aboard = 0;
    view = project();
    assert(view.lifecycle == Lifecycle::PartiallyDelivered);
    assert(view.objectives[3].completed == 1);
    assert(view.nextAction->type == ObjectiveType::TravelToPickup);
    job.atDelivery = false;

    job.waiting = 1;
    job.aboard = 1;
    job.pickedUp = 2;
    job.stage = Stage::Returning;
    view = project();
    assert(view.lifecycle == Lifecycle::RecoveryRequired);
    assert(view.nextAction->type == ObjectiveType::TravelToReturn);
    job.atPickup = true;
    view = project();
    assert(view.nextAction->interaction == "ReturnCargo");
    const auto cancelledWithoutReturn = [&]()
    {
        auto invalid = job;
        invalid.stage = Stage::Cancelled;
        return ProjectJob(invalid);
    }();
    assert(cancelledWithoutReturn.lifecycle == Lifecycle::RecoveryRequired);
    assert(cancelledWithoutReturn.nextAction->blocking[0] == "InvalidCargoOrJobReference");

    job.stage = Stage::Cancelled;
    job.aboard = 0;
    job.waiting = 2;
    job.returned = 1;
    view = project();
    assert(view.lifecycle == Lifecycle::Cancelled);
    assert(!view.nextAction);
    assert(view.objectives.back().status == ObjectiveStatus::Completed);

    job.delivered = job.pickedUp = job.total;
    job.waiting = job.returned = 0;
    job.stage = Stage::Delivered;
    view = project();
    assert(view.lifecycle == Lifecycle::AwaitingInspection);
    assert(view.nextAction->interaction == "AwaitInspection");
    job.stage = Stage::Inspected;
    view = project();
    assert(view.lifecycle == Lifecycle::ReadyForSettlement);
    assert(view.nextAction->interaction == "AwaitSettlement");
    job.stage = Stage::Settled;
    job.settlementReference = "job-01/settlement";
    view = project();
    assert(view.lifecycle == Lifecycle::Completed);
    assert(view.objectives.back().evidence == "job-01/settlement");
    assert(!view.nextAction);

    auto invalidGraph = view.objectives;
    invalidGraph.front().prerequisites = {invalidGraph.back().id};
    assert(!IsValidObjectiveGraph(invalidGraph));
    invalidGraph.front().prerequisites = {"unknown"};
    assert(!IsValidObjectiveGraph(invalidGraph));
    invalidGraph = view.objectives;
    invalidGraph[1].prerequisiteMinimums = {2};
    assert(!IsValidObjectiveGraph(invalidGraph));
    invalidGraph = view.objectives;
    invalidGraph[1].id = invalidGraph[0].id;
    assert(!IsValidObjectiveGraph(invalidGraph));

    std::cout << "Active job objective projection and DAG tests passed.\n";
}
