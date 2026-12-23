# Omni VII over Ethernet (REMOTE mode): what works, and how

Written 2026-12-22 on the Windows build (branch `omni-ethernet-tune`, merged
to `master`) as the reference for anyone bringing the same features to
another build. Everything marked **on air** was verified by the operator on
his own radio; the rest is tested against a loopback fake radio only.

Sources followed: Ten-Tec's One Plug source (VB6) and the Omni VII
Programmer's Reference Rev 1.009. Where they disagree with the radio, the
radio won; those places are called out.

## The link

- The radio is a UDP endpoint: commands to **port 49152**, the audio stream
  (RIP receive, TRIP transmit, and the keying frame) on **49152 + 2 = 49154**.
- Each command datagram = 2-byte big-endian passcode (0 here) + the CAT frame
  + CR. **Replies carry no passcode.**
- UDP is connectionless: the radio keeps no session and answers whatever
  address sent the command. Nothing on one computer "holds" the radio; it is
  free for another computer as soon as the first stops sending.
- REMOTE mode: power off, hold button 2 while powering on (RADIO = button 1).
  The radio remembers REMOTE across power cycles. The front panel is locked
  in REMOTE. There is no network power on/off command.
- Station setup: radio 192.168.2.123, cable straight into the PC's wired
  port (no router), PC static 192.168.2.10/24, no gateway.

## Keying: the one thing that was wrong for a long time

- **`*T 04 00` on the COMMAND port never keys this radio.** On air it gave
  0 W. This was the old Ethernet PTT.
- What keys it (One Plug's way, **on air**): `*T <d1> 03` sent **three times
  to the AUDIO port (49154)**, re-sent every 2 s while keyed.
  - `d1 = 0x0C`: key, transmit audio from the radio's own input (mic /
    line-in / SignaLink). Used for TUNE, PTT from WSJT-X/rigctld, MOX.
  - `d1 = 0x04`: key, transmit the TRIP stream from the computer
    (computer mic, voice keyer, remote WSJT-X). **on air**
- Key-up: `*T 00 03` three times to the audio port, plus `*T 00 00` on the
  command port.
- Code: `TenTecOmni7::setTuneKey`, `setPtt`, `sendAudioPort`.

## TUNE (on air)

A carrier at the console's TUNE watts, like the Orion: save mode and power,
`*C1X` = TUNE watts (0..127 scale), mode FM, key with `*T 0C 03`, and on
stop key up and restore mode and power. FM is what makes the power follow
`*C1X`. The radio's own `*C2A` tune cycle (bits: b0 tuner on, b1 tuning,
b2 tuned) is still in the code (`setRadioTune`) but the button no longer
uses it: it ran at a fixed ~15 W.

## Receive audio: RIP

- Turn on: `*T 01 02` to the audio port, repeated every 2 s as keepalive
  (d0 bit 1 = 8-bit compression, required on firmware 1036). Off: `*T 00 00`.
- Packets: 12-byte header, then signed 8-bit samples at **7013 Hz**.
- The radio's AF volume does NOT change the RIP level; the computer scales it.
- Speaker: `*C2O0` = speaker on, `*C2O1` = muted (also mutes the rear SPKR
  jack; headphones unaffected). Query `?C2O`.

## SPKR button (on air)

One switch: lit = the radio's speaker on and RIP off; dark = speaker muted
and RIP playing on the computer. The A volume slider always controls what
you hear: `*U` (radio AF) when lit, the computer's RIP level when dark
(saved as `radio/ripVolume`). B is greyed (one receiver). While SPKR is dark
the CW reader, RTTY and the tune bar take the RIP stream in-process
(`AudioCwSource::setFeed/feedPcm`), because the SignaLink, wired to the
radio's speaker output, hears nothing then. **on air**

## Transmit audio: TRIP (on air)

- 8-bit samples at 7013 Hz to the audio port, keyed with `*T 04 03`.
- Voice gets +12 dB (`radio/tripGainDb`) and a soft limiter before the
  8-bit conversion; capture is low-passed at 0.45 x 7013 Hz, so the stream
  tops out near 3.15 kHz whatever the radio's TX filter says. WSJT-X audio
  goes at unity.
- Devices are picked by name (SDR > TX audio (remote)): microphone,
  digital (WSJT-X) source, where receive audio plays. A named device that
  is missing is reported, never replaced by the Windows default (that
  once blasted the WSJT-X copy out of the speakers at full level).

## FT8

- Local (SignaLink): the FT8 button turns DIG on (mic 0, speech proc 0,
  line-in 100), starts WSJT-X + GridTracker, and turns the radio's speaker
  on so the SignaLink hears the radio; FT8 off gives SPKR back. WSJT-X keys
  through the console's rigctld (:4532), which now keys with `*T 0C 03`.
  **on air**
- Remote (no SignaLink): WSJT-X runs as a second instance
  (`--rig-name Omni-Remote`) recording from a virtual cable that the
  console fills with RIP, and playing into a cable the console streams as
  TRIP; CAT PTT keys with `*T 04 03`. Only when `radio/ripDigitalSink` is
  set. **on air** (a QSO was made). On Windows that cable is VB-Audio
  Virtual Cable; on Linux a PipeWire/Pulse null sink would play its part.

## Typed CW through the radio's own keyer (on air)

- `*C2K <count> <ASCII>` puts characters in the radio's internal keyer
  (keyer on with `*C2F` bit 2; speed `*C2L` = wpm*127/63). No WinKeyer.
- `?C2K` reports FREE slots: 20 when empty on this radio (the reference
  says 16), and after a power cycle the empty reading wanders between 20
  and 21. A single odd reading is ignored; one steady for 8 s is taken as
  empty.
- The keyer silently ignores characters unless the radio is in CW. The
  console refuses to send otherwise.
- Nothing empties the radio's buffer (keyer off/on does not), so the console
  hands over at most 3 characters at a time; STOP leaves at most those 3.
- Live keys: Backspace takes back anything still on the computer; the 3 in
  the radio stay in the line and are sent.
- Computer sidetone: the radio's sidetone can't be heard over Ethernet, so
  the console plays each character as `?C2K` shows the radio starting it.
  Verified in step against a KiwiSDR.
- CW panel: `*C1Q` sidetone volume, `*C1L` pitch, `*C1M` QSK delay,
  `*C1C` rise/fall.

## Other commands used

`*C1P` tuner, `*C1N` transmit enable (One Plug's TUNE gate), `*C1X` power
0..127, `*C1D` mic, `*C1E` line-in, `*C1F` speech processor, `*C1W`
monitor, `*C1I` TX EQ tilt (0..127, 63 flat), `*C1J` rolloff 70..300 Hz,
`*C1O` TX bandwidth (17 presets). Mode codes: 4 FM, 5 CWL.

## What the console leaves in the radio when it exits

Since 2026-12-22 a clean exit puts the radio back (`TenTecOmni7::leaveRadio`,
called from `~MainWindow`): unkey if keyed, TRIP and RIP off (`*T 00 00` to
the audio port), the internal CW keyer off, the speaker ON (`*C2O0`); then
the speaker-on and RIP-off are sent once more 250 ms later, with another
250 ms before the process exits (UDP has no acknowledgement). A process
that is killed sends none of this: the radio then keeps whatever SPKR set
(a muted speaker means a SignaLink on the speaker jack hears nothing) and
RIP streams until its keepalive lapses.

## For the Linux side (2026-12-22)

**The cable and the radio's Ethernet port are proven good.** The Linux
box's Ethernet link to the Omni stopped working (it had worked before), so
the same cable was brought to the Windows PC, which then controlled the
radio over it all evening: receive, TUNE, FT8 both ways, typed CW and Live
keys. A fault there is on the Linux side. Check, in this order:

1. **Addressing.** The wired port must be static 192.168.2.10/24 (or any
   free 192.168.2.x), no gateway, and NetworkManager must not be running
   DHCP on it or handing it a link-local 169.254 address. `ip addr` on the
   port; `ping 192.168.2.123` must answer.
2. **The right port.** The cable goes straight to the PC, no router, into
   the interface that has the static address (a second NIC, a USB adapter
   or a renamed interface can carry the address while the cable is in the
   other one). `ip link` shows which one has carrier.
3. **Local port 49152.** The radio replies to UDP port 49152 on the PC, so
   the program must bind local 49152 (and 49154 for audio), not an
   ephemeral port. Something else already bound to 49152 (another copy of
   the console, AetherSDR, a hung process) means no replies.
   `ss -ulpn | grep 4915` shows the owner.
4. **Firewall.** firewalld/ufw/nftables must let inbound UDP 49152 and
   49154 in from 192.168.2.123.
5. **The radio's mode.** REMOTE (power on holding button 2); its network
   menu still 192.168.2.123, port 49152, passcode 0.
6. **Radio state left by Windows.** UDP holds no session, so Windows cannot
   "hold" the radio. Before the clean exit existed, a killed Windows copy
   could leave the speaker muted (`*C2O1`), RIP streaming and the internal
   keyer on: annoying but never a block on control. Power-cycling the radio
   clears all of it. Since v0.2.9 a clean exit puts it back (section above).

**The settings lesson from Windows:** a blank radio address (Station setup
saved REMOTE with no address) left the console running with no radio and
every radio control dead (SPKR, TUNE, volume) and no clear reason given.
v0.2.9 says "no radio port or address is set" and opens Station setup, and
Station setup refuses to save REMOTE without a `udp:` address
(commit 4997c92). Worth the same guard on Linux.

Shipped: this whole Omni Ethernet feature set is in the Windows release
**v0.2.9-2026.12.22**, master commit 4997c92.
