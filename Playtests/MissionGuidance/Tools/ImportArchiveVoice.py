"""Import the archival receipt narration as a cooked voice sound wave."""
from pathlib import Path
import unreal as ue

source=Path(__file__).resolve().parents[1]/"Content/SurveyData/Archive-English.wav"
task=ue.AssetImportTask()
task.filename=str(source)
task.destination_path="/Game/Survey/StationArt"
task.destination_name="ArchiveNarration"
task.automated=True
task.replace_existing=True
task.save=False
ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
wave=ue.load_asset("/Game/Survey/StationArt/ArchiveNarration")
if not wave or wave.get_editor_property("duration")<14.:
    raise RuntimeError("Archive narration could not be imported")
wave.set_editor_property("sound_group",ue.SoundGroup.SOUNDGROUP_VOICE)
assert ue.EditorAssetLibrary.save_loaded_asset(wave,False)
