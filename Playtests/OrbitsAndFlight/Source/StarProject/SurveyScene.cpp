#include "SurveyScene.h"
#include "SurveyWorld.h"
#include "SurveyPort.h"
#include "SurveySettlement.h"
#include "SurveyFieldDistrict.h"
#include "SurveyGeology.h"
#include "QuarryBasaltOutcrop.h"
#include "EngineUtils.h"

namespace
{
    void SetResidentActor(AActor& Actor, bool Visible)
    {
        Actor.SetActorHiddenInGame(!Visible);
        Actor.SetActorEnableCollision(Visible);
    }
}

double USurveyScene::Time(const UWorld* World)
{
    const auto* Scene = World ? World->GetSubsystem<USurveyScene>() : nullptr;
    return Scene ? Scene->Seconds : 0.;
}

void USurveyScene::ShowBody(ESurveyBody Body)
{
    UWorld* World = GetWorld();
    Resident = Body;
    for (TActorIterator<ASurveyPlanet> It(World); It; ++It)
    {
        const bool Active = It->BodyId==Body;
        SetResidentActor(**It,Active);
        It->SetActorTickEnabled(Active);
        It->SetAtmosphereActive(Active);
    }
    for (TActorIterator<ASurveyFieldDistrict> It(World); It; ++It) SetResidentActor(**It,It->Planet()==Body);
    const bool Home = Body==ESurveyBody::Meridian;
    for (TActorIterator<ASurveyPort> It(World); It; ++It) SetResidentActor(**It,Home);
    for (TActorIterator<ASurveySettlement> It(World); It; ++It) SetResidentActor(**It,Home);
    for (TActorIterator<ASurveyGeology> It(World); It; ++It) SetResidentActor(**It,Home);
    for (TActorIterator<AQuarryBasaltOutcrop> It(World); It; ++It) SetResidentActor(**It,Home);
}

void USurveyScene::CentreSpace(const FVector& P)
{
    if (Resident==ESurveyBody::DeepSpace && FVector::DistSquared(P,SpaceOriginM)>FMath::Square(500000.))
        SpaceOriginM = P;
}

FQuat USurveyScene::Axes() const
{
    return SurveyEphemeris::BodyRotation(Resident,Seconds);
}

FVector USurveyScene::ProjectM(const FVector& P) const
{
    if (!SurveySystem::IsPlanet(Resident)) return P-SpaceOriginM;
    return Axes().UnrotateVector(P-SurveyEphemeris::Planet(Resident,Seconds).PositionM)
        +SurveySystem::StageCentreM(Resident,GetWorld());
}

FVector USurveyScene::UnprojectM(const FVector& P) const
{
    if (!SurveySystem::IsPlanet(Resident)) return P+SpaceOriginM;
    return SurveyEphemeris::Planet(Resident,Seconds).PositionM
        +Axes().RotateVector(P-SurveySystem::StageCentreM(Resident,GetWorld()));
}
