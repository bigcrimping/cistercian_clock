# Cistercian Clock

![github](https://github.com/user-attachments/assets/9cd29f81-9203-4d00-91ab-066bb83d9574)

I keep a list of project ideas I want to do, and fairly near the top it says "NEW CLOCK".
After reading about [Cistercian Numerals](https://en.wikipedia.org/wiki/Cistercian_numerals) I decided to make a clock which:

1) Shows the date and time in the least amount of digits
2) Acts as a way of training my brain to do repetitive maths (something I don't enjoy)

[![Watch on YouTube](https://img.youtube.com/vi/COuOULkGAXk/0.jpg)](https://youtu.be/COuOULkGAXk)

The design is a custom PCB based on a ESP32 and MAX6969 LED drivers in a 3D printed housing

# How to read the time

The Cistercian Numeral system uses one digit to be able to count up to 9999

![cistercian](https://github.com/user-attachments/assets/e4d96275-dfc1-48ae-9558-1d56f32a0f27)

The clock has two digits, left and right. The goal was to use as much of the range of each digit as possible.

The right hand digit is counting up in seconds until it reaches 7200 which is 2 hours.

The left hand digit is counting up in 2 hour increments, 4380 sets of 2 hours in a year.

# Software Setup

The firmware is written in C for the ESP32-C3 and is in the `firmware` folder. To build it you need [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.2.7/esp32c3/get-started/index.html) v5.2.

Copy `firmware/main/secrets.example.h` to `firmware/main/secrets.h`, then choose an update password (at least 8 characters). `secrets.h` is gitignored so your password won't be committed. WiFi details don't go in here, the clock asks for them.

You can change your timezone in `firmware/main/config.h` using `TIMEZONE_OFFSET` (hours from UTC, e.g. `1` for CET or `5.5` for IST)

## First install, over USB

Connect the clock with a USB-C cable, then in an ESP-IDF terminal:

```
cd firmware
idf.py erase-flash flash monitor
```

`erase-flash` removes everything on the ESP32, including MicroPython if it was there and any saved WiFi details. It is only needed the first time.

## Connecting the clock to WiFi

When only the two vertical lines fade in and out, the clock is waiting to be set up:

1) On a phone or computer, join the WiFi network `Cistercian-Clock-Setup`. It has no password
2) The setup page opens by itself. If it doesn't, go to `http://192.168.4.1/`
3) Choose your network, enter its password and press Save. The clock restarts and connects

All the LEDs fade in and out while the clock connects and gets the time from NTP. It re-syncs with NTP once a day, and reconnects by itself if WiFi drops out.

If the clock can't connect within a minute of being turned on, the setup network appears again. So after a change of router or password, turn the clock off and on and repeat the steps above. The saved details are kept until you enter new ones, and the clock keeps trying them, so after a power cut it carries on by itself once the router is back.

The setup network is open, so somebody nearby could in theory listen in while you enter the password.

## Updates over WiFi

1) Build the new firmware with `idf.py build`
2) Open `http://cistercian-clock.local/` in a browser on the same network. If that name doesn't work, use the clock's IP address, which is shown by `idf.py monitor` and in your router
3) Select `firmware/build/cistercian_clock.bin`, enter the update password and press Update

Or from the command line:

```
curl -H "X-OTA-Password: YOUR_PASSWORD" --data-binary "@build/cistercian_clock.bin" http://cistercian-clock.local/update
```

The clock keeps the previous firmware. If the new one can't connect to WiFi, turn the clock off and on again and it goes back to the previous one.

The update page uses plain HTTP, so only use it on a network you trust. The `.bin` file contains your update password, so don't share it.

## MicroPython version

The original MicroPython version is still in the `code` folder. It has no updates over WiFi. To use it, load MicroPython from https://micropython.org/download/, copy `code/secrets.example.py` to `code/secrets.py`, fill in your WiFi details, and put `main.py` and `secrets.py` into the MicroPython environment.

# Mechanical Build

To assemble the clock first put the button into the rear housing

<img width="842" height="595" alt="1_button_in" src="https://github.com/user-attachments/assets/d2c16063-397d-480b-a1e8-7cee21601b09" />

Then insert the PCB into the rear housing

<img width="842" height="595" alt="2_pcb_in" src="https://github.com/user-attachments/assets/8c8cd346-18d9-495c-a6f6-451f53d804d1" />

Insert the light guide and diffuser

<img width="842" height="595" alt="3_front_panels" src="https://github.com/user-attachments/assets/a6eb7dae-0c17-49a0-ac08-1ad3aa21ce69" />

Attach with M2 screws

<img width="842" height="595" alt="4_screws" src="https://github.com/user-attachments/assets/2f19beb2-e1d7-46d9-a878-7834d54a9bcf" />


# PCB Build

The PCB is a simple double-sided board. The Gerbers are in the relevant folder and should be easy to produce by any PCB vendor.



