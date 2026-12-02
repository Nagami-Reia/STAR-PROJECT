# Mission Guidance Windows playtest

Extract all files from [the Windows playtest](StarProject-MissionGuidance-Windows.zip) into one directory and run `StarProject.exe`. The opening mission displays “Take the express into the city”. The archive includes the updated astronaut face, controls and credits.

The ZIP is stored with Git LFS. Its SHA-256 is `97e57a75ef4cbce3ef4c8b6377b378a099c80530667ce69b0508d451d76bd10b`.

## Editing the playtest

Run `git lfs pull` and open the `StarProject.uproject` in this directory with Unreal Engine 5.8.4 (CL 58902052). This project has its own game module, configuration and content.

The packaged game includes the crew animations and station staff. To regenerate those editor assets locally, install Epic’s [Game Animation Sample](https://www.fab.com/listings/880e319a-a59e-4ed2-b268-b32dac7fa016) and MetaHuman Creator content. [BakeSurveyorMotion.py](Tools/BakeSurveyorMotion.py) retargets the sample takes onto Surveyor. [ExportFieldPersonnel.ps1](Tools/ExportFieldPersonnel.ps1) exports the installed MetaHuman templates for the [staff generator](ArtSource/FieldPersonnel/BuildFieldPersonnel.py) and [Unreal importer](Tools/ImportFieldPersonnel.py). Original reference photographs are listed with their sources in [the photo catalog](ArtSource/ReferencePlates/Photo/sources.json) and [spaceflight references](ArtSource/ReferencePlates/Photo/SpaceReferences.json).
