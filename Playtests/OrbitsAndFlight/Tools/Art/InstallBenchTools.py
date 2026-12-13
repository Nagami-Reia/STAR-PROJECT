"""Retain the measured envelopes and original photographic UV channel."""
from pathlib import Path
import runpy

api=runpy.run_path(str(Path(__file__).with_name('ReimportGeometry.py')))
api['rebuild']('Workshop/Prepared','Workshop',['BenchVice','Hammer','Spanner'],tolerance=.1,source_uvs=1)
