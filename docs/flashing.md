# Putting the firmware on an LC-Relay-ESP32-4R-A2

The board has no USB port, so the first time you need a small USB-serial
adapter and four wires. This takes about ten minutes. After that the firmware
updates itself over WiFi, and the adapter goes back in the drawer.

## What you need

- A **USB-serial adapter that can run at 3.3 V**, such as one with an FTDI,
  CP2102 or CH340 chip. Many have a jumper or switch for 3.3 V or 5 V. Set it
  to **3.3 V**: 5 V on the data pins can damage the ESP32.
- Four female-to-female jumper wires.
- A **DC power supply of 7 to 30 V** (a 12 V or 24 V supply is fine) for the
  board's DC terminal.
- A computer with **Chrome or Edge**. Firefox and Safari cannot talk to a
  serial port from a web page.
- The firmware file `relay-board-esp32-<version>-merged.bin` from the
  [latest release](https://github.com/dirkwa/espos-relay-board/releases/latest).
  Take the file whose name ends in **`-merged.bin`**, not `-ota.bin`.

> **Mains.** If your board is wired to 230 V, disconnect the mains before you
> touch the board, and keep it disconnected while the adapter is attached.
> Power the board from the DC terminal while flashing.

## 1. Connect the adapter

The programming header is the unlabelled row of six pins to the right of the
ESP32 module. Count the pins from the bottom: pin 1 is the bottom one.

![Wiring the adapter to the programming header](img/flash-wiring.svg)

| Header pin | Signal | Connect to the adapter's |
|---|---|---|
| 1 | IO0 | nothing (the board has an IO0 button) |
| 2 | GND | GND |
| 3 | GND | (second ground, not needed) |
| 4 | RX | **TXD** |
| 5 | TX | **RXD** |
| 6 | 5 V | nothing |

TX goes to RX and RX goes to TX: the adapter's transmit line is the board's
receive line. Leave the adapter's VCC pin unconnected; the board gets its
power from the DC terminal.

This pinout was measured on one board. Boards from another batch may differ,
so before you connect anything, check with a multimeter that pins 2 and 3 are
connected to the minus (−) of the DC terminal.

## 2. Put the board into download mode

1. Connect the DC power supply to the board.
2. Press and **hold the IO0 button**.
3. While holding it, briefly press the **EN button** (this restarts the board).
4. Release IO0.

The board now waits for new firmware. Nothing visible happens, which is
normal.

## 3. Write the firmware

1. Plug the adapter into the computer.
2. Open the [esptool web page](https://espressif.github.io/esptool-js/) from
   Espressif in Chrome or Edge.
3. Click **Connect** and pick the adapter's serial port in the list. The
   console shows the chip (ESP32) once it is connected. If it does not
   connect, put the board into download mode again (section 2) and
   click **Connect** once more.
4. In the **Flash Address** field, replace `0x1000` with **`0x0`**. This
   matters: the merged image must start at address 0.
5. Click **Add File** if there is no file row yet, then choose the
   `-merged.bin` file you downloaded.
6. Click **Program** and wait until the progress bar is done (one to two
   minutes).
7. Unplug the adapter and switch the DC supply off and on again. The new
   firmware starts.

Prefer the command line? With [esptool](https://docs.espressif.com/projects/esptool/)
installed, steps 3 to 6 are one command:

```sh
esptool --chip esp32 --port <your port> write-flash 0x0 relay-board-esp32-<version>-merged.bin
```

(Older esptool versions spell it `esptool.py` and `write_flash`.)

## 4. Connect it to your WiFi

1. On a phone or laptop, join the open WiFi network named **`espOS-`**
   followed by four characters.
2. The setup page usually opens by itself. If it does not, open a browser
   and go to the **router** (or **gateway**) address shown in your phone's or
   laptop's details for that WiFi network.
3. Choose your boat's WiFi and enter its password. The board joins it and the
   setup network goes away.

The board then finds your Signal K server by itself and asks for access. In
the Signal K admin page, go to **Security → Access Requests** and approve
the request from `relay-board`. After that, the relays appear as switches in
Signal K. How to name and pair them is in the
[README](../README.md#settings).

## Later updates: over WiFi

You never need the adapter again for this board. To install a new version:

1. Open the board's web page. Its address is in your router's list of
   connected devices.
2. Go to the **OTA** tab.
3. Under **From a URL**, paste the link to the new release's
   **`-ota.bin`** file (right-click it on the
   [releases page](https://github.com/dirkwa/espos-relay-board/releases) and
   copy the link), then click **Install**.

The board downloads the update, checks that it is signed for this firmware,
restarts, and goes back to the previous version by itself if the new one
does not start properly. Your WiFi and relay settings are kept.

You need the adapter again only if the board no longer starts at all.

## If something goes wrong

| What you see | What to try |
|---|---|
| **Connect** finds no port | Another program (Arduino IDE, a serial monitor) may be holding the port: close it. On Windows, a CH340 or CP2102 adapter may need its driver. |
| It connects but stops at "Connecting..." or times out | The board is not in download mode: do section 2 again (hold IO0, tap EN, release IO0), then click **Connect** again. Check that TXD and RXD are not swapped. |
| Programming fails halfway | Choose a lower **Baudrate** (115200) and try again. |
| No `espOS-` WiFi network after the restart | Check that the flash address was `0x0` and that you used the `-merged.bin` file, then flash again. |
