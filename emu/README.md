# Kobo Clara Colour firmware under QEMU (WSL2)

Runs the stock 6.1.286258 root filesystem from `qt6-update-6.1.286258.zip` in a
`qemu-arm` (user-mode) chroot inside WSL2 Ubuntu 24.04. Nickel uses its own
`kobo` display plugin, which draws into a fake `/dev/fb0`. `x11vnc` serves that
framebuffer on **localhost:5900** at 1072x1448.

Run these from the project folder:

```powershell
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/setup.sh        # once: unpack firmware to /opt/kobo
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/run-nickel.sh   # start (boots in ~20 s); VNC localhost:5900
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/stop.sh         # stop and unmount
```

### Kobo software 4
The same setup runs 4.46.23852 from `/opt/kobo4`. Only one version can run at a
time, and the other scripts here work on version 4 with `KOBO=/opt/kobo4` set.

```powershell
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/setup4.sh       # once: download and unpack to /opt/kobo4
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/run-nickel4.sh  # start; VNC localhost:5900
wsl -d Ubuntu-24.04 -u root --cd . -- env KOBO=/opt/kobo4 bash emu/stop.sh
```

User storage is a FAT32 image (`onboard.img`), because version 4 only saves
covers when it is a separate drive. A crash prints lines starting with `crash:`
in `logs/nickel4.log` (`shim/crash.c`); look an offset up in
`/opt/kobo4/libnickelgrid.debug.so` with NickelTC's `addr2line`.
VNC snapshots can miss thin changes; `/opt/kobo4/root/tmp/fb0.raw` is exact.

To get a fresh first-boot state, delete `/opt/kobo/onboard/.kobo` (inside WSL) before starting.

### Skipping first-run setup
Setup needs Wi-Fi and a Kobo account, so it can't finish here. To go straight
to the Home screen, boot once (so Nickel creates its database), stop, then:

```powershell
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/skip-setup.sh
```

This adds a local, offline user to `KoboReader.sqlite`. `___DeviceID` must stay
NULL. Nickel 6 stores that ID encrypted, and a value it can't decrypt makes it
show a "Critical Error ... Sign out" (wipe) dialog on every boot.
`KOBO_SIDELOADED=1` also turns on sideloaded mode, which has no store or Home
tab and opens on the library. My Books shows a "Got time to sync?" prompt the
first time; **Close** dismisses it.

## Layout
| Path | What |
|---|---|
| `/opt/kobo/root` | writable copy of the firmware rootfs |
| `/opt/kobo/onboard` | fake user storage (`/mnt/onboard`: `.kobo`, `.adds`, books) |
| `/opt/kobo/hwcfg.img` | fake hwcfg partition, from `make-hwcfg.sh` |
| `shim/fakefb.c` | LD_PRELOAD fake framebuffer; `shim/build.sh` cross-compiles it |
| `logs/nickel.log` | Nickel stdout/stderr; `logread.sh` prints its syslog (the detailed app log) |

Options: `KOBO_BATTERY=` (0-100), `KOBO_SERIAL=`, `KOBO_VNC_PORT=`,
`KOBO_STRACE=1 KOBO_LOG=/opt/kobo/strace.log` (system call trace; see
`trace-summary.sh` and `trace-crash.sh`), `KOBO_DISPLAY=qtvnc` (Qt's VNC plugin,
which Nickel doesn't paint through).

## What's faked and why
- **Isolation.** Nickel runs in its own PID and mount namespace without
  `CAP_SYS_BOOT`, so its `reboot()` can't take down WSL. It also gets its own
  `/proc`, which qemu needs to fake `/proc/self/auxv`; without it OpenCV aborts
  with "NEON not available".
- **Hardware identity.** `make-hwcfg.sh` writes a Netronix HW CONFIG block into
  sector 1 of a fake hwcfg partition. The key fields are PCB `E60T00`, CPU
  `mt8113t`, a 1448x1072 panel and `EPD_Flags` CFA. With it, `hwdetect` reports
  spa / mt8113 / CFA, which matches the firmware's own
  `aud8113tp1-E60T00-...-8113T.dtb`. The environment sets
  `PLATFORM=mt8113t-ntx PRODUCT=spaKoboColour`, the same values the device's
  `nickel-env.sh` derives. Without them Nickel falls back to its i.MX508 class
  and an 800x600 layout.
- **Display.** `fakefb.so` redirects `/dev/fb0` to `/tmp/fb0.raw`, answers
  FBIOGET/PUT with a 1072x1448 XRGB8888 mode, and treats every MediaTek refresh
  ioctl as a no-op.
- **Power.** The fake `/sys` provides battery files under
  `class/power_supply/battery`. Without them Nickel shows "Please charge your eReader".
- **Boot counter.** `bootcount-ctl` keeps a boot counter and checksum in the MBR
  of `/dev/mmcblk0`, which here is a fake disk image. `run-nickel.sh` resets it
  on each start, as the device's `mount-userdata` script does.

- **Touch.** Click or drag in the VNC viewer to tap or swipe. x11vnc pipes
  pointer events (`-pipeinput`) to `touch/touch-bridge.py`, which writes
  32-bit ARM `input_event` records into a FIFO at the chroot's
  `/dev/input/event1`. `fakefb.so` answers that device's evdev ioctls, which
  qemu-user can't pass through, as a landscape 1448x1072 multitouch digitizer.
  Nickel rotates touches 270 degrees into the portrait UI, like on the real
  panel. Qt reads it through `evdevtouch` (`QT_QPA_GENERIC_PLUGINS`).
- Scripted input: `python3 emu/touch/vnctap.py tap X Y`, `swipe X1 Y1 X2 Y2`,
  `key ff0d` or `text "..."`, all in screen coordinates.

## Not done yet
- **Setup needs Wi-Fi.** "Let's get started" tries to bring up Wi-Fi, fails and
  returns to the welcome screen. Use `skip-setup.sh` instead (see above).
- No Wi-Fi, RTC, suspend or hardware buttons (`/dev/input/event0`); Nickel logs warnings and keeps running.
- Under emulation, screens take several seconds to settle, and partial
  redraws can briefly leave lines from the previous screen.
- The hwcfg values beyond PCB, CPU, resolution and colour are educated guesses.
