# MEMS Tools on a Mac

Scripts and patches that run Andrew Revill's MEMS Tools (MEMS Mapper and MEMS Flasher,
Windows programs for Rover MEMS3 engine ECUs) on a Mac under Wine, talking to the car
over an FTDI KKL USB cable.

Stock Wine on macOS cannot open the cable at the speed the tools use, so the ECU never
answers. This repo holds the fixes for that, a launcher, a helper for driving the tools'
windows from the command line, and notes on the MEMS3 map format worked out along the way.

**Not in this repo:** MEMS Tools itself (get it from andrewrevill.co.uk), Wine, and any
ECU dump or log. Dumps carry the car's VIN and coding, so they stay off GitHub.

## What has been tested

On one car (MG ZS 1.6, ECU NNN100743, boot `bootp021`, firmware `klr3p009`, map
`kfhhi125`), with MEMS Tools 10.48, Wine 11.0 x86_64 under Rosetta on an Apple silicon
Mac, December 2026:

| Operation | Result |
|---|---|
| About ECU | works |
| Full read in the Flasher (firmware, coding and map, 1x) | 4 min 20 s, file valid in the Mapper |
| Map Only write in the Flasher (1x), three times | about 14 s each |
| Verify (Map Only) after each write | "ECU verified OK." each time |
| Live Diagnostics in the Mapper, engine running and while driving | works, about 2 records a second with 8 parameters |

Never tried: firmware or boot loader writes, write speeds above 1x, the tools' FTDI
"direct" connection mode, "High Speed" live mode, the Mapper's own Write, any other ECU
or firmware, any other Wine build, an Intel Mac.

The setup steps below describe the working install. They have not been re-run from
scratch on a clean machine. `build.sh` has been run from scratch: the rebuilt `wclick.exe`
and `winlist` were checked against the running tools, and Wine starts with the rebuilt
serial shim inserted, but the rebuilt shim has not been used on a car (the one that was
is built from the same source).

A failed or interrupted write can leave a car that will not start until a write
completes. Take a full read first and keep it safe.

## Why stock Wine fails, and the three fixes

1. **Wine rejects 10400 baud.** The tools talk to the ECU at 10400 baud. Wine's macOS
   serial code only knows a fixed list of speeds and fails anything else
   (`err:comm:set_baud_rate baudrate 10400`). `bin/patch_ntdll.py` changes two places in
   Wine's `ntdll.so` so unknown speeds are passed through.
2. **macOS needs a special call for custom speeds.** `tcsetattr()` only takes traditional
   speeds; anything else has to be set with the `IOSSIOSPEED` ioctl, which Wine does not
   use. `bin/src/serialfix.c` builds a small library that wraps `tcsetattr`/`tcgetattr`
   and is inserted into Wine with `DYLD_INSERT_LIBRARIES`.
3. **`WaitCommEvent` fails when asked for every event.** The tools set a comm mask that
   includes `EV_TXEMPTY`; Wine's macOS code returned an error for that, so the tools'
   reader thread never received a byte. A third, one-byte change in the same patch
   script skips that check.

All three are needed.

The patch script checks the bytes before it changes anything and refuses a build it was
not written for. It matches the `x86_64-unix/ntdll.so` of one Wine 11.0 build (setup
notes record it as `cx-26.3.0-9` from athei/wine-build), sha256
`abf8aac18d21fe1721ce5b40eadd67331996b6f7ff25111e7c6de3512e2c93f3` before patching. For
another build the three sites have to be found again; the docstring in the script says
what each one does.

## Layout

Everything expects to live in `~/MEMSTools`:

```
~/MEMSTools
  app/        MEMS Tools, unpacked (app/Executables/MemsMapper.EU3.64.exe ...)
  wine/       a Wine x86_64 build (wine/bin/wine, wine/lib/wine/x86_64-unix/ntdll.so)
  prefix/     the Wine prefix
  cable       symlink to the USB serial device, kept up to date by bin/mems
  bin/        this repo
  dumps/ livedata/ logs/    your own files, ignored by git
```

## Setup

1. Clone this repo as `~/MEMSTools`, unpack MEMS Tools into `~/MEMSTools/app` and a Wine
   x86_64 build into `~/MEMSTools/wine`.
2. Build the helpers: `brew install llvm lld`, then `./build.sh`.
3. Patch Wine: `python3 bin/patch_ntdll.py wine/lib/wine/x86_64-unix/ntdll.so`
   (the original is kept as `ntdll.so.orig`).
4. Create the prefix and point it at the tools and the cable:

   ```sh
   . bin/env.sh
   "$WINE" wineboot
   ln -s ../../app "$WINEPREFIX/drive_c/MEMSTools"
   ln -sfn "$MEMS_HOME/cable" "$WINEPREFIX/dosdevices/com1"
   "$WINE" reg add 'HKLM\Software\Wine\Ports' /v COM1 /d "$MEMS_HOME/cable" /f
   ```
5. Check: `bin/mems status`. All three patch sites should say `patched`.
6. Start a tool: `bin/mems mapper` or `bin/mems flasher`. In the tool's connection
   settings pick "COM Serial Port" and COM1, not the FTDI direct mode.

`app-wrappers/` holds two minimal `.app` bundles that just run `bin/mems`, for starting
the tools from Finder or Spotlight. Copy them to `~/Applications`.

## The launcher

```
bin/mems mapper      MEMS Mapper EU3 (the default)
bin/mems flasher     Simple MEMS Flasher EU3
bin/mems terminal    KWP2000 Terminal
bin/mems run <exe>   any tool in app/Executables
bin/mems list        list the tools
bin/mems status      cable, COM port, Wine patch and shim checks
bin/mems stop        close everything, the Wine session included
```

While a tool is open the launcher keeps `~/MEMSTools/cable` linked to the cable's
`/dev/cu.usbserial*` device, so the cable can go in before or after the tool starts.

`DYLD_INSERT_LIBRARIES` is stripped whenever Wine is started through one of Apple's own
programs (`nohup`, `env`, `open` and so on), and the cable then silently stops working.
The launcher starts Wine directly for that reason. To check a running tool:
`vmmap <pid> | grep serialfix`.

## Driving the tools without the mouse

`wclick.exe` is a small Windows program that runs inside the same Wine session and lists
or operates the tools' controls, so nothing touches the Mac's pointer or keyboard.

```sh
. bin/env.sh
"$WINE" bin/wclick.exe list                          # top-level windows
"$WINE" bin/wclick.exe list "MEMS Flasher"           # one window's controls
"$WINE" bin/wclick.exe press "MEMS Flasher" "About ECU"
"$WINE" bin/wclick.exe fit '#2009A'                  # put a window fully on screen (handle from list)
```

The full command list is at the top of `bin/src/wclick.c`. Use `press`, not `click`.
Text inside the tools' message boxes has no window handle, so read those from a
screenshot: `bin/auto/winlist` prints macOS window ids for `screencapture -l<id>`.

The tools close their own dialogs (as Cancel) whenever another window is clicked, so a
script has to act on a dialog in the same command that opened it. `bin/auto/` holds the
scripts built on this, including `confirm_write.sh`, which opens the Flasher's Confirm
Write dialog, unticks the three "clear / learn" options, checks the result from a
screenshot and only then presses "Map Only".

## Editing a map

`bin/make_tune.py` makes an overrun "pop and crackle" edit of a `klr3p009` / `kfhhi125`
dump: base ignition in the 20 kPa column, the overrun fuel-cut entry delay, and
optionally the overrun pressure set point. It always starts from a stock read, refuses
to run unless the tables hold exactly the stock values, fixes the checksum and never
overwrites a file.

```sh
bin/make_tune.py stock.mm3 new.mm3 --ign 2 --delay 4 --orpc 20
```

It is written for that one firmware and map. The format notes that would let it be
adapted, what each table does, and what was and was not established on the car are in
[docs/NOTES.md](docs/NOTES.md).

Retarded ignition with fuel still on during overrun burns fuel in the exhaust. That puts
a lot of heat into the manifold, the oxygen sensor and any catalyst still fitted.
