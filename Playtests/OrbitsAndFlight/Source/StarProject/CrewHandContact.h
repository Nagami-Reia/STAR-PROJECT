#pragma once

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"

namespace CrewHandContact
{
template<typename Action>
void OnTouch(AActor& Owner,Action&& Apply)
{
    FTimerHandle Timer;
    Owner.GetWorldTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(&Owner,Forward<Action>(Apply)),.28f,false);
}
}
