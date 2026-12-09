# KPM
KPM is a lightweight package manager for Kindles.

## Features
- Differential streamed upgrades
  - Packages only download files that has changed when upgrading
  - Packages are parsed as they are downloaded
  - See [KPKG Spec.drawio](./docs/KPKGSpec.drawio) and [packages.md](./docs/packages.md) for further information
- Experimental dependency resolution support (Most other Kindle-specific package managers don't seem to offer this)
- Rootless support
  - KPM is designed to work on an immutable rootfs
  - See [paths.md](./docs/paths.md) and [packages.md](./docs/packages.md) for further information
- Simple API for integration with third-party GUIs
  - See [kpm.h](./src/include/kpm/kpm.h) for further information