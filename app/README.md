# app: the programs

- `fh/`: the visual application (`fh`, Windows: a window program; started from a console its messages go there).
  Options: `-run script.as` runs a script and closes with exit code 0 or 1 (feature tests), `-noquit` keeps it open.
- `fh_minimal/`: the geographic shell without the hazards, configured with `FHAppConfig`: an example of a program made
  with the shell.
- `<xx>_cli/`: the command-line program of every model (`ff_cli` FastFlood, `fw_cli` FastWind, `fs_cli` FastSlide,
  `fh_cli` FastHeat, `fha_cli` FastHail, `fd_cli` FastDrought, `fc_cli` FastCoast, `fe_cli` FastErosion,
  `fn_cli` FastNoise, `fr_cli` FastRisk, `fwf_cli` FastWildfire).
- `mainclifunc.h`, `climodelinputs.h`, `clicallmodel.h`, `ffinputprepare.h`, `ffoptions.h`: the shared parts of the
  programs: options, the preparation of inputs (downloads with an account), running and writing the results.

Every program prints its options with `-help`. They need an API key (`-key`) for the data services; with your own
input files they run without data downloads. In a community build (no secrets, see the main README) the licence check
and the data services are not there.
