#include "Modules/ModuleManager.h"
#include "Internationalization/StringTableRegistry.h"
#include "Misc/Paths.h"

class FStarProjectModule : public FDefaultGameModuleImpl
{
public:
    virtual void StartupModule() override
    {
        LOCTABLE_FROMFILE_GAME("MeridianExpedition", "MeridianExpedition", "SurveyData/Quarry04.csv");
        LOCTABLE_FROMFILE_GAME("SystemFlight", "SystemFlight", "SurveyData/SystemFlight.csv");
        LOCTABLE_FROMFILE_GAME("PlanetSurvey", "PlanetSurvey", "SurveyData/PlanetSurvey.csv");
        LOCTABLE_FROMFILE_GAME("FieldInvestigations", "FieldInvestigations", "SurveyData/Investigation.csv");
        LOCTABLE_FROMFILE_GAME("OrbitalStation", "OrbitalStation", "SurveyData/Station.csv");
        LOCTABLE_FROMFILE_GAME("SurveyWeather", "SurveyWeather", "SurveyData/WeatherAndArchive.csv");
        LOCTABLE_FROMFILE_GAME("SurveyRelease", "SurveyRelease", "SurveyData/Release.csv");
    }
    virtual void ShutdownModule() override
    {
        FStringTableRegistry::Get().UnregisterStringTable(TEXT("MeridianExpedition"));
        FStringTableRegistry::Get().UnregisterStringTable(TEXT("SystemFlight"));
        FStringTableRegistry::Get().UnregisterStringTable(TEXT("PlanetSurvey"));
        FStringTableRegistry::Get().UnregisterStringTable(TEXT("FieldInvestigations"));
        FStringTableRegistry::Get().UnregisterStringTable(TEXT("OrbitalStation"));
        FStringTableRegistry::Get().UnregisterStringTable(TEXT("SurveyWeather"));
        FStringTableRegistry::Get().UnregisterStringTable(TEXT("SurveyRelease"));
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FStarProjectModule, StarProject, "StarProject");
