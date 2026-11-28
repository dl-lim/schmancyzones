# Build and test environment. KWin plugins must be built against the exact
# KWin release they run in, so this image tracks Arch Linux's current KWin.
FROM archlinux:latest

RUN pacman -Syu --noconfirm --needed \
        base-devel cmake ninja extra-cmake-modules git \
        qt6-base qt6-declarative qt6-wayland qt6-tools \
        kwin kglobalaccel kconfig kcoreaddons ki18n kwindowsystem \
        plasma-wayland-protocols wayland vulkan-headers \
        python python-pywayland python-dbus \
        dbus xorg-xwayland mesa ttf-dejavu \
    && pacman -Scc --noconfirm

# makepkg refuses to run as root.
RUN useradd -m builder && echo 'builder ALL=(ALL) NOPASSWD: ALL' > /etc/sudoers.d/builder

WORKDIR /src
