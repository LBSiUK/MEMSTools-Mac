# Notes: MEMS3 `klr3p009` / `kfhhi125`

Worked out in December 2026 on one MG ZS 1.6 (ECU NNN100743, boot `bootp021`, firmware
`klr3p009`, map `kfhhi125`) with MEMS Tools 10.48. Each section says how it was
established. "Read from the firmware" means disassembled and read, not run.

## The `.mm3` file

A `.mm3` saved by the Flasher is raw and 197,292 bytes for a full read:

| File offset | ECU address | Contents |
|---|---|---|
| 0x00000 | 0x110000 | firmware |
| 0x2C000 | 0x13C000 | map |
| 0x30000 | | coding block: part number, VIN, ZCS codes, boot id |

A full read does not include the boot loader. The Flasher's Save dialog defaults to
`.mm3`, so a typed `name.bin` is saved as `name.bin.mm3`.

## Map layout

All values are big-endian 16-bit words. Checked against what the Mapper displays and
against the firmware.

| Map offset | Contents |
|---|---|
| +0x0000 | used length (0x3A7C) |
| +0x0002 | ids, 16 characters: `kfhhi125klr3p009` |
| +0x0012 | marker 0x5AA5 |
| scalars | at the `$offset` the Mapper shows for each |
| +0x3940 | table directory: 157 two-byte offsets; entry N is Mapper table N |
| +0x3A7A | checksum word (used length minus 2) |

A table is `[nx][ny]`, then the X axis (nx words), the Y axis (ny words, left out when
ny is 1), then the data row by row with Y as the outer index. Values are signed.

**Checksum.** Read from the firmware (routine at 0x114448): the 16-bit sum of all
0x2000 words of the map region must be 0xA5A5 with the marker counted as 0xFFFF, which
is 0x004B with 0x5AA5 in place. `make_tune.py` keeps the sum unchanged by adjusting the
checksum word. Three files made that way were accepted by the Mapper ("Valid, Checksum
Pass"), written to the ECU and verified.

## Tables and scalars used

Numbers are the Mapper's table numbers for this firmware. Scaling: kPa x100, degrees
x10, rpm x1.

| Table | Name in the Mapper | Axes | Stock |
|---|---|---|---|
| 109 | Ignition - Advance - Base Map | X MAP 20,30,40,50,60,70,80,90,95,98 kPa; Y 800,1000,1250,1400,1700,2100,2600,3100,3700,4100,4750,5250,5750,6000,6500 rpm | 20 kPa column: 25,18,18,19,23,25,25, then 35 for the last eight rows |
| 135 | Fuelling - ORFCO - Entry Delay TDCs (Pop & Crackle) | X 2000,2500,3000,3500,4000,5000 rpm; Y gear 0 to 5 | see below |
| 35 | Overrun - Pressure Control - Set Point | X estimated ambient 70,90,95 kPa | 15, 20, 22 kPa |
| 63 | reinstate speed | coolant 20,40,80 C | 2000, 1650, 1500 rpm |
| 106 | Idle - Stab. - Ign. Advance - Closed Loop Short Term | X idle speed error | 12.0 deg at zero error |

Stock table 135, in TDCs:

| Gear | 2000 | 2500 | 3000 | 3500 | 4000 | 5000 rpm |
|---|---|---|---|---|---|---|
| 0 | 30 | 30 | 30 | 30 | 30 | 30 |
| 1 | 35 | 27 | 25 | 25 | 25 | 25 |
| 2 | 35 | 32 | 30 | 30 | 20 | 10 |
| 3 | 35 | 35 | 46 | 35 | 20 | 20 |
| 4 | 45 | 60 | 60 | 65 | 65 | 65 |
| 5 | 45 | 65 | 60 | 65 | 65 | 65 |

The delay is counted in crank strokes ("TDCs", two per revolution on a four-cylinder),
looked up once at lift-off. So a delay in seconds is a different number at each rpm
site: **TDCs = seconds x rpm / 30**. Four seconds is 267, 333, 400, 467, 533, 667.

Scalars: `$41E` minimum ignition allowed = -40.0 deg, `$420` maximum = 90 deg; `$616`
fuel-resume ignition adjustment = -35 deg, `$618` over 40 strokes, `$61A` resume
enrichment 112%; `$322` gears = 5, `$324` backup gear = 2; `$838` onwards gear
thresholds 10, 73, 117, 157, 196, 250 (mph per 1000 rpm x10).

## Firmware (CPU32)

Read from the firmware with `bin/auto/m68.py` (capstone). Register a5 holds the map base.

| Address | What |
|---|---|
| 0x11581A | 2D table lookup: d1 = directory entry, d2 = X, d3 = Y. Used by tables 109, 119, 106, 135 |
| 0x12D7E0 | entry delay lookup: table 135 with X = RAM `$534` (engine speed), Y = RAM `$9AA` (gear), result to `$C36` |
| 0x11D24A | gear routine: `$9AA` = first index whose threshold exceeds the speed/rpm ratio, else the backup gear |
| 0x12D3CA | overrun fuel cut-off state machine, state byte `$103F`: 0 init, 1 wait for the overrun flag then latch the delay into `$6A6`, 2 count down and cut when `$6A6` <= 0, 3 cut until the overrun flag clears, 4 resume |
| 0x12D51A | fuel resume state machine, state `$1040` |

The delay counter `$6A6` is 16-bit and tested as signed, so values up to 32767 fit. The
routine that decrements it was not found.

## What the car showed

Three maps, each built from the stock read with `make_tune.py` and written Map Only.
These commands reproduce the three files byte for byte:

```sh
make_tune.py stock.mm3 map1.mm3 --ign 5 --delay 4
make_tune.py stock.mm3 map2.mm3 --ign 2 --delay 4 --orpc 20
make_tune.py stock.mm3 map3.mm3 --ign=-10 --delay 4 --orpc 20 --all-gears
```

| Map | Change | Reported on the road |
|---|---|---|
| 1 | 20 kPa column 5 deg BTDC at 1700-6000 rpm; 4 s delay on the gear 0 row | faint burbles, no pops |
| 2 | 2 deg BTDC; overrun set point 22 -> 20 kPa | burbles only after a tap of the throttle, no pops |
| 3 | 10 deg ATDC; 4 s delay on all six gear rows; set point 20 kPa | not yet reported |

The car has a modified exhaust. The table has no 1600 rpm site, so 1700 is the first row
changed.

**Why map 1 was weak (inferred from the tables, then consistent with the log).** Table
35 makes the idle valve hold the manifold at about 22 kPa on overrun. That sits between
the 20 and 30 kPa ignition columns, and the stock 30 kPa column is 30 to 38 deg, so 5 deg
in the 20 kPa column would blend to roughly 10 deg. With the set point at 20 kPa the log
of map 2 showed closed-throttle manifold pressure of 18 to 20.7 kPa and ignition at
exactly 2.0 deg above about 2600 rpm.

**From the drive log of map 2** (8 parameters, about 2 records a second, 20 lift-offs
above 1900 rpm, all in 2nd gear):

- Closed throttle below about 2300 rpm reads 12.0 deg. That is not from table 109. It
  matches table 106 at zero error, but the source was not traced.
- The burbles after a throttle tap line up with the ECU's own fuel-resume retard: the
  log shows -14.2 and -18.6 deg with enrichment at those moments. Steady overrun at 2 deg
  BTDC with fuel on was not audible.
- Fuel on overrun was irregular. Most lift-offs show injector pulse width 0 for 0.5 to
  1 s right after the throttle closes, then fuel on for the rest of the coast (up to
  8.5 s). A few stayed cut throughout and a few never cut.

**Not established:**

- The fuel pattern above is not explained by the state machine as read.
- Whether the ECU uses rows 1 to 5 of table 135 when driving in gear. An earlier reading
  that only the gear 0 row is used was withdrawn; map 3 sets all six rows for that reason.
- How map 3 behaves.

A log of fewer parameters (faster), or the state byte `$103F`, would settle the first two.

## The Flasher

- **Confirm Write** has five tick boxes: boot loader rewrite, clear adaptations, auto
  verify, clear diagnostic information, learn immobiliser code. The two clears and the
  immobiliser learn are ticked by default. For the writes here all were unticked, so
  nothing changed but the map.
- The tick boxes are a custom class (`TMemsCheckbox`). `BM_GETCHECK` always returns 0.
  Toggle one with a posted `WM_LBUTTONDOWN`/`WM_LBUTTONUP` at (14,12) and read its state
  from a screenshot. `bin/auto/confirm_write.sh` does this. The pixel positions in
  `boxes.py` assume a 2x (Retina) display. The dialog keeps its tick state for as long
  as the app stays open.
- After a write the Flasher opens About ECU by itself. Verify has its own confirm dialog
  and ends with an "ECU verified OK." box.
- With "Close on Click Outside Dialogs" on (`CloseOnDeactivate=1` in the `.set` files,
  the default here) a dialog closes as Cancel when any other window is clicked. A dialog
  that vanished did nothing.
- The ECU only answers with the ignition on. Writes were done with the engine off.

## Live Diagnostics in the Mapper

- All 113 parameters give one record every 1.8 s, and the values inside one record are
  up to 1.8 s apart, so such a log cannot time a lift-off. Eight parameters give about
  2 records a second.
- "Save Live Data" writes a zipped CSV with one block per parameter selection, separated
  by a blank line and a header. `bin/auto/ldshow.py` prints the 8-parameter block.
  `bin/auto/autosave_live.sh` saves a copy every two minutes during a drive.
- "Clear Diagnostic Info" on the same page clears the stored fault codes.
- "High Speed" mode was not used.

## Serial details

- Fast init as the Mapper sends it: break low for about 17 ms, then StartCommunication
  `81 13 F7 81 0C` about 51 ms after the break starts, then headerless frames
  (`02 1A 9A B6`).
- A dry run needs no car: `bin/test/fakeport.py <link> --ecu` is a pty that echoes like a
  K-line and answers StartCommunication; pass `~/MEMSTools/cable` as the link.
  `bin/test/ptytest.c` builds a second library to insert into Wine, which fakes the
  modem-line and break ioctls a pty lacks.
- Do not leave `WINEDEBUG=+comm` on for a long read.
