## What and why

<!-- One subject per pull request: what it changes, and why. Link the issue: "Fixes #123". -->

## How it was tested

<!-- The tests you added or ran (cmake --build <build> --target check, or ctest -L unit), and what you checked by hand.
     For a change in memory handling or a crash, add the label "sanitizers": the tests then also run under
     AddressSanitizer and UndefinedBehaviorSanitizer. -->

## Checklist

- [ ] Tests added or updated (`test/`), and `cmake --build <build> --target check` passes
- [ ] The code follows the [style guide](https://github.com/FastFlood/FastFlood-Core/blob/main/styleguide.md)
      (CRLF line ends, braces on a new line, documented code)
- [ ] New tools and script functions have documentation in `data/docs/` (the help and the
      [documentation site](https://fastflood.github.io/FastFlood-Core/) are made from it)
- [ ] No API keys, tokens, passwords, `tmp.json`, private files or large generated outputs in the commits
      (`python tools/release/check_secrets.py`)
- [ ] Code or data from elsewhere is listed with its licence in
      [THIRD_PARTY_NOTICES.md](https://github.com/FastFlood/FastFlood-Core/blob/main/THIRD_PARTY_NOTICES.md)

## Licence of contributions

- [ ] I agree to the "Licence of contributions" in
      [CONTRIBUTING.md](https://github.com/FastFlood/FastFlood-Core/blob/main/CONTRIBUTING.md) for this and all my
      contributions to this repository, and I have the right to make them.
