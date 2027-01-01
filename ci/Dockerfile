# CI image for XMMS Classic release gates: Ubuntu 24.04 pinned by digest with
# every dependency the Meson build, gates and deb build need preinstalled,
# including FFmpeg 6.1 CLI and development libraries for audio fixture tests.
#
# Rebuilds are deliberate. The apt archive moves under a frozen base digest,
# so rebuilding the same Dockerfile yields a new image digest by design. After
# rebuilding and pushing, update the pinned digest in:
#   .github/workflows/release-gates.yml
#   .github/workflows/release-linux-packages.yml (build-package job)
#   tools/build-deb.sh (containerized local Debian builds)
FROM ubuntu@sha256:261d8cb462e9e7dba34577fd5e443220b1d9cc650157958bbab4523a5c5124e2

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      binutils \
      build-essential \
      ca-certificates \
      cppcheck \
      dbus-x11 \
      debhelper-compat \
      dpkg-dev \
      file \
      ffmpeg \
      gettext \
      glib-networking \
      libasound2-dev \
      libavcodec-dev \
      libavformat-dev \
      libavutil-dev \
      libegl-dev \
      libgl-dev \
      libgtk-4-dev \
      libmikmod-dev \
      libsm-dev \
      libswresample-dev \
      libvorbis-dev \
      libwayland-dev \
      libx11-dev \
      libxext-dev \
      libxtst-dev \
      libxxf86vm-dev \
      lintian \
      meson \
      ninja-build \
      pkg-config \
      x11-utils \
      xauth \
      xfonts-base \
      xvfb \
      zlib1g-dev \
 && pkg-config --atleast-version=60.16.100 libavformat \
 && pkg-config --atleast-version=60.31.102 libavcodec \
 && pkg-config --atleast-version=58.29.100 libavutil \
 && pkg-config --atleast-version=4.12.100 libswresample \
 && ffmpeg -version >/dev/null \
 && rm -rf /var/lib/apt/lists/*
