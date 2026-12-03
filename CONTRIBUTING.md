# Contributing

Thank you for helping to improve FastHazard and FastFlood.

## Before you start
- Read [ARCHITECTURE.md](ARCHITECTURE.md) for the structure of the code and its philosophy, and
  [styleguide.md](styleguide.md) for the code style (CRLF line endings, `//` comments, braces on a new line, 4 spaces,
  `m_` for members, PascalCase for functions and types, documented code).
- Open an issue first for larger changes, so we can agree on the approach.

## Pull requests
- One subject per pull request, with tests (`test/`) for new functions, tools and script functions, and documentation
  (see "Documentation" in ARCHITECTURE.md).
- Run the tests: `cmake --build <build> --target check` (or `ctest -L unit`), see test/README.md.
- Never commit API keys, tokens or `tmp.json`. `python tools/release/check_secrets.py`
  checks the files of the repository.

## Licence of contributions
Every contributor must agree to these terms before the first commit to this repository: a pull request is accepted
only from a contributor who agreed, by stating so in the pull request or in writing to info@fasthazard.com.

By contributing you agree that your contribution is licensed under the licence of this repository (LICENSE), and you
grant Fast Hazard B.V. a perpetual, worldwide, royalty-free licence to use, modify and relicense your contribution
under other terms as well, including commercial terms. You confirm that you have the right to do so (the contribution
is your own work, or you have the permission of its owner). The licence of the repository is decided by
Fast Hazard B.V.; contributions do not change it.

The contributors are listed in [CONTRIBUTORS.md](CONTRIBUTORS.md).
