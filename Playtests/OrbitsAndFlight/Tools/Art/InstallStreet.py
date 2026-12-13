"""Reimport the street-scale fittings without rebuilding painted signs."""
from pathlib import Path
import runpy

rebuild=runpy.run_path(str(Path(__file__).with_name('ReimportGeometry.py')))['rebuild']
for family,parts in (('PromenadeFrontage',['FreightArcade','PostalSortingOffice','PostalTray','PumpServiceYard']),
                     ('ServiceMarket',['FreightWeighDesk','LockService'])):
    path='Architecture/'+family
    rebuild(path,path,parts,source_uvs=1)
