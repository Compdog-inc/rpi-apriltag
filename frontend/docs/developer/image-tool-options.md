---
title: Image tool options and workflows
description: Complete imgtool target, path, cache, and packaging reference.
group: Developer guide
order: 10
---

# Image tool options and workflows

Run from the repository root as root or with `sudo`, on Debian/Ubuntu with `apt` installed. The script locates the repository through Git, so it should be run from a checkout. Use `sudo scripts/imgtool.sh --help` to see the built-in help.

## Targets

| Target | Behavior |
| --- | --- |
| `clean` | Removes `build/orangepi-build/rootfs`, `output`, and `*.cache.img`; regular base images are preserved. |
| `build` | Creates or updates a reusable cache image; skips final installation/cleanup, trimming and compression. |
| `package` | Builds and finalizes an image; defaults to trimming and `.xz` compression. |

## Shared build and package options

| Option | Behavior |
| --- | --- |
| `-b`, `--base-image <path>` | Relative paths are resolved under `build/orangepi-build/images`; absolute paths are accepted. The file must already exist. |
| `--no-cache` | Ignores cache images when selecting a base; selects a regular `.img` instead. |
| `-o`, `--output-image <path>` | Relative paths are resolved under `build/orangepi-build/output`; absolute paths are accepted. |
| `-c`, `--configure` | Forces CMake configure; skipped by default when the selected base is a cache image. |
| `-f`, `--frontend` | Forces the frontend static export; skipped by default with a cache image only if `frontend/out` already exists. |
| `-i`, `--install` | Forces package installation even when using a cache image. |
| `-v`, `--verbose` | Enables verbose output; normal output is quiet. |
| `-h`, `--help` | Prints usage. |

## Package-only options

| Option | Behavior |
| --- | --- |
| `--no-trim` | Skips shrinking the image after finalization. |
| `--no-compress` | Leaves the uncompressed `.img` as the final output. |
| `--keep-uncompressed` | Keeps the raw `.img` as well as the `.img.xz` archive. |

## Recommended workflows

```sh
# First download a regular .img and put it in build/orangepi-build/images/
# The first build creates the cache and takes around an hour and a half.
sudo scripts/imgtool.sh build

# For iterative native changes, update the cache:
sudo scripts/imgtool.sh build
# If frontend sources changed, force the frontend export:
sudo scripts/imgtool.sh build -f

# When ready for a flashable image:
sudo scripts/imgtool.sh package

# Reuse a named cache and force configuration/frontend rebuilding
sudo scripts/imgtool.sh package -b goatvision.cache.img -c -f

# Keep both raw and compressed outputs
sudo scripts/imgtool.sh package --keep-uncompressed
```

The host pipeline installs required tools through `apt`, sets up Node.js 26 and pnpm through NVM/Corepack, copies source, mounts the image, and runs setup in a QEMU `chroot`. It needs a Linux host with root access and sufficient disk space. The image setup builds wiringOP and GoatVision and can install the systemd service during packaging.

If no base image is found, the tool stops; it will not download one. Use the [Orange Pi Zero 2W official support page](http://www.orangepi.org/html/hardWare/computerAndMicrocontrollers/service-and-support/Orange-Pi-Zero-2W.html) or the [official Orange Pi Google Drive image folder](https://drive.google.com/drive/folders/1wW6y2XFpMrFkv1IKqw5lZ2Ly-DssASDd).
