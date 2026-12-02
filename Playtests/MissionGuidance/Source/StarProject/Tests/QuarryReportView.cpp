#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyReportView.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/Children.h"
#include "Widgets/SWidget.h"

namespace
{
TSharedPtr<SWidget> FindPaintedCore(const TSharedRef<SWidget>& Widget)
{
    if (Widget->GetType() == FName(TEXT("SCoreEndView")) && Widget->GetPaintSpaceGeometry().GetLocalSize().X > 1.)
        return Widget;
    FChildren* Children = Widget->GetChildren();
    if (!Children) return {};
    for (int32 Index = 0; Index < Children->Num(); ++Index)
        if (const auto Core = FindPaintedCore(Children->GetChildAt(Index))) return Core;
    return {};
}

bool HasVisibleFractures(const TSharedRef<SWidget>& Core)
{
    TArray<FColor> Pixels;
    FIntVector Size;
    if (!FSlateApplication::Get().TakeScreenshot(Core, Pixels, Size) || Size.X < 8 || Size.Y < 8 ||
        Pixels.Num() < int64(Size.X) * Size.Y) return false;
    const int32 Diameter = FMath::Min(Size.X, Size.Y);
    const FIntPoint Centre(Size.X / 2, Diameter / 2), Half(Diameter / 4, Diameter / 4);
    int32 Fractures = 0, Basalt = 0;
    for (int32 Y = Centre.Y - Half.Y; Y < Centre.Y + Half.Y; ++Y)
        for (int32 X = Centre.X - Half.X; X < Centre.X + Half.X; ++X)
        {
            const FColor P = Pixels[Y * Size.X + X];
            if (P.R < 75 && P.G < 75 && P.B < 75) ++Fractures;
            if (P.R > 85 && P.R < 170 && FMath::Abs(int32(P.R) - P.G) < 20 &&
                FMath::Abs(int32(P.G) - P.B) < 20) ++Basalt;
        }
    const int32 Area = 4 * Half.X * Half.Y;
    return Fractures > Area / 25 && Basalt > Area / 4;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuarryReportViewTest, "StarProject.Settlement.QuarryReportView",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FQuarryReportViewTest::RunTest(const FString&)
{
    UGameViewportClient* Viewport = GEngine->GameViewport;
    if (!TestNotNull(TEXT("Playable viewport"), Viewport)) return false;
    auto& Tests = FAutomationTestFramework::Get();
    for (const bool bFiled : {false, true})
    {
        const TSharedRef<SWidget> Sheet = MakeSurveyReportView(bFiled, FText::FromString(TEXT("0.05127° N   0.80997° E")),
            &ASurveyPawn::ExpeditionText, [](int32) { return false; }, FSimpleDelegate());
        Tests.EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(
            [Viewport, Sheet] { Viewport->AddViewportWidgetContent(Sheet, 20); }, .05f));
        Tests.EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>([this, Viewport, Sheet, bFiled]
        {
            const FVector2D Size = Sheet->GetPaintSpaceGeometry().GetLocalSize();
            TestTrue(bFiled ? TEXT("Filed atlas painted") : TEXT("Unfiled report painted"), Size.X > 1. && Size.Y > 1.);
            const auto Core = FindPaintedCore(Sheet);
            TestTrue(TEXT("Enlarged core contains visible dark fractures and grey column faces"),
                Core.IsValid() && HasVisibleFractures(Core.ToSharedRef()));
            Viewport->RemoveViewportWidgetContent(Sheet);
            FSlateApplication::Get().SetAllUserFocusToGameViewport();
        }, .6f));
    }
    return true;
}
#endif
