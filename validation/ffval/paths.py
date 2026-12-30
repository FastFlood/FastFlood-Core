"""The folders of the validation."""

import os
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "data"                 # small tables from papers, in the repository
RESULTS = ROOT / "results"           # figures, numbers and reports, in the repository
WORK = Path(os.environ.get("FFVAL_WORK", ROOT / "work"))                 # files of the runs, not in the repository
EXAMPLES = ROOT.parent / "data" / "examples" / "data"
