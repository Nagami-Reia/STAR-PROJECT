"""Bundle a staged Development build, verify its CRCs and expand the delivered copy."""
from pathlib import Path
import zipfile
import hashlib
import json

root=Path(__file__).resolve().parents[2]
delivery=root/"Build/StationCity"
windows=delivery/"Delivery/Windows"
assert (windows/"StarProject.exe").is_file()
package=delivery/"Meridian-Station-Windows-Development.zip"
with zipfile.ZipFile(package.with_suffix(".partial"),"w",zipfile.ZIP_DEFLATED,compresslevel=2,allowZip64=True) as z:
    for p in sorted(windows.rglob("*")):
        rel=p.relative_to(windows)
        if p.is_file() and "Saved" not in rel.parts and p.suffix.lower() not in (".pdb",".log") and not p.name.startswith("Manifest_"):
            z.write(p,Path("Windows")/rel)
with zipfile.ZipFile(package.with_suffix(".partial")) as z:
    assert z.testzip() is None
    z.extractall(delivery/"Installed")
package.with_suffix(".partial").replace(package)
parts=["ArtSource/OrbitalStation/City","ArtSource/OrbitalStation/Residence","ArtSource/OrbitalStation/T_ReceivingSigns.png","Content/Survey/OrbitalStation",
       "Tools/StationCity","Tools/StationLife","Tools/ModelFreightArchitecture.py","Tools/BakeReceivingSigns.py","Tools/CreateOrbitalMaterials.py",
       "Docs/StationCity.md","Docs/StationLife.md","Source/StarProject/StarProject.Build.cs",
       "Source/StarProject/Tests/DockArrival.cpp","Source/StarProject/Tests/GravityHabitats.cpp",
       "Source/StarProject/Tests/MeridianOrbit.cpp","Source/StarProject/Tests/SurveyFlightFixture.h",
       "Source/StarProject/Tests/HabitatStability.cpp","Source/StarProject/Tests/HabitatLighting.cpp",
       "Source/StarProject/Tests/HabitatSurvey.cpp","Source/StarProject/Tests/HabitatTransit.h",
       "Source/StarProject/SurveyMode.cpp","Source/StarProject/SurveyMode.h","Source/StarProject/SurveyNavigation.cpp",
       "Source/StarProject/SurveyOrbitalStation.cpp","Source/StarProject/SurveyOrbitalStation.h","Source/StarProject/SurveyJournal.cpp",
       "Source/StarProject/SurveyJournal.h","Source/StarProject/CrosslinePassenger.cpp","Config/DefaultGame.ini"]
for mask in ("MeridianCity*","MeridianStation*","MeridianHabitat*","Station*","HabitatRotorMesh*","Tests/Station*"):
    parts+= [str(p.relative_to(root)) for p in (root/"Source/StarProject").glob(mask)]
sources=delivery/"Meridian-Station-Sources.zip"
files=set()
for part in parts:
    p=root/part
    if p.is_dir():files.update(f for f in p.rglob("*") if f.is_file() and "__pycache__" not in f.parts)
    elif p.is_file():files.add(p)
with zipfile.ZipFile(sources,"w",zipfile.ZIP_DEFLATED,compresslevel=3) as z:
    for p in sorted(files):z.write(p,p.relative_to(root))
with zipfile.ZipFile(sources) as z:assert z.testzip() is None
def digest(path):
    with path.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()
binary="StarProject/Binaries/Win64/StarProject.exe"
assert digest(windows/binary)==digest(delivery/"Installed/Windows"/binary)
(delivery/"Evidence/Delivery.json").write_text(json.dumps({"package":package.name,"package_sha256":digest(package),
    "game_sha256":digest(windows/binary),"size_bytes":package.stat().st_size,
    "sources":sources.name,"sources_sha256":digest(sources),"crc":"passed"},indent=2),encoding="utf-8")
