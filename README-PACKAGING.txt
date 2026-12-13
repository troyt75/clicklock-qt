ClickLock Qt — Arch Linux package build
========================================

This directory contains a PKGBUILD and ClickLock Qt 0.3 source based on the
uploaded project. It includes the 10-second systemd startup delay confirmed
working by the user, a KDE/XDG login autostart entry, and a desktop launcher.
The daemon's built-in button mapping defaults now match the GUI and example
configuration (left-handed mapping).

Build on Arch Linux / CachyOS:

  sudo pacman -S --needed base-devel cmake qt6-base pkgconf systemd-libs polkit
  makepkg -si

The resulting package is clicklock-qt-0.3.0-1-x86_64.pkg.tar.zst.
It can subsequently be installed with:

  sudo pacman -U ./clicklock-qt-0.3.0-1-x86_64.pkg.tar.zst

The package installs the GUI, daemon, systemd service, example configuration,
.desktop launcher, and KDE/XDG login autostart entry. It deliberately does not
claim or replace /etc/clicklock-qt.conf, so an existing manual-install config
is preserved. If no config exists, the daemon uses built-in defaults. The GUI
writes /etc/clicklock-qt.conf when settings are applied.

The GUI starts automatically at desktop login. The privileged system service
is not enabled automatically by package install; enable it using the GUI's
“Start service automatically at boot” checkbox.

The package install script reloads systemd, and the service unit includes
ExecStartPre=/usr/bin/sleep 10
