#pragma once
#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"

namespace SurveyTerrain
{
    constexpr double MeanRadius = 150000000.; // centimetres
    constexpr int Cells = 144;
    constexpr int DetailTileCells = 32;
    FVector Vertex(int Face, int X, int Y, ESurveyBody Body = ESurveyBody::Meridian);
    double GroundRadius(const FVector& Direction, ESurveyBody Body = ESurveyBody::Meridian);
    double BaseGroundRadius(const FVector& Direction,ESurveyBody Body);
    bool IsGradedMeridianGround(const FVector& Direction);
    FVector DetailVertex(ESurveyBody Body,int32 Face,int32 X,int32 Y);
    void NearbyDetailTiles(ESurveyBody Body,const FVector& Direction,TArray<FIntVector>& OutTiles);
    FVector Normal(const FVector& Direction, ESurveyBody Body = ESurveyBody::Meridian);
    FLinearColor Albedo(ESurveyBody Body,const FVector& Radial,const FVector& Normal,double HeightCm);
}
