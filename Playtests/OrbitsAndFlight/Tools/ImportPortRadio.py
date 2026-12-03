"""Import English port and station calls from the flight dispatch register."""
import csv
from pathlib import Path
import unreal as ue

def import_lines(project,only_missing=False):
    folder="/Game/Survey/Fleet/Radio"
    library=ue.EditorAssetLibrary;tools=ue.AssetToolsHelpers.get_asset_tools()
    library.make_directory(folder)
    with (project/"Content/SurveyData/FlightRadio.csv").open(encoding="utf8",newline="") as source:
        for row in csv.DictReader(source):
            name=row["Key"]
            target=folder+"/"+name
            if only_missing and library.does_asset_exist(target):continue
            wave=project/"ArtSource/FlightOps/Radio"/(name+".wav")
            task=ue.AssetImportTask();task.filename=str(wave);task.destination_path=folder;task.destination_name=name
            task.automated=True;task.replace_existing=True;task.replace_existing_settings=False;task.save=False
            tools.import_asset_tasks([task]);clip=ue.load_asset(target)
            if not isinstance(clip,ue.SoundWave) or clip.duration<.5:raise ValueError(wave)
            clip.set_editor_property("sound_group",ue.SoundGroup.SOUNDGROUP_VOICE)
            assert library.save_loaded_asset(clip,False)

if __name__=="__main__":
    import_lines(Path(__file__).resolve().parents[1],True)
    ue.log("PORT_RADIO_IMPORT_OK")
