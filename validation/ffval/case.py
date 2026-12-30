"""A validation case: what is tested, against what, and the outcome."""

import traceback
from dataclasses import dataclass, field
from typing import Callable, Dict, List, Optional

HAZARDS = {
    "flood": "Floods", "tsunami": "Tsunami", "coast": "Coastal waves and surge", "landslide": "Landslides and debris flows", "wildfire": "Wildfire",
    "heat": "Heat stress", "drought": "Drought", "hail": "Hail", "noise": "Noise", "wind": "Wind", "multihazard": "Hurricane Maria, Dominica",
}
KINDS = {
    "field": "real event", "laboratory": "laboratory", "analytical": "exact solution", "reference": "published reference",
    "calibrated": "real event that set one number",
}


@dataclass
class Check:
    """One number of the model next to its reference. `limit` is the largest error that is accepted, set before the run."""
    name: str
    model: float
    reference: Optional[float]
    unit: str
    limit: str
    ok: bool


@dataclass
class Result:
    """What a case found. `finding`: one or two plain sentences; `figure`: a matplotlib figure."""
    finding: str = ""
    figure: object = None
    checks: List[Check] = field(default_factory=list)

    def close(self, name, model, reference, rel=None, abs=None, unit=""):
        """The model is within a relative (0.1: 10%) or absolute distance of the reference."""
        import math
        error = math.fabs(model - reference)
        allowed = abs if abs is not None else rel * math.fabs(reference)
        text = f"±{abs:g} {unit}".strip() if abs is not None else f"±{100 * rel:g}%"
        self.checks.append(Check(name, float(model), float(reference), unit, text, bool(error <= allowed)))

    def below(self, name, model, limit, unit=""):
        self.checks.append(Check(name, float(model), None, unit, f"at most {limit:g} {unit}".strip(), bool(model <= limit)))

    def above(self, name, model, limit, unit=""):
        self.checks.append(Check(name, float(model), None, unit, f"at least {limit:g} {unit}".strip(), bool(model >= limit)))

    def between(self, name, model, low, high, unit=""):
        self.checks.append(Check(name, float(model), None, unit, f"{low:g} to {high:g} {unit}".strip(), bool(low <= model <= high)))

    def info(self, name, model, reference=None, unit=""):
        """A number to know, without a judgement."""
        self.checks.append(Check(name, float(model), None if reference is None else float(reference), unit, "", True))

    @property
    def status(self):
        judged = [c for c in self.checks if c.limit]
        good = sum(c.ok for c in judged)
        return "pass" if good == len(judged) else "partly" if good else "fail"


class Skipped(Exception):
    """Raised with a Result by a case that cannot run here, for example without a key."""


@dataclass
class Case:
    hazard: str
    id: str
    title: str
    kind: str
    question: str
    sources: List[str]
    run: Callable[[], Result]
    minutes: float = 0.1

    @property
    def key(self):
        return f"{self.hazard}/{self.id}"

    def execute(self) -> Dict:
        """Run it; a crash is an outcome as well, not the end of the validation."""
        import time
        start = time.time()
        try:
            result, status = self.run(), None
        except Skipped as e:
            result, status = e.args[0], "skipped"
        except Exception as e:  # noqa: BLE001
            result, status = Result(finding=f"The case stopped: {type(e).__name__}: {e}"), "error"
            traceback.print_exc()
        return {"result": result, "status": status or result.status, "seconds": round(time.time() - start, 1)}


_cases: Dict[str, Case] = {}


def case(hazard, id, title, kind, question, sources, minutes=0.1):
    """Register the function below as a validation case."""
    assert hazard in HAZARDS and kind in KINDS, (hazard, kind)

    def register(run):
        c = Case(hazard, id, title, kind, question, list(sources), run, minutes)
        assert c.key not in _cases, c.key
        _cases[c.key] = c
        return run
    return register


def all_cases() -> List[Case]:
    order = list(HAZARDS)
    return sorted(_cases.values(), key=lambda c: (order.index(c.hazard), c.id))
