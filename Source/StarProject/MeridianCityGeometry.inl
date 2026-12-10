// Each module has a nearby local origin. The hall is fixed to the axle; the
// platforms, coach and yard are authored in their own rotating deck frames.
// Meridian's interstellar transport MYS-04, measured along the construction
// berth in metres. The midships port side is deliberately open at frames 6–9.
void AssemblyShip(FBuilder& M)
{
    constexpr int Frames=14,Sides=12;
    const double Width[]={5.6,7.3,8.2,10.2,12.1,12.3,12.3,12.3,12.1,11.7,10.8,9.5,7.6,4.6,1.25};
    const double Depth[]={5.0,5.3,5.2,5.8,6.7,7.,7.,7.,6.9,6.7,6.6,6.,4.9,3.2,.9};
    auto Skin=[&](int Frame,double Angle,double Inset=0.) {
        const double A=2.*UE_DOUBLE_PI*Angle/Sides;
        return FVector((Width[Frame]-Inset)*FMath::Cos(A),-65.+Frame*9.1,6.+(Depth[Frame]-Inset*.6)*FMath::Sin(A));
    };
    M.Beam({0,-68.,2.8},{0,64.,3.15},2.35,3.16,Ochre);
    for(int I=0;I<=Frames;++I)for(int J=0;J<Sides;++J) {
        const FVector A=Skin(I,J),B=Skin(I,J+1);
        M.Beam(A,B,.50,.56,I>=5 && I<=9?Gold:Pale);
        if(I==Frames)continue;
        const FVector C=Skin(I+1,J),D=Skin(I+1,J+1);
        M.Beam(A,C,.29,.34,Slate);
        const bool Open=I>=6 && I<=8 && J>=2 && J<=8;
        if(Open) {
            if((I+J)%2==0)M.Beam(Skin(I,J,.55),Skin(I+1,J+1,.55),.17,.20,Ochre);
            continue;
        }
        const FLinearColor Ink=J==5 || J==6?(I==2 || I==10?Gold:Ivory):I%4==0?Pale:J<6?Blue:Slate;
        const FVector AC=(C-A)*.025,BD=(D-B)*.025,AB=(B-A)*.025,CD=(D-C)*.025;
        M.Face(Shell,Ink,A+AC+AB,C-AC+CD,D-BD-CD,B+BD-AB);
        if(J==5 && I>1 && I<12) {
            const FVector S=(B-A)*.61,T=(D-C)*.61;
            M.Beam(A+S+(C-A)*.11-FVector(.08,0,0),C+T-(C-A)*.29-FVector(.08,0,0),.25,.32,
                I%3?Ivory:Gold,I%3?Lamps:AmberLamps);
        }
    }
    // Deck beams, cable carriers, a pressure drum and a matching module on
    // the lift table make the order of assembly visible from the near gallery.
    for(int I=5;I<=9;++I) {
        const double Y=Skin(I,0).Y;
        M.Beam({-9.5,Y,3.5},{9.5,Y,3.5},.4,.51,Pale);
        M.Box({2.4,Y+2.6,4.30},{8.60,4.6,1.3},Blue);
        M.Box({4.5,Y+2.5,5.03},{3.8,3.5,.12},Ivory);
        M.Beam({-8.8,Y,3.15},{-8.8,Y+7.4,3.15},.15,.16,Ivory,Lamps);
    }
    for(double X:{-4.,0.,4.})M.Beam({X,-14.,4.95},{X,23.,4.95},.24,.29,X==0?Gold:Blue);
    // Recessed stern bells, raised bridge and instrument windows.
    for(double X:{-4.3,4.3})for(double Z:{3.5,8.3}) {
        M.Beam({X,-69.,Z},{X,-60.5,Z},4.35,4.20,Pale);
        M.Beam({X,-71.,Z},{X,-68.8,Z},3.90,3.76,Iron);
        M.Beam({X,-71.25,Z},{X,-71.,Z},2.60,2.5,Blue);
    }
    M.Beam({0,28.,12.1},{0,49.,10.2},7.,3.2,Pale);
    for(int I=0;I<5;++I)M.Box({-3.54,29.8+I*2.7,12.10-I*.21},{.13,1.9,.59},Cyan,Lamps);
    // Four independent assembly portals leave space beside the observation deck.
    for(double Y:{-50.,-12.,10.,48.}) {
        for(double X:{-16.4,16.4}) {
            M.Beam({X,Y,-5.2},{X,Y,20.6},.82,.89,Ochre);
            M.Beam({X,Y-3.1,-4.8},{X,Y,2.7},.51,.59,Blue);
            M.Box({X,Y,-5.24},{2.9,6.8,.62},Slate);
            M.Box({X,Y,15.1},{.95,.97,.65},Ivory,Lamps);
        }
        M.Beam({-16.4,Y,20.6},{16.4,Y,20.6},1.18,1.4,Gold);
        for(double X=-14.;X<14.;X+=4.)M.Beam({X,Y,19.4},{X+3.1,Y,20.45},.19,.22,Slate);
    }
    for(double X:{-14.8,14.8}) {
        M.Beam({X,-55.,-.1},{X,52.,-.1},2.9,.34,Pale);
        for(double Y=-53.;Y<52.;Y+=5.5)M.Beam({X-1.3,Y,0},{X-1.3,Y,1.17},.10,.10,Ochre);
        M.Beam({X-1.3,-54.,1.17},{X-1.3,51.,1.17},.11,.12,Gold);
    }
    for(double Y:{-39.,-36.,-33.})for(double X:{-12.8,-10.5})
        M.Box({X,Y,-3.8},{1.63,2.45,1.55},X<-12?Blue:Ivory);
    M.Beam({-11.,13.,2.2},{-5.,13.,2.2},3.2,.62,Ochre);
}


void CityModule(FBuilder& M,MeridianCity::EModule Kind)
{
    using enum MeridianCity::EModule;
    M.TileMetres=3.2;
    const FLinearColor Green(.10,.32,.27), Cream(.72,.72,.61), Plum(.39,.15,.12), Dark(.08,.115,.125);
    auto Box=[&](FVector P,FVector D,FLinearColor C,ELayer L=Shell){M.Box(P,D,C,L);};
    auto Post=[&](double X,double Y,double H,FLinearColor C) {Box({X,Y,H*.5},{.32,.40,H},C);};
    for(const auto& Light:MeridianCity::LivingLights)if(Light.Site==Kind) {
        const auto P=Light.At;
        const bool Narrow=Light.Kind!=MeridianCity::ELight::Lantern;
        const double W=Light.Width,D=Narrow?.34:.78;
        Box(P+FVector(0,0,.13),{D+.18,W+.18,.20},Dark);
        Box(P,{D,W,.058},Ivory,Light.Kind==MeridianCity::ELight::Garden?Lamps:AmberLamps);
        if(Kind==Court){
            M.Beam(P+FVector(0,0,.23),{P.X,P.Y,4.20},.07,.07,Iron);
            M.Beam({P.X,P.Y,4.20},{P.X,P.Y<0.?-8.:16.,4.20},.095,.13,Green);
        }else if(Kind==Park || Light.Kind==MeridianCity::ELight::Terrace) {
            const double X=P.X-.74;
            Box({X,P.Y,.12},{.48,.48,.24},Green);
            Box({X,P.Y,(P.Z+.22)*.5},{.13,.16,P.Z+.22},Green);
            Box({P.X-.34,P.Y,P.Z+.23},{.84,.14,.10},Green);
        }
    }
    switch(Kind) {
    case Central: {
        Box({6.98,2.12,3.18},{.93,.09,.11},Iron);
        Box({12.82,2.95,2.68},{.31,.08,.11},Iron);
        Box({31.6,6.2,-.24},{48.4,32.4,.48},Slate);
        Box({10.,0.,3.50},{5.4,3.8,.24},Blue);
        for(double Y:{-1.9,1.9})Box({10.,Y,1.75},{5.30,.18,3.50},Cream);
        for(double Y:{-9.95,22.35}) Box({34.1,Y,7.6},{43.3,.28,15.2},Blue);
        Box({55.8,6.2,7.6},{.35,32.5,15.2},Blue);
        for(auto Span:{FVector2D(-10.,-1.86),FVector2D(1.86,22.4)})Box({12.55,(Span.X+Span.Y)*.5,7.6},{.27,Span.Y-Span.X,15.2},Cream);
        Box({12.55,0,9.5},{.27,3.76,11.48},Cream);
        Box({34.1,6.2,15.35},{43.6,32.6,.42},Slate);
        for(double Y:{-7.8,20.2}) {
            Box({34.1,Y,5.7},{43.3,4.2,.4},Pale);
            Box({34.1,Y,10.4},{43.3,4.2,.32},Blue);
            for(double X:{17.,26.,35.,44.,52.})Post(X,Y,15.1,Cream);
        }
        Box({34.5,6.,.43},{7.5,6.2,.86},Green);
        Box({34.5,6.,.94},{7.2,5.95,.16},Cream);
        for(int I=0;I<48;++I) {
            const double A=I*UE_DOUBLE_PI/24.,B=(I+1)*UE_DOUBLE_PI/24.;
            auto Ring=[&](double T,double R,double Z){return FVector(34.5+FMath::Cos(T)*R,6.+FMath::Sin(T)*R,Z);};
            M.Face(Shell,Dark,{34.5,6.,1.05},Ring(A,2.79,1.05),Ring(B,2.79,1.05),{34.5,6.,1.05},true);
            M.Beam(Ring(A,2.80,1.08),Ring(B,2.80,1.08),.055,.045,I%4?Green:Gold,I%4?Shell:AmberLamps);
        }
        for(double Y:{-1.32,1.32})Box({22.2,Y,.032},{18.,.105,.042},Cyan,Lamps);
        for(double Y:{2.1,9.8})M.Beam({37.,Y,7.45},{37.,Y,14.83},.09,.09,Iron);
        M.Beam({37.,2.1,7.32},{37.,9.8,7.32},.15,.12,Green);
        for(double Y:{-5.72,18.05})for(double Height:{5.88,10.55}) {
            for(double X=14.;X<55.;X+=3.4)Box({X,Y,Height+.62},{.12,.12,1.24},Green);
            M.Beam({13.,Y,Height+1.20},{55.5,Y,Height+1.20},.14,.13,Gold);
            M.Beam({13.,Y,Height+.57},{55.5,Y,Height+.57},.08,.09,Blue);
        }
        for(double X:{16.,23.5,31.,38.5,46.,53.5}) {
            for(double Y:{-9.5,21.9}){
                Box({X,Y,7.6},{.55,.65,15.2},Cream);
                Box({X,Y+(Y<0?.37:-.37),12.2},{.19,.08,4.9},Ivory,Lamps);
            }
            M.Beam({X,-9.5,14.95},{X,21.9,14.95},.49,.48,Green);
            Box({X,6.2,14.65},{.27,15.,.08},Ivory,Lamps);
        }
        // Open stairs against the far wall join both occupied gallery levels.
        for(int Level=0;Level<2;++Level) {
            const double Rise=Level?4.72:5.90,StartZ=Level?5.90:0.;
            const int Count=FMath::CeilToInt(Rise/.17);
            for(int I=0;I<Count;++I){
                const double H=Rise*(I+1)/Count;
                const double Y=Level?18.-(I+.5)*.32:-5.4+(I+.5)*.32;
                Box({51.9,Y,StartZ+H-.11},{2.65,.34,.22},Cream);
            }
            const double Y0=Level?18.:-5.4,Y1=Y0+(Level?-1.:1.)*Count*.32;
            for(double X:{50.60,53.20})M.Beam({X,Y0,StartZ+1.05},{X,Y1,StartZ+Rise+1.05},.1,.12,Green);
            const double End=Level?-5.75:18.3;
            Box({51.9,(Y1+End)*.5,StartZ+Rise-.13},{2.72,FMath::Abs(Y1-End)+.36,.26},Cream);
        }
        Box({23.55,-4.35,1.82},{.23,6.20,3.04},Green);
        for(double Y:{-6.71,-1.99})Box({23.55,Y,.16},{.43,.62,.32},Green);
        Box({23.40,-4.35,1.83},{.06,5.94,2.76},Dark);
        for(int I=0;I<7;++I) {
            const FVector P(23.33,-6.84+I*.82,1.73);
            if(I<6)Box(P+FVector(0,.41,0),{.04,.78,.045},I<4?Ivory:Gold,I<4?Lamps:AmberLamps);
            Box(P,{.065,.13,.17},Ivory,Lamps);
        }
        break;
    }
    case Court:
        Box({91.3,18.10,1.49},{.14,.14,2.98},Green);
        Box({91.3,18.10,.10},{.46,.43,.20},Iron);
        for(double Y:{-8.,16.}) {
            Box({65.,Y,4.16},{27.,1.1,.30},Cream);
            for(double X:{52.,65.,78.})Post(X,Y,4.2,Green);
        }
        M.Beam({78.19,-8.,4.1},{78.19,-4.52,4.1},.12,.14,Green);
        for(double Y:{-6.42,-4.54})M.Beam({78.19,Y,4.10},{78.19,Y,3.55},.065,.08,Iron);
        Box({64.,6.8,.90},{6.4,1.65,.15},Cream);
        for(double X:{61.35,66.65})Box({X,6.8,.42},{.23,1.17,.84},Green);
        for(int I=0;I<7;++I) {
            const double X=54.+I*3.4;
            M.Face(Fabric,I%2?FLinearColor(.68,.36,.18):FLinearColor(.84,.68,.43),
                {X,-7.8,4.42},{X+2.8,-7.8,4.42},{X+2.38,15.6,5.60},{X+.42,15.6,5.60});
            M.Face(Fabric,I%2?FLinearColor(.68,.36,.18):FLinearColor(.84,.68,.43),
                {X+.42,15.6,5.60},{X+2.38,15.6,5.60},{X+2.8,-7.8,4.42},{X,-7.8,4.42});
        }
        break;
    case Park:
        // Bolt the garden directory to the back of a floor-mounted stanchion.
        Box({97.,4.99,1.42},{.14,.14,2.84},Green);
        Box({97.,4.99,.075},{.48,.40,.15},Iron);
        for(double Y:{-15.,11.})Box({MeridianCity::PlanterX,Y,.32},{3.35,3.2,.64},Green);
        Box({MeridianCity::IrrigationX,7.6,.62},{2.5,1.2,1.24},Blue);break;
    case Platform:
        // Coach coordinates; the negative X edge is inside the pressure hull.
        Box({-7.05,0.,-.18},{9.78,4.65,.36},Slate);
        Box({-7.05,0.,3.70},{9.8,4.65,.23},Blue);
        for(double Y:{-2.29,2.29}) {
            Box({-7.05,Y,.48},{9.8,.14,.96},Green);
            for(double X:{-10.7,-6.5,-2.45})Post(X,Y,3.7,Cream);
        }
        Box({-2.33,0,.015},{.26,4.22,.028},Ochre,Trim);
        Box({-6.6,1.94,1.18},{.65,.22,1.37},Blue);
        Box({-6.6,1.80,1.36},{.35,.055,.26},Gold,AmberLamps);break;
    case Train:
        Box({0,0,-.16},{4.34,13.8,.32},Green);
        Box({0,0,3.08},{4.34,13.8,.24},Blue);
        for(double X:{-2.13,2.13}) {
            for(auto Span:{FVector2D(-6.85,-1.38),FVector2D(1.38,6.85)}) {
                const double Y=(Span.X+Span.Y)*.5;
                Box({X,Y,.38},{.14,Span.Y-Span.X,.76},Green);
                Box({X,Y,2.81},{.14,Span.Y-Span.X,.33},Pale);
                for(double J:{Span.X,Span.Y})Post(X,J,3.0,Blue);
            }
        }
        Box({2.13,0,1.5},{.16,2.8,3.0},Cream);
        Box({1.98,0,1.45},{.18,.86,.55},Blue);
        Box({1.87,0,1.43},{.045,.59,.28},Gold,AmberLamps);
        for(double Y:{-6.76,6.76}) {
            Box({0,Y,.60},{4.25,.25,1.2},Green);
            Box({0,Y,2.76},{4.25,.25,.46},Pale);
        }
        for(double Y:{-4.5,4.5})Box({1.31,Y,.49},{.83,3.3,.48},Green);
        break;
    case Leaf:
        Box({0,0,1.42},{.095,1.40,2.84},Pale);
        Box({-.054,0,1.5},{.018,1.17,.78},Blue,Trim);
        Box({0,0,.26},{.103,1.4,.19},Ochre,Trim);break;
    case Market:
        // The market directory spans the public aisle on a bracket from the stall canopy.
        Box({90.02,-26.75,3.94},{5.06,.15,.16},Ochre);
        Box({87.54,-26.75,1.96},{.15,.19,3.92},Green);
        for(double X:{89.6,92.4})Box({X,-26.75,3.77},{.075,.085,.33},Iron);
        for(int I=0;I<6;++I) {
            double Y=-33.+I*11.5;
            const double H=I<2?2.:1.02;
            Box({87.,Y,H*.5},{2.45,5.5,H},I<2?Green:Plum);
            if(I>=2)Box({87.,Y,.96},{2.85,5.7,.12},Cream);
            Box({87.7,Y,3.0},{4.4,6.2,.28},I%2?Plum:Ochre);
            for(double End:{-2.9,2.9})Post(85.75,Y+End,3.02,Green);
            for(int Stripe=0;Stripe<8;++Stripe)Box({89.76,Y-2.67+Stripe*.76,2.78},{.19,.73,.39},Stripe%2?Cream:Plum,Fabric);
        }
        // At 43 m along this tangent the curved deck is already about 0.48 m higher.
        Box({100.6,43.12,1.27},{1.14,1.55,.16},Cream);
        Box({100.6,43.12,.823},{.25,.57,.735},Green);
        Box({100.6,43.12,.491},{.59,.81,.095},Iron);
        break;
    case Yard:
        for(double Y:{-.85,.85})Box({111.05,Y,3.78},{.075,.08,1.31},Iron);
        Box({174.95,1.75,3.60},{.08,.08,1.60},Iron);
        Box({110.54,-18.3,1.44},{.09,.10,.65},Green);
        Box({179.86,12.,1.44},{.09,.10,.65},Ochre);
        Box({142.1,0,-.22},{76.,4.0,.44},Slate);
        Box({113.,-17.,-.22},{5.,36.,.44},Slate);
        Box({113.,-33.,-.22},{12.,7.,.44},Slate);
        Box({177.,8.,-.22},{6.,19.,.44},Slate);
        for(double Y:{-1.95,1.95})for(double X:{109.,122.,140.,158.,175.})Post(X,Y,4.4,Blue);
        Box({142.1,0,4.5},{76.,4.35,.22},Blue);
        Box({113,-36.4,.57},{12.,.14,1.14},Green);
        for(double S:{-1.,1.})Box({113.+S*4.2,-29.6,.57},{3.6,.14,1.14},Green);
        Box({179.95,9.5,.56},{.14,17.,1.12},Ochre);
        for(double X:{120.,132.,150.,168.}) {
            Box({X,0,4.31},{3.,.18,.06},Ivory,Lamps);
            Box({X,-2.18,1.08},{4.2,.13,2.16},Green);
            Box({X,-2.20,2.23},{4.5,.21,.10},Gold,AmberLamps);
        }
        for(double X:{110.52,115.48})Box({X,-17.,1.12},{.1,32.,.12},Green);
        for(double Y:{-28.,-20.,-12.,-4.})for(double X:{110.53,115.47})Post(X,Y,1.12,Green);
        break;
    case Hull: AssemblyShip(M);break;
    case Hoist:
        Box({0,0,0},{2.70,2.30,1.15},Blue);
        for(double S:{-1.,1.}){
            M.Beam({S*.89,0,-.32},{S*.89,0,-7.2},.10,.10,Iron);
            M.Beam({S*.89,0,-7.2},{S*2.7,0,-9.8},.085,.085,Gold);
        }
        M.Beam({-2.9,0,-9.85},{2.9,0,-9.85},1.12,.61,Pale);
        M.Beam({-2.7,0,-9.95},{-2.05,0,-11.35},.39,1.02,Blue);
        M.Beam({2.7,0,-9.95},{2.05,0,-11.35},.39,1.02,Blue);
        Box({0,0,-.61},{1.28,.83,.10},Gold,AmberLamps);
        break;
    case Guideway:
        for(double X:{-1.52,1.52})for(int I=0;I<180;++I) {
            const auto A=MeridianCity::RailFrame(I/180.),B=MeridianCity::RailFrame((I+1)/180.);
            auto Rail=[X](const FTransform& T,double Z){return T.TransformPosition(FVector(X,0,Z)*100.)*.01;};
            M.Beam(Rail(A,-.68),Rail(B,-.68),.34,.46,Blue,Shell,A.GetUnitAxis(EAxis::Z));
            if(X>0 && I%3==0)M.Beam(Rail(A,-.85),A.TransformPosition(FVector(-1.68,0,-.85)*100.)*.01,.30,.35,Gold);
            if(X>0 && I%6==0)M.Beam(Rail(A,-.40),Rail(A,-.33)+A.GetUnitAxis(EAxis::Y)*1.5,.20,.12,Ivory,Lamps);
        }
        break;
    }
}
