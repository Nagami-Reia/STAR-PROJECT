#include "PortRadio.h"
#include "Components/AudioComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"
#include "Sound/SoundBase.h"

namespace
{
struct FRadioLine { FString Name,Text; };
const TMap<FName,FRadioLine>& RadioBook()
{
    static const auto Book=[] {
        TMap<FName,FRadioLine> Lines;
        FString File;
        if(FFileHelper::LoadFileToString(File,*(FPaths::ProjectContentDir()/TEXT("SurveyData/FlightRadio.csv"))))
        {
            FCsvParser Csv(MoveTemp(File));
            const auto& Rows=Csv.GetRows();
            for(int I=1;I<Rows.Num();++I) if(Rows[I].Num()>=3)
                Lines.Add(FName(Rows[I][0]),{Rows[I][1],Rows[I][2]});
        }
        return Lines;
    }();
    return Book;
}
}

double PlayPortRadio(UAudioComponent& Receiver,FName Key,FString& Speaker,FString& Words)
{
    const auto* Line=RadioBook().Find(Key);
    if(!Line) return 0.;
    Speaker=Line->Name;Words=Line->Text;
    const FString Id=Key.ToString();
    const FString Path=FString::Printf(TEXT("/Game/Survey/Fleet/Radio/%s.%s"),*Id,*Id);
    if(auto* Sound=LoadObject<USoundBase>(nullptr,*Path))
    {
        Receiver.SetSound(Sound);Receiver.Play();return Sound->GetDuration()+.9;
    }
    return 6.;
}
