# Season Clock

A two-screen desk clock that counts down to the holidays. The left screen shows the time, date and current temperature. The right screen shows an animated scene for whatever is coming up next, along with the number of days to go.

It runs on an ESP32 with two round 1.28 inch displays, and you set it up from your phone. There is no app to install and no account to create.

I made it for my own desk, and I'm sharing it so anyone who likes it can build one.

## What it does

**Left screen**

- 12 or 24 hour time, with the day and date
- Current temperature and a weather icon
- An optional ring that counts the seconds

**Right screen**, which can stay on one view or rotate through the ones you tick

- An animated holiday scene with a countdown
- Sun and Moon: the sun or the moon in its current phase crossing the sky, with the time to sunrise or sunset
- Year Wheel: the whole year as a ring, with your holidays and personal dates marked on it
- The next two occasions
- Weather: conditions, feels like, high and low, chance of rain, sunrise and sunset

Scenes add more detail as the day gets closer, and the outer ring fills up over the last 30 days. When the next holiday is more than a month away, you can have it show the current season instead.

**Seasons theme**

Pick **Seasons** on the Screens tab and both screens change to match the TikiShark faceplate: a clean clock face with large digits, and a landscape that follows the season, day and night, and the real moon, with the next occasion written underneath. The other right-screen views get a matching seasonal background. On the eve and the day of a holiday, its own animation comes back.

**Also**

- Nine countries, with their own holidays
- Three personal dates for birthdays or anniversaries
- Night mode that dims or blanks both screens between times you choose
- Screen alignment, to straighten either picture by up to 10 degrees if a display sits crooked
- Automatic time zone from your location, or pick one yourself
- A setup password that is different on every clock, and an optional password for the settings page

## Holidays

Choose your country on the settings page: United States, United Kingdom, Ireland, Canada, Australia, Germany, Sweden, Norway or Denmark.

These can be added in any country by ticking them:

- Lunar New Year
- Diwali
- Hanukkah
- Eid al-Fitr
- Eid al-Adha

Their dates follow lunar calendars, so they are stored as a list that runs through 2035. Eid depends on the sighting of the moon and can differ by a day or two from the date shown. Diwali can differ by a day between regions. Hanukkah counts down to the first candle.

This is a decorative calendar, not an official one. It does not work out substitute days off.

## Parts

| Part | Notes |
| --- | --- |
| [30-pin ESP32 dev board](https://www.amazon.com/dp/B0DF2YJSHN) | ESP-WROOM-32 |
| [Two GC9A01 round 1.28" displays](https://www.amazon.com/dp/B0B7TFRNN1) | 240 x 240, 7 pin. One for the clock, one for the holidays |
| [30-pin ESP32 GPIO breakout board](https://www.amazon.com/dp/B0BNQ85GF3) | Screw terminals, so no soldering. Needed for the TikiShark case |
| Jumper wires or soldered leads | To connect the displays |
| USB cable | It has to carry data, not just power |

## Wiring

Both displays share the same SCL and SDA pins. Each display has its own RES, DC, and CS pins.

**Clock display (left)**

| Display pin | ESP32 pin |
| --- | --- |
| GND | GND |
| VCC | 3.3V |
| SCL | GPIO 18 (D18) |
| SDA | GPIO 23 (D23) |
| RES | GPIO 21 (D21) |
| DC | GPIO 17 (TX2) |
| CS | GPIO 16 (RX2) |

**Holiday display (right)**

| Display pin | ESP32 pin |
| --- | --- |
| GND | GND |
| VCC | 3.3V |
| SCL | GPIO 18 (D18, shared) |
| SDA | GPIO 23 (D23, shared) |
| RES | GPIO 4 (D4) |
| DC | GPIO 2 (D2) |
| CS | GPIO 5 (D5) |

## The case (optional)

The software runs on the bare boards, so any housing will do. I designed the TikiShark clock case to hold them: one body with swappable faceplates, including a SeasonClock plate. The plates come thin or thick, in one color or three, so pick whichever you like. [Get the case free on MakerWorld](https://makerworld.com/en/models/3955491-esp32-dual-display-desk-clock-swappable-faceplate).

![The TikiShark clock case with the SeasonClock faceplate (render)](case.png)

The case needs the 30-pin screw-terminal breakout board, because its rails hold that board.

## Installing

You don't need to install any programming tools.

1. Plug the ESP32 into your computer.
2. Open https://tikishark777.github.io/SeasonClock/ in Chrome or Edge on a desktop computer.
3. Click the install button and pick the serial port for your board.

Installing this way can erase the saved settings, so be ready to enter them again.

## First setup

1. On your phone, join the Wi-Fi network **SeasonClock-Setup**. The password is shown on the right screen.
2. Open http://192.168.4.1/ in the browser.
3. Under **Wi-Fi**, choose your home network and enter its password. It has to be a 2.4 GHz network.
4. Put your phone back on your home Wi-Fi. Open the address shown at the bottom of the left screen. It appears for the first 30 seconds after power up, and stays there until a location is set, so unplug the clock and plug it back in if you missed it.
5. Under **Clock**, search for your city. This sets the time zone and the weather.
6. Under **Holidays**, pick your country, then press **Save**.

## Settings

| Tab | What's there |
| --- | --- |
| Home | What's next, the weather, and the clock's address |
| Holidays | Country, automatic or a single holiday, extra holidays, personal dates |
| Screens | Theme, right screen view, which views rotate and how fast, animation, night mode |
| Clock | Location, time zone, time and date format, Fahrenheit or Celsius, seconds ring |
| Wi-Fi | Home network and settings password |

To see how a scene looks without waiting for the date, open **Screens**, then **Preview a scene stage**. Set it back to off when you're done.

## Troubleshooting

**The temperature is in the wrong units.** On the Clock tab, change **Temperature** under Left screen, then press **Save**. "By country" shows Fahrenheit only when the country is the United States.

**The time shows UTC.** Set your city on the Clock tab, or choose a time zone by hand.

**Weather says waiting.** Check that a location is set and the clock is on Wi-Fi. It updates every 15 minutes.

**I can't reach the settings page.** Make sure your phone is on the same network as the clock. If the clock can't reach your Wi-Fi, it starts SeasonClock-Setup again.

**I forgot the settings password.** Hold the BOOT button on the ESP32 for five seconds while the clock is running. In the TikiShark case, take off the rear panel to reach it. Installing again with erase also clears it.

**A screen stays blank.** Check that screen's RES, DC and CS wires against the table, and that both screens have 3.3V and ground.

## Building it yourself

The project uses PlatformIO.

```
pio run               # build
pio run -t upload     # flash over USB
pio device monitor    # serial log at 115200
```

If you fork the repository, GitHub Actions will build the firmware and publish your own installer page. Set **Settings > Pages > Source** to **GitHub Actions**.

| File | Contents |
| --- | --- |
| `src/main.cpp` | Calendar, drawing, Wi-Fi, weather and settings |
| `src/web_ui.h` | The settings page |
| `src/season_theme.h` | The Seasons theme |
| `src/band_canvas.h` | Draws each screen in strips so it doesn't flicker |
| `web-installer/` | The install website |

## Good to know

Each clock makes its own setup password the first time it starts. The settings page has no password until you add one on the Wi-Fi tab. The clock serves plain HTTP, so the password keeps out casual changes but is not strong protection on a network you don't trust. Anyone who has the board in hand can read what is stored on it, including your Wi-Fi password.

## More TikiShark clocks

See [github.com/Tikishark777](https://github.com/Tikishark777) for my clocks, with many more to come.

## Credits

Made by John Christensen ([@Tikishark777](https://github.com/Tikishark777)). The TikiShark clock case is my own design.

The display wiring follows the layout used in [SkyOrb](https://github.com/GulfCoastMaker/SkyOrb) by GulfCoastMaker.

Weather, time zone and city search come from [Open-Meteo](https://open-meteo.com/), which is free for non-commercial use.

## License

MIT. See [LICENSE](LICENSE).
