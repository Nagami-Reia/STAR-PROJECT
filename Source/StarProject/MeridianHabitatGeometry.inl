// Included with the station mesh builder so the pressure shell, window reveals
// and furnishings use the same plate, enamel and lamp sections as Dock 01.
struct FRoomKit
{
    FBuilder& Mesh;
    FTransform Frame;
    FVector P(FVector M) const { return Frame.TransformPosition(M*100.)*.01; }
    void Box(FVector C,FVector Size,FLinearColor Ink,ELayer Layer=Shell) const {
        const FVector Half=Size*.5;
        for(int Axis=0;Axis<3;++Axis) for(double S : {-1.,1.}) {
            FVector O=C,U=FVector::ZeroVector,V=FVector::ZeroVector;
            O[Axis]+=S*Half[Axis];
            U[(Axis+1)%3]=Half[(Axis+1)%3]; V[(Axis+2)%3]=S*Half[(Axis+2)%3];
            Mesh.Face(Layer,Ink,P(O-U-V),P(O+U-V),P(O+U+V),P(O-U+V));
        }
    }
    void Bar(FVector A,FVector B,double W,double H,FLinearColor Ink,ELayer Layer=Shell) const {
        Mesh.Beam(P(A),P(B),W,H,Ink,Layer,Frame.GetUnitAxis(EAxis::Z),true);
    }
};

void LiftLanding(FBuilder& Mesh,const FTransform& Frame)
{
    FRoomKit K{Mesh,Frame};
    for(double S : {-1.,1.}) {
        K.Box({0,S*2.56,1.65},{4.18,.12,3.3},Slate);
        K.Box({2.04,S*1.82,1.40},{.18,1.44,2.8},Blue);
        K.Box({2.16,S*1.18,1.36},{.13,.15,2.72},Ochre);
        K.Box({2.24,S*1.18,2.30},{.035,.075,.52},Cyan,Lamps);
    }
    K.Box({-2.12,0,1.63},{.15,5.2,3.4},Iron);
    K.Box({0,0,-.12},{4.3,5.24,.22},Slate);
    K.Box({0,0,3.22},{4.3,5.24,.16},Slate);
    K.Box({2.06,0,2.95},{.26,5.14,.47},Iron);
    K.Box({2.25,1.61,1.36},{.22,.43,.70},Iron);
    K.Box({2.38,1.61,1.32},{.045,.22,.19},Gold,AmberLamps);
}
void LiftCabin(FBuilder& Mesh)
{
    FRoomKit K{Mesh,FTransform::Identity};
    Mesh.TileMetres=3.2;
    K.Box({-.06,0,-.095},{4.02,4.90,.19},Slate);
    K.Box({-.06,0,3.03},{4.02,4.90,.20},Blue);
    K.Box({-1.97,0,1.49},{.18,4.90,2.98},Pale);
    for(double S : {-1.,1.}) {
        K.Box({0,S*2.38,1.49},{4.,.16,2.98},Blue);
        K.Box({0,S*2.27,1.67},{3.73,.09,1.61},Pale);
        K.Bar({-1.64,S*2.14,.99},{1.55,S*2.14,.99},.09,.10,Ochre);
        K.Box({1.90,S*1.76,1.4},{.12,1.34,2.8},Slate);
        K.Box({0,S*1.73,2.90},{3.16,.14,.06},Ivory,Lamps);
    }
    K.Box({1.90,0,2.82},{.15,4.6,.28},Slate);
    K.Box({-1.77,0,1.48},{.24,1.75,1.11},Iron);
    K.Box({-1.63,0,1.45},{.04,1.42,.54},Blue);
    for(double Y : {-.45,0.,.45}) K.Box({-1.59,Y,1.25},{.035,.28,.09},Gold,AmberLamps);
}
void LiftDoor(FBuilder& Mesh)
{
    Mesh.TileMetres=2.4;
    FRoomKit K{Mesh,FTransform::Identity};
    K.Box({0,0,1.35},{.105,1.115,2.70},Blue);
    for(double S : {-1.,1.}) {
        K.Box({S*.061,0,1.54},{.023,.98,1.79},Pale);
        K.Box({S*.08,0,.55},{.024,.98,.12},Ochre);
    }
}

void ObservationCanopy(FRoomKit& K,double S)
{
    // The deckhead meets the solid transom above the first row of glass.
    K.Box({-S*.4,0,5.48},{11.35,14.8,.30},Slate);
    for(double Y : {-7.,7.}) {
        K.Box({-S*5.82,Y,2.64},{.29,.38,5.28},Blue);
        K.Bar({-S*5.82,Y,4.28},{-S*4.83,Y,5.27},.33,.35,Pale);
        K.Box({-S*.32,Y,5.25},{11.25,.35,.20},Iron);
        K.Box({-S*5.64,Y,1.28},{.075,.44,.30},Ochre,Trim);
    }
    for(double Y : {-MeridianHabitat::LoungeLightY,MeridianHabitat::LoungeLightY}) {
        K.Box({-S*.55,Y,5.29},{10.8,.15,.09},Blue,Trim);
        const double X=-S*MeridianHabitat::LoungeLightX;
        K.Box({X,Y,5.24},{3.74,.24,.056},Iron,Trim);
        K.Box({X,Y,MeridianHabitat::LoungeLightZ},{3.52,.129,.024},Ivory,Lamps);
    }
    constexpr double LampZ=MeridianHabitat::CanopyLightZ,Outer=1.08,Inner=.92;
    const FVector Center(S*.65,0,0);
    auto Rim=[&](double Radius,double A,double Z) {
        return K.P(Center+FVector(Radius*FMath::Cos(A),Radius*FMath::Sin(A),Z));
    };
    // Recess the warm diffuser inside a dark, suspended annular housing.
    for(int I=0;I<32;++I) {
        const double A=2.*UE_DOUBLE_PI*I/32.,B=2.*UE_DOUBLE_PI*(I+1)/32.;
        K.Mesh.Face(Trim,Slate,Rim(Outer,A,LampZ),Rim(Outer,B,LampZ),Rim(Outer,B,LampZ+.13),Rim(Outer,A,LampZ+.13));
        K.Mesh.Face(Trim,Iron,Rim(Inner,B,LampZ),Rim(Inner,A,LampZ),Rim(Inner,A,LampZ+.13),Rim(Inner,B,LampZ+.13));
        K.Mesh.Face(Trim,Iron,Rim(Outer,A,LampZ+.13),Rim(Outer,B,LampZ+.13),Rim(Inner,B,LampZ+.13),Rim(Inner,A,LampZ+.13));
        K.Mesh.Face(I%8==0?Trim:AmberLamps,I%8==0?Slate:Ivory,
            Rim(Inner,A,LampZ),Rim(Inner,B,LampZ),Rim(Outer,B,LampZ),Rim(Outer,A,LampZ));
        if(I%8==0) K.Box(Center+FVector(FMath::Cos(A),FMath::Sin(A),5.02),{.045,.045,.63},Iron,Trim);
    }
}

void FBuilder::Habitat(FBuilder& Glass)
{
    using namespace MeridianHabitat;
    TileMetres=5.5;
    const FLinearColor Enamel(.47f,.59f,.57f),Petrol(.08f,.22f,.24f),Floor(.085f,.115f,.13f);
    for(int Stop : {HabitatA,HabitatB}) {
        Region=Stop==HabitatA?0:1;
        const double Center=Stop==HabitatA?0.:180.;
        auto Point=[&](double X,double Angle,double Height){return Polar(X,FloorRadius-Height,Center+Angle);};
        for(int Cell=0;Cell<FMath::RoundToInt(2*HalfArc/FloorStep);++Cell) {
            const double L=-HalfArc+Cell*FloorStep,H=L+FloorStep;
            auto Axial=[&](double X0,double X1,double Z,ELayer Layer,FLinearColor Ink) {
                Face(Layer,Ink,Point(X0,L,Z),Point(X1,L,Z),Point(X1,H,Z),Point(X0,H,Z));
            };
            Axial(-WindowX,WindowX,0.,Shell,Floor);
            Axial(WindowX,-WindowX,Ceiling,Shell,Slate);
            for(double S : {-1.,1.}) {
                const double X=S*WindowX;
                auto Span=[&](double Start,double End,double Bottom,double Top,bool Pane) {
                    if(End<=Start || Top<=Bottom)return;
                    FVector V[]={Point(X,Start,Bottom),Point(X,End,Bottom),Point(X,End,Top),Point(X,Start,Top)};
                    if(S<0) Swap(V[1],V[3]);
                    if(Pane) Glass.Face(Shell,FLinearColor::White,V[0],V[1],V[2],V[3]);
                    else {
                        Face(Shell,Petrol,V[3],V[2],V[1],V[0]);
                        const FVector Offset(.18*S,0,0);
                        Face(Shell,Blue,V[0]+Offset,V[1]+Offset,V[2]+Offset,V[3]+Offset);
                    }
                };
                auto Wall=[&](double Bottom,double Top,bool Pane) {
                    for(double Door : {MeridianCity::RailAzimuth,MeridianCity::YardAzimuth}) {
                        if(S<0. || Bottom>=3.36 || (Door==MeridianCity::YardAzimuth && Stop!=HabitatB))continue;
                        const double Left=Door-.056,Right=Door+.056;
                        if(H<=Left || L>=Right)continue;
                        Span(L,FMath::Min(H,Left),Bottom,Top,Pane);
                        Span(FMath::Max(L,Right),H,Bottom,Top,Pane);
                        Span(FMath::Max(L,Left),FMath::Min(H,Right),FMath::Max(Bottom,3.36),Top,Pane);
                        return;
                    }
                    Span(L,H,Bottom,Top,Pane);
                };
                if(L>=-WindowHalfArc && H<=WindowHalfArc) {
                    double Bottom=0.;
                    for(int Row=0;Row<3;++Row) {
                        const double Z=Sill+Row*RowPitch;
                        Wall(Bottom,Z,false); Wall(Z,Z+WindowHeight,true);
                        Bottom=Z+WindowHeight;
                    }
                    Wall(Bottom,Ceiling,false);
                } else Wall(0,Ceiling,false);
                // Blue route inlay, overhead light track and window head rail.
                Axial(S*93.-.09,S*93.+.09,.035,Trim,Cyan);
                Axial(S*WindowSeatX+.13,S*WindowSeatX-.13,DeckLightZ,Lamps,Ivory);
            }
        }
        // Flush linear luminaires over the open deck, between the two existing window tracks.
        for(int Row=-LastLightRow;Row<=LastLightRow;++Row) {
            FRoomKit K{*this,DeckFrame(0.,Center+Row)};
            for(int Column=1-DeckColumns;Column<DeckColumns;++Column) {
                const double X=DeckLightX(Column);
                auto Panel=[&](double W,double L,double Height,ELayer Layer,FLinearColor Tint) {
                    Face(Layer,Tint,K.P({X-W,-L,Height}),K.P({X-W,L,Height}),
                         K.P({X+W,L,Height}),K.P({X+W,-L,Height}));
                };
                Panel(.36,3.5,DeckLightZ+.035,Trim,Iron);
                Panel(.215,3.31,DeckLightZ,Lamps,Ivory);
            }
        }
        for(double End : {-HalfArc,HalfArc}) {
            FVector V[]={Point(-WindowX,End,0),Point(WindowX,End,0),Point(WindowX,End,Ceiling),Point(-WindowX,End,Ceiling)};
            Face(Shell,Enamel,V[0],V[1],V[2],V[3]); Face(Shell,Enamel,V[3],V[2],V[1],V[0]);
        }
        // Slim pressure mullions on 17 m centres. Three uninterrupted rows
        // run along each axial face. Only the narrow mullions occlude the glass.
        for(int Bay=-126;Bay<=126;++Bay) for(double S : {-1.,1.}) {
            const double Angle=Bay*.5;
            FRoomKit K{*this,DeckFrame(S*WindowX,Center+Angle)};
            const double Base=S>0. && Stop==HabitatB && FMath::IsNearlyEqual(Angle,MeridianCity::YardAzimuth)?3.36:0.;
            K.Box({0,0,(Ceiling+Base)*.5},{.38,.22,Ceiling-Base},Pale);
            if(Bay%4==0) {
                K.Bar({-S*.07,0,13.8},{-S*1.55,0,16.06},.29,.30,Blue);
                K.Box({-S*.22,0,.48},{.34,.36,.72},Ochre);
            }
        }
        // The same addressed room program supplies the physical fit-out and its lights.
        for(int Bay=-LastRoomBay;Bay<=LastRoomBay;++Bay) for(double S : {-1.,1.}) {
            const StationLife::FBay Address{Stop,Bay,int(S)};
            const double Angle=Center+Bay*3.;
            FRoomKit K{*this,DeckFrame(S*RoomX,Angle)};
            const double Y=BayOffset(Bay);
            K.Box({0,Y+.1,2.08},{.25,8.8,4.16},Enamel);
            K.Box({S*2.82,Y+4.38,2.08},{5.75,.18,4.16},Blue);
            K.Box({S*2.8,Y,4.16},{5.8,8.9,.20},Slate);
            K.Box({S*3.,Y,4.02},{.38,6.92,.12},Iron,Trim);
            K.Box({S*3.,Y,RoomLightZ},{.19,6.61,.038},Ivory,Lamps);
            // Recess the second strip in the end of the canopy over the open aisle.
            K.Box({S*AisleLightX,Y,4.015},{.28,5.88,.108},Petrol,Trim);
            K.Box({S*AisleLightX,Y,AisleLightZ},{.12,5.64,.044},Ivory,AmberLamps);
            K.Box({S*.15,Y,.31},{.11,8.57,.58},Petrol,Trim);
            if(Bay==0) K.Box({S*.17,Y+.6,2.99},{.085,4.64,.54},Petrol,Trim);
            if(Address.Bunks()) {
                for(double Dy : {-2.22,.66}) {
                    const double BedY=Y+Dy;
                    K.Box({S*1.38,BedY,.33},{2.27,1.25,.70},Petrol);
                    K.Box({S*2.52,BedY,.39},{.04,1.12,.39},Blue,Trim);
                    K.Box({S*2.55,BedY,.47},{.035,.38,.043},Ochre,Trim);
                    K.Bar({S*.24,BedY,.73},{S*2.52,BedY,.73},1.34,.24,Ivory,Fabric);
                    K.Bar({S*.37,BedY,.91},{S*.83,BedY,.91},1.04,.21,Pale,Fabric);
                    K.Box({S*.18,BedY,1.34},{.095,1.61,.98},Petrol,Trim);
                    K.Box({S*.29,BedY,1.70},{.20,1.04,.15},Iron,Trim);
                    // Fixed runner above the full curtain travel. The two wall
                    // returns support both the extended and gathered fabric.
                    K.Box({S*2.94,BedY,2.255},{.116,1.93,.070},Iron,Trim);
                    for(double Side:{-1.,1.}) {
                        K.Box({S*1.525,BedY+Side*.93,2.31},{2.82,.062,.058},Blue,Trim);
                        K.Box({S*.134,BedY+Side*.93,2.31},{.062,.17,.24},Ochre,Trim);
                    }
                }
                K.Box({S*1.01,Y+3.,1.14},{1.7,1.,2.27},Ochre);
                K.Box({S*1.88,Y+3.,1.17},{.08,.92,2.11},Enamel,Trim);
                K.Box({S*1.95,Y+3.29,1.15},{.08,.07,.27},Iron,Trim);
                for(double Z : {.40,.52,.64}) K.Box({S*1.928,Y+3.,Z},{.017,.63,.045},Slate,Trim);
            } else if(Address.Dining()) {
                K.Box({S*2.7,Y,.43},{.65,2.2,.82},Blue);
                K.Box({S*2.7,Y,.90},{1.44,3.4,.14},Enamel);
                for(double DX : {1.15,4.25}) {
                    K.Box({S*DX,Y,.28},{.56,2.9,.50},Ochre);
                    K.Box({S*DX,Y,.58},{.67,3.2,.15},Petrol);
                }
            }
            {
                auto ServiceBay=[&](double X,double Mid,double Length,FLinearColor Wall) {
                    K.Box({S*(X-1.30),Mid,1.60},{.16,Length,3.2},Wall);
                    K.Box({S*(X+1.),Mid,3.28},{4.75,Length,.16},Slate);
                    K.Box({S*(X+1.6),Mid,3.17},{.31,Length-.45,.08},Blue,Trim);
                    K.Box({S*(X+1.6),Mid,3.115},{.17,Length-.60,.03},Ivory,Lamps);
                };
                if(Address.HasWC())ServiceBay(1.4,-15.1,12.45,Enamel);
                if(Address.Dining())ServiceBay(1.,-37.1,14.8,Petrol);
                if(Address.Use()==StationLife::EUse::Clinic || (Bay==0 && S>0.))ServiceBay(-13.5,15.,5.7,Enamel);
            }
            // Observation seats face the sky. Armrests and feet stay behind
            // the sight line of a standing passenger at the pressure pane.
            FRoomKit Lounge{*this,DeckFrame(S*WindowSeatX,Angle)};
            if(HasCanopy(Bay) && Address.WindowSeats()>0)ObservationCanopy(Lounge,S);
        }
        LiftLanding(*this,Landing(Stop));
        FRoomKit Hall{*this,DeckFrame(0,Center)};
        for(int Column=-HallSpan;Column<=HallSpan;++Column) {
            const double X=Column*24.;
            Hall.Box({X,7.,3.65},{.45,.55,7.3},Blue);
            Hall.Box({X,-7.,3.65},{.45,.55,7.3},Blue);
            Hall.Box({X,0,7.32},{1.1,14.7,.34},Enamel);
            Hall.Box({X,0,HallLightZ},{.22,12.,.07},Ivory,Lamps);
        }
    }
}
