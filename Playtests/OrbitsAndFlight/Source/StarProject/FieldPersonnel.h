#pragma once

#include "CoreMinimal.h"

class AActor;
class UStaticMeshComponent;

// Posed civilian staff built from the Epic MetaHuman template (see Tools/ImportFieldPersonnel.py).
// The desk clerk replaces /Game/Survey/SettlementArt/SurveyDeskClerk in place; the archivist lives in
// /Game/Survey/StationArt. Both are plain static meshes with no MetaHuman plugin dependency.
namespace FieldPersonnel
{
    // Places a staff member standing on the owner's local floor point, facing local Yaw (degrees).
    // Returns nullptr when the cooked asset is absent so callers keep working without the staff art.
    UStaticMeshComponent* Place(AActor& Owner,const TCHAR* Folder,const TCHAR* Mesh,FVector LocationCm,float Yaw);
    UStaticMeshComponent* PlaceArchivist(AActor& Owner);
}
