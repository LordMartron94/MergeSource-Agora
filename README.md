# Agora

C library scaffold. `agora.h` is the public header; implementation files belong
in `src/`, named `a_<system>.c`.

## Build

MergeSource discovers this library automatically. From the workspace root:

```sh
make configure
```

Consumers include `<agora.h>` and link `Agora::Agora`. The target is currently
interface-only. Adding C sources under `src/` makes it a shared library on the
next build.

This repository can also be configured on its own:

```sh
cmake -S . -B build
cmake --build build
```

## Development

Work on `development`.
