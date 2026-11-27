FROM debian:12
# arm64 packages provide real Firefox ESR (Gecko + SpiderMonkey + WebRender)
# and its Wayland/GTK3/EGL/GLES runtime libraries for gx on Nintendo Switch.
RUN dpkg --add-architecture arm64
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential gcc-aarch64-linux-gnu libc6-dev-arm64-cross qemu-user-static \
    flex bison bc libelf-dev python3 git make rsync cpio ca-certificates file gdb-multiarch curl:arm64 \
    libegl1:arm64 libgles2:arm64 libegl-mesa0:arm64 libgl1-mesa-dri:arm64 libegl-dev:arm64 libgles-dev:arm64 \
    libwayland-client0:arm64 libwayland-egl1:arm64 libwayland-cursor0:arm64 \
    libavcodec-dev:arm64 libavutil-dev:arm64 libswresample-dev:arm64 \
    firefox-esr:arm64 fonts-dejavu-core e2fsprogs \
    libxkbcommon-tools xkb-data \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /project
