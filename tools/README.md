# tools

- `release/`: `check_secrets.py` (checks the files for keys, secrets and private files)
- `git-hooks/`: `pre-commit` (no secrets, private files or large files in a commit; enable once with
  `git config core.hooksPath tools/git-hooks`)
- `docs/`: `embed_docs.mjs` (the help pages into the program) and `export_hazard_docs.mjs`
- `adaptation/`, `bathymetry/`: data preparation scripts
