#include "SurveyJournal.h"
#include "SurveyScene.h"
#include "Engine/World.h"
#include "BoardingExtension.h"
#include "SurveyTerrain.h"
#include "SurveyWeather.h"
#include "RedbankDust.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "Misc/SecureHash.h"
#include "PlatformFeatures.h"
#include "SaveGameSystem.h"
#include <algorithm>

namespace
{
    constexpr uint8 JournalSeal[]={'S','T','A','R','J','N','L',1};
    constexpr int32 SealSize=sizeof(JournalSeal)+sizeof(uint32)*2;

    bool HasJournalPayload(const TArray<uint8>& Data)
    {
        // UE 5.8 tagged SaveGame archives end the root property list with None and the absent object GUID.
        static constexpr uint8 EndTag[]={5,0,0,0,'N','o','n','e',0,0,0,0,0};
        static constexpr ANSICHAR ClassName[]="/Script/StarProject.SurveyJournal";
        if (Data.Num()<4+sizeof(ClassName)+sizeof(EndTag) || FMemory::Memcmp(Data.GetData(),"GVAS",4)!=0 ||
            FMemory::Memcmp(Data.GetData()+Data.Num()-sizeof(EndTag),EndTag,sizeof(EndTag))!=0) return false;
        const uint8* Begin=Data.GetData();
        const uint8* End=Begin+Data.Num()-sizeof(EndTag);
        return std::search(Begin,End,ClassName,ClassName+sizeof(ClassName))!=End;
    }
}

bool USurveyJournal::WriteSlot(const FString& Slot)
{
    TArray<uint8> Data;
    if (!Valid() || !UGameplayStatics::SaveGameToMemory(this,Data)) return false;
    const uint32 Length=Data.Num(), Checksum=FCrc::MemCrc32(Data.GetData(),Data.Num());
    Data.Append(JournalSeal,UE_ARRAY_COUNT(JournalSeal));
    Data.Append(reinterpret_cast<const uint8*>(&Length),sizeof(Length));
    Data.Append(reinterpret_cast<const uint8*>(&Checksum),sizeof(Checksum));
    return UGameplayStatics::SaveDataToSlot(Data,Slot,0);
}

USurveyJournal* USurveyJournal::ReadNewest(const FString& Profile, bool& bDamaged)
{
    bDamaged=false;
    USurveyJournal* Best=nullptr;
    for (int32 I=0; I<2; ++I)
    {
        const FString Slot=Profile+FString::FromInt(I);
        if (USurveyJournal* Candidate=ReadSlot(Slot))
        {
            if (!Best || Candidate->Generation>Best->Generation) Best=Candidate;
        }
        else if (UGameplayStatics::DoesSaveGameExist(Slot,0)) bDamaged=true;
    }
    return Best;
}

static bool BackupSlots(const FString& Profile,const FString& Suffix)
{
    auto* Storage=IPlatformFeaturesModule::Get().GetSaveGameSystem();
    if (!Storage) return false;
    for (int32 I=0; I<2; ++I)
    {
        const FString Source=Profile+FString::FromInt(I);
        if (!UGameplayStatics::DoesSaveGameExist(Source,0)) continue;
        TArray<uint8> Bytes;
        if (!Storage->LoadGame(false,*Source,0,Bytes)) return false;
        FSHAHash Hash;
        FSHA1::HashBuffer(Bytes.GetData(),Bytes.Num(),Hash.Hash);
        const FString Backup=Source+Suffix+Hash.ToString();
        TArray<uint8> ReadBack;
        if (Storage->LoadGame(false,*Backup,0,ReadBack) && ReadBack==Bytes) continue;
        if (!Storage->SaveGame(false,*Backup,0,Bytes) ||
            !Storage->LoadGame(false,*Backup,0,ReadBack) || ReadBack!=Bytes) return false;
    }
    return true;
}

bool USurveyJournal::PreserveDamagedSlots(const FString& Profile)
{
    return BackupSlots(Profile,TEXT("_damaged_"));
}

bool USurveyJournal::ResetProfile(const FString& Profile)
{
    if(!BackupSlots(Profile,TEXT("_reset_"))) return false;
    const FString A=Profile+TEXT("0"), B=Profile+TEXT("1");
    const auto* Left=ReadSlot(A);
    const auto* Right=ReadSlot(B);
    const bool LeftNewest=Left && (!Right || Left->Generation>=Right->Generation);
    for(const FString& Slot : {LeftNewest?B:A,LeftNewest?A:B})
        if(UGameplayStatics::DoesSaveGameExist(Slot,0) && !UGameplayStatics::DeleteGameInSlot(Slot,0)) return false;
    return true;
}

USurveyJournal* USurveyJournal::ReadSlot(const FString& Slot)
{
    TArray<uint8> Data;
    if (!UGameplayStatics::LoadDataFromSlot(Data,Slot,0)) return nullptr;
    const int32 PayloadSize=Data.Num()-SealSize;
    if (PayloadSize>=0 && FMemory::Memcmp(Data.GetData()+PayloadSize,JournalSeal,sizeof(JournalSeal))==0)
    {
        uint32 Length,Checksum;
        FMemory::Memcpy(&Length,Data.GetData()+PayloadSize+sizeof(JournalSeal),sizeof(Length));
        FMemory::Memcpy(&Checksum,Data.GetData()+Data.Num()-sizeof(Checksum),sizeof(Checksum));
        if (Length!=uint32(PayloadSize) || Checksum!=FCrc::MemCrc32(Data.GetData(),PayloadSize)) return nullptr;
        Data.SetNum(PayloadSize,EAllowShrinking::No);
    }
    if (!HasJournalPayload(Data)) return nullptr;
    auto* Journal=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Data));
    return Journal && Journal->Valid() ? Journal : nullptr;
}
void USurveyJournal::MigrateOrbitalCoordinates()
{
    if(Version>=12 || bConvertedLegacyCoordinates) return;
    bConvertedLegacyCoordinates=true;
    const double WeatherAge=Version>=7?Weather.Elapsed:0.;
    EpochSeconds=WeatherAge;
    if(Version>=6)
    {
        const double Offset=FMath::UnwindRadians(Station.PhaseRad-SurveyOrbit::StepPhase(.18,WeatherAge));
        EpochSeconds+=Offset/SurveyOrbit::AngularSpeed();
        if(EpochSeconds < -1.e-6) EpochSeconds+=2.*UE_DOUBLE_PI/SurveyOrbit::AngularSpeed();
        EpochSeconds=FMath::Max(0.,EpochSeconds);
    }
    // In versions 3–11 these were fixed scene positions in metres. Attach a legacy
    // inertial fix to its nearest old world at the new epoch, preserving the local offset.
    const FVector OldCentres[]={{0.,0.,0.},{235000000.,54000000.,22000000.},
        {-370000000.,132000000.,75000000.},{130000000.,-192000000.,-68000000.}};
    auto Nearest=[&](const FVector& P)
    {
        int32 Best=0;
        for(int32 I=1;I<UE_ARRAY_COUNT(OldCentres);++I)
            if(FVector::DistSquared(P,OldCentres[I])<FVector::DistSquared(P,OldCentres[Best])) Best=I;
        return Best;
    };
    auto Fix=[&](FSurveyFix& Point)
    {
        if(Point.Body!=ESurveyBody::DeepSpace) return;
        const int32 I=Nearest(Point.SpacePositionM);
        Point.SpacePositionM=SurveyEphemeris::FromBody(ESurveyBody(I),
            {Point.SpacePositionM-OldCentres[I],FVector::ZeroVector},EpochSeconds).PositionM;
    };
    if(SystemFlight.InTransfer())
    {
        const int32 I=Nearest(SystemFlight.PositionM);
        const auto Anchor=ESurveyBody(I);
        const auto State=SurveyEphemeris::FromBody(Anchor,{SystemFlight.PositionM-OldCentres[I],SystemFlight.VelocityMS},EpochSeconds);
        SystemFlight.InertialM=State.PositionM;
        SystemFlight.InertialMS=State.VelocityMS;
        SystemFlight.bInertial=true;
        const auto Now=SurveyEphemeris::ReferenceAt(State.PositionM,EpochSeconds);
        const FQuat Axes=SurveyEphemeris::BodyRotation(Now,EpochSeconds).Inverse()*SurveyEphemeris::BodyRotation(Anchor,EpochSeconds);
        Forward=Axes.RotateVector(Forward);
        ShipForward=Axes.RotateVector(ShipForward);
        SystemFlight.CabinUp=Axes.RotateVector(SystemFlight.CabinUp);
        PilotLog.HullUp=Axes.RotateVector(PilotLog.HullUp);
        PilotLog.Spin=Axes.RotateVector(PilotLog.Spin);
    }
    Fix(Pilot);
    Fix(Vessel);
    for(auto& Mark:Marks) Fix(Mark.Fix);
}

FVector FSurveyFix::Resolve(const UWorld* World) const
{
    if (Body == ESurveyBody::DeepSpace)
    {
        const auto* Scene=World?World->GetSubsystem<USurveyScene>():nullptr;
        return (Scene?Scene->ProjectM(SpacePositionM):SpacePositionM)*100.;
    }
    const FVector N=Direction.GetSafeNormal();
    return SurveySystem::WorldCm(Body, N*(SurveyTerrain::GroundRadius(N,Body)+Height),World);
}
FSurveyFix FSurveyFix::At(const FVector& P, ESurveyBody Frame, const UWorld* World)
{
    FSurveyFix F;
    F.Body = Frame;
    if (Frame == ESurveyBody::DeepSpace)
    {
        const auto* Scene=World?World->GetSubsystem<USurveyScene>():nullptr;
        F.SpacePositionM = Scene?Scene->UnprojectM(P*.01):P*.01;
        return F;
    }
    const FVector Local = SurveySystem::LocalCm(Frame, P,World);
    F.Direction=Local.GetSafeNormal();
    F.Height=Local.Size()-SurveyTerrain::GroundRadius(F.Direction,Frame);
    return F;
}
bool FSurveyFix::Valid() const
{
    if (Body == ESurveyBody::DeepSpace) return !SpacePositionM.ContainsNaN();
    return SurveySystem::IsLandable(Body) && !Direction.ContainsNaN() && Direction.IsUnit(.001) &&
        FMath::IsFinite(Height) && Height>=-10000. && Height<1.e14;
}

bool FQuarryCommission::Valid() const
{
    if ((bObserved && !Exposure.Valid()) || (bHasCore && !SampleCounter.Valid())) return false;
    return Finding == EQuarryFinding::Unfiled || (IsFiled() && bAccepted && bObserved && bHasCore);
}

FQuarryCommission USurveyJournal::RestoreCommission() const
{
    if (Version >= 2) return QuarryCommission;
    FQuarryCommission Restored;
    for (const FSurveyMark& Mark : Marks)
    {
        if (Mark.Source == TEXT("Exchange dispatch")) Restored.bAccepted = true;
        if (Mark.Source == TEXT("Quarry core record"))
        {
            Restored.bHasCore = true;
            Restored.SampleCounter = Mark.Fix;
        }
    }
    return Restored;
}

bool FWeatherLog::Valid() const
{
    using namespace SurveyWeather;
    constexpr int32 PerBody=FGlobe::Count*FGlobe::ValuesPerColumn;
    if (!FMath::IsFinite(Elapsed) || Elapsed<0. || !FMath::IsFinite(ClimateRemainder) ||
        ClimateRemainder<0. || ClimateRemainder>=15. || ClimateRemainder>Elapsed+1.e-6) return false;
    if (Columns.IsEmpty() && MineDust.IsEmpty()) return Elapsed==0.;
    if (Columns.Num()!=GlobeCount*PerBody || !FRedbankDust::ValidData(MineDust)) return false;
    for (int I=0; I<GlobeCount; ++I)
        if (!FGlobe::ValidData(MakeArrayView(Columns).Slice(I*PerBody,PerBody))) return false;
    return true;
}

bool USurveyJournal::Valid() const
{
    if(Version>=9 && (!FMath::IsFinite(PilotLog.GearExtension) || !FMath::IsWithinInclusive(PilotLog.GearExtension,0.,1.) ||
       !FMath::IsFinite(PilotLog.StairExtension) || !FMath::IsWithinInclusive(PilotLog.StairExtension,0.,1.))) return false;
    if(bTrainRecorded && (!FMath::IsFinite(TrainProgress) || !FMath::IsWithinInclusive(TrainProgress,0.,1.) ||
        (bPassenger && (Flying || Pilot.Body!=ESurveyBody::Meridian)))) return false;
    if (Version>=10 && !Crew.Valid()) return false;
    if (Version>=14 && !PortFlight.Valid()) return false;
    if (Version>=17 && !PowerWatch.Valid()) return false;
    if (Version>=15 && !PilotLog.Airframe.Valid()) return false;
    if (Version>=13 && (!FMath::IsFinite(PilotLog.PropellantKg) || !FMath::IsWithinInclusive(PilotLog.PropellantKg,0.,SurveyLaunch::TankKg))) return false;
    if (Version>=8 && (!FMath::IsFinite(PilotLog.Throttle) || !FMath::IsWithinInclusive(PilotLog.Throttle,0.,1.) ||
        PilotLog.HullUp.ContainsNaN() || PilotLog.Spin.ContainsNaN() ||
        !FMath::IsWithinInclusive(PilotLog.CircuitLeg,0,3) || !FMath::IsWithinInclusive(PilotLog.Assignment,-1,4))) return false;
    if(!FMath::IsFinite(EpochSeconds) || EpochSeconds<0. || Version<1 || Version>CurrentVersion || (Version<3 && Planet!=TEXT("Survey-01")) || Generation<=0 || !Pilot.Valid() || !Vessel.Valid() ||
        Forward.ContainsNaN() || ShipForward.ContainsNaN() || !FMath::IsFinite(Pitch) ||
        Destination<0 || Destination>=20+Marks.Num() || (Version >= 2 && !QuarryCommission.Valid())) return false;
    if (Version >= 3 && (!SystemFlight.Valid() || (SystemFlight.InTransfer() && !Flying) ||
        (Pilot.Body == ESurveyBody::DeepSpace && !SystemFlight.InTransfer()))) return false;
    if (Version>=4 && SystemFlight.CourseMark!=INDEX_NONE && (!SystemFlight.bCoursePlotted ||
        !Marks.IsValidIndex(SystemFlight.CourseMark) || Marks[SystemFlight.CourseMark].Fix.Body!=SystemFlight.Course)) return false;
    if(Version>=6 && (!Station.Valid() || (Station.Attached() &&
        ((Flying==Station.OnFoot() && !(Version>=10 && !Flying && Station.Access==EStationAccess::Berthed &&
               (Crew.Place==ECrewPlace::Cabin || Crew.Place==ECrewPlace::Gangway))) || SystemFlight.InTransfer() || Pilot.Body!=ESurveyBody::Meridian)) ||
        (Station.bCourse && (!SystemFlight.bCoursePlotted || SystemFlight.CourseMark!=INDEX_NONE ||
            SystemFlight.Course!=ESurveyBody::Meridian)))) return false;
    if(Version>=5)
    {
        TSet<ESurveyBody> Seen;
        for(const auto& Survey : Investigations)
        {
            if(!Survey.Valid() || Seen.Contains(Survey.Body)) return false;
            Seen.Add(Survey.Body);
        }
    }
    if (Version>=7)
    {
        if (!Weather.Valid() || (bArchivistSpeaking && (!bAtlasSubmitted || !Station.AtArchive()))) return false;
        if (bAtlasSubmitted && (!QuarryCommission.IsFiled() || Investigations.Num()!=3 ||
            Investigations.ContainsByPredicate([](const auto& B){return !B.IsFiled();}))) return false;
    }
    for(const auto& M:Marks) if(!M.Fix.Valid() || M.Name.IsEmpty() || M.Name.Len()>64) return false;
    return true;
}


bool FSurveyCrewLog::Valid() const
{
    return uint8(Place)<=uint8(ECrewPlace::Gangway) &&
        FMath::IsWithinInclusive(JumpReturnSeconds,0.,3.) &&
        FMath::IsWithinInclusive(Stair,-double(FCrewStairExtension::MaxRisers)/8.,1.) && FMath::IsWithinInclusive(Hatch,0.,1.) &&
        FMath::IsWithinInclusive(Seat,0.,1.) && FMath::IsWithinInclusive(CabinPa,0.,1000000.) &&
        !DeckFeet.ContainsNaN() && DeckFeet.GetAbsMax()<1000.;
}
