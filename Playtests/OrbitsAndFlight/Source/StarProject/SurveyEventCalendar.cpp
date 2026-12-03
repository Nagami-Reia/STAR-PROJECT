#include "SurveyEventCalendar.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

const TArray<FSurveyEclipse>& SurveyEventCalendar()
{
    static const TArray<FSurveyEclipse> Calendar=[] {
        TArray<FString> Rows;TArray<FSurveyEclipse> Result;
        FFileHelper::LoadFileToStringArray(Rows,*(FPaths::ProjectContentDir()/TEXT("SurveyData/Eclipses.csv")));
        for(int I=1;I<Rows.Num();++I)
        {
            TArray<FString> Fields;Rows[I].ParseIntoArray(Fields,TEXT(","),false);
            if(Fields.Num()==6) Result.Add({Fields[0],Fields[1],FCString::Atod(*Fields[2]),
                FCString::Atod(*Fields[3]),FCString::Atod(*Fields[4]),FCString::Atod(*Fields[5])});
        }
        return Result;
    }();
    return Calendar;
}
