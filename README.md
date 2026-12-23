# Wio Terminal Games

Two color racing games for the **Seeed Wio Terminal**, written as single Arduino sketches with a comment on nearly every line. They only use the parts built into the Wio Terminal.

| Game | What it is |
|---|---|
| [Gremlin Kart](gremlin_kart/gremlin_kart.ino) | Kart racing with 3 rivals, 3 tracks, drifting and items |
| [Traffic Racer](traffic_racer/traffic_racer.ino) | Tilt to weave through traffic, by day or night |

The pictures below come from a simulator, not photos of the real screen.

## Getting started

1. In the Arduino IDE, add this address under **Settings > Additional boards manager URLs**:
   `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`
2. Install **Seeed SAMD Boards** in the Boards Manager. These games were built with version 1.8.6 and need no extra libraries.
3. Open a game's `.ino` file. Keep it in the folder with the same name.
4. Choose **Seeeduino Wio Terminal** and your port, then click **Upload**.

If the upload says "No device found", click **Upload** again. If it still fails, slide the power switch down past off twice, quickly, and try once more.

## Gremlin Kart

![Gremlin Kart's menus, three tracks and results](images/gremlin_kart.png)

The kart drives forward by itself.

| Control | What it does |
|---|---|
| Tilt, or joystick left/right | Steers |
| Joystick down | Brakes |
| Hold the top right button | Drifts; let go after a long drift for a boost |
| Top left button, or joystick up | Uses your item |
| Top middle button | Pauses |

**Items:** chili gives a speed boost, slime spins out whoever drives into it, the smelly sock chases the kart ahead, and the bubble protects you.

**Tracks:** Soggy Sock Swamp, Leftover Glacier and Homework Highway.

## Traffic Racer

![Traffic Racer's menus and its day and night modes](images/traffic_racer.png)

| Control | What it does |
|---|---|
| Tilt | Steers |
| Joystick up / down | Gas / brakes |
| Joystick press, or top left button | Horn |
| Top right button, or a clap | Nitro |
| Top middle button | Pauses |
| Cover the light sensor on the back | Night mode |

## Make it yours

The settings are at the top of each sketch. Good ones to try first are `RIVAL_SPEED` and `TURNING` in Gremlin Kart, and `FULL_TILT` and `TOP_SPEED` in Traffic Racer.
