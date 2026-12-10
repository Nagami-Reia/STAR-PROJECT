// All three passages meet their deck at Z=0 in their own local frame.
void BuildApronLock(FBuilder& M)
{
    using namespace MeridianBerth;
    FRoomKit K{M,FTransform(FVector(PadCenterX,0,DeckZ+.025)*100.)};
    for(double S:{-1.,1.}) {
        K.Box({S*2.74,InsideGate,1.62},{1.80,.46,3.24},Blue);
        K.Box({S*1.90,InsideGate,1.62},{.12,.54,3.24},Ochre);
    }
    K.Box({0,InsideGate,3.62},{7.22,.48,.86},Slate);
    // One operating console faces the aisle; the other two face arriving passengers.
    K.Box({2.94,(OutsideGate+InsideGate)*.5,1.48},{.82,2.48,1.10},Iron);
    for(double Y:{OutsideGate+.65,InsideGate-.31}) {
        const double X=Y>OutsideGate?3.02:2.28;
        K.Box({X,Y,1.53},{.61,.22,.77},Iron);
        K.Box({X,Y+(Y>OutsideGate?.13:-.13),1.38},{.43,.05,.13},Gold,AmberLamps);
    }
}

namespace Axial
{
const FLinearColor Alloy(.31f,.46f,.58f),Mist(.51f,.64f,.71f),Edge(.14f,.23f,.32f),
    Copper(.93f,.49f,.18f),Champagne(.96f,.68f,.37f),Enamel(.67f,.76f,.79f),Seal(.027f,.044f,.06f);

// One profile describes the inner and outer wall cut, stepped bezel, seal
// and the collision pane. Across cross Up points out of the pressure shell.
void Window(const FRoomKit& K,FBuilder& Panes,FVector Base,FVector Across,
    double Span,double Height,double W,double H,double Z,double Cut)
{
    const FVector Out=Across^FVector::ZAxisVector;
    auto P=[&](FVector2D A,double Depth) {
        return K.P(Base+Across*A.X+FVector::ZAxisVector*A.Y+Out*Depth);
    };
    using FLoop=TStaticArray<FVector2D,8>;
    auto Profile=[&](double D) {
        const double R=W*.5+D,B=Z-H*.5-D,T=Z+H*.5+D;
        const double Top=Cut+.586*D,Bottom=.055+.586*D;
        FLoop L;
        L[0]={-R+Bottom,B};L[1]={R-Bottom,B};L[2]={R,B+Bottom};L[3]={R,T-Top};
        L[4]={R-Top,T};L[5]={-R+Top,T};L[6]={-R,T-Top};L[7]={-R,B+Bottom};
        return L;
    };
    const double R=Span*.5;
    FLoop Wall;
    Wall[0]={-R,0};Wall[1]={R,0};Wall[2]={R,Z-H*.5};Wall[3]={R,Z+H*.5-Cut};
    Wall[4]={R,Height};Wall[5]={-R,Height};Wall[6]={-R,Z+H*.5-Cut};Wall[7]={-R,Z-H*.5};
    const auto Aperture=Profile(0.);
    for(double Side:{-1.,1.}) {
        FLoop Previous=Wall;
        double Depth=.12;
        auto Band=[&](double Size,double NextDepth,FLinearColor Ink) {
            const auto Next=Profile(Size);
            for(int A=0;A<8;++A) {
                const int B=(A+1)%8;
                const int I=Side>0?A:B,J=Side>0?B:A;
                K.Mesh.Face(Shell,Ink,P(Previous[I],Side*Depth),P(Previous[J],Side*Depth),
                            P(Next[J],Side*NextDepth),P(Next[I],Side*NextDepth));
            }
            Previous=Next;Depth=NextDepth;
        };
        Band(.228,.12,Side>0?Alloy:Mist);
        Band(.204,.133,Edge);
        Band(.15,.17,Side>0?Copper:Alloy);
        Band(.116,.17,Champagne);
        Band(.065,.105,Edge);
        Band(.034,.076,Mist);
        Band(0.,.052,Seal);
        Band(0.,0.,Seal);
    }
    // A single two-sided transparent surface avoids sorting two coincident panes.
    for(int I=0;I<8;++I) {
        const FVector Centre=P({0,Z},0);
        Panes.Face(Shell,Ivory,Centre,P(Aperture[I],0.),P(Aperture[(I+1)%8],0.),Centre,true);
    }
}

void Passage(const FRoomKit& K,FBuilder& Panes,int Port)
{
    using namespace MeridianBerth;
    const double X=PortX(Port),Mid=(LobbyFaceY+CollarY)*.5,Run=PassageLength-.30;
    const FLinearColor Route=Port?Copper:Cyan;
    auto Box=[&](double DX,double Y,double Z,FVector Size,FLinearColor C,ELayer Layer=Trim) {
        K.Box({X+DX,Y,Z},Size,C,Layer);
    };
    // Continuous deck and ceiling, including the solid sockets at both ends.
    Box(0,Mid,-.14,{3.54,PassageLength,.28},Edge,Shell);
    Box(0,Mid,3.07,{3.54,PassageLength,.28},Alloy,Shell);
    Box(0,Mid,3.22,{1.52,PassageLength,.06},Edge);
    Box(0,Mid,-.43,{2.47,PassageLength,.34},Edge,Shell);
    Box(0,LobbyFaceY,3.565,{3.06,.24,1.27},Alloy,Shell);
    Box(0,121.,4.002,{2.06,.36,.08},Ivory,Lamps);
    for(double S:{-1.,1.}) {
        Box(S*.82,(121.6+CollarY-.34)*.5,.006,{.058,CollarY-121.6-.34,.012},Route);
        Box(S*1.37,Mid-.15,.22,{.34,Run,.44},Edge,Shell);
        Box(S*1.348,Mid-.15,.459,{.18,Run,.038},Mist);
        Box(S*1.406,Mid-.15,.65,{.066,Run,.055},Champagne);
        Box(S*1.48,Mid-.15,2.81,{.19,Run,.24},Edge);
        Box(S*1.405,Mid-.15,2.678,{.038,Run,.026},Ivory,Lamps);
        Box(S*1.65,Mid,-.14,{.31,PassageLength,.34},Alloy);
        Box(S*1.65,Mid,3.045,{.31,PassageLength,.35},Mist);
        Box(S*1.47,Mid,3.24,{.09,PassageLength,.08},Edge);
        for(double Y:{LobbyFaceY+EndCap*.5,CollarY-EndCap*.5})
            Box(S*1.65,Y,1.465,{.24,EndCap,2.93},Alloy,Shell);
    }
    for(int I=0;I<WindowBays;++I) {
        const double Y=BayY(I);
        Box(0,Y,2.902,{2.25,.50,.056},Seal);
        Box(0,Y,2.863,{2.04,.32,.026},Ivory,Lamps);
        Box(0,Y,3.257,{1.34,6.88,.03},Alloy);
        for(double S:{-1.,1.}) {
            Window(K,Panes,{X+S*1.65,Y,0},{0,S,0},BayPitch,2.93,SideGlassWidth,SideGlassHeight,SideGlassZ,.40);
            // Recessed vents and a raised cap on the roof service channel.
            Box(S*1.78,Y,2.766,{.041,5.80,.212},Edge);
            for(int J=-1;J<=1;++J)Box(S*1.807,Y,2.766+J*.058,{.018,5.50,.028},Seal);
            Box(S*1.78,Y,.21,{.04,6.63,.07},Mist);
            Box(S*1.05,Y,3.228,{.41,6.22,.046},Seal);
            for(double D:{-.134,0.,.134})Box(S*(1.05+D),Y,3.263,{.078,6.06,.035},Blue);
            for(double D:{-2.55,2.55}) {
                Box(S*1.46,Y+D,.53,{.16,.063,.24},Edge);
                Box(S*1.49,Y+D,.669,{.095,.215,.039},Ivory,Lamps);
            }
        }
        for(double D:{-3.,-1.,1.,3.})Box(0,Y+D,.002,{1.54,.017,.004},Seal);
    }
    // Each sleeve closes the adjoining panels on all four faces.
    for(int I=0;I<=WindowBays;++I) {
        const double Y=BayY(I)-BayPitch*.5;
        const bool Major=I%3==0;
        const double Width=Major?1.22:.45;
        const FLinearColor Tone=Major?Copper:Alloy;
        Box(0,Y,3.30,{3.79,Width,.196},Tone);
        Box(0,Y,-.36,{3.79,Width,.19},Tone);
        Box(0,Y,2.862,{3.09,.18,.136},Edge);
        for(double S:{-1.,1.}) {
            Box(S*1.825,Y,1.46,{.14,Width,3.59},Tone);
            Box(S*1.479,Y,1.49,{.122,.18,2.87},Edge);
            Box(S*1.406,Y,1.71,{.033,.116,.59},Ivory,Lamps);
            for(double D:{-1.,1.}) {
                Box(S*1.899,Y+D*(Width*.5-.042),1.46,{.022,.047,3.5},Major?Champagne:Edge);
                Box(S*1.906,Y+D*(Width*.5-.094),1.46,{.03,.027,3.5},Edge);
                for(double Z:{.16,2.76})Box(S*1.912,Y+D*(Width*.5-.15),Z,{.04,.067,.066},Seal);
            }
            if(Major)for(int J=-1;J<=1;++J)
                K.Bar({X+S*1.91,Y+J*.256-.07,1.06},{X+S*1.91,Y+J*.256+.07,1.38},.092,.033,Enamel,Trim);
        }
    }
    // Flanged feet straddle the curved spindle. Both load paths meet a saddle.
    Box(0,LobbyFaceY+.24,3.30,{4.22,.55,.36},Edge,Shell);
    Box(0,LobbyFaceY+.22,-.47,{4.22,.57,.62},Edge,Shell);
    for(double S:{-1.,1.})Box(S*1.922,LobbyFaceY+.24,1.46,{.39,.54,3.58},Edge,Shell);
    const double Saddle=BayY(6)-BayPitch*.5;
    Box(0,Saddle,-.72,{3.66,2.68,.64},Edge,Shell);
    Box(0,Saddle,-1.02,{2.34,2.31,.45},Copper,Shell);
    K.Bar({X,86.,-20.},{X,Saddle,-.82},1.64,1.42,Ochre);
    K.Bar({X,88.,-9.},{X,120.,-.52},2.8,2.16,Blue);
    for(double Z:{-18.,-7.}) {
        Box(0,94.,Z,{5.95,6.48,5.24},Edge,Shell);
        Box(0,97.4,Z,{4.56,.61,4.04},Alloy,Shell);
        Box(0,97.95,Z,{3.43,.74,3.35},Seal,Shell);
        for(double S:{-1.,1.})for(double D:{-1.,1.})
            Box(S*1.95,97.74,Z+1.64*D,{.27,.19,.27},Champagne);
    }
    K.Bar({X,98.,-17.5},{X,120.,-.57},1.12,.94,Edge);
    K.Bar({X,120.,-.58},{X,139.,-8.58},.84,.75,Blue);
    Box(0,120.,-.52,{3.46,3.1,.7},Edge,Shell);
    // The shutter retracts sideways into the jambs.
    for(double S:{-1.,1.}) {
        Box(S*1.354,CollarY-.16,1.46,{.868,.32,2.92},Edge,Shell);
        Box(S*1.10,CollarY+.035,1.31,{.082,.077,2.03},Cyan,Lamps);
        Box(S*1.854,CollarY-.18,1.46,{.52,.59,3.70},Alloy,Shell);
        Box(S*1.854,CollarY+.122,1.46,{.39,.05,3.45},Seal);
        for(double Z:{.32,2.64})Box(S*1.854,CollarY+.166,Z,{.30,.088,.17},Gold,AmberLamps);
    }
    Box(0,CollarY-.16,2.665,{2.03,.32,.53},Seal,Shell);
    Box(0,CollarY-.15,3.254,{3.66,.48,.21},Copper,Shell);
    Box(0,CollarY-.15,-.365,{3.66,.48,.24},Copper,Shell);
}
}

void BuildAxialLobby(FBuilder& M,FBuilder& Panes)
{
    using namespace MeridianBerth;
    const double X0=275.1,X1=315.,Y0=116.,Y1=LobbyFaceY;
    FRoomKit K{M,FTransform(FVector(0,0,HubFloor)*100.)};
    LiftLanding(M,MeridianHabitat::Landing(MeridianHabitat::AxialHub));
    K.Box({(X0+X1)*.5,121.,-.18},{X1-X0,10.,.36},Slate);
    K.Box({(X0+X1)*.5,121.,4.2},{X1-X0,10.4,.32},Blue);
    K.Box({(X0+X1)*.5,Y0,2.1},{X1-X0,.28,4.2},Pale);
    K.Box({X1,121.,2.1},{.28,10.,4.2},Blue);
    // Projecting seams, luggage rails, a paired suspended directory and inset route strips.
    const double Mid=295.;
    K.Box({Mid,Y0+.20,.53},{39.7,.16,.94},Blue);
    K.Box({Mid,Y0+.23,2.94},{39.7,.22,.19},Ochre);
    for(double X:{277.,285.,291.,299.,305.,313.}) {
        K.Box({X,Y0+.26,1.95},{.21,.26,3.92},Slate);
        K.Box({X,Y0+.40,2.07},{.061,.038,.95},Ivory,Lamps);
        K.Box({X,121.,3.94},{.22,9.88,.22},Blue);
        if(FMath::Abs(X-Mid)>GalleryGlassWidth*.5+.5)
            K.Box({X,125.75,1.99},{.21,.29,3.98},Blue);
    }
    for(double Y:{119.2,121.6}) {
        K.Box({Mid,Y,3.78},{.068,.069,.62},Iron);
        K.Box({Mid,Y,.008},{38.45,.089,.015},Y<120.?Gold:Cyan,Trim);
    }
    K.Box({Mid,120.4,3.28},{.12,4.68,.56},Iron);
    K.Box({Mid,120.4,2.992},{.126,4.48,.032},Ivory,Lamps);
    for(double X:{289.,301.}) {
        K.Box({X,121.,3.98},{.55,4.2,.12},Slate);
        K.Box({X,121.,3.89},{.22,3.85,.062},Ivory,Lamps);
    }
    for(int J=0;J<3;++J) {
        const double X=291.4+J*3.6;
        K.Box({X,116.77,.48},{3.38,.84,.17},Ochre);
        K.Box({X,116.44,.95},{3.38,.16,.80},Blue);
        for(double Side:{-1.,1.})K.Box({X+Side*1.35,116.77,.20},{.14,.60,.40},Iron);
    }
    for(auto Span:{FVector2D(Y0,118.85),FVector2D(121.15,Y1)})
        K.Box({X0,(Span.X+Span.Y)*.5,2.1},{.24,Span.Y-Span.X,4.2},Pale);
    K.Box({X0,120.,3.59},{.24,2.4,1.22},Slate);
    const double West=PortX(0)-1.53,East=PortX(1)+1.53;
    K.Box({(X0+West)*.5,Y1,2.1},{West-X0,.24,4.2},Axial::Alloy);
    K.Box({(East+X1)*.5,Y1,2.1},{X1-East,.24,4.2},Axial::Alloy);
    Axial::Window(K,Panes,{Mid,Y1,0},{-1,0,0},PortX(1)-PortX(0)-3.06,4.2,
                  GalleryGlassWidth,GalleryGlassHeight,GalleryGlassZ,.72);
    K.Box({Mid,Y1-.23,.294},{16.96,.28,.162},Axial::Edge);
    K.Box({Mid,Y1-.38,.312},{16.68,.025,.04},Ivory,Lamps);
    K.Box({Mid,Y1+.136,3.924},{18.38,.101,.114},Axial::Copper,Trim);
    for(int I=0;I<PortCount;++I)Axial::Passage(K,Panes,I);
}
