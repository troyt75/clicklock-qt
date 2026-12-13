# ClickLock Qt (0.3)

A Qt6 control panel and Linux evdev/uinput service for Windows-style click-lock and left/right button remapping. Intended initially for Arch/CachyOS with KDE Plasma Wayland.

## Build dependencies (Arch)

```bash
sudo pacman -S --needed base-devel cmake qt6-base pkgconf systemd
```

## Build and install

```bash
cd clicklock-qt
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j
sudo cmake --install build
sudo install -Dm644 clicklock-qt.conf.example /etc/clicklock-qt.conf
sudo systemctl daemon-reload
```

Launch the GUI with:

```bash
clicklock-qt
```

Use the GUI's Start/Stop controls. Settings are remembered in your desktop user profile and written to `/etc/clicklock-qt.conf` when you apply them. The tray icon offers Open, Start, Stop, and Quit. Closing the window hides it in the tray; choose Quit from the tray menu to exit. The GUI uses `pkexec` for privileged service/configuration changes; install and enable a polkit authentication agent in your desktop session. The boot checkbox enables/disables the system service through systemd.

## Important prototype limitations

- This first prototype enumerates mice present when the service starts; unplug/replug requires restarting the service.
- It grabs compatible mouse devices so their events are not duplicated, then forwards movement, wheel, and button events through a virtual mouse. The current prototype uses one shared ClickLock state across the connected mice.
- Test cautiously with a keyboard available. If the pointer or buttons stop responding, switch to a TTY with Ctrl+Alt+F3 and run `sudo systemctl stop clicklock-qt.service`.
- Touchpads, tablets, unusual high-resolution scroll protocols, hotplug, per-device settings, and robust recovery from device removal need further testing before treating this as production-ready.


## Version 0.3 notes

- Added a system tray icon with Open, Start, Stop, and Quit actions.
- Closing the main window hides it in the tray when a tray is available.
- GUI choices are saved with Qt settings and restored on next launch.
- Added a start-at-boot checkbox reflecting the systemd enablement state.
- Service status refreshes periodically and is reflected in the tray tooltip.
