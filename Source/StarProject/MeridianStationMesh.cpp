#include "MeridianStationMesh.h"
#include "MeridianHabitat.h"
#include "MeridianCity.h"
#include "MeridianBerth.h"
#include "StationLifePlan.h"
#include "ProceduralMeshComponent.h"

namespace MeridianStation
{
namespace
{
// Linear tints modulate the baked paint, grime and fastener tile.
const FLinearColor Blue(.30f,.43f,.49f), Pale(.70f,.76f,.75f), Slate(.15f,.21f,.24f),
    Iron(.065f,.085f,.091f), Gold(.91f,.43f,.055f), Ochre(.47f,.22f,.042f),
    Ivory(.87f,.83f,.69f), Rubber(.031f,.04f,.043f), Cyan(.18f,.78f,.86f);
enum ELayer { Shell, Trim, Lamps, Signs, Service, Waymarks, ReceivingSigns, AmberLamps, Fabric, LayerCount };
struct FSection
{
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UV, OffsetXY, OffsetZ;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;
};
FVector Radial(double Angle)
{
    const double A=FMath::DegreesToRadians(Angle);
    return FVector(0,FMath::Cos(A),FMath::Sin(A));
}
FVector Polar(double X,double R,double Angle) { return FVector(X,0,0)+R*Radial(Angle); }

struct FBuilder
{
    FSection Layers[LayerCount];
    // Two independent detail bands for each disc half, cargo, mast and apron.
    FSection Detail[10];
    int Region=0;
    FSection* Batch=nullptr;
    FVector BeamOrigin, BeamAxis;
    double TileMetres=85.;

    void StartDetail(FVector A,FVector B,double Thickness)
    {
        Batch=&Detail[2*Region+(Thickness>2.5?1:0)];
        BeamOrigin=A; BeamAxis=(B-A).GetSafeNormal();
    }

    void Face(ELayer Layer,FLinearColor Tint,FVector A,FVector B,FVector C,FVector D,
        bool Triangle=false)
    {
        auto& M=Batch?*Batch:Layers[Layer];
        const int Base=M.Vertices.Num();
        const FVector N=((B-A)^(C-A)).GetSafeNormal();
        const FVector U=(B-A).GetSafeNormal(), V=N^U;
        for (FVector P : {A,B,C,D}) {
            if(Batch) {
                const FVector ToAxis=(BeamOrigin+BeamAxis*((P-BeamOrigin)|BeamAxis)-P)*100.;
                M.OffsetXY.Add({ToAxis.X,ToAxis.Y}); M.OffsetZ.Add({ToAxis.Z,0});
            }
            M.Vertices.Add(P*100.); M.Normals.Add(N); M.Colors.Add(Tint);
            M.UV.Add({((P-A)|U)/TileMetres,((P-A)|V)/TileMetres});
        }
        M.Indices.Append({Base,Base+2,Base+1});
        if(!Triangle) M.Indices.Append({Base,Base+3,Base+2});
    }

    // Chamfered beam between arbitrary endpoints. Width follows the horizontal
    // lateral axis unless a radial frame is supplied for polar structures.
    void Beam(FVector A,FVector B,double Width,double Height,FLinearColor Tint,
        ELayer Layer=Shell,FVector UpHint=FVector::ZAxisVector,bool KeepSilhouette=false)
    {
        if(!KeepSilhouette && Layer==Trim && FMath::Max(Width,Height)<=32.)
            StartDetail(A,B,FMath::Min(Width,Height));
        const FVector X=(B-A).GetSafeNormal();
        if(FMath::Abs(X|UpHint)>.99) UpHint=FVector::XAxisVector;
        const FVector Y=(UpHint^X).GetSafeNormal()*Width*.5;
        const FVector Z=(X^Y).GetSafeNormal()*Height*.5;
        const FVector P[]={-Y-Z*.72,-Y*.72-Z,Y*.72-Z,Y-Z*.72,Y+Z*.72,Y*.72+Z,-Y*.72+Z,-Y+Z*.72};
        for(int I=0;I<8;++I) {
            const int J=(I+1)%8;
            Face(Layer,Tint,A+P[I],A+P[J],B+P[J],B+P[I]);
            Face(Layer,Tint,B,B+P[I],B+P[J],B,true);
            Face(Layer,Tint,A,A+P[J],A+P[I],A,true);
        }
        Batch=nullptr;
    }

    void Pipe(FVector A,FVector B,double R,FLinearColor Tint)
    {
        StartDetail(A,B,2*R);
        FVector Y,Z;
        (B-A).GetSafeNormal().FindBestAxisVectors(Y,Z);
        if (((Y^Z)|(B-A))<0.) Z=-Z;
        for(int I=0;I<10;++I) {
            auto Rim=[&](int J){const double T=2.*UE_DOUBLE_PI*J/10.;return (Y*FMath::Cos(T)+Z*FMath::Sin(T))*R;};
            const FVector U=Rim(I),V=Rim(I+1);
            Face(Trim,Tint,A+U,A+V,B+V,B+U);
        }
        Batch=nullptr;
    }

    void Box(FVector P,FVector Size,FLinearColor Tint,ELayer Layer=Shell)
    {
        const FVector X(Size.X*.5,0,0),Y(0,Size.Y*.5,0),Z(0,0,Size.Z*.5);
        if(Layer==Trim && Size.GetMax()<=100.) {
            const FVector Along=Size.X>=Size.Y && Size.X>=Size.Z?X:(Size.Y>=Size.Z?Y:Z);
            StartDetail(P-Along,P+Along,Size.GetMin());
        }
        for(double S : {-1.,1.}) {
            const FVector I=X*S,J=Y*S,K=Z*S;
            Face(Layer,Tint,P+I-Y-Z*S,P+I+Y-Z*S,P+I+Y+Z*S,P+I-Y+Z*S);
            Face(Layer,Tint,P+J-X+Z*S,P+J+X+Z*S,P+J+X-Z*S,P+J-X-Z*S);
            Face(Layer,Tint,P+K-X-Y*S,P+K+X-Y*S,P+K+X+Y*S,P+K-X+Y*S);
        }
        Batch=nullptr;
    }

    // Annular sector with bevelled edges, end bulkheads and an empty interior.
    void Arc(double X,double R0,double R1,double Width,double Start,double Sweep,
             int Steps,FLinearColor Tint,ELayer Layer=Shell)
    {
        const double W=Width*.5,Bevel=FMath::Min3(Width*.12,(R1-R0)*.18,22.);
        const FVector2D Profile[]={{-W+Bevel,R1},{W-Bevel,R1},{W,R1-Bevel},{W,R0+Bevel},
            {W-Bevel,R0},{-W+Bevel,R0},{-W,R0+Bevel},{-W,R1-Bevel}};
        auto P=[&](int J,double A){return Polar(X+Profile[J].X,Profile[J].Y,A);};
        for(int I=0;I<Steps;++I) {
            const double A=Start+Sweep*I/Steps,B=Start+Sweep*(I+1)/Steps;
            for(int J=0;J<8;++J) {
                const int K=(J+1)%8;
                Face(Layer,Tint,P(J,A),P(J,B),P(K,B),P(K,A));
                if(Sweep<359.999) {
                    if(I==0) Face(Layer,Tint,Polar(X,(R0+R1)*.5,A),P(J,A),P(K,A),P(K,A),true);
                    if(I==Steps-1) Face(Layer,Tint,Polar(X,(R0+R1)*.5,B),P(K,B),P(J,B),P(J,B),true);
                }
            }
        }
    }

    void Disc()
    {
        // Two opposed sectors leave the top and bottom completely open.
        for(double Side : {0.,180.}) {
            Region=Side==0.?0:1;
            const double Start=Side-66.;
            // Split both armour skins around the habitable pressure envelope.
            // No opaque back plate or radial bay-cap crosses the observation decks.
            Arc(0,1120,1928,188,Start,132,66,Slate);
            Arc(0,1950,1980,188,Start,132,66,Slate);
            for(int Bay=0;Bay<22;++Bay) {
                const double A=Start+6.*Bay;
                const FLinearColor Armor=Bay%5==1 ? Blue*.80f : Blue;
                Arc(0,1486,1928,209,A+.10,5.80,3,Armor);
                Arc(0,1950,1958,209,A+.10,5.80,3,Armor);
                Arc(0,1961,DiscRadius,194,A+.05,5.9,3,Bay%6<2?Gold:Pale);
                Arc(0,1125,1280,221,A+.12,5.76,3,Armor);
                for(double FaceX : {-1.,1.}) {
                    // The recessed annular service race carries X bracing,
                    // separate rails, cable covers and light slits.
                    Arc(FaceX*108,1286,1311,13,A,6,3,Ivory,Trim);
                    Arc(FaceX*108,1454,1479,13,A,6,3,Pale,Trim);
                    for(int Cell=0;Cell<3;++Cell) {
                        const double T=A+Cell*2.;
                        Beam(Polar(FaceX*104,1318,T),Polar(FaceX*104,1448,T+1.92),
                             8,9,Iron,Trim,FVector::XAxisVector);
                        Beam(Polar(FaceX*104,1448,T),Polar(FaceX*104,1318,T+1.92),
                             6,8,Pale,Trim,FVector::XAxisVector);
                    }
                    Arc(FaceX*107,1830,1852,5,A+.5,1.6,2,Bay%4?Slate:Ivory,Trim);
                    if(Bay%3==0) Arc(FaceX*112,1250,1256,4,A+1,3.5,3,Cyan,Lamps);
                }
            }
            for(double A : {Side-51.,Side-27.,Side,Side+27.,Side+51.}) {
                const FVector Out=Radial(A), Tangent=FVector::XAxisVector^Out;
                // Outer buttress pods straddle the rim but stay inside r=2 km.
                for(double S : {-1.,1.}) {
                    const FVector Center=Polar(S*167,1740,A);
                    Beam(Center-Out*175.,Center+Out*180.,122,133,Pale,Shell,FVector::XAxisVector);
                    Beam(Center+FVector(S*69,0,0)-Out*125.,Center+FVector(S*69,0,0)+Out*125.,
                         75,10,Blue,Trim,FVector::XAxisVector);
                    Beam(Center+Tangent*58.-Out*90.,Center+Tangent*58.+Out*82.,10,24,Gold,Trim,FVector::XAxisVector);
                }
            }
            // Tangential service saddles and projecting axial stacks give the
            // gravity disc its stepped silhouette in an oblique view.
            for(double Angle : {Side-43.,Side+8.,Side+43.}) {
                if(Side==180. && Angle==188.)Angle=198.;
                const FVector D=Radial(Angle), T=Radial(Angle+90.);
                const FVector Foot=Polar(0,1880,Angle);
                for(double S : {-1.,1.}) {
                    const FVector Base=Foot+T*S*60.;
                    Beam(Base+FVector(-140,0,0),Base+FVector(235,0,0),65,92,Slate,Shell,D);
                    Beam(Base+FVector(232,0,0),Base+FVector(310,0,0),50,73,Pale,Shell,D);
                    Beam(Base+FVector(280,0,0)+D*12.,Base+FVector(332,0,0)+D*12.,25,24,Gold,Trim,D);
                    for(double X : {-98.,-46.,6.})
                        Beam(Base+FVector(X,0,0)-D*45.,Base+FVector(X,0,0)+D*45.,11,72,Pale,Trim);
                }
            }
            // Three radial, triangulated bridges from the central bearing to each arc.
            for(double Offset : {-39.,0.,39.}) {
                const double A=Side+Offset;
                const FVector T=Radial(A+90.);
                for(double S : {-1.,1.}) {
                    Beam(Polar(0,635,A)+T*S*31.,Polar(0,1200,A)+T*S*60.,32,64,Blue,Shell,FVector::XAxisVector);
                    // Seat the compression and tension members on opposite chord
                    // faces. A single primary diagonal spans each bay at all ranges.
                    const FVector D=Radial(A);
                    const FVector Depth(18.*S,0,0);
                    const FVector PipeStart=Polar(-34,640,A)+T*S*31.;
                    const FVector PipeEnd=Polar(-34,1165,A)+T*S*59.;
                    Pipe(PipeStart,PipeEnd,5.5,Slate);
                    for(int I=0;I<5;++I) {
                        const double R=655.+I*97.;
                        const FVector Joint=Polar(0,R,A)+T*S*(34.+I*5);
                        const FVector Tip=Polar(0,R+97,A)-T*S*(39.+I*5);
                        Beam(Joint+Depth,Tip+Depth,S<0?12.:8.,S<0?18.:12.,
                             S<0?Ivory:Blue,Trim,FVector::XAxisVector,S<0);
                        const FVector Mount=Joint-FVector(32.,0,0);
                        Beam(Mount-D*6.,Mount+D*6.,34.,7.,Ochre,Trim,FVector::XAxisVector);
                        const FVector Collar=FMath::ClosestPointOnSegment(Mount,PipeStart,PipeEnd);
                        Pipe(Collar-D*3.5,Collar+D*3.5,7.6,Gold);
                        for(double K : {-1.,1.}) {
                            const FVector Pin=Mount+T*K*10.;
                            Beam(Pin-FVector(6.,0,0),Pin,2.4,2.4,Pale,Trim);
                        }
                    }
                }
                Beam(Polar(0,1000,A),Polar(0,1190,A),119,100,Slate,Shell,FVector::XAxisVector);
            }
        }
        Arc(0,568,650,154,0,360,96,Blue);
        Arc(-80,597,632,12,0,360,96,Gold,Trim);
        Arc(81,573,596,11,0,360,96,Pale,Trim);
        // A separate broken bearing on the fork side, with daylight between skins.
        for(double Start : {-65.,115.}) Arc(-270,405,515,100,Start,130,40,Slate);
        for(int I=0;I<8;++I) {
            const double A=22.5+I*45.;
            Beam(Polar(-35,94,A),Polar(0,572,A+8),26,46,Pale,Shell,FVector::XAxisVector);
            Beam(Polar(45,115,A),Polar(-35,565,A+8),9,14,Iron,Trim,FVector::XAxisVector);
            if(I%4==0 || I%4==3)
                Beam(Polar(-30,603,A),Polar(-270,458,A),28,38,Gold,Shell,FVector::XAxisVector);
        }
    }

    void Spine()
    {
        Region=2;
        // Cylindrical hub and alternating bearing collars. The axial bore stays open.
        Arc(525,66,95,2010,0,360,40,Slate);
        for(int I=0;I<15;++I)
            Arc(-430.+I*132.,95,118+(I%3)*8.,I%3?25:49,0,360,40,I%3?Pale:Gold);
        for(double S : {-1.,1.}) {
            // Parallel armoured blades: bevelled noses, stepped shoes, dark insets,
            // continuous amber edge strips and individually jointed face plates.
            const double Y=S*99.;
            Beam({-580,Y*.55,0},{-1040,Y,0},175,190,Slate);
            Beam({-1040,Y,0},{ForkTip+105,Y,0},145,168,Gold);
            Beam({ForkTip+105,Y,0},{ForkTip,Y,0},130,145,Ochre);
            for(int I=0;I<17;++I) {
                const double X=-1046.-I*195.;
                Beam({X,Y,77},{X-188.,Y,77},111,22,I%6==2?Slate:Blue,Trim);
                Beam({X,Y,-77},{X-188.,Y,-77},114,20,Iron,Trim);
                Box({X-55,Y+S*73.,5},{68,3,39},I%5?Pale:Slate,Trim);
            }
            for(double X : {-960.,-760.})
                Beam({X,Y-60.,0},{X,Y+60.,0},44,212,Pale);
        }
        // Four clustered modules, each divided into two stacks with separate cages.
        for(double S : {-1.,1.}) for(double ZSide : {-1.,1.}) {
            const double Y=S*230., Z=ZSide*173.;
            Beam({710,Y*.22,Z*.22},{1020,Y,Z},73,66,Slate);
            for(int Bay=0;Bay<2;++Bay) {
                const double X=1320.+Bay*730.;
                const FLinearColor Paint=ZSide<0 && Bay==1?Gold:(Bay?Blue:Slate);
                Beam({X-330,Y,Z},{X+330,Y,Z},338,267,Iron);
                for(double J : {-1.,1.}) {
                    Box({X,Y+J*166,Z},{585,12,177},Paint,Trim);
                    Box({X,Y,Z+J*130},{594,232,12},Paint,Trim);
                    for(double K : {-1.,1.}) {
                        const FVector O(0,Y+J*182,Z+K*146);
                        Beam(FVector(X-347,0,0)+O,FVector(X+347,0,0)+O,15,18,Pale);
                        Beam({X-340,Y+J*182,Z-146},{X-340,Y+J*182,Z+146},18,18,Pale);
                        Beam({X+340,Y+J*182,Z-146},{X+340,Y+J*182,Z+146},18,18,Pale);
                    }
                    for(int I=0;I<7;++I) {
                        const double B=X-280.+I*90.;
                        Box({B,Y+J*176,Z-67},{58,8,23},Rubber,Trim);
                        Box({B,Y+J*177,Z+91},{63,10,8},Ivory,Trim);
                    }
                }
            }
            Beam({2380,Y,Z},{2690,Y*.16,Z*.16},42,42,Slate);
        }
        // Tapered three-chord mast, braced bay by bay. The far tips are a comb of aerials.
        Region=3;
        auto Chord=[](int J,int I) {
            const double R=FMath::Lerp(47.,7.,I/38.);
            return Polar(2530.+(AntennaTip-100.-2530.)*I/38.,R,J*120.+90.);
        };
        for(int I=0;I<38;++I) for(int J=0;J<3;++J) {
            const int K=(J+1)%3;
            Beam(Chord(J,I),Chord(J,I+1),7,7,Pale);
            Beam(Chord(J,I),Chord(K,I+1),3.5,3.5,Slate,Trim);
            Beam(Chord(J,I),Chord(K,I),4,4,Slate,Trim);
        }
        Beam({AntennaTip-113.,0,0},{AntennaTip,0,0},5,5,Pale);
        for(int I=0;I<4;++I) {
            const FVector D=Radial(25.+90.*I), T=Radial(115.+90.*I), Hub(4990,0,0);
            Beam(Hub,Hub+D*640.,70,46,Iron,Shell,FVector::XAxisVector);
            for(double S : {-1.,1.}) {
                Beam(Hub+D*245.+T*S*22.,Hub+D*900.+T*S*50.,22,30,Blue,Shell,FVector::XAxisVector);
                Beam(Hub+D*100.+FVector(174,0,0),Hub+D*340.+T*S*18.,11,13,Pale);
            }
        }
    }

    // Removable 2160 x 1440 mm service enclosure. Use one map across the
    // entire face, including its clipped corners, at a known physical scale.
    void ServiceCover(FVector Center)
    {
        const FVector2D Corners[]={{-1.08,-.62},{-.98,-.72},{.98,-.72},{1.08,-.62},
            {1.08,.62},{.98,.72},{-.98,.72},{-1.08,.62}};
        auto Point=[&](int I,double Scale,double Depth) {
            return Center+FVector(Corners[I].X*Scale,Depth,Corners[I].Y*Scale);
        };
        const FVector Front=Center+FVector(0,.14,0);
        for(int I=0;I<8;++I) {
            const int J=(I+1)%8;
            Face(Shell,Slate,Point(I,1.,-.04),Point(J,1.,-.04),Point(J,1.,.113),Point(I,1.,.113));
            Face(Shell,Pale,Point(I,1.,.113),Point(J,1.,.113),Point(J,.976,.14),Point(I,.976,.14));
            // Top edge reads upwards while the mechanic faces station -Y.
            const FVector Ends[]={Front,Point(J,.976,.14),Point(I,.976,.14),Point(I,.976,.14)};
            Face(Service,FLinearColor::White,Ends[0],Ends[1],Ends[2],Ends[3],true);
            auto& UV=Layers[Service].UV;
            for(int K=0;K<4;++K) UV[UV.Num()-4+K]={.5+(Ends[K].X-Center.X)/(2.16*.976),
                .5-(Ends[K].Z-Center.Z)/(1.44*.976)};
        }
        for(double Side : {-1.,1.}) {
            const FVector Edge=Center+FVector(Side*.94,.15,0);
            for(double H : {-.16,.16}) Beam(Edge+FVector(0,0,H),Edge+FVector(0,.075,H),.043,.05,Iron);
            Beam(Edge+FVector(0,.075,-.17),Edge+FVector(0,.075,.17),.047,.05,Ochre);
        }
    }

    void Dock()
    {
        Region=4;
        // An open, planet-level apron on the +Y side of the hub. Keep approach
        // volume above the pad clear; the canopy only covers the transfer gallery.
        TileMetres=28.;
        const FVector Origin(PadCenterX,0,DeckZ);
        auto P=[&](double X,double Y,double Z){ return Origin+FVector(X,Y,Z); };
        auto Slab=[&](double X,double Y,double Z,FVector Size,FLinearColor Color,ELayer Layer=Shell){
            Box(P(X,Y,Z),Size,Color,Layer);
        };
        auto Sign=[&](double X,double Y,double Z,double W,double H,int Tile,ELayer Layer=Signs) {
            const FVector A=P(X-W*.5,Y,Z),B=P(X-W*.5,Y,Z+H),
                C=P(X+W*.5,Y,Z+H),D=P(X+W*.5,Y,Z);
            Face(Layer,Ivory,A,B,C,D);
            auto& UV=Layers[Layer].UV;
            const FVector2D Base((Tile%2)*.5,(Tile/2)*.5);
            const FVector2D Corners[]={{.002,.498},{.002,.002},{.498,.002},{.498,.498}};
            for(int I=0;I<4;++I) UV[UV.Num()-4+I]=Base+Corners[I];
        };
        Slab(0,231,-4,{176,358,8},Slate);
        // Box-girder flanges carry the landing slab; keep hardware below the lip.
        for(double Side : {-1.,1.}) {
            const double X=Side*86.;
            Beam(P(X,65,-3),P(X,409,-3),5.,3.,Blue);
            Beam(P(X,65,-12),P(X,409,-12),5.8,2.1,Iron);
            for(int Bay=0;Bay<11;++Bay) {
                const double Y=69.+30.*Bay;
                Beam(P(X,Y,-3),P(X,Y+14.,-11.),2.,2.8,Pale);
                Beam(P(X,Y+14.,-11.),P(X,Y+29.,-3.),2.,2.8,Slate);
            }
            // Shielded pairs read as a funnel from beyond the outer sill.
            for(double Y : {408.,377.,346.,315.,284.,253.,222.}) {
                const double Inset=FMath::Lerp(67.,79.,(Y-222.)/186.);
                const FVector Socket=P(Side*Inset,Y,.22);
                Beam(Socket-FVector(0,2.7,0),Socket+FVector(0,2.7,0),1.6,.44,Iron);
                Beam(Socket+FVector(0,-2.25,.24),Socket+FVector(0,2.25,.24),.74,.09,Cyan,Lamps);
            }
        }
        TileMetres=7.;
        for(double S : {-1.,1.}) {
            Beam(P(S*75,72,-28),P(S*75,409,-7),7,9,Iron);
            for(int J=0;J<6;++J) {
                const double Y=82.+J*52.;
                Beam(P(S*75,Y,-7),P(S*75,Y+47,-22.+J*2.5),4,4,Gold);
            }
            Slab(S*84,300,.04,{1.3,207,.08},Gold,Trim);
            for(int J=0;J<12;++J)
                Slab(S*81,201.+J*17.,.09,{.85,5,.12},Cyan,Lamps);
            for(double Y : {213.,384.}) {
                Slab(S*58,Y,.05,{18,1,.10},Ivory,Trim);
                Slab(S*66,Y+(Y<300?8:-8),.05,{1,16,.10},Ivory,Trim);
            }
        }
        for(int I=0;I<40;++I) {
            const double A=I*2.*UE_DOUBLE_PI/40., B=A+2.*UE_DOUBLE_PI/40.*.88;
            Beam(P(43.*FMath::Cos(A),PadCenterY+43.*FMath::Sin(A),.055),
                 P(43.*FMath::Cos(B),PadCenterY+43.*FMath::Sin(B),.055),1.3,.10,Ivory,Trim);
        }
        auto Paint=[&](double X1,double Y1,double X2,double Y2,double W,FLinearColor Ink) {
            Beam(P(X1,Y1,.025),P(X2,Y2,.025),W,.018,Ink,Trim,FVector::ZAxisVector,true);
        };
        for(double S : {-1.,1.}) for(double T : {-1.,1.}) {
            Paint(S*6.4,300.+T*8.8,S*6.4,300.+T*14.2,.52,Gold);
            Paint(S*6.4,300.+T*14.2,S*2.1,300.+T*14.2,.52,Gold);
        }
        Paint(-2.5,300.,2.5,300.,.55,Ivory);Paint(0,297.5,0,302.5,.55,Ivory);
        // 01 faces inbound traffic on the +Y lip. Clear the berth itself for
        // the 19 m hull and keep the pedestrian line outside the starboard skid.
        const FVector2D Zero[]={{-10,352},{-13,355},{-13,366},{-10,369},{-4,369},
            {-1,366},{-1,355},{-4,352},{-10,352}};
        for(int I=1;I<UE_ARRAY_COUNT(Zero);++I)
            Paint(Zero[I-1].X,Zero[I-1].Y,Zero[I].X,Zero[I].Y,2.4,Ivory);
        Paint(3,356,8,352,2.4,Ivory); Paint(8,352,8,369,2.4,Ivory); Paint(3,369,13,369,2.4,Ivory);
        for(double Y : {383.,397.}) {
            Paint(-4.1,Y+4.,0,Y,.95,Ivory);Paint(0,Y,4.1,Y+4.,.95,Ivory);
        }
        for(double Y : {323.,332.,377.}) Paint(0,Y,0,Y+4.,.8,Gold);
        const FLinearColor Lane(.13f,.58f,.65f);
        const FVector2D WalkLine[]={{4.4,298},{7.5,286},{7.5,185},{3.,173},{0,157}};
        for(double Side : {-1.,1.}) for(int I=1;I<UE_ARRAY_COUNT(WalkLine);++I) {
            const auto A=WalkLine[I-1],B=WalkLine[I];
            Paint(A.X+Side*1.55,A.Y,B.X+Side*1.55,B.Y,.22,Lane);
        }
        for(double Y : {280.,265.,250.,235.,220.,205.,190.}) {
            Paint(7.5,Y+1.1,7.5,Y-.6,.24,Ivory);
            Paint(6.9,Y,7.5,Y-.7,.22,Ivory);Paint(8.1,Y,7.5,Y-.7,.22,Ivory);
        }
        for(double Y : {244.,211.,185.}) {
            // Recessed cargo sleds sit beyond the marked crew lane and berth.
            for(double X : {24.,34.}) {
                Beam(P(X,Y-5.,.21),P(X,Y+5.,.21),.65,.42,Slate);
                for(double D : {-3.7,3.7}) {
                    Beam(P(X,Y+D,.41),P(X,Y+D,1.32),.52,.56,Blue);
                    Slab(X,Y+D,1.34,{1.0,.75,.21},Ochre);
                }
            }
            for(double D : {-3.7,3.7}) Beam(P(24.,Y+D,.64),P(34.,Y+D,.64),.48,.66,Pale);
        }
        Slab(11.4,239.,.14,{1.8,1.05,.28},Slate);
        Beam(P(11.4,239.,.28),P(11.4,239.,2.2),.32,.42,Blue);
        Slab(11.4,239.,1.83,{3.9,.36,1.06},Iron);
        Sign(11.4,239.195,1.36,3.72,.93,2,Waymarks);

        // Set the flank walls apart to create a real 20 m-wide axial access socket.
        // The inner fit-out shares this structural shell and the apron datum.
        for(double S : {-1.,1.}) {
            Slab(S*11,110,6,{2,110,12},Pale);
            Slab(S*47,141,14,{70,15,28},Ochre);
            for(int J=0;J<3;++J) {
                const double X=S*(23+J*22.);
                Slab(X,149.2,13,{20,1.5,17},Gold);
                Slab(X,150.1,6,{19,.4,.45},Ivory,Trim);
                Slab(X,150.2,22.5,{18,.6,1.2},Iron,Trim);
                for(double K : {-1.,1.}) {
                    Slab(X+K*9.3,150.5,13,{.55,1.2,17},Pale);
                    for(double Z : {7.,19.})
                        Slab(X+K*8.6,151.1,Z,{.55,.45,.55},Iron,Trim);
                }
                for(int L=0;L<12;++L)
                    Slab(X-8.+L*1.38,150.2,2.5,{.63,.4,3.6},Iron,Trim);
            }
            // Recessed access hatch with mitred ribs, latch boxes and lower grilles.
            const double Hatch=S*67.;
            const FVector2D Rim[]={{-7,7},{-7,17},{-4.8,20},{4.8,20},{7,17},{7,7},{4.8,5},{-4.8,5}};
            for(int J=0;J<8;++J) {
                const auto A=Rim[J],B=Rim[(J+1)%8];
                Beam(P(Hatch+A.X,150.9,A.Y),P(Hatch+B.X,150.9,B.Y),.65,.78,Ochre,Trim,FVector::YAxisVector);
            }
            for(double K : {-1.,1.}) {
                Slab(Hatch+K*7.2,151.4,11,{.7,.8,1.6},Pale);
                const double Rack=S*30.+K*3.3;
                Slab(Rack,151,3,{4.5,1,5.6},Iron);
                for(int J=0;J<7;++J)
                    Beam(P(Rack-1.8,151.6,.7+J*.57),P(Rack+1.8,151.6,1.3+J*.57),.15,.14,Pale,Trim);
            }
            // Box-section columns with diagonal knees, footplates and exposed rams.
            for(double Y : {150.,172.}) {
                for(double X : {S*16.,S*78.}) {
                    Slab(X,Y,.6,{4.6,5,1.2},Iron);
                    Beam(P(X,Y,1),P(X,Y,28),2.7,3,Pale);
                    Beam(P(X,Y+2.,2),P(X+S*3.8,Y+2.,12),1.3,1.5,Gold);
                    Beam(P(X,Y,17),P(X-S*5.,Y,27),1.6,2,Gold);
                }
                Beam(P(S*12,Y,27),P(S*84,Y,27),3,4,Pale);
            }
            for(int J=0;J<7;++J) {
                const double X=S*(17.+J*10.);
                Beam(P(X,145,27),P(X,177,27),1.3,1.5,Iron);
                Slab(X,160,28.8,{8.6,30,.85},Slate);
                Beam(P(X,174,25),P(X,179,29),1.45,1.7,Gold);
            }
            for(int J=0;J<3;++J) {
                const double Z=21.4+J*.55;
                Pipe(P(S*13,155,Z),P(S*80,155,Z),.20,J==1?Ochre:Iron);
                Pipe(P(S*80,155,Z),P(S*81,155,Z-1.),.20,Iron);
                Pipe(P(S*81,155,Z-1.),P(S*81,155,2.),.20,Iron);
            }
            for(double X : {S*16.,S*78.}) {
                Pipe(P(X,174.2,2),P(X,174.2,14),.59,Ochre);
                Pipe(P(X,174.2,14),P(X,174.2,19),.30,Pale);
                for(double Z : {3.,12.8,18.})
                    Slab(X,174.2,Z,{1.7,1.6,.65},Iron,Trim);
            }
            for(double Z : {22.6,24.2})
                Beam(P(S*12,153,Z),P(S*83,153,Z),.8,.8,Pale,Trim);
            Slab(S*47,153,25.5,{56,1,.3},Ivory,Lamps);
        }
        Slab(0,110,12.7,{24,110,1.4},Slate);
        Slab(9.65,164.85,1.14,{2.28,.64,2.28},Iron);
        Slab(9.65,164.85,.11,{2.5,.91,.22},Slate);
        ServiceCover(P(9.65,165.19,1.48));
        Beam(P(11.1,165.7,2.8),P(10.99,165.99,2.77),.16,.13,Slate);
        Slab(10.99,165.99,2.74,{.22,.22,.07},Ivory,Lamps);
        // Chamfered soffit and suspended destination board above the threshold.
        for(double S : {-1.,1.}) {
            Beam(P(S*10.6,160,1),P(S*10.6,160,11),1.2,1.7,Iron);
            Beam(P(S*10.6,160,10),P(S*8.2,160,13),1.4,1.7,Gold);
            for(double Y : {72.,98.,124.})
                Slab(S*9.96,Y,8.5,{.2,8,.32},Ivory,Lamps);
        }
        Slab(0,160,14,{21,2.3,2.4},Pale);
        Slab(0,165.8,16.5,{17,.8,4.2},Iron);
        for(double X : {-6.8,6.8}) Beam(P(X,160,13),P(X,165.8,17.8),.6,.8,Gold);
        Sign(0,166.23,14.85,15.4,3.15,1);
        Sign(-45,150.65,10.3,18,8.6,0);
        Sign(45,150.65,10.3,18,8.6,3);
        // The trolley runs on an overhead twin-girder bridge. Its parked hook
        // hangs over the freight hardstand, clear of the crew entrance.
        for(double S : {-1.,1.}) {
            const double X=S*25.;
            Slab(X,178.,.34,{5.2,5.8,.68},Slate);
            Beam(P(X,178.,.65),P(X,170.,30.),2.45,2.65,Blue);
            Beam(P(X,153.,.45),P(X,170.,30.),1.45,2.,Pale);
            Beam(P(X,175.,10.),P(S*18.,171.,26.),1.3,1.65,Ochre);
            for(double Y : {168.,174.}) {
                Beam(P(0,Y,26.6),P(X,Y,26.6),1.3,1.5,Slate);
                Beam(P(0,Y,30.0),P(X,Y,30.0),1.35,1.25,Gold);
                for(int Bay=0;Bay<4;++Bay) {
                    const double A=S*(Bay*6.),B=A+S*6.;
                    Beam(P(A,Y,26.8),P(B,Y,29.8),.55,.62,Pale);
                }
            }
            // Recess the portal lights inside the mitred frame at walking height.
            const double Post=S*9.18;
            Beam(P(Post,164.,.15),P(Post,164.,9.8),.75,1.05,Blue);
            Beam(P(Post,164.,9.8),P(S*7.3,164.,11.7),.82,.98,Pale);
            for(double Z : {1.1,3.3,5.5,7.7}) {
                Slab(Post,164.57,Z,{.34,.15,1.5},Iron);
                Slab(Post,164.66,Z,{.14,.06,1.18},Cyan,Lamps);
            }
            const double PipeX=S*11.7;
            Pipe(P(PipeX,166.,1.05),P(PipeX,166.,10.4),.16,Slate);
            for(double Z : {1.65,3.65,5.65,7.65,9.65}) {
                Beam(P(PipeX,165.2,Z),P(PipeX,165.96,Z),.42,.16,Pale);
                Pipe(P(PipeX,166.,Z-.085),P(PipeX,166.,Z+.085),.215,Ochre);
            }
        }
        Beam(P(-7.4,164.,11.7),P(7.4,164.,11.7),.82,1.05,Pale);
        Slab(0,175.,28.7,{36.,.95,8.9},Blue);
        Sign(0,175.5,24.55,34.4,8.35,0,Waymarks);
        Slab(0,166.,10.15,{13.8,.58,3.3},Slate);
        Sign(0,166.32,8.62,13.05,3.02,1,Waymarks);
        // This blade remains visible after walking below the overhead sign.
        Beam(P(10.3,160.6,3.88),P(4.8,160.6,3.88),.26,.23,Slate);
        Slab(7.25,160.6,3.07,{5.,.32,1.44},Iron);
        Sign(7.25,160.78,2.47,4.78,1.19,1,Waymarks);
        Slab(-7.0,165.9,2.14,{3.2,.65,4.28},Blue);
        Sign(-7.,166.25,2.35,3.05,.76,2,Waymarks);
        ServiceCover(P(-7.,166.25,1.24));
        // The wheel flanges, twin lines, spreader and open hook have actual depth.
        Slab(19.0,171.,24.95,{5.9,6.8,1.15},Iron);
        Pipe(P(16.0,173.1,23.75),P(22.,173.1,23.75),1.02,Ochre);
        for(double X : {16.2,17.4,20.6,21.8}) Pipe(P(X-.11,173.1,23.75),P(X+.11,173.1,23.75),1.23,Slate);
        for(double X : {17.5,20.5}) Pipe(P(X,173.9,23.7),P(X,173.9,10.5),.13,Iron);
        Beam(P(17.05,173.9,10.5),P(20.95,173.9,10.5),.93,.85,Gold);
        Beam(P(19.,173.9,10.3),P(19.,173.9,8.7),.37,.4,Iron);
        Beam(P(19.,173.9,8.7),P(19.86,173.9,8.35),.36,.4,Ochre);
        Beam(P(19.86,173.9,8.35),P(20.18,173.9,8.98),.29,.34,Ochre);
        for(double Side : {-1.,1.}) for(int I=0;I<6;++I) {
            const double X=Side*(4.4+I*1.6);
            Paint(X,163.,X+Side*.95,165.,.65,Gold);
        }
    }
    void TransferInterior();
    void Habitat(FBuilder& Glazing);
    void Publish(UProceduralMeshComponent& Mesh) const;
};

// Stations are built in metres. Y decreases on the walk from the apron to the
// desk. Only Shell participates in collision, including furniture at body height.
void FBuilder::TransferInterior()
{
    Region=4;
    TileMetres=4.8;
    auto P=[](double X,double Y,double H){return FVector(PadCenterX+X,Y,DeckZ+H);};
    auto Block=[&](double X,double Y,double H,FVector Size,FLinearColor Color,ELayer Layer=Shell){
        Box(P(X,Y,H),Size,Color,Layer);
    };
    enum EPlate { Gallery, Receiving, Exit, Stores, WallChart, Manifest };
    auto Plate=[&](FVector Center,FVector Right,FVector Up,double Width,double Height,EPlate Art) {
        const FVector X=Right*(Width*.5), Z=Up*(Height*.5);
        Face(ReceivingSigns,FLinearColor::White,Center-X-Z,Center-X+Z,Center+X+Z,Center+X-Z);
        const double L=(int(Art)%2)*.5, T=int(Art)/2*.25, B=Art>=WallChart?1.:T+.25;
        auto& UV=Layers[ReceivingSigns].UV;
        const double Pad=.002;
        UV[UV.Num()-4]={L+Pad,B-Pad}; UV[UV.Num()-3]={L+Pad,T+Pad};
        UV[UV.Num()-2]={L+.5-Pad,T+Pad}; UV.Last()={L+.5-Pad,B-Pad};
    };
    const FVector Inbound=FVector::XAxisVector, Up=FVector::ZAxisVector;
    const FLinearColor Enamel(.48f,.59f,.57f), Petrol(.085f,.23f,.25f), Deck(.085f,.115f,.13f);
    const double OuterDoorY=GalleryEntryY-2., Length=OuterDoorY-ReceivingDoorY;
    const double Mid=(OuterDoorY+ReceivingDoorY)*.5, W=GalleryHalfWidth;
    const double RoomLength=ReceivingDoorY-ReceivingRearY, RoomY=(ReceivingDoorY+ReceivingRearY)*.5;
    const double R=ReceivingHalfWidth;

    // The original apron ends at Y=52. The room carries its own full-depth
    // floor beyond that edge. Both finished floors meet at +25 mm.
    Block(0,(GalleryEntryY+ReceivingDoorY)*.5,-.075,{2*W,GalleryEntryY-ReceivingDoorY,.20},Deck);
    Block(0,RoomY,-.335,{2*R+.4,RoomLength,.72},Deck);
    Block(0,Mid,4.34,{2*W+.4,Length,.38},Slate);
    for(double S : {-1.,1.}) {
        Block(S*(W+.10),Mid,2.1,{.20,Length,4.2},Slate);
        Block(S*(W-.11),Mid,.29,{.24,Length,.52},Iron);
        Pipe(P(S*(W-.24),ReceivingDoorY+.8,.98),P(S*(W-.24),OuterDoorY-.8,.98),.065,Pale);
    }
    auto FloorMark=[&](double X,double From,double To,double Width,FLinearColor Paint) {
        Face(Trim,Paint,P(X-Width*.5,From,.038),P(X+Width*.5,From,.038),
            P(X+Width*.5,To,.038),P(X-Width*.5,To,.038));
    };
    for(double S : {-1.,1.}) FloorMark(S*1.55,40.9,GalleryEntryY,.115,Petrol*1.85f);
    FloorMark(0,40.9,ReceivingDoorY,2.98,FLinearColor(.042f,.091f,.102f));
    FloorMark(0,40.70,40.80,3.20,Ochre);

    for(int I=0;I<GalleryBays;++I) {
        const double Y=GalleryBayCenter(I), Bay=GalleryBayLength;
        for(double S : {-1.,1.}) {
            // Recessed cable trays alternate with enamel access doors below
            // the angled shoulders of the pressure liner.
            Block(S*(W-.06),Y,2.03,{.15,Bay-.50,1.72},Enamel);
            Block(S*(W-.15),Y,1.21,{.09,Bay-.54,.12},Petrol);
            Beam(P(S*(W-.23),Y-Bay*.43,3.04),P(S*(W-.23),Y+Bay*.43,3.04),.48,.23,Blue);
            for(double D : {-4.4,4.4}) {
                Block(S*(W-.16),Y+D,1.59,{.08,.34,.08},Iron);
                Block(S*(W-.16),Y+D,.92,{.18,.16,.30},Ochre);
            }
            if((I+(S>0?1:0))%3==0) {
                Block(S*(W-.16),Y,2.20,{.11,4.56,.88},Iron);
                for(double Z : {2.01,2.20,2.39}) {
                    Pipe(P(S*(W-.24),Y-2.1,Z),P(S*(W-.24),Y+2.1,Z),.065,Z>2.3?Ochre:Blue);
                }
                for(double D : {-1.55,1.55}) Block(S*(W-.25),Y+D,2.20,{.12,.12,.70},Pale);
            } else if((I==2 && S<0) || (I==4 && S>0)) {
                Block(S*(W-.18),Y,1.93,{.12,3.24,.87},Iron);
                Plate(P(S*(W-.25),Y,1.93),FVector::YAxisVector*S,Up,3.08,.77,Receiving);
            }
            const double FrameY=Y-Bay*.46;
            Beam(P(S*(W-.20),FrameY,.04),P(S*(W-.20),FrameY,3.05),.28,.31,Blue);
            Beam(P(S*(W-.20),FrameY,3.04),P(S*(W-.95),FrameY,4.04),.32,.34,Pale);
            Block(S*(W-.19),Y,.57,{.06,2.1,.055},Cyan,Lamps);
        }
        Block(0,Y,4.05,{4.8,Bay-.42,.18},Enamel);
        Block(0,Y,3.91,{3.8,.48,.15},Iron);
        Block(0,Y,3.822,{3.36,.23,.035},Ivory,Lamps);
        FloorMark(0,Y-.95,Y-.2,.09,Ivory);
        const double Z=.041;
        Face(Trim,Ivory,P(-.27,Y-.43,Z),P(0,Y-.94,Z),P(.27,Y-.43,Z),P(0,Y-.56,Z));
    }

    // Fill the old bulkhead on either side of the opening. Return graphics
    // face the other way and the parked leaves sit inside the side pockets.
    auto Portal=[&](double Y,double HalfOpening,double Height,EPlate Name) {
        constexpr double HalfShell=10.;
        for(double S : {-1.,1.}) {
            Block(S*(HalfShell+HalfOpening)*.5,Y,6.,{HalfShell-HalfOpening,.8,12.},Slate);
            Block(S*(HalfOpening+.225),Y,Height*.5,{.45,1.12,Height},Blue);
            Block(S*(HalfOpening+.49),Y+.46,1.48,{.12,.19,2.54},Ochre);
            Block(S*(HalfOpening+.49),Y+.57,2.20,{.055,.04,.50},Cyan,Lamps);
            Beam(P(S*(HalfOpening+.04),Y,Height-.51),P(S*(HalfOpening-.39),Y,Height-.03),.45,.12,Ochre);
        }
        Block(0,Y,(12.+Height)*.5,{2*HalfOpening,.8,12.-Height},Slate);
        Block(0,Y,Height+.33,{2*HalfOpening+1.4,1.14,.66},Iron);
        Plate(P(0,Y+.582,Height+.33),Inbound,Up,2.46,.615,Name);
        Plate(P(0,Y-.582,Height+.33),-Inbound,Up,2.46,.615,Exit);
    };
    Portal(OuterDoorY,2.65,3.40,Gallery);
    Portal(ReceivingDoorY,1.92,3.10,Receiving);

    // Receiving room. Side benches and stores leave a broad central aisle
    // from the pocketed bulkhead to the standing manifest desk.
    Block(0,RoomY,5.03,{2*R+.40,RoomLength,.44},Blue);
    Block(0,ReceivingRearY+.14,2.45,{2*R+.40,.28,4.92},Enamel);
    for(double S : {-1.,1.}) {
        if(S>0.) {
            for(auto Span:{FVector2D(ReceivingRearY,42.30),FVector2D(46.10,ReceivingDoorY)}) {
                Block(R+.1,(Span.X+Span.Y)*.5,2.47,{.20,Span.Y-Span.X,4.96},Enamel);
                Block(R-.11,(Span.X+Span.Y)*.5,.43,{.24,Span.Y-Span.X,.80},Petrol);
            }
            Block(R+.1,44.2,4.23,{.20,3.8,1.43},Enamel);
        } else {
            for(const FVector2D Span : {FVector2D(ReceivingRearY,50.10),FVector2D(52.50,ReceivingDoorY)}) {
                Block(-R-.1,(Span.X+Span.Y)*.5,2.47,{.2,Span.Y-Span.X,4.96},Enamel);
                Block(-R+.11,(Span.X+Span.Y)*.5,.43,{.24,Span.Y-Span.X,.80},Petrol);
            }
            Block(-R-.1,51.3,3.86,{.20,2.4,2.18},Slate);
        }
        for(double Y : {38.3,44.8,51.3}) {
            if((S>0. && Y!=44.8) || (S<0. && Y<51.)) Beam(P(S*(R-.12),Y,.04),P(S*(R-.12),Y,3.62),.28,.32,Slate);
            Beam(P(S*(R-.12),Y,3.62),P(S*(R-1.18),Y,4.71),.29,.34,Blue);
            Block(S*3.65,Y,4.66,{5.5,1.66,.26},Pale);
            Block(S*3.65,Y,4.48,{3.55,.31,.12},Iron);
            Block(S*3.65,Y,4.406,{3.27,.17,.03},Ivory,Lamps);
        }
    }
    // The low seats face the stores across the arrivals lane.
    for(int I=0;I<5;++I) {
        const double Y=41.7+I*1.65;
        if(I>0 && I<4)continue;
        Block(R-.61,Y,1.42,{1.22,1.59,2.78},Blue);
        Block(R-1.25,Y,1.45,{.10,1.44,2.54},I==2?Ochre:Enamel);
        Block(R-1.32,Y+.48,1.31,{.095,.09,.40},Iron);
        for(double Z : {.49,.61,.73}) Block(R-1.307,Y,Z,{.02,.78,.047},Slate);
    }
    Plate(P(R-1.32,48.3,2.16),FVector::YAxisVector,Up,1.30,.325,Stores);
    for(double Y : {42.2,45.1,48.}) {
        Block(-R+.78,Y,.29,{.68,1.86,.47},Slate);
        Block(-R+.95,Y,.55,{1.11,2.53,.19},Ochre);
        Block(-R+.98,Y,.68,{.94,2.44,.16},Rubber);
        Beam(P(-R+.49,Y-1.2,.81),P(-R+.49,Y+1.2,.81),.17,.65,Blue);
    }
    // A strapped transit case sits on its skid at the inbound end of the seats.
    for(double X : {-5.95,-4.91}) Block(X,38.9,.13,{.21,1.74,.21},Iron);
    Block(-5.43,38.9,.65,{1.85,1.55,.86},Ochre);
    Block(-5.43,38.9,1.10,{1.91,1.61,.12},Pale);
    for(double X : {-6.03,-4.83}) {
        Block(X,38.9,1.18,{.11,1.62,.065},Slate);
        Block(X,39.69,.68,{.11,.07,.90},Slate);
        Block(X,39.74,.85,{.19,.06,.14},Iron);
    }
    // A recessed knee space and two equipment pedestals support the worktop.
    Block(0,ReceivingRearY+.59,2.50,{9.8,.61,4.35},Petrol);
    Block(0,ReceivingRearY+.96,2.87,{6.78,.25,3.37},Iron);
    Plate(P(0,ReceivingRearY+1.10,2.87),Inbound,Up,6.40,3.20,WallChart);
    for(double S : {-1.,1.}) {
        Block(S*3.91,ReceivingRearY+1.,2.45,{.11,.16,3.4},Gold,AmberLamps);
        Block(S*1.98,39.,.14,{1.10,1.40,.23},Iron);
        Block(S*1.98,39.,.59,{1.18,1.49,.81},Petrol);
        Block(S*1.98,39.76,.63,{.98,.05,.57},Blue);
        for(double Z : {.52,.60,.68}) Block(S*1.98,39.795,Z,{.65,.02,.033},Iron);
    }
    Block(0,38.54,.71,{3.,.22,.51},Slate);
    Block(0,39.,1.07,{5.34,1.64,.22},Blue);
    Block(0,39.83,1.075,{4.91,.045,.067},Ochre);
    const FVector DeskUp(0,-.80,.60);
    Beam(P(-1.67,38.84,1.35),P(1.67,38.84,1.35),1.04,.12,Iron,Shell,FVector(0,.60,.80));
    Plate(P(0,38.84,1.35)+FVector(0,.60,.80)*.066,Inbound,DeskUp,1.94,.97,Manifest);
    for(double X : {-2.38,2.38}) Block(X,39.44,1.205,{.29,.36,.05},Ochre);
}

void FBuilder::Publish(UProceduralMeshComponent& Hull) const
{
    Hull.ClearAllMeshSections();
    for(int I=0;I<LayerCount;++I) {
        const FSection& M=Layers[I];
        Hull.CreateMeshSection_LinearColor(I,M.Vertices,M.Indices,M.Normals,M.UV,M.Colors,{},I==Shell || I==Fabric,false);
    }
    static_assert(LayerCount==FirstDetailSection);
    for(int I=0;I<UE_ARRAY_COUNT(Detail);++I) {
        const FSection& M=Detail[I];
        if(!M.Vertices.IsEmpty())
            Hull.CreateMeshSection_LinearColor(FirstDetailSection+I,M.Vertices,M.Indices,M.Normals,M.UV,
                M.OffsetXY,M.OffsetZ,{},M.Colors,{},false,false);
    }
}
#include "MeridianHabitatGeometry.inl"
#include "MeridianBerthGeometry.inl"
#include "MeridianCityGeometry.inl"
}

void BuildHull(UProceduralMeshComponent& Hull,UProceduralMeshComponent& Rotor,UProceduralMeshComponent& Glass)
{
    FBuilder Fixed,Wheel,Panes;
    Fixed.Spine(); Fixed.Dock(); Fixed.TransferInterior();
    LiftLanding(Fixed,MeridianHabitat::Landing(0));
    BuildApronLock(Fixed);
    Wheel.Disc(); Wheel.Habitat(Panes);
    Fixed.Publish(Hull); Wheel.Publish(Rotor);
    const FSection& M=Panes.Layers[Shell];
    Glass.CreateMeshSection_LinearColor(0,M.Vertices,M.Indices,M.Normals,M.UV,M.Colors,{},true,false);
}

void BuildBerthHall(UProceduralMeshComponent& ShellMesh,UProceduralMeshComponent& Glass)
{
    FBuilder Clad,Panes;
    Clad.TileMetres=14.;
    BuildAxialLobby(Clad,Panes);
    Clad.Publish(ShellMesh);
    const auto& Windows=Panes.Layers[Shell];
    Glass.CreateMeshSection_LinearColor(0,Windows.Vertices,Windows.Indices,Windows.Normals,
        Windows.UV,Windows.Colors,{},true,false);
}
void BuildLiftCar(UProceduralMeshComponent& Mesh) { FBuilder Car; LiftCabin(Car); Car.Publish(Mesh); }
void BuildLiftLeaf(UProceduralMeshComponent& Mesh) { FBuilder Leaf; LiftDoor(Leaf); Leaf.Publish(Mesh); }
void BuildPressureLeaf(UProceduralMeshComponent& Mesh,double Width,double Height) {
    FBuilder M;M.TileMetres=2.;
    M.Box({0,0,Height*.5},{Width,.18,Height},Blue);
    for(double S:{-1.,1.}) {
        M.Box({0,S*.105,Height*.59},{Width-.10,.036,Height*.67},Pale);
        M.Box({0,S*.126,Height*.30},{Width-.14,.026,.09},Ochre);
    }
    M.Publish(Mesh);
}
void BuildBridge(UProceduralMeshComponent& Mesh) {
    FBuilder M;M.TileMetres=6.;
    FRoomKit K{M,FTransform::Identity};
    // The ship's raised threshold begins 2.24 m beyond the collar. The tongue
    // goes underneath it, through the point where the cabin takes over gravity.
    K.Box({0,1.12,-.075},{1.62,2.24,.15},Slate);
    K.Box({0,2.38,-.083},{.84,.32,.15},Slate);
    for(double S:{-1.,1.}) {
        K.Box({S*.565,1.06,.008},{.045,2.09,.016},Ivory,Lamps);
        K.Box({S*.75,1.,1.08},{.12,2.04,2.16},Rubber);
        K.Box({S*.86,.056,1.15},{.34,.14,2.56},Axial::Edge);
        for(double Y:{.32,.79,1.26,1.73}) {
            K.Box({S*.84,Y,1.08},{.10,.085,2.38},Ochre,Trim);
            K.Box({S*.68,Y,1.08},{.025,.083,2.16},Axial::Edge,Trim);
        }
        K.Box({S*.664,1.08,.85},{.022,1.91,.053},Axial::Copper,Trim);
        K.Box({S*.681,1.907,1.35},{.025,.036,.67},Ivory,AmberLamps);
    }
    K.Box({0,1.,2.22},{1.62,2.04,.12},Slate);
    K.Box({0,1.1,2.14},{.28,1.28,.045},Iron,Trim);
    K.Box({0,1.1,2.108},{.18,1.14,.024},Ivory,AmberLamps);
    K.Box({0,.056,2.31},{1.48,.14,.30},Axial::Edge);
    // A continuous reducer between the rectangular bellows and the existing
    // 1.92 m circular hatch. Sample the exact corners of both rectangular lips.
    TArray<double> Angles;
    for(int I=0;I<48;++I)Angles.Add(I*UE_DOUBLE_PI/24.);
    for(double S:{-1.,1.})for(double X:{.69,.81})for(double Z:{-1.05,1.11})
        Angles.Add(FMath::Fmod(FMath::Atan2(Z,S*X)+2.*UE_DOUBLE_PI,2.*UE_DOUBLE_PI));
    Angles.Sort();
    auto Point=[](double A,int Ring) {
        const double X=FMath::Cos(A),Z=FMath::Sin(A);
        const double Reach=Ring==0?.69:.81;
        const double R=Ring==1?.965:Ring==2?1.097:
            FMath::Min(Reach/FMath::Max(1.e-8,FMath::Abs(X)),(Z<0.?1.05:1.11)/FMath::Max(1.e-8,FMath::Abs(Z)));
        return FVector(X*R,(Ring==0 || Ring==3)?2.02:2.324,1.05+Z*R);
    };
    for(int I=0;I<Angles.Num();++I) {
        const double A=Angles[I],B=Angles[(I+1)%Angles.Num()];
        for(int Ring=0;Ring<3;++Ring)
            M.Face(Shell,Ring==0?Iron:Ring==1?Rubber:Axial::Copper,Point(A,Ring),Point(B,Ring),Point(B,Ring+1),Point(A,Ring+1));
    }
    M.Publish(Mesh);
}
}

void MeridianCity::BuildModule(UProceduralMeshComponent& Mesh,EModule Module) {
    MeridianStation::FBuilder Model;
    MeridianStation::CityModule(Model,Module);
    Model.Publish(Mesh);
}
