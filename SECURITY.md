# Security

## Reporting
Please report security problems privately to **security@fasthazard.com**, not in public issues. Describe the problem,
how to reproduce it, and the version; you get an answer within a week. Please give us time to fix the problem before
you publish it (90 days, or less when it is fixed sooner).

## How the licence check works (and why publishing the source does not open the data services)
- The data services of FastHazard check every request on the server (API key, token, rate limits). The checks in the
  programs only give fast feedback to users; removing them gives no access to data.
- The licence check of the official builds and its settings are not in the public source. A build of the public
  source is a community build: everything works with local data, there is no licence check and no access to the
  data services.
- The certificate of the licence server is checked (with the certificates of the system where curl supports it).

## For maintainers
- The private part (licence check, its settings, server programs, installers, branding and the prebuilt libraries)
  is the separate private repository FastFlood-Core-Private; the secrets themselves are in its `private/secrets/`,
  which is never committed, not even there. Keep them in CI secret variables; never print them in build logs.
- This repository never contains a `private/` folder (it is ignored here, for a local checkout) nor secrets:
  `tools/git-hooks/pre-commit` refuses such commits (`git config core.hooksPath tools/git-hooks`).
- Earlier versions of the code (the former FastFlood-Kernel repository) had the secrets in the source: rotate them on
  the licence server and in the official builds before the first public release.
