# Contributing to libsinty

## Issues

Report bugs and request features in the
[Singularity Desktop tracker](https://github.com/singularityos-lab/singularity-desktop/issues/new/choose).

## Development setup

```bash
git clone https://github.com/singularityos-lab/libsinty
git clone https://github.com/singularityos-lab/libsingularity
git clone -b foundation https://github.com/singularityos-lab/sit
cd libsinty
foundation check .
```

## Code style

- Language: Foundation, `fcs strict`. `foundationc format`, `foundationc imports` and `foundationc lint` must be clean.
- One package per area, declared in `foundation.workspace`.
- Doc comments on every exported function and type.
- Keep strings that name CSS classes, configuration paths and D-Bus names identical to libsingularity, so apps on either library share the same theme and settings.

## License

By contributing you agree your code will be released under [LGPL-2.1-only](LICENSE).
