# TX-6 test procedure (stock firmware, nothing to flash)

For Callum's TX-6 (firmware 1.3.3) and Model:Samples (OS 1.13). Nothing here changes firmware on either device. Two
parts, about 30 minutes in all. Part A needs a Windows PC with Chrome or Edge; part B needs no computer.

## Part A: record what the TX-6 sends (TX-6 to PC)

What you need: the TX-6, a USB-C data cable (not a charge-only one), Chrome or Edge.

1. Download the monitor page: open
   [tx6map/monitor/tx6-midi-monitor.html](monitor/tx6-midi-monitor.html) on GitHub, press the **Download raw file**
   button, and save it anywhere (for example Downloads).
2. Double-click the saved file so it opens in Chrome or Edge. If it opens in another browser, right-click it, **Open
   with**, Chrome.
3. Connect the TX-6 to the PC with the USB-C cable and turn it on.
4. Put the TX-6 in **controller mode**. TE's guide documents what it sends in controller mode but the web text we
   could read doesn't say where the switch is: look in the TX-6 system menu under MIDI. Write down the menu path you
   used; it goes in the report.
5. In the page, press **Connect MIDI** and allow MIDI access when the browser asks. The TX-6 shows up as an input
   with a tick. Move a fader: its cell in **Live view** lights up with a value.
   *If nothing shows up:* try another cable, then check controller mode, then check Windows sees the TX-6 as a MIDI
   device (Device Manager > Sound, video and game controllers).
6. Fill in **TX-6 firmware** (1.3.3) and **Connection** ("USB-C to PC").
7. Run the **Guided test**: press **Start step**, do what the step says, press **Done**. Skip any step that doesn't
   apply. 15 steps: faders, knobs, a track button, the encoder both ways (slow and fast), encoder press, FX I and II,
   SHIFT (alone and with a fader and knob), AUX and CUE, transport, and 5 seconds of doing nothing.
8. Optional: if the TX-6 has the 1.3.0 **MIDI CC knob function** in its menu, try it and note what it sends.
9. Press **Download report (JSON)** and **Download CSV**, and post both files in the project thread.

What you should see if it all matches TE's guide: **What we learned** shows channel 1, faders 0 to 127, the track
button sending 127 then 0, and the encoder sending 1 to the right and 127 to the left. Anything different is
exactly what we need to know.

## Part B: does the TX-6 talk MIDI to the Model:Samples over USB? (the gate)

What you need: both devices, a USB cable from the Model:Samples' mini-USB to the TX-6's USB-C (a mini-USB to USB-C
data cable, or mini-USB to USB-A plus a USB-A to USB-C adapter), the Model:Samples on its own power supply.

Back up first: nothing here changes a project, but save your project (and use an empty one if you like) so the knob
moves below don't matter.

1. On the Model:Samples, write down your current MIDI settings so you can put them back, then set:
   * SETTINGS > MIDI > PORTS > **INP FROM** = **USB** (or **M+U**)
   * SETTINGS > MIDI > FILTER > **RCV CC** = on
   * SETTINGS > MIDI > IN CHAN > **T1 IN** = **1**
   * the USB mode setting (SETTINGS > SYSTEM, "USB" or "USB CONFIG", wording per your OS) = a mode with MIDI in it,
     such as **A+M** (audio and MIDI) or MIDI only
2. Connect the cable: Model:Samples mini-USB to TX-6 USB-C. Turn on the TX-6. Watch the TX-6 screen for a USB host
   icon and write down what it shows.
3. Put the TX-6 in controller mode (as in part A).
4. Select track 1 on the Model:Samples and turn these TX-6 controls slowly:

   | TX-6 control | Sends | What should move on Model:Samples track 1 |
   | --- | --- | --- |
   | Upper knob 1 | CC 7 | VOLUME + DIST |
   | Upper knob 4 | CC 10 | PAN |
   | Middle knob 1 | CC 13 | REVERB SEND |
   | Middle knob 4 | CC 16 | PITCH |
   | Lower knob 2 | CC 20 | SAMPLE LENGTH |

   Faders (CC 1 to 6) should do nothing on stock firmware. That is expected: the mod gives them a job.
5. Result:
   * **Track 1's knobs move** (the screen shows the values changing): the USB MIDI link works. The TX-6 map mod is
     all we need. 
   * **Nothing moves:** try INP FROM = M+U, try power-cycling both with the cable connected (TX-6 first, then the
     Model:Samples), and try another cable. If still nothing, the TX-6's host mode does not accept the Model:Samples
     for MIDI; tell us what the TX-6 screen showed.
6. While connected, also check audio (from the plan's USB test): play a pattern and see whether any Model:Samples
   audio arrives on a TX-6 channel.
7. Put your MIDI settings back.
8. Post in the project thread: did track 1 move (which controls), what the TX-6 showed, and whether audio arrived.

## What happens with the results

* Part A fixes the details the mod can't know without your unit: fader direction (NORM/INV), encoder steps, what
  SHIFT does, whether anything is sent unasked. The recording also becomes the test input for the mod in emulation
  (`tx6map/build/tx6_replay your-recording.csv` shows what the Model:Samples would do with it).
* Part B decides whether the TX-6 map mod goes ahead on direct USB, as the plan's B7 gate says.
