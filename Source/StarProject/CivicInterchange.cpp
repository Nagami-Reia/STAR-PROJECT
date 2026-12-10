#include "CivicInterchange.h"
#include "SurveyPort.h"

namespace MeridianCivic
{
const FColor Jade(143,255,231),Violet(215,195,255),Gold(255,214,148);
const FColor White(241,248,252);
FName Trim(int Hand){return Hand>0?"CivicLine":"CivicIris";}
FColor Ink(int Hand){return Hand>0?Jade:Violet;}

// X is relative to the express centreline, Y is the surveyed port northing.
// Everything, including sign anchors and light sources, is baked with the hall.
struct FKit
{
    TMap<FName,TArray<FTransform>>& Batches;
    TArray<FCivicLamp>& Lamps;
    TArray<FCivicSign>& Signs;
    double Floor;
    FVector At(FVector P) const {return P+FVector(ASurveyPort::CityStation,0,Floor);}
    void Put(FName Layer,FVector P,FVector Scale,FQuat Q=FQuat::Identity){
        Batches.FindOrAdd(Layer).Emplace(Q,At(P)*100.,Scale);
    }
    void Box(FName L,double X,double Y,double Z,double W,double D,double H){
        Put(L,{X,Y,Z},{W,D,H});
    }
    void Beam(FName L,FVector A,FVector B,double W,double H){
        Put(L,(A+B)*.5,{(B-A).Size()+.026,W,H},(B-A).Rotation().Quaternion());
    }
    void Text(FVector P,const FString& Label,float Height,FColor Colour=White,float Yaw=-90.f,int Platform=INDEX_NONE){
        auto& Sign=Signs.AddDefaulted_GetRef();
        Sign.Local=At(P);Sign.Caption=Label;Sign.Colour=Colour;
        Sign.Size=Height;Sign.Yaw=Yaw;Sign.Platform=Platform;
    }
    void Light(FVector P,bool Cross=false){
        Put("CivicCassettes",P,FVector::OneVector,FRotator(0,Cross?90.:0.,0).Quaternion());
        auto& Source=Lamps.AddDefaulted_GetRef();Source.Floor=Floor;Source.Local=At(P)-FVector(0,0,.32);
    }
    void Seats(double X,double Y,double Facing){
        Put("CivicSeatBays",{X,Y,0},FVector::OneVector,FRotator(0,Facing+90.,0).Quaternion());
        auto& Source=Lamps.AddDefaulted_GetRef();Source.Floor=Floor;
        Source.Local=At({X,Y,3.10})+FRotator(0,Facing,0).Vector()*.34;
    }
    void Guide(FName Finish,std::initializer_list<FVector2D> Points){
        const FVector2D* A=Points.begin();
        for(const FVector2D* B=A+1;B!=Points.end();A=B++){
            Beam("CivicGraphite",FVector(*A,.008),FVector(*B,.008),.27,.016);
            Beam(Finish,FVector(*A,.021),FVector(*B,.021),.105,.014);
        }
    }

    // Flared porcelain portal, suspended cross head and three recessed lamp trays.
    void Truss(double Y,double Leg,double Crown,double Roof){
        Box("CivicGraphite",0,Y,Crown+.21,13.4,1.26,.52);
        Box("Steel",0,Y,Crown+.53,13.2,.90,.14);
        for(int H:{-1,1}){
            const double X=H*Leg;
            Box("CivicPearl",X,Y,2.65,.92,1.22,5.3);
            Box("CivicGraphite",X,Y,.43,1.5,1.82,.86);
            Box("Steel",X,Y,.92,1.22,1.55,.14);
            for(int Face:{-1,1}){
                Box("CivicGraphite",X,Y+Face*.64,2.87,.53,.10,3.72);
                Box("CivicWarm",X,Y+Face*.705,2.85,.126,.044,2.84);
            }
            Beam("CivicPearl",{X,Y,5.02},{H*6.48,Y,Crown+.25},1.24,.85);
            Beam("CivicGraphite",{H*(Leg-.40),Y,4.91},{H*6.36,Y,Crown-.19},1.04,.18);
            Beam(Trim(H),{H*(Leg-.45),Y,4.77},{H*6.35,Y,Crown-.31},.74,.075);
            Box("Steel",H*5.7,Y,(Roof+Crown)*.5,.115,.15,Roof-Crown);
            Box("CivicGraphite",H*5.7,Y,Crown+1.10,.35,.45,1.4);
            Light({H*4.32,Y,Crown-.08});
        }
        Light({0,Y,Crown-.08});
    }

    void Envelope(){
        // The shell sits between the station liner and the tower's original corner piers.
        constexpr double Front=-30.5,End=96.,Length=End-Front,Mid=(Front+End)*.5;
        Box("CivicDeck",0,Mid,-.35,88.,Length,.70);
        Box("Steel",0,Mid,-1.22,88.5,Length,1.04);
        Box("CivicPearl",0,Mid,-2.44,89.,Length+1.,1.46);
        Box("CivicGraphite",0,End,9.65,88.,.76,19.3);
        Box("CivicPearl",0,End-.65,6.05,87.,.84,12.1);
        Box("Pane",0,Mid,22.60,17.,Length,.20);
        Box("CivicGraphite",0,Front,14.98,88.,.72,15.46);
        Box("CivicPearl",0,End,20.80,17.,.92,4.1);
        // Existing native station lettering faces each way on this beam.
        Box("CivicGraphite",0,-15.,6.98,18.6,.56,2.16);
        Box("CivicWarm",0,-15.,5.86,18.62,.64,.08);
        Box("CivicPearl",0,-15.,8.2,19.,1.08,.30);
        for(int H:{-1,1}){
            const FName L=Trim(H);
            Box("CivicGraphite",H*9.1,-15.,3.05,.66,1.0,6.10);
            Box("CivicPearl",H*9.1,-15.,4.2,.55,1.15,6.5);
            Box(L,H*8.72,-15.,3.1,.10,.81,5.3);
            Box("Pane",H*34.,Front,3.64,20.,.23,7.28);
            // The inboard edge of each roof panel turns around the lift well.
            // Do not run even the non-colliding light strip through the car.
            const double Near=CoreY-3.,Far=CoreY+3.;
            auto RoofPanel=[&](FName Material,double Left,double Right,double Z,double Depth,double Extra){
                const double W=Right-Left;
                Box(Material,H*(Left+Right)*.5,(Front-Extra+Near)*.5,Z,W,Near-Front+Extra,Depth);
                Box(Material,H*(Left+Right)*.5,(End+Extra+Far)*.5,Z,W,End+Extra-Far,Depth);
                Box(Material,H*(Left+CoreX-3.42)*.5,CoreY,Z,CoreX-3.42-Left,Far-Near,Depth);
                Box(Material,H*(CoreX+3.42+Right)*.5,CoreY,Z,Right-CoreX-3.42,Far-Near,Depth);
            };
            RoofPanel("CivicGraphite",8.5,44.,19.35,1.05,.5);
            RoofPanel("CivicPearl",8.3,45.,20.15,.58,1.);
            Box("Pane",H*8.5,Mid,21.,.16,Length,3.35);
            Box("CivicPearl",H*8.55,Mid,22.6,.68,Length+1.,.52);
            Box(L,H*8.33,Mid,22.16,.18,Length,.16);
            Box("Pane",H*43.9,Mid,9.53,.21,Length,19.06);
            Box("CivicPearl",H*43.88,Mid,.56,.82,Length,1.12);
            Box("Steel",H*43.9,Mid,6.96,.75,Length,.60);
            Box("CivicPearl",H*43.95,Mid,17.48,1.45,Length+1.,3.1);
            Box(L,H*44.72,Mid,16.28,.13,Length,.15);
            Box("CivicGraphite",H*37.,Mid,-3.62,8.,Length,.94);
            for(int Bay=0;Bay<=11;++Bay){
                const double Y=Front+Length*Bay/11.;
                Box("CivicGraphite",H*43.8,Y,9.3,.72,.58,18.6);
                Box("CivicPearl",H*42.82,Y,5.2,1.44,.94,10.4);
                Beam("CivicPearl",{H*42.8,Y,10.1},{H*35.2,Y,18.56},1.,1.34);
                Beam("Steel",{H*41.8,Y,10.2},{H*34.9,Y,17.77},1.02,.24);
                const double Start=FMath::Abs(Y-CoreY)<3.5?CoreX+3.42:8.01;
                Box("CivicPearl",H*(Start+36.29)*.5,Y,18.50,36.29-Start,.98,.71);
                Box("CivicWarm",H*(Start+34.)*.5,Y,18.095,34.-Start,.36,.10);
                Box("CivicPearl",H*4.24,Y,22.53,8.6,.34,.55);
                Box("CivicPearl",H*8.55,Y,20.64,.54,.61,4.02);
                Box("Steel",H*44.4,Y,8.,1.3,1.48,16.);
                if(Bay%2==0){
                    Box("CivicPearl",H*36.,Y,-5.15,9.,4.1,2.5);
                    Box("Concrete",H*36.,Y,-55.0,4.25,3.4,101.);
                    Box("Steel",H*36.,Y,-10.,5.3,4.,8.);
                    Beam("CivicGraphite",{H*36.,Y,-11.5},{H*27.,Y,-3.1},2.8,1.6);
                }
            }
            // A two-storey finned gable around the original MX screen doors.
            Box("CivicPearl",H*34.2,Front-1.35,10.10,19.7,2.85,20.2);
            Box("Solar",H*34.2,Front-2.98,9.8,15.4,.62,16.8);
            for(int J:{-1,1}){
                const double X=H*34.2+J*6.05;
                Box("CivicPearl",X,Front-3.7,6.42,1.57,1.45,12.84);
                Beam("CivicPearl",{X,Front-3.7,12.54},{X-J*3.4,Front-3.7,17.5},1.45,1.41);
            }
            Box(L,H*34.2,Front-3.41,9.52,.5,.21,14.68);
            Box("CivicGraphite",H*17.6,Front-1.,14.,12.,1.4,8.);
            Box("CivicPearl",H*24.,Front-1.6,14.,1.,2.7,8.7);
            Text({H*17.6,Front-1.77,14.},H>0?TEXT("MX"):TEXT("01"),276,Ink(H));
        }
        Box("CivicPearl",0,Front-1.81,18.65,50.,2.6,1.52);
        Box("CivicWarm",0,Front-3.16,18.14,49.,.15,.13);
        Box("CivicPearl",0,Front-.91,9.23,50.,1.84,1.36);
        Box("CivicGraphite",0,Front-1.,14.,23.4,1.4,8.04);
        Text({0,Front-1.78,14.},TEXT("CIVIC CENTRAL"),238);
        // Light wells between platform and tower. The last two trusses flare
        // outward before the split, leaving the floor guides and directory clear.
        for(double Y:{-5.,7.,19.,31.,43.})Truss(Y,11.,8.7,22.55);
        Truss(55.,19.3,11.05,22.55);
        Truss(76.8,19.3,12.15,22.55);
    }

    // Occupied tower, express stop and ground entrance read as a single
    // station from the air. The MX guideway enters from -X at Y=-44.
    void Podium(double Main,double Street){
        const double Depth=Floor-Street+5.;
        const double Crown=Main-Floor;
        // Solid maintenance core behind the ground lobby. The street walkway
        // and its short glass porch remain outside the back face at Y=110.
        Box("CivicGraphite",0,38.,-Depth*.5-1.8,32.,144.,Depth);
        Box("CivicPearl",0,108.,-Depth*.5,27.,3.2,Depth);
        Box("Solar",0,109.75,-Depth*.5,18.,.36,Depth-.8);
        Box("Steel",0,34.,-3.52,90.6,133.,1.15);
        Box("CivicWarm",0,-32.61,-3.35,89.,.19,.14);
        // Rail canopy, faired fascia and a deep weather sill in front of the
        // transparent platform wall. Keep its two terminal tracks clear.
        Box("CivicGraphite",0,-40.48,7.96,49.95,22.25,1.12);
        Box("CivicPearl",0,-40.94,8.73,51.2,22.80,.53);
        Box("Steel",0,-40.65,9.095,45.,18.68,.21);
        for(int I=-4;I<=4;++I)
            Box("CivicPearl",I*5.1,-40.55,9.32,.44,19.2,.4);
        Box("CivicPearl",0,-51.35,7.8,51.,1.05,1.22);
        Box("CivicLine",0,-51.91,7.47,49.84,.11,.115);
        Box("CivicGraphite",0,-41.1,-1.87,50.25,22.45,2.25);
        Box("CivicPearl",0,-51.86,-.66,51.74,1.57,1.43);
        Box("CivicIris",0,-52.69,-.45,50.76,.11,.12);
        Box("CivicGraphite",0,-52.16,6.46,21.8,.48,1.93);
        Text({0,-52.46,6.50},TEXT("MX     /     MERIDIAN EXPRESS"),83.,Jade);
        for(double X:{-24.,-16.,-8.,0.,8.,16.,24.})
            Box("Steel",X,-51.28,3.65,.33,.68,7.47);
        for(int H:{-1,1}){
            const FName L=Trim(H);
            Box("CivicGraphite",H*28.,35.,-Depth*.5-2.,27.,136.,Depth);
            // Recessed blue curtain walls and ribs meet the terrace below the
            // observation tower. The ground portal remains open on the north.
            Box("Solar",H*41.76,35.,-Depth*.5-1.7,.58,135.6,Depth-4.);
            Box("Solar",H*28.,-33.4,-Depth*.5-1.4,26.84,.90,Depth-4.);
            Box("Solar",H*28.,103.42,-Depth*.5-1.4,26.84,.90,Depth-4.);
            for(double Y:{-29.,-5.,19.,43.,67.,91.}){
                Box("CivicPearl",H*42.32,Y,-Depth*.5,1.57,3.24,Depth);
                Box("Steel",H*43.18,Y,-Depth*.5,.21,1.22,Depth-8.);
                Box(L,H*43.37,Y,-13.,.18,.25,14.);
            }
            for(double Z=-9.;Z>-Depth+3.;Z-=9.4){
                Box("Steel",H*42.,35.,Z,.53,136.3,.78);
                Box("Steel",H*28.,-33.9,Z,27.7,.64,.78);
                Box("Steel",H*28.,103.9,Z,27.7,.64,.78);
            }
            for(double X:{17.,27.5,38.}){
                Box("CivicPearl",H*X,-34.44,-Depth*.5,2.27,2.21,Depth);
                Box("Steel",H*X,-35.6,-Depth*.5,.62,.33,Depth-7.);
                Box(L,H*X,-35.81,-15.,.17,.16,16.);
            }
            Beam("CivicPearl",{H*18.,-34.,-21.},{H*18.,-48.,-3.2},2.8,3.21);
            Beam("Steel",{H*19.48,-34.,-21.},{H*19.48,-48.,-3.2},.32,2.03);
            // Transfer trusses link the wider tower footprint to the lower wings.
            Box("CivicGraphite",H*50.8,78.,22.4,15.4,141.,1.8);
            Box("CivicPearl",H*58.69,78.,23.66,1.76,141.8,2.25);
            Box(L,H*59.63,78.,23.33,.18,140.,.21);
            for(double Y:{17.,139.}){
                Box("CivicGraphite",H*51.,Y,-Depth*.5+10.,13.2,13.,Depth+24.);
                Box("Solar",H*57.7,Y,-Depth*.5+10.,.45,9.,Depth+18.);
                Box("CivicPearl",H*51.,Y-6.87,-Depth*.5+10.,13.55,1.26,Depth+24.);
                Box("Steel",H*51.,Y-7.65,-Depth*.5+10.,5.4,.61,Depth+24.);
                Box(L,H*51.,Y-8.02,3.,.45,.18,35.4);
            }
            for(double Y:{8.,148.}){
                Box("CivicPearl",H*29.,Y,23.16,58.3,2.23,2.07);
                Box("Steel",H*29.,Y,25.56,58.5,2.46,2.74);
                Box(L,H*29.,Y,26.77,58.7,2.73,.22);
                for(double X:{9.,26.,44.}){
                    Beam("CivicPearl",{H*X,Y,26.8},{H*(X+9.),Y,Crown-.95},2.42,3.22);
                    Beam("Steel",{H*(X-2.),Y,26.8},{H*(X+7.),Y,Crown-.95},2.44,.63);
                }
            }
            Box("CivicGraphite",H*29.,8.,Crown-1.34,58.4,3.3,2.67);
            for(double Y:{26.,52.,78.,104.,130.})
                Box("CivicPearl",H*58.1,Y,(Crown+23.)*.5,2.73,3.11,Crown-23.);
            // Narrow daylight diffusers above the central aisle, between the
            // glazed ridge and the structural floor of the tower.
            for(int Bay=0;Bay<8;++Bay)
                Box("CivicPearl",H*4.11,13.46+Bay*10.64,22.985,8.12,10.2,.18);
        }
    }


    void Arrivals(){
        Envelope();
        // A recessed civic emblem and an illuminated line diagram terminate
        // the long view. The low podium directly below is the all-floor lift.
        Box("CivicGraphite",0,91.3,6.7,21.8,7.2,12.25);
        Box("Steel",0,87.57,6.65,21.2,.29,11.72);
        Box("CivicGraphite",0,87.35,6.64,20.85,.24,11.43);
        Box("CivicLine",0,87.18,12.17,20.43,.105,.092);
        Box("CivicWarm",0,87.18,5.34,20.43,.105,.055);
        for(int I=0;I<32;++I){
            auto Arc=[](int J){const double A=PI*(J+2)/36.;return FVector(2.45*FMath::Cos(A),87.13,8.36+2.45*FMath::Sin(A));};
            Beam("CivicLine",Arc(I),Arc(I+1),.094,.097);
        }
        for(int H:{-1,1}){
            Beam("CivicWarm",{H*1.28,87.04,8.66},{0,87.04,11.22},.12,.20);
            Box(Trim(H),H*4.85,87.14,4.33,9.22,.11,.064);
        }
        Text({0,87.14,6.85},TEXT("CIVIC CENTRAL"),163.);
        Text({0,87.13,2.67},TEXT("MERIDIAN    /    DISTRICT TRANSIT"),48.,Jade);
        const TCHAR* Stops[]={TEXT("W3"),TEXT("W2"),TEXT("W1"),TEXT("MX"),TEXT("E1"),TEXT("E2")};
        for(int I=0;I<6;++I){
            const double X=I<3?-8.7+3.1*I:I==3?0.:4.1*(I-3);
            const double Size=I==3?.42:.24;
            Box("CivicWarm",X,87.02,4.33,Size,.12,Size);
            Text({X,87.10,3.60},Stops[I],39.,I==3?Gold:Ink(I-3));
        }
        Box("CivicGraphite",0,84.70,.57,4.8,1.56,1.14);
        Box("CivicPearl",0,84.7,1.16,5.,1.65,.16);
        Box("CivicWarm",0,83.86,.83,4.76,.06,.065);
        Box("Steel",0,84.52,1.73,3.94,.21,1.02);
        Box("CivicGraphite",0,84.36,1.73,3.86,.13,.94);
        Text({0,84.26,1.91},TEXT("[ F ]    ALL FLOORS"),23.f,Gold);
        Text({0,84.26,1.55},TEXT("STREET   /   MARKET   /   RAIL"),14.f);
        for(int H:{-1,1}){
            const FName L=Trim(H);
            const double X=H*CoreX;
            // Shallow brass bars, bevelled vertical reveals and a dark datum line.
            for(int I=0;I<9;++I){
                const double U=H*(18.5+I*2.89);
                Box("Steel",U,94.92,7.1,.86,.76,14.2);
                Box("CivicPearl",U,94.35,6.7,.52,.50,13.4);
                Box(L,U,94.04,7.05,.094,.14,8.);
            }
            Guide(L,{{H*2.86,-30.42},{H*2.86,42.4},{X,53.54},{X,81.34}});
            for(double Y:{-21.,-17.,-13.,-9.,-5.,-1.,3.,7.,11.,15.,19.,23.,27.,31.,35.,39.}){
                Box("Steel",H*6.45,Y,.008,6.22,.052,.016);
                Box("CivicWarm",H*9.7,Y,.014,.27,.063,.024);
            }
            // Double-faced gate blades and exposed hanger rods.
            Box("CivicGraphite",X,73.5,9.36,15.9,.53,2.38);
            Box(L,X,73.5,8.13,15.92,.56,.095);
            Box("Steel",X,73.5,10.66,16.08,.74,.30);
            for(double J:{-7.22,7.22})
                Box("Steel",X+J,73.5,14.82,.105,.14,8.1);
            Text({X,73.19,9.80},H>0?TEXT("EAST    /    E1  E2"):TEXT("WEST    /    W1  W2  W3"),78.,Ink(H));
            Text({X,73.19,8.80},H>0?TEXT("EAST CUSTOMS     /     L05 - L06"):TEXT("MARKET  +  MEDICAL     /     WEST CUSTOMS"),34.);
            Text({X,73.81,9.37},TEXT("MX    /    SPACEPORT"),75.,White,90.);
            // Low lounges face the main aisle, with clear passage behind them.
            Box("CivicGraphite",H*32.9,25.4,7.55,17.6,94.,.83);
            Box("CivicPearl",H*32.9,25.4,8.20,18.15,94.3,.5);
            Box(L,H*24.06,25.4,7.58,.13,94.,.135);
            for(double Y:{-16.,-3.,10.,23.,36.,49.,62.}){
                Seats(H*22.6,Y,H>0?180.:0.);Seats(H*38.2,Y,H>0?180.:0.);
                Box("CivicGraphite",H*26.4,Y,3.70,1.50,1.45,7.40);
                Box("CivicPearl",H*26.4,Y,4.42,1.6,1.56,4.5);
                Box(L,H*25.55,Y,4.0,.11,.84,3.25);
                Box("Steel",H*32.,Y,.016,11.,.076,.028);
                Light({H*32.,Y,7.10});
            }
            for(double Y:{-12.,8.,28.,48.}){
                const double U=H*17.4;
                Box("CivicGraphite",U,Y,.50,2.2,6.,1.);
                Box("CivicPearl",U,Y,1.06,2.3,6.16,.15);
                Box("CivicWarm",U-H*1.12,Y,.83,.06,5.78,.048);
                for(double D:{-1.57,1.57}){
                    Box("Steel",U,Y+D,1.37,.16,.36,.49);
                    Box("CivicGraphite",U,Y+D,1.73,.20,1.66,.93);
                    Box(L,U-H*.119,Y+D,1.73,.048,1.51,.78);
                }
            }
            for(double Y:{76.,88.}){
                Seats(H*36.,Y,H>0?180.:0.);
                Light({H*30.,Y,11.});
                Box("Steel",H*30.,Y,15.08,.15,.15,8.18);
            }
            // A local departures board is visible before entering each lift.
            Box("CivicPearl",H*25.5,80.7,3.60,12.34,1.24,7.20);
            Box("CivicGraphite",H*25.5,79.92,3.72,12.,.46,6.62);
            Box(L,H*25.5,79.63,6.91,11.78,.12,.083);
            Text({H*25.5,79.64,6.17},H>0?TEXT("E    /    EAST LINES"):TEXT("W    /    WEST LINES"),61.,Ink(H));
            for(int J=0;J<3;++J)
                Box("Steel",H*25.5,79.64,5.49-1.58*J,11.35,.078,.041);
            if(H>0){
                Text({25.5,79.59,1.81},TEXT("L01    /    TRADE SKYWALK"),38.,Jade);
                Text({25.5,79.59,1.23},TEXT("GEOLOGICAL EXCHANGE"),29.,White);
            }
        }
    }

    // Shaft shell is continuous between floor doors. Slab cuts match the
    // free envelope; closed floors get a full-height face, not a false door.
    void ShaftShell(int H,double Height){
        const double X=H*CoreX;
        Box("CivicGraphite",X,CoreY+2.38,Height*.5,6.42,.34,Height);
        for(int J:{-1,1}){
            Box("CivicPearl",X+J*3.07,CoreY,Height*.5,.38,4.87,Height);
            Box("CivicGraphite",X+J*3.18,CoreY-2.21,Height*.5,.55,.79,Height);
            Box(Trim(H),X+J*3.16,CoreY-2.64,Height*.5,.105,.08,Height);
        }
        Box("CivicGraphite",X,CoreY,Height,6.48,5.13,.44);
    }

    void Door(int H,double Span,bool Served,const FString& Level,const FString& Caption){
        const double X=H*CoreX,Y=CoreY;
        const FName L=Trim(H);
        if(!Served){
            Box("CivicPearl",X,Y-2.2,Span*.5,6.03,.36,Span);
            Box("Steel",X,Y-2.43,4.97,4.2,.12,9.95);
            return;
        }
        Box("CivicPearl",X,Y-2.2,(Span+2.7)*.5,6.02,.36,Span-2.7);
        for(int J:{-1,1}){
            Box("CivicGraphite",X+J*2.07,Y-2.15,1.35,1.96,.18,2.7);
            Box("CivicPearl",X+J*2.13,Y-2.31,1.35,1.76,.17,2.7);
            Box("Bronze",X+J*1.17,Y-2.32,1.35,.14,.24,2.7);
            Box(L,X+J*1.17,Y-2.45,2.05,.09,.05,.92);
            Box(L,X+J*1.05,Y-3.54,.021,.074,2.2,.034);
        }
        Box("CivicGraphite",X,Y-2.44,3.28,5.8,.21,1.1);
        Box("CivicWarm",X,Y-2.574,2.81,4.78,.08,.058);
        Box("CivicGraphite",X+1.68,Y-2.46,1.43,.57,.16,.90);
        Box("AmberLight",X+1.68,Y-2.56,1.30,.28,.08,.20);
        Box("CivicGraphite",X,Y-2.46,6.64,4.94,.20,4.63);
        Box(L,X,Y-2.61,4.4,4.77,.118,.11);
        Box("CivicGraphite",X,Y-2.4,12.77,4.2,.28,7.72);
        for(int K=0;K<5;++K)Box("Steel",X,Y-2.60,9.64+K*.48,3.47,.16,.19);
        Text({X,Y-2.60,3.31},Caption,28.,Ink(H));
        Text({X,Y-2.63,6.57},Level,Level.Len()==1?224.f:162.f,Ink(H));
        Box("Steel",X,Y-5.45,13.37,.18,.18,7.0);
        Box("CivicGraphite",X,Y-3.95,9.91,.38,3.44,.31);
        Light({X,Y-5.45,9.77});
    }

    void Court(int Line){
        const bool East=Line>=WestLines;
        const int H=East?1:-1;
        const double Rail=East?109.:47.;
        const FName L=Trim(H);
        // A broad cross aisle on the west floors skirts the buffer. The east
        // aisle wraps around the outer side of its own shaft before turning in.
        if(East)Guide(L,{{14.,81.},{14.,78.},{17.,75.},{21.,75.},{23.,77.},{23.,106.},{20.,109.},{5.,109.}});
        else Guide(L,{{-14.,81.},{-14.,75.},{-11.,72.},{11.,72.},{14.,69.},{14.,50.},{11.,47.},{5.,47.}});
        // Each headhouse lands on the actual platform centre, clear of its
        // boarding leaf and of the full rail swept envelope at X = 0.
        const FString Code=FString(ASurveyPort::LineTitle(Line)).Left(2);
        const FString Title=FString(ASurveyPort::LineTitle(Line)).Mid(4);
        for(int J:{-1,1}){
            const double Y=Rail+J*13.1;
            Box("CivicPearl",30.,Y,3.63,1.11,1.,7.26);
            Box("CivicGraphite",30.,Y,.62,1.74,1.58,1.24);
            Beam("CivicPearl",{30.,Y,7.},{24.,Y,11.},1.08,.86);
            Box("CivicGraphite",14.55,Y,11.1,19.81,1.25,.68);
            Box(L,14.55,Y,10.72,18.88,.47,.085);
            Box("CivicPearl",4.86,Y,8.12,.88,1.0,6.2);
            Box("CivicPearl",4.86,Y,2.75,.73,.69,5.5);
            Box("CivicGraphite",4.86,Y,.48,1.17,1.17,.96);
            Box("CivicWarm",5.245,Y,2.96,.056,.18,2.8);
            Seats(34.,Rail+J*8.,180.);
            Seats(49.,Rail+J*8.,180.);
            Seats(-23.,Rail+J*9.,0.);
            for(double X:{10.,18.,25.})Light({X,Rail+J*8.,10.88},true);
        }
        Box("CivicGraphite",14.74,Rail,11.6,20.,27.4,.64);
        Box("CivicPearl",15.0,Rail,12.2,20.6,28.,.60);
        for(double X:{8.,14.,20.})Light({X,Rail,11.21},true);
        for(int J:{-1,1}){
            Box("Steel",12.2,Rail+J*5.,8.8,.12,.145,5.22);
            Box("CivicGraphite",12.2,Rail+J*5.,4.38,.47,.45,3.9);
        }
        Box("CivicGraphite",12.2,Rail,5.61,.55,11.5,2.72);
        Box(L,12.2,Rail,4.22,.58,11.52,.09);
        Text({12.52,Rail,6.1},Code+TEXT("    /    L0")+FString::FromInt(Line+2),73.,Ink(H),0.);
        Text({12.52,Rail,5.02},Title,43.,White,0.);
        Text({11.88,Rail,5.93},TEXT("MX    /    CONNECTIONS"),54.,Ink(H),180.);
        Text({11.88,Rail,4.99},East?TEXT("EAST LIFT    /    FOLLOW JADE"):TEXT("WEST LIFT    /    FOLLOW VIOLET"),31.,White,180.);
        // A two-faced suspended blade is visible immediately on leaving the lift.
        const double X=Shaft(East);
        Box("CivicGraphite",X,69.,5.13,11.9,.58,2.33);
        Box(L,X,69.,3.91,11.94,.62,.12);
        for(int J:{-1,1}){
            Box("CivicPearl",X+J*5.67,69.,2.06,.52,.6,4.12);
            Box(L,X+J*5.67,69.35,2.1,.14,.11,2.9);
        }
        Text({X,69.34,5.57},Code+TEXT("    /    PLATFORM    >"),61.,Ink(H),90.);
        Text({X,69.34,4.61},Title,38.,White,90.);
        Text({X,68.66,5.08},East?TEXT("E   /   EXPRESS LIFT"):TEXT("W   /   EXPRESS LIFT"),49.,Ink(H));
        // Beacons for the general lift and seating at the opposite window.
        Box("Steel",0,79.,10.17,.16,.16,2.8);
        Box("CivicGraphite",0,79.,11.75,11.,1.04,.42);
        Box("Steel",0,85.5,12.,.20,13.5,.26);
        Box("CivicPearl",0,92.,6.13,1.6,1.4,12.26);
        for(double J:{-4.,0.,4.})Light({J,79.,11.48});
        for(int J:{-1,1}){
            Seats(J*35.,78.,J>0?180.:0.);
            for(double Y:{16.,136.})Seats(J*39.,Y,J>0?180.:0.);
        }
    }
};
}

void ASurveyPort::BuildCivicInterchange(TMap<FName,TArray<FTransform>>& Batches,double Main,double Pitch,double Street)
{
    using namespace MeridianCivic;
    CivicSigns.Reset();
    const double Arrival=RailPoint(Spans).Z-.30;
    MeridianCivic::FKit Kit{Batches,CivicLamps,CivicSigns,Arrival};
    Kit.Arrivals();
    Kit.Podium(Main,Street);
    for(int H:{-1,1}){
        const bool East=H>0;
        const double X=Shaft(East);
        Kit.Floor=Arrival;
        Kit.ShaftShell(H,Main+Pitch*RailFloors+18.-Arrival);
        auto Landing=[&](const FString& Name){
            FInteriorStop& Stop=InteriorStops.AddDefaulted_GetRef();
            Stop.Network=Network(East);Stop.Label=Name;
            Stop.Local=Kit.At({X,DoorY,0});Stop.LandingYaw=-90.f;
        };
        Landing(East?TEXT("MX  /  Civic East"):TEXT("MX  /  Civic West"));
        Kit.Door(H,Main-Arrival,true,East?TEXT("E"):TEXT("W"),East?TEXT("EAST    /    DISTRICT"):TEXT("WEST    /    DISTRICT"));
        Kit.Floor=Main;
        Landing(East?TEXT("L01  /  Trade skywalk E"):TEXT("L01  /  Trade skywalk W"));
        Kit.Door(H,Pitch,true,East?TEXT("E"):TEXT("W"),TEXT("MX    /    CIVIC CENTRAL"));
        Kit.Guide(Trim(H),{{X,81.},{X,80.},{X-H*2.,78.},{H*6.,78.},{H*2.6,81.4},{H*2.6,96.}});
        for(int Line=0;Line<RailFloors;++Line){
            Kit.Floor=Main+Pitch*(Line+1);
            const bool Served=Serves(East,Line);
            const FString Code=FString(LineTitle(Line)).Left(2);
            Kit.Door(H,Line==RailFloors-1?18.:Pitch,Served,Code,East?TEXT("EAST    /    MX  +  TRADE"):TEXT("WEST    /    MX  +  TRADE"));
            if(!Served)continue;
            const FString Name=FString::Printf(TEXT("L%02d  /  %s"),Line+2,LineTitle(Line));
            Landing(Name);
            const FName Net(*FString::Printf(TEXT("Metro%d"),Line));
            const int Platform=InteriorStops.IndexOfByPredicate([Net](const FInteriorStop& P){return P.Network==Net && P.Label==TEXT("Civic Central");});
            check(Platform!=INDEX_NONE);
            const double Row=4.90-(East?Line-WestLines:Line)*1.58;
            Kit.Floor=Arrival;
            Kit.Text({H*25.5,79.59,Row},Name,36.,Ink(H));
            Kit.Text({H*25.5,79.59,Row-.55},TEXT(""),30.,White,-90.,Platform);
        }
    }
    for(int Line=0;Line<RailFloors;++Line){
        Kit.Floor=Main+Pitch*(Line+1);
        Kit.Court(Line);
    }
    Kit.Floor=Street;
    Kit.Box("CivicGraphite",0,133.12,5.90,11.2,.51,2.24);
    Kit.Box("CivicLine",0,133.41,4.78,11.22,.11,.11);
    Kit.Text({0,133.44,6.28},TEXT("CIVIC CENTRAL"),74.,White,90.);
    Kit.Text({0,133.44,5.34},TEXT("STREET LIFT    /    MX   +   DISTRICT"),32.,Jade,90.);
    Kit.Box("CivicGraphite",0,110.46,4.56,12.,.32,3.66);
    Kit.Text({0,110.68,4.91},TEXT("ALL FLOORS"),66.,White,90.);
    Kit.Text({0,110.68,3.67},TEXT("[ F ]    LIFT DIRECTORY"),34.,Jade,90.);
    for(int H:{-1,1}){
        Kit.Box("CivicPearl",H*4.58,133.12,1.54,.84,.94,6.72);
        Kit.Box(Trim(H),H*4.58,133.65,2.20,.17,.14,4.45);
        Kit.Box("Steel",H*4.58,128.52,4.99,.59,9.63,.54);
    }
}
