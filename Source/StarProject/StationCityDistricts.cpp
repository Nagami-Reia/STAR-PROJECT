#include "StationCity.h"
#include "SurveyOrbitalStation.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

void UStationCity::BuildDistricts(USceneComponent* Wheel)
{
    using namespace MeridianHabitat;
    const TCHAR* Names[]={TEXT("CourtHouse"),TEXT("StoreHall"),TEXT("WindowLoggia")};
    UStaticMesh* Models[3];
    for(int I=0;I<3;++I)Models[I]=LoadObject<UStaticMesh>(nullptr,*(FString(TEXT("/Game/Survey/OrbitalStation/City/SM_"))+Names[I]));
    // Six strips with open parallel streets. Bay boundaries and the centre of
    // each block have wider cross-streets. The addresses along the two legacy
    // shopfronts retain their original doors, furniture and window-side path.
    const FVector2D Strips[]={{-103.7,-81.1},{-79.6,-42.4},{-40.7,-2.5},{2.5,40.7},{42.4,79.6},{81.1,103.7}};
    TMap<int,UHierarchicalInstancedStaticMeshComponent*> Batches;
    for(int Stop:{1,2})for(int Bay=-22;Bay<=22;++Bay) {
        const double Centre=3.*Bay,Lo=FMath::Max(-HalfArc,Centre-1.5),Hi=FMath::Min(HalfArc,Centre+1.5);
        for(int Half:{0,1}) {
            const double CrossStreet=Bay==0?.245:.048;
            const double Left=Half?Centre+CrossStreet:Lo+.048,Right=Half?Hi-.048:Centre-CrossStreet;
            if(Right<=Left)continue;
            const double Bearing=(Stop==1?0.:180.)+(Left+Right)*.5;
            // A tangent rectangle subtends this exact angle. Use the chord's
            // (shorter) length when reporting area on the cylindrical deck.
            const double Length=2.*FloorRadius*FMath::Sin(FMath::DegreesToRadians((Right-Left)*.5));
            for(int Band=0;Band<UE_ARRAY_COUNT(Strips);++Band) {
                if(Band>=4 && Bay>=0 && Bay<=(Stop==1?1:2))continue;
                const bool Loggia=Band==0 || Band==5;
                const int Model=Loggia?2:Stop==1?0:1;
                if(!Models[Model])continue;
                const auto Strip=Strips[Band];
                const double Width=Strip.Y-Strip.X;
                const auto Deck=DeckFrame((Strip.X+Strip.Y)*.5,Bearing);
                const FVector Offset(0.,0.,-3.);
                const FBox Bounds=Models[Model]->GetBoundingBox();
                const FVector Size=Bounds.GetSize()*.01;
                if(Size.X<=0. || Size.Y<=0.)continue;
                const int Chunk=(Bay+22)/2;
                // Keep the instance buffer close to the rendered shopfront. Six bays previously
                // put the corner of a nearby window hundreds of metres from its batch origin.
                const auto GroupFrame=DeckFrame((Strip.X+Strip.Y)*.5,(Stop==1?0.:180.)-66.+6.*Chunk+1.5);
                const int Key=Stop*1000+Band*32+Chunk;
                auto*& Group=Batches.FindOrAdd(Key);
                if(!Group) {
                    Group=NewObject<UHierarchicalInstancedStaticMeshComponent>(Station);
                    Group->SetupAttachment(Wheel);Group->SetRelativeTransform(GroupFrame);Group->SetStaticMesh(Models[Model]);
                    Group->SetMobility(EComponentMobility::Movable);Group->SetCanEverAffectNavigation(false);
                    Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Group->SetCullDistances(52000,66000);Group->bAutoRebuildTreeOnInstanceChanges=false;
                    Group->SetCastShadow(false);Districts.Add(Group);
                }
                const FVector Scale(Width/Size.X,Length/Size.Y,1.);
                // Mirror the inboard bench on the western glass promenade.
                const FQuat Orientation=Loggia && Band==0?FQuat(FVector::ZAxisVector,UE_DOUBLE_PI):FQuat::Identity;
                FTransform Lot=FTransform(Orientation,Offset,Scale)*Deck;
                if(Group->AddInstance(Lot.GetRelativeTransform(GroupFrame))==INDEX_NONE)continue;
                Parcels.Add({Models[Model],Lot});
                DistrictFootprint+=Size.X*Scale.X*Size.Y*Scale.Y;
                auto Fixture=[&](FVector At,FVector Aim,EParcelLamp Type) {
                    const auto Q=Lot.GetRotation()*FRotationMatrix::MakeFromXY(Aim,FVector::YAxisVector).ToQuat();
                    const auto Location=Lot.TransformPosition(At*100.);
                    LampCells.FindOrAdd(LampCell(Location*.01)).Add(DistrictLamps.Add({FTransform(Q,Location),Type}));
                };
                if(Loggia) {
                    for(double Y:{-14.,12.})Fixture({-9.59,Y,2.01},{.72,0,-.69},EParcelLamp::Loggia);
                } else {
                    for(double Y:{-13.,13.})Fixture({0,Y,Model==0?10.17:8.77},-FVector::ZAxisVector,EParcelLamp::Street);
                    for(double Side:{-1.,1.})for(double Y:{-10.8,10.8})
                        Fixture({Side*16.36,Y,2.55},{Side*.08,0,-1.},EParcelLamp::Entrance);
                }
            }
        }
    }
    for(auto& G:Districts){G->RegisterComponent();G->BuildTreeIfOutdated(false,true);}
}

void UStationCity::StreamBuildings()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    const APawn* Pilot=PC?PC->GetPawn():nullptr;
    if(!Pilot)return;
    // Use the actual pedestrian, including an immediate teleport or restore.
    // Retire dormant colliders without transporting a thousand multi-shape
    // kinematic bodies around the spindle on every physics tick.
    FVector P=Station->WheelFrame().InverseTransformPosition(Pilot->GetActorLocation());
    if(FMath::Abs(P.X)>17000. || FMath::Abs(FVector2D(P.Y,P.Z).Size()-MeridianHabitat::FloorRadius*100.)>9700.)
        P=FVector::ZeroVector;
    if((P-LastPedestrian).SizeSquared()<FMath::Square(180.))return;
    LastPedestrian=P;
    TArray<int,TInlineAllocator<24>> Wanted;
    for(int I=0;I<Parcels.Num();++I)if((Parcels[I].Pose.GetLocation()-P).SizeSquared()<FMath::Square(5800.))
        Wanted.Add(I);
    for(int I=0;I<SolidParcels.Num();++I)if(SolidParcels[I]!=INDEX_NONE && !Wanted.Contains(SolidParcels[I])){
        NearBuildings[I]->SetCollisionEnabled(ECollisionEnabled::NoCollision);SolidParcels[I]=INDEX_NONE;
    }
    for(int I:Wanted)if(!SolidParcels.Contains(I)) {
        int Slot=SolidParcels.Find(INDEX_NONE);
        if(Slot==INDEX_NONE) {
            auto* C=NewObject<UStaticMeshComponent>(Station);C->SetupAttachment(Station->ResidenceParent(1));
            C->SetMobility(EComponentMobility::Movable);C->SetVisibility(false);C->SetCastShadow(false);
            C->SetCanEverAffectNavigation(false);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetCollisionResponseToAllChannels(ECR_Block);C->RegisterComponent();
            Slot=NearBuildings.Add(C);SolidParcels.Add(INDEX_NONE);
        }
        auto* C=NearBuildings[Slot].Get();C->SetStaticMesh(Parcels[I].Mesh);C->SetRelativeTransform(Parcels[I].Pose);
        C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);SolidParcels[Slot]=I;
    }
}
