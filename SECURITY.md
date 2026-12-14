# Security

## Reporting
Please report security problems privately to **security@fasthazard.com**, not in public issues. Describe the problem,
how to reproduce it, and the version; you get an answer within a week. Please give us time to fix the problem before
you publish it (90 days, or less when it is fixed sooner).

## How data access works (and why publishing the source does not open the data services)
- Every program and the application run without a key; without one they work with local data only.
- The data services of FastHazard check every request on the server (session token or key token, subscription, active
  key, rate limits). Nothing in the programs grants access: changing the code gives no access to data.
- The application signs in with the user name and password of the account and sends its session token. The command
  line programs take a key (`-key`, the CLI key or an API key of the account), never a password.
- The data token of a key is the hash of the key with a salt of the services. Official builds have the salt and make
  the token themselves; community builds send the key over https to the authentication service
  (`authapi.fastflood.org/datatoken`), which gives the same token for a known, active key. The salt is never in the
  public source.
- The certificates of the servers are checked (with the certificates of the system where curl supports it).

## For maintainers
- The private part (the salt of the data tokens, installers, branding and the prebuilt libraries)
  is the separate private repository FastFlood-Core-Private; the secrets themselves are in its `private/secrets/`,
  which is never committed, not even there. Keep them in CI secret variables; never print them in build logs.
- This repository never contains a `private/` folder (it is ignored here, for a local checkout) nor secrets:
  `tools/git-hooks/pre-commit` refuses such commits (`git config core.hooksPath tools/git-hooks`).
- Earlier versions of the code (the former FastFlood-Kernel repository) had the secrets in the source: rotate them on
  the servers and in the official builds before the first public release.
