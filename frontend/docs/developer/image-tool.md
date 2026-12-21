---
title: Orange Pi image tool
description: Provide a base image and build or package GoatVision for Orange Pi Zero 2W.
group: Developer guide
order: 9
---

# Orange Pi image tool

Use `scripts/imgtool.sh` to build a reusable cache image or package a flashable GoatVision image. It works only as root or through `sudo`, on a Debian/Ubuntu Linux host with `apt` installed. It is not an image downloader and it does not build a base OS from scratch.

## 1. Provide the base image first

**You must supply a base Orange Pi Zero 2W image before running `build` or `package`.** The default search directory is:

```text
build/orangepi-build/images/
```

Create that directory and put an extracted `.img` file in it. The tool searches for `*.img`; it does not download or extract archives for you. If the official download is compressed, extract it first. An absolute path is also accepted with `-b`, but using the default directory makes automatic selection straightforward.

Get a suitable base image from the [Orange Pi Zero 2W official support page](http://www.orangepi.org/html/hardWare/computerAndMicrocontrollers/service-and-support/Orange-Pi-Zero-2W.html), specifically the [official Orange Pi Google Drive image folder](https://drive.google.com/drive/folders/1wW6y2XFpMrFkv1IKqw5lZ2Ly-DssASDd). Choose the Zero 2W image, not another Orange Pi board. The build scripts reference a Debian Bookworm server image; verify the selected image matches that board and OS before proceeding.

```sh
mkdir -p build/orangepi-build/images
# Copy or extract your downloaded base image here.
sudo scripts/imgtool.sh --help
```

## 2. Choose a target

`build` prepares a reusable cache image. It does not install or clean up the final application in the image, and it skips trimming and compression. The first build from a regular base image takes around an hour and a half; plan for that time before starting. `package` builds and finalizes an image for flashing; it trims and compresses by default.

```sh
sudo scripts/imgtool.sh build
# For later native changes, rerun build to update the cache:
sudo scripts/imgtool.sh build
# If frontend sources changed:
sudo scripts/imgtool.sh build -f
# When ready to produce a flashable .img.xz:
sudo scripts/imgtool.sh package
```

If you already have a cache image, `build` and `package` prefer it automatically. A cache image is recognized by the `.cache.img` suffix. Use `--no-cache` to select a regular base image instead, or `-b` to select an exact file.

## 3. Find the result

With a regular base image, `build` defaults to a sibling `*.cache.img` file in the images directory. If the selected base is already a cache image, `build` defaults to updating that same file. `package` writes to `build/orangepi-build/output/`; its default filename includes the version from `version`, for example `goatvision-v1.0.0-linuxarm64_orangepizero2w.img.xz`.

Use `--keep-uncompressed` if you also need the raw `.img`. See [Image tool options and workflows](./image-tool-options) for all flags and cache behavior.
