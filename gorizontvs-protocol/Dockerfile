FROM ubuntu:20.04

ENV DEBIAN_FRONTEND=noninteractive
ENV TZ=Etc/UTC

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    wget \
    git \
    file \
    patchelf \
    pkg-config \
    qtbase5-dev \
    qt5-qmake \
    qttools5-dev-tools \
    libqt5svg5-dev \
    libsdl2-dev \
    libsdl2-ttf-dev \
    libopus-dev \
    libssl-dev \
    libavcodec-dev \
    libavutil-dev \
    libswscale-dev \
    libva-dev \
    libvdpau-dev \
    libdrm-dev \
    libegl1-mesa-dev \
    libgl1-mesa-dev \
    libx11-dev \
    libxext-dev \
    libxfixes-dev \
    libxi-dev \
    libxrandr-dev \
    libxkbcommon-dev \
    libxkbcommon-x11-dev \
    libusb-1.0-0-dev \
    libvpx-dev \
    desktop-file-utils \
    libusb-1.0-0-dev  \
    && rm -rf /var/lib/apt/lists/*

RUN wget -O /tmp/linuxdeployqt.AppImage \
      https://github.com/probonopd/linuxdeployqt/releases/download/continuous/linuxdeployqt-continuous-x86_64.AppImage \
    && chmod +x /tmp/linuxdeployqt.AppImage \
    && cd /tmp \
    && ./linuxdeployqt.AppImage --appimage-extract \
    && mv /tmp/squashfs-root /opt/linuxdeployqt \
    && ln -s /opt/linuxdeployqt/AppRun /usr/local/bin/linuxdeployqt \
    && rm /tmp/linuxdeployqt.AppImage

WORKDIR /opt/gorizontvs-protocol

COPY . /opt/gorizontvs-protocol


