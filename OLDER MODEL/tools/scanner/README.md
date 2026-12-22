# TRAIN scanner — milestone 2 BLE observer

Pure observer sketch for learning how the two Duplo trains differ
before any motor command is written (milestone 3). It scans, logs
every advertiser, connects to anything advertising the LEGO Wireless
Protocol service, subscribes, and logs every notification as hex
with the message type named. **It sends no commands to the train** —
no motor, no light, no sound.

What it settles:

- Advertisement contents, including the system-type byte in LEGO
  manufacturer data: `0x20` = Duplo train 1st gen (10874),
  `0x21` = 2nd gen (10427). That byte is how each remote will later
  recognise its own train before connecting.
- Hub Attached I/O (type `0x04`) notifications: the port map and
  device types, needed before milestone 3.
- Pairing: the 10427 reportedly requires BLE bonding, the 10874 does
  not. For `0x21` only, the sketch requests a secured Just Works
  bonded link right after connecting and logs the outcome; for
  `0x20` it stays plain. Bonds persist in NVS, so a second 10427 run
  should show `already bonded=1` and reconnect without pairing —
  the "kids never see Bluetooth" property, proven on the bench.

## How to run

Same board settings as the bring-up sketch (ESP32 Dev Module,
4 MB flash, PSRAM disabled), plus **NimBLE-Arduino 2.x** from
Library Manager. Upload `scanner.ino`, open serial monitor at
115200.

One train at a time, LEGO app closed (one BLE connection at a time):

1. Switch ONE train on — light blinking white means connectable,
   roughly 30 s.
2. The sketch connects, logs notifications for up to 90 s,
   disconnects, and resumes scanning.
3. Switch that train off, repeat with the other one, compare logs.
4. Run the 10427 a second time to see the stored-bond reconnect.

Status: added 2026-12-19 after bring-up passed on the Heemol
("bring-up: whack me" — display, touch, calibration all work).
Compiled, uploaded and run the same evening.

## Results so far

**10874 (first gen) — done 2026-12-19.** System type `0x20`
confirmed in the advertisement; connected plain, no bonding;
characteristic `canNotify=1 canWrite=1 canRead=0`. Hub Attached
I/O port map:

| port | ioType | device |
|------|--------|--------|
| 0 | `0x0029` | train base motor |
| 1 | `0x002A` | speaker |
| 17 | `0x0017` | RGB light |
| 18 | `0x002B` | colour sensor |
| 19 | `0x002C` | speedometer |
| 20 | `0x0014` | voltage |

**10427 (second gen) — pending.** Still to unpack; when it is out,
run the scanner against it (twice: second run should show
`already bonded=1`) and record its port map here, then combine
both generations into the milestone-3 motor sketch.
