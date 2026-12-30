"""The results: a figure and the numbers of every case, a page per hazard, and the overview."""

import json
import re

from matplotlib.patches import FancyBboxPatch

from .case import HAZARDS, KINDS, all_cases
from .paths import RESULTS, ROOT
from .plot import BLUE, GREY, LIGHT, NAVY, ORANGE, SKY, SOFT, finish, plt

STATUS = {"pass": "agrees", "partly": "partly agrees", "fail": "does not agree", "skipped": "needs a key", "error": "did not run"}
COLOURS = {"pass": SKY, "partly": SOFT, "fail": ORANGE, "skipped": GREY, "error": NAVY, None: LIGHT}


SHOWN = 6                                                                                # commands of an example on the page of its hazard


def _number(x, unit=""):
    text = "" if x is None else "0" if abs(x) < 5e-5 and x != 0 else f"{x:.3g}" if abs(x) < 1000 else f"{x:,.0f}"
    return f"{text} {unit}".strip()


def _anchor(title):
    """The link to a heading, as GitHub makes it."""
    return re.sub(r"[^\w\- ]", "", title.lower()).replace(" ", "-")


def keep(c, out):
    """Save what one case found."""
    folder = RESULTS / c.hazard
    folder.mkdir(parents=True, exist_ok=True)
    r = out["result"]
    if r.figure is not None:
        finish(r.figure, c.title, c.question, STATUS[out["status"]], COLOURS[out["status"]], c.key)
        r.figure.savefig(folder / f"{c.id}.png")
        plt.close(r.figure)
    checks = [{"name": k.name, "model": k.model, "reference": k.reference, "unit": k.unit, "limit": k.limit, "ok": k.ok} for k in r.checks]
    (folder / f"{c.id}.json").write_text(json.dumps({"case": c.key, "status": out["status"], "finding": r.finding, "checks": checks}, indent=1), encoding="utf-8")


def _load(c):
    f = RESULTS / c.hazard / f"{c.id}.json"
    return json.loads(f.read_text(encoding="utf-8")) if f.exists() else None


def _example(c):
    """How to run the simulations of a case: all of it with run.py, or by hand with its commands and script."""
    folder, link = ROOT / "examples" / c.hazard / c.id, f"../../examples/{c.hazard}/{c.id}"
    lines = [f"Run and compare it: `python run.py {c.hazard}/{c.id[:2]}`", ""]
    if not (folder / "run.sh").exists():
        return lines
    commands = [x for x in (folder / "run.sh").read_text(encoding="utf-8").splitlines() if x and not x.startswith("#")]
    script = (folder / "run.as").read_text(encoding="utf-8") if (folder / "run.as").exists() else ""
    lines += ["<details>", f"<summary>Only the simulations, by hand ({'script' if script else 'command line'})</summary>", "", f"In the folder [{c.id}]({link}), with `run.bat` on Windows or `run.sh`:", ""]
    lines += ["```sh", *commands[:SHOWN], *([f"# and {len(commands) - SHOWN} more, see run.sh"] if len(commands) > SHOWN else []), "```", ""]
    if script:
        body = script[script.index("void main()"):].splitlines()
        lines += ["The script run.as:", "", "```cpp", *body[: 2 * SHOWN], *(["    // and more, see run.as"] if len(body) > 2 * SHOWN else []), "```", ""]
    return lines + ["</details>", ""]


def _case(c):
    d = _load(c)
    lines = [f"## {c.title}", "", f"*{c.question}*", ""]
    if d is None:
        return lines + ["Not run yet.", ""]
    lines += [f"**{STATUS[d['status']].capitalize()}.** {d['finding']}", ""]
    if (RESULTS / c.hazard / f"{c.id}.png").exists():
        lines += [f"![{c.title}]({c.id}.png)", ""]
    if d["checks"]:
        lines += ["| | FastHazard | Reference | Accepted | |", "|---|---:|---:|---|---|"]
        lines += [f"| {k['name']} | {_number(k['model'], k['unit'])} | {_number(k['reference'], k['unit']) if k['reference'] is not None else ''} | {k['limit']} | "
                  f"{'' if not k['limit'] else 'yes' if k['ok'] else '**no**'} |" for k in d["checks"]]
        lines += [""]
    return lines + [f"Compared with: {KINDS[c.kind]}."] + [""] + _example(c) + [f"- {s}" for s in c.sources] + [""]


def _page(hazard, cases):
    how, _, improve = (ROOT / "notes" / f"{hazard}.md").read_text(encoding="utf-8").partition("## What to improve")
    lines = [f"# {HAZARDS[hazard]}", "", "[All hazards](../RESULTS.md)", "", how.strip(), "", "| Case | Compared with | Result |", "|---|---|---|"]
    lines += [f"| [{c.title}](#{_anchor(c.title)}) | {KINDS[c.kind]} | {STATUS.get((_load(c) or {}).get('status'), 'not run')} |" for c in cases]
    lines += ["", "Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).", ""]
    for c in cases:
        lines += _case(c)
    return "\n".join(lines + ["## What to improve" + improve])


def _examples(groups):
    """The list of examples: what each runs and what you find in its folder."""
    folder = ROOT / "examples"
    lines = [(ROOT / "notes" / "examples.md").read_text(encoding="utf-8").strip(), ""]
    for hazard, cases in groups.items():
        own = [c for c in cases if (folder / hazard / c.id / "run.sh").exists()]
        if not own:
            continue
        lines += [f"## {HAZARDS[hazard]}", "", "| Example | Runs | How often | What to expect |", "|---|---|---:|---|"]
        for c in own:
            here = folder / hazard / c.id
            script = (here / "run.as").read_text(encoding="utf-8") if (here / "run.as").exists() else ""
            runs = re.findall(r'RunTool\("(\w+)"', script) + [x.split()[0] for x in (here / "run.sh").read_text(encoding="utf-8").splitlines() if x and x[0] not in "#m" and "run.as" not in x]
            names = ", ".join(f"`{n}`" for n in dict.fromkeys(runs))
            lines.append(f"| [{c.title}]({hazard}/{c.id}) | {names} | {len(runs)} | [figure and numbers](../results/{hazard}/README.md#{_anchor(c.title)}) |")
        lines.append("")
    if folder.exists():
        (folder / "README.md").write_text("\n".join(lines), encoding="utf-8")


def _overview(groups):
    """One square per case, coloured by its result."""
    fig, ax = plt.subplots(figsize=(9, 0.42 * len(groups) + 0.7))
    for row, (hazard, cases) in enumerate(groups.items()):
        for i, c in enumerate(cases):
            status = (_load(c) or {}).get("status")
            ax.add_patch(FancyBboxPatch((i + 0.07, -row - 0.33), 0.76, 0.66, boxstyle="round,pad=0,rounding_size=0.14", fc=COLOURS[status], ec="none"))
            ax.text(i + 0.45, -row, c.id[:2].lstrip("0"), ha="center", va="center", color="white", fontsize=8.5, fontweight="semibold")
        ax.text(-0.3, -row, HAZARDS[hazard], ha="right", va="center", color=NAVY)
    states = [(_load(c) or {}).get("status") for g in groups.values() for c in g]
    for i, s in enumerate(("pass", "partly", "fail", "skipped")):
        ax.add_patch(FancyBboxPatch((3.1 * i + 0.07, -len(groups) - 0.6), 0.36, 0.42, boxstyle="round,pad=0,rounding_size=0.1", fc=COLOURS[s], ec="none"))
        ax.text(3.1 * i + 0.6, -len(groups) - 0.4, f"{STATUS[s]}: {states.count(s)}", va="center", fontsize=9)
    ax.set(xlim=(-5.4, 12.2), ylim=(-len(groups) - 0.8, 0.6))
    ax.axis("off")
    finish(fig, "Does FastHazard give the right answer?", "A square for every case, against exact solutions, laboratory tests and real disasters.", f"{len(states)} cases", BLUE, "results")
    fig.savefig(RESULTS / "overview.png")
    plt.close(fig)


def _repairs():
    """What the validation repaired: before, now and the right value. The values of now come from the last run of the cases."""
    known = {c.key: c for c in all_cases()}
    fig, axes = plt.subplots(2, 4, figsize=(9, 4.6))
    for ax, k in zip(axes.ravel(), json.loads((ROOT / "data" / "repairs.json").read_text(encoding="utf-8"))):
        check = next((c for c in (_load(known[k["case"]]) or {"checks": []})["checks"] if c["name"] == k["check"]), None)
        now = abs(check["model"]) if check else 0
        right = abs(k["right"] if "right" in k else check["reference"] if check else 0)
        values = [abs(k["before"]), now]
        ax.bar([0, 1], values, color=[SOFT, SKY], width=0.62)
        for x, v in enumerate(values):
            ax.text(x, v / 2, f"{v:.2f}" if v < 2 else f"{v:.1f}", ha="center", va="center", color="white" if x else NAVY, fontweight="semibold")
        ax.axhline(right, color=ORANGE, lw=2)
        ax.set(title=k["title"], xticks=[0, 1], xticklabels=["before", "now"], yticks=[], ylim=(0, 1.15 * max(*values, right)), xlabel=k["what"])
        ax.grid(False)
    finish(fig, "What the validation repaired", "Eight of the errors that the cases found, before and after the repair. The orange line is the right value.", "December 2026", BLUE, "FIXES.md")
    fig.savefig(RESULTS / "repairs.png")
    plt.close(fig)


def _open(cases):
    """The cases that do not agree, or only partly: what is wrong, and what would repair it (notes/open.json)."""
    remedies = json.loads((ROOT / "notes" / "open.json").read_text(encoding="utf-8"))
    found = [(c, d) for c in cases if (d := _load(c)) and d["status"] in ("fail", "partly")]
    lines = ["# What does not agree yet", "", "[All results](RESULTS.md)", ""]
    for status, title in (("fail", "Do not agree"), ("partly", "Partly agree")):
        own = [(c, d) for c, d in found if d["status"] == status]
        lines += [f"## {title}: {len(own)} cases", "", "| Case | Hazard | Furthest off |", "|---|---|---|"]
        for c, d in own:
            worst = next(k for k in d["checks"] if k["limit"] and not k["ok"])
            should = f"should be {_number(worst['reference'], worst['unit'])}" if worst["reference"] is not None else f"accepted {worst['limit']}"
            lines += [f"| [{c.title}](#{_anchor(c.title)}) | {HAZARDS[c.hazard]} | {worst['name'].capitalize()}: {_number(worst['model'], worst['unit'])}, {should} |"]
        lines += [""]
    for c, d in sorted(found, key=lambda f: f[1]["status"] != "fail"):
        lines += [f"## {c.title}", "", f"*{c.question}*", "", d["finding"], ""]
        lines += [f"**What would repair it.** {remedies[c.key]}", ""] if c.key in remedies else []
        lines += [f"![{c.title}]({c.hazard}/{c.id}.png)", "", f"[All numbers]({c.hazard}/README.md#{_anchor(c.title)})", ""]
    (RESULTS / "OPEN.md").write_text("\n".join(lines), encoding="utf-8")


def write_reports():
    cases = all_cases()
    if not cases:                                                                        # else every result below would be of a case that is gone
        raise RuntimeError("The cases are not loaded: use run.py")
    groups = {h: [c for c in cases if c.hazard == h] for h in HAZARDS}
    groups = {h: g for h, g in groups.items() if g}
    known = {f"{c.hazard}/{c.id}" for c in cases}
    for f in RESULTS.glob("*/[0-9]*.*"):                                                 # results of cases that are gone
        if f"{f.parent.name}/{f.stem}" not in known:
            f.unlink()
    _overview(groups)
    _examples(groups)
    _repairs()
    _open(cases)
    lines = ["# Results", "", "![A square for every case](overview.png)", "", "The accepted difference of every number was set before the case ran, from the scatter of the measurements "
             "or from what similar models reach. Cases that do not agree stay in the list: **[what does not agree yet](OPEN.md)** shows each of them, with what would repair it.", "",
             "| Hazard | Cases | Agree | Partly | Do not agree | Need a key |", "|---|---:|---:|---:|---:|---:|"]
    total = [0] * 5
    for hazard, own in groups.items():
        (RESULTS / hazard).mkdir(parents=True, exist_ok=True)
        (RESULTS / hazard / "README.md").write_text(_page(hazard, own), encoding="utf-8")
        s = [(_load(c) or {}).get("status") for c in own]
        row = [len(own), s.count("pass"), s.count("partly"), s.count("fail") + s.count("error"), s.count("skipped")]
        total = [a + b for a, b in zip(total, row)]
        lines.append(f"| [{HAZARDS[hazard]}]({hazard}/README.md) | " + " | ".join(map(str, row)) + " |")
    lines += ["| **All** | " + " | ".join(f"**{v}**" for v in total) + " |"]
    (RESULTS / "RESULTS.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
