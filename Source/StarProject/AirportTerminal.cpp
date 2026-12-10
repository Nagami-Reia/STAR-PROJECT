#include "SurveyPort.h"

// All dimensions are metres in the airport tangent plane. The train and
// passenger level share one datum, including the original boarding sill.
double ASurveyPort::TransferHeight() const
{
    double High=RailPoint(0).Z-.30;
    for(int I:{0,6})
        High=FMath::Max(High,GetActorTransform().InverseTransformPosition(PadPosition(I)).Z*.01);
    return High+12.;
}

FTransform ASurveyPort::LiftLanding(int Stop) const
{
    const FInteriorStop& S=InteriorStops[Stop];
    const FRotator R(0,S.LandingYaw,0);
    return FTransform(R,(S.Local-R.Vector()*4.)*100.);
}

void ASurveyPort::BuildAirport(TMap<FName,TArray<FTransform>>& Batches)
{
    const FVector Origin=RailPoint(0)-FVector(0,0,.30);
    const double TransferZ=TransferHeight(),Rise=TransferZ-Origin.Z;
    const double Eaves=FMath::Max(20.,Rise+6.);
    const double HallY=GetActorTransform().InverseTransformPosition((PadPosition(0)+PadPosition(3))*.5).Y*.01;
    auto Part=[&](FName Material,FVector P,FVector Size,FQuat Rotation=FQuat::Identity){
        Batches.FindOrAdd(Material).Emplace(Rotation,P*100.,Size);
    };
    auto Box=[&](FName Material,double X,double Y,double Z,double W,double D,double H){
        Part(Material,Origin+FVector(X,Y,Z),{W,D,H});
    };
    auto Beam=[&](FName Material,FVector A,FVector B,double W,double H){
        Part(Material,Origin+(A+B)*.5,{(B-A).Size()+.035,W,H},(B-A).Rotation().Quaternion());
    };
    auto Seat=[&](FVector P,FVector Front){
        const FQuat Facing=FRotationMatrix::MakeFromYZ(-Front,FVector::UpVector).ToQuat();
        Part("CivicSeatBays",P,FVector::OneVector,Facing);
        FCivicLamp Lamp;Lamp.Floor=P.Z;Lamp.Local=P+Front*.34+FVector(0,0,3.10);
        CivicLamps.Add(Lamp);
    };
    auto Pendant=[&](double X,double Y,double Mount){
        const FVector P=Origin+FVector(X,Y,Mount);
        Part("CivicCassettes",P,FVector::OneVector);
        FCivicLamp Lamp;Lamp.Floor=Origin.Z;Lamp.Local=P-FVector(0,0,.32);
        CivicLamps.Add(Lamp);
    };
    // A folded pearl roof surrounds a longitudinal skylight. A lower, narrower
    // volume wraps the express stop, leaving the full eastern tube bore clear.
    Box("Concrete",0,58.75,-2.3,80.,90.5,3.2);
    Box("CivicDeck",0,58.75,-.35,80.,90.5,.70);
    Box("CivicGraphite",0,3.3,8.12,50.,21.2,1.46);
    Box("CivicPearl",0,3.3,9.,52.,22.2,.76);
    Box("CivicLine",0,-7.36,8.26,49.,.08,.14);
    Box("CivicGraphite",0,13.6,(7.4+Eaves)*.5,80.,.46,Eaves-7.4);
    Box("Pane",0,13.28,13.8,77.,.16,7.4);
    Box("CivicPearl",0,13.,Eaves-1.2,81.,1.1,2.4);
    Box("CivicGraphite",0,18.5,6.96,20.,.55,3.16);
    Box("CivicLine",0,18.5,5.40,20.02,.62,.08);
    Box("CivicPearl",0,13.6,7.27,80.,.52,.3);
    Box("CivicGraphite",0,104.,(Rise-.55)*.5,80.,.56,Rise-.55);
    Box("CivicPearl",0,104.,(Eaves+Rise+4.5)*.5,80.,.60,Eaves-Rise-4.5);
    Box("Pane",0,104.,Rise+1.98,17.1,.26,5.08);
    Box("Pane",0,58.75,Eaves+4.,15.6,91.,.18);
    Box("CivicGraphite",0,13.55,Eaves+2.,16.,.45,4.);
    Box("CivicGraphite",0,104.,Eaves+2.,16.,.45,4.);
    // The rear wall doubles as a luminous route diagram. The ribs, seats and
    // diagram sit beyond the through aisle and both landing door clearances.
    Box("CivicPearl",0,103.44,5.65,79.,.72,11.3);
    Box("CivicGraphite",0,102.8,5.8,17.6,.75,9.4);
    Box("Steel",0,102.34,2.35,17.1,.22,2.12);
    Box("CivicLine",0,102.15,9.98,16.96,.16,.095);
    Box("CivicWarm",0,102.15,4.65,16.96,.16,.065);
    for(int I=0;I<24;++I){
        const double A=PI*(I+2)/28.,B=PI*(I+3)/28.;
        Beam("CivicLine",{2.08*FMath::Cos(A),102.29,6.8+2.08*FMath::Sin(A)},
            {2.08*FMath::Cos(B),102.29,6.8+2.08*FMath::Sin(B)},.086,.095);
    }
    Beam("CivicWarm",{-1.11,102.23,7.07},{0,102.23,9.33},.12,.22);
    Beam("CivicWarm",{0,102.23,9.33},{1.11,102.23,7.07},.12,.22);
    Box("CivicPearl",0,12.78,10.18,79.,1.,1.08);
    Box("CivicWarm",0,12.16,10.51,78.,.30,.13);
    Box("CivicPearl",0,12.4,17.71,82.,1.34,.73);
    Box("CivicLine",0,11.67,17.48,80.,.12,.12);
    Box("CivicGraphite",0,12.,14.,48.,1.78,6.42);
    Box("CivicGraphite",0,3.12,9.52,43.,16.,.33);
    for(double Y:{-3.,1.,5.,9.})Box("CivicPearl",0,Y,9.86,43.2,.55,.47);
    for(double Y:{24.,36.,48.,61.,71.,94.}){
        const double H=Y<60.?8.6:10.4;
        Box("CivicGraphite",0,Y,H+.14,13.6,1.16,.37);
        for(double S:{-1.,1.}){
            const double Leg=Y<60.?10.8:17.8;
            Box("CivicPearl",S*Leg,Y,2.42,.86,1.10,4.84);
            Box("CivicGraphite",S*Leg,Y,.44,1.45,1.75,.88);
            Beam("CivicPearl",{S*Leg,Y,4.56},{S*6.52,Y,H+.15},1.12,.75);
            Beam("CivicLine",{S*(Leg-.42),Y,4.48},{S*6.48,Y,H-.24},.31,.075);
            Box("CivicGraphite",S*Leg,Y-.60,2.59,.39,.13,3.34);
            Box("CivicWarm",S*Leg,Y-.69,2.67,.112,.065,2.72);
            Box("Steel",S*5.9,Y,(Eaves+H)*.5,.12,.14,Eaves-H);
            Pendant(S*4.28,Y,H-.055);
        }
        Pendant(0,Y,H-.055);
    }
    for(int Side:{-1,1}){
        const double S=Side;
        const FName Stripe=Side<0?"CivicIris":"CivicLine";
        for(int I=0;I<10;++I){
            const double X=10.+I*3.05;
            Box("Steel",S*X,102.86,5.6,.75,.9,11.2);
            Box("CivicPearl",S*X,102.26,5.8,.54,.34,10.8);
            Box(Stripe,S*X,102.02,6.,.13,.14,7.);
        }
        Box(Stripe,S*4.5,102.13,3.95,7.9,.12,.065);
        for(int I=0;I<6;++I)Box("CivicWarm",S*(1.+I*1.38),102.03,3.95,.23,.11,.23);
        // Layered, chamfered end pylons frame the inset station volume without
        // touching the train envelope on the east side of the building.
        Box("CivicPearl",S*32.2,11.9,9.6,15.22,3.3,19.25);
        Box("Solar",S*32.2,10.03,9.72,11.6,.55,15.5);
        Box("CivicGraphite",S*32.2,9.52,9.72,8.,.55,15.54);
        Box(Stripe,S*32.2,9.18,9.72,.38,.33,13.8);
        for(double J:{-1.,1.}){
            Box("CivicPearl",S*32.2+J*4.4,9.04,8.47,1.03,1.48,13.04);
            Beam("CivicPearl",{S*32.2+J*4.4,9.04,14.7},{S*32.2+J*2.23,9.04,17.43},1.48,1.);
        }
        Box("CivicPearl",S*12.8,12.26,14.,.85,2.72,6.64);
        Box("CivicPearl",S*23.78,12.14,14.,1.27,2.72,6.64);
        Box("CivicGraphite",S*22.42,3.47,9.67,.84,19.,.62);
        Box(Stripe,S*22.42,3.47,10.02,.33,18.,.08);
        Box("CivicPearl",S*23.57,-6.86,4.24,1.29,1.67,8.48);
        Box("Pane",S*32.,13.6,3.64,16.,.18,7.28);
        Box("CivicPearl",S*27.75,104.,Rise+1.98,24.5,.56,5.06);
        Box("Pane",S*39.8,58.75,Eaves*.5,.22,90.5,Eaves);
        Box("CivicPearl",S*39.82,58.75,.63,.74,91.,1.26);
        Box("CivicGraphite",S*39.86,58.75,6.45,.7,91.,.62);
        Box("CivicPearl",S*39.92,58.75,Eaves-1.9,1.4,92.,3.8);
        Box(Stripe,S*40.67,58.75,Eaves-3.5,.12,91.,.15);
        Box("CivicGraphite",S*24.,58.75,Eaves,33.,92.,1.18);
        Box("CivicPearl",S*25.,58.75,Eaves+.71,35.,94.,.58);
        Box("Pane",S*7.8,58.75,Eaves+2.,.16,91.,4.);
        Box("CivicPearl",S*7.85,58.75,Eaves+4.,.8,92.5,.68);
        Box("CivicLine",S*7.62,58.75,Eaves+3.55,.18,91.,.14);
        Box("CivicGraphite",S*30.,59.,Eaves+1.43,11.,78.,.9);
        for(int Bay=0;Bay<10;++Bay){
            const double Y=14.+Bay*9.95;
            Box("CivicGraphite",S*39.68,Y,Eaves*.5,.64,.48,Eaves);
            Box("CivicPearl",S*38.85,Y,5.3,1.35,.86,10.6);
            Beam("CivicPearl",{S*38.85,Y,10.3},{S*32.,Y,Eaves-.62},.90,1.28);
            Beam("CivicGraphite",{S*37.75,Y,10.25},{S*31.38,Y,Eaves-.8},.92,.25);
            Box("CivicPearl",S*20.,Y,Eaves-.87,25.4,.93,.68);
            Box("CivicWarm",S*20.,Y,Eaves-1.24,21.4,.31,.065);
            Box("CivicPearl",S*4.,Y,Eaves+3.9,8.,.38,.43);
            Box("CivicPearl",S*7.86,Y,Eaves+1.46,.42,.43,4.66);
            Box("CivicPearl",S*30.,Y,Eaves+1.95,11.4,.35,.18);
            Box("CivicGraphite",S*40.3,Y,9.4,1.4,1.35,18.8);
        }
        // Paired, colour-coded luminous floor inlays branch towards the two
        // lift banks. Keep the central spine and the platform gates clear.
        for(double Offset:{-.07,.07}){
            const FName Finish=Offset<0?"CivicGraphite":Stripe;
            const double X=2.85+Offset;
            Beam(Finish,{S*X,13.55,.016},{S*X,52.,.016},.115,.022);
            Beam(Finish,{S*X,52.,.016},{S*(12.+Offset),61.15,.016},.115,.022);
            Beam(Finish,{S*(12.+Offset),61.15,.016},{S*(12.+Offset),79.4,.016},.115,.022);
        }
        for(double Y:{28.,40.,52.,64.,76.,91.}){
            Seat(Origin+FVector(S*21.,Y,0),{-S,0,0});
            Seat(Origin+FVector(S*34.,Y,0),{-S,0,0});
            Box("CivicGraphite",S*24.,Y,3.6,1.5,1.35,7.2);
            Box("CivicPearl",S*24.,Y,4.12,1.65,1.51,4.8);
            Box(Stripe,S*23.14,Y,4.,.055,.8,3.68);
        }
        Box("CivicGraphite",S*29.5,57.,7.53,16.,77.,.82);
        Box("CivicPearl",S*29.5,57.,8.16,16.4,77.6,.64);
        Box(Stripe,S*21.43,57.,7.52,.15,76.,.16);
        for(double Y:{28.,43.,58.}){
            Box("CivicGraphite",S*17.,Y,.52,2.35,6.,1.04);
            Box("CivicPearl",S*17.,Y,1.08,2.44,6.2,.11);
            Box("CivicWarm",S*15.81,Y,.85,.044,5.85,.06);
            for(double J:{-1.44,1.44}){
                Box("Steel",S*17.,Y+J,1.37,.14,.22,.48);
                Box("CivicGraphite",S*17.,Y+J,1.66,.16,1.44,.79);
                Box("CivicLine",S*16.9,Y+J,1.66,.06,1.26,.61);
            }
        }
        Box("CivicGraphite",S*12.,75.,8.9,14.,.45,1.97);
        Box(Stripe,S*12.,75.,7.88,14.1,.50,.10);
        for(double DX:{-6.4,6.4})Box("Steel",S*12.+DX,75.,(Eaves+9.86)*.5,.14,.16,Eaves-9.86);
        for(double Y:{26.,38.,50.,62.,74.,86.}){
            Box("Steel",S*26.5,Y,.025,13.5,.087,.047);
            Box("CivicWarm",S*20.,Y,.036,.68,.10,.054);
        }
        for(double Y:{29.,33.,37.,41.,45.,49.,53.})
            Box("Steel",S*6.25,Y,.012,5.98,.046,.018);
    }
    // Independent passenger cores. The gate at each pad faces its own
    // flight well; opposite gates stand back-to-back in the shared hall.
    for(int Wing=0;Wing<2;++Wing){
        const int Side=Wing?1:-1;
        const FName Net=Wing?"AirEast":"AirWest", Stripe=Wing?"CivicLine":"CivicIris";
        const FVector Hub=Origin+FVector(Side*12.,83.,0);
        const double FarX=GetActorTransform().InverseTransformPosition(PadPosition(Wing?8:0)).X*.01;
        for(int N=0;N<=6;++N){
            const int Pad=Wing*6+N-1;
            const int Out=N>3?1:-1;
            FVector Base=Hub;
            if(N){
                Base=GetActorTransform().InverseTransformPosition(PadPosition(Pad))*.01;
                Base.Y=HallY+Out*3.32;
            }
            FInteriorStop& Stop=InteriorStops.AddDefaulted_GetRef();
            Stop.Network=Net;Stop.LandingYaw=Out*90.f;
            Stop.Label=N?FString::Printf(TEXT("Hangar %02d / %s lift"),Pad+1,Wing?TEXT("East"):TEXT("West")):
                FString(Wing?TEXT("Airport / East lifts"):TEXT("Airport / West lifts"));
            Stop.Local=Base+FVector(0,Out*4.,0);
            const FTransform Frame=LiftLanding(InteriorStops.Num()-1);
            auto Fit=[&](FName Material,FVector P,FVector Size){
                Part(Material,Frame.TransformPosition(P*100.)*.01,Size,Frame.GetRotation());
            };
            const double H=TransferZ-Base.Z-.46;
            Fit("CivicGraphite",{-2.33,0,H*.5},{.36,6.28,H});
            for(int S:{-1,1}){
                Fit("CivicPearl",{0,S*2.98,H*.5},{4.89,.38,H});
                Fit("CivicGraphite",{2.14,S*2.08,1.36},{.18,1.94,2.72});
                Fit("CivicPearl",{2.29,S*2.14,1.35},{.15,1.76,2.70});
                Fit("Bronze",{2.31,S*1.17,1.35},{.24,.14,2.70});
                Fit(Stripe,{2.45,S*1.17,2.12},{.044,.086,.84});
                Fit("CivicGraphite",{2.34,S*2.91,H*.5},{.47,.34,H});
                Fit(Stripe,{2.59,S*2.91,H*.5},{.056,.11,H-.35});
                Fit(Stripe,{N?4.73:3.10,S*1.05,.023},{N?4.42:1.4,.067,.032});
            }
            Fit("CivicPearl",{2.18,0,(H+2.7)*.5},{.36,5.88,H-2.7});
            Fit("CivicGraphite",{2.38,0,3.26},{.19,5.62,.97});
            Fit("CivicWarm",{2.49,0,2.81},{.09,4.25,.047});
            Fit("CivicGraphite",{2.45,1.68,1.44},{.17,.57,.86});
            Fit("AmberLight",{2.56,1.68,1.30},{.08,.27,.18});
            Fit("CivicGraphite",{2.42,0,6.22},{.14,4.28,3.7});
            Fit(Stripe,{2.52,0,4.53},{.07,4.13,.09});
            if(!N){
                Fit("CivicGraphite",{2.43,0,(H+8.32)*.5},{.21,3.8,H-8.32});
                for(int J=0;J<5;++J)Fit("Steel",{2.59,0,8.7+.55*J},{.19,3.5,.21});
            }
            if(N){
                for(double S:{-1.,1.}){
                    Fit("CivicPearl",{8.39,S*3.54,2.43},{1.06,.88,4.86});
                    Fit(Stripe,{8.39,S*3.06,2.19},{.93,.09,4.18});
                    Seat(Base+FVector(S*9.,Out*4.8,0),{-S,0,0});
                }
                Fit("CivicGraphite",{8.36,0,4.98},{1.08,8.,1.12});
                Fit("CivicWarm",{8.36,0,4.43},{1.15,6.,.05});
                Fit("CivicGraphite",{9.31,0,5.64},{.57,11.,2.2});
                for(double S:{-1.,1.}){
                    Fit("CivicPearl",{9.55,S*4.4,2.26},{1.08,2.4,4.52});
                    Fit(Stripe,{10.12,S*3.51,2.29},{.11,.19,4.11});
                    Fit("Steel",{10.05,S*5.19,2.26},{.35,.53,4.52});
                }
                Fit("CivicPearl",{5.35,0,8.72},{6.3,11.2,.49});
                for(double X:{3.1,5.25,7.4})
                    Fit("CivicLine",{X,0,8.45},{.17,10.7,.06});
            }
        }
        // Enclosed overhead transfer guide. Each elbow and pad shaft is open
        // to its respective running envelope; no path crosses a flight well.
        const double Length=FMath::Abs(FarX-Hub.X)+7.,MidX=(Hub.X+FarX)*.5;
        const double TurnY=HallY-7.,Run=TurnY-Hub.Y+3.5,MidY=TurnY-Run*.5;
        for(int S:{-1,1}){
            Part("CivicPearl",{Hub.X+S*3.43,MidY,TransferZ+1.98},{.28,Run,5.});
            const double Panel=Length-(S<0?7.:0.);
            const double Offset=S<0?Side*3.5:0.;
            Part("CivicPearl",{MidX+Offset,HallY+S*6.86,TransferZ+1.98},{Panel,.26,5.});
            Part(Stripe,{MidX+Offset,HallY+S*7.04,TransferZ+1.85},{Panel,.1,.15});
            Part("CivicPearl",{MidX+S*(Length*.5-.13),HallY,TransferZ+1.98},{.26,14.,5.});
        }
        Part("CivicGraphite",{Hub.X,MidY,TransferZ+4.38},{7.,Run,.26});
        Part("CivicGraphite",{Hub.X,MidY+3.1,TransferZ-.38},{7.,Run-6.2,.26});
        Part("CivicPearl",{Hub.X,Hub.Y-3.42,TransferZ+1.98},{7.,.23,5.});
        Part("CivicGraphite",{MidX,HallY,TransferZ+4.38},{Length,14.,.26});
        double Edge=Hub.X-Side*3.5;
        for(int I=0;I<3;++I){
            const int Pad=Wing?6+I:2-I;
            const double X=GetActorTransform().InverseTransformPosition(PadPosition(Pad)).X*.01;
            const double End=X-Side*3.13;
            Part("CivicGraphite",{(Edge+End)*.5,HallY,TransferZ-.38},{FMath::Abs(End-Edge),14.,.26});
            Edge=X+Side*3.13;
        }
        const double Abutment=GetActorTransform().InverseTransformPosition(PadPosition(Wing?6:2)).X*.01-Side*61.;
        const int SpansToWing=FMath::CeilToInt(FMath::Abs(Abutment-Hub.X)/36.);
        for(int I=0;I<SpansToWing;++I){
            const double X=FMath::Lerp(Hub.X,Abutment,double(I)/SpansToWing);
            for(double S:{-1.,1.}){
                Part("CivicPearl",{X,HallY+S*5.4,TransferZ-9.},{2.8,2.4,17.4});
                Part("CivicGraphite",{X,HallY+S*6.7,TransferZ-9.},{1.7,.38,17.4});
                Part("CivicPearl",{X,HallY+S*7.,TransferZ+1.9},{2.6,.72,5.4});
            }
            Part("Steel",{X,HallY,TransferZ-.86},{5.,14.6,1.1});
        }
    }
}
