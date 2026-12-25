# Season Clock — Evolving Holiday & Celebration Display

**Version 0.6.0 test build — original independent project branding by John Christensen (@Tikishark777).**

**Season Clock** combines an international clock on the left 1.28-inch round GC9A01 screen with an elegant living seasonal scene on the right. Designed for a 30-pin ESP-WROOM-32 and two 240 × 240 displays. It shares the proven display wiring of SkyOrb, but is a separate firmware and future original housing project.

**Project website (after the first GitHub build):** https://tikishark777.github.io/SeasonClock/  
**Source:** https://github.com/Tikishark777/SeasonClock  
**Scene storyboard (after deployment):** https://tikishark777.github.io/SeasonClock/scene-preview.html  
**Status:** Test source. GitHub build and actual-screen verification are still needed; do not list as stable v1.0 yet.

## What makes this different

### A scene that changes as the day approaches

Season Clock uses **five calendar stages** and no huge downloaded photo files:

| Time until the celebration | What happens |
| --- | --- |
| More than 30 days | The current season may appear as the backdrop; holiday-specific decorations begin closer to the date. |
| 30–8 days | Decorations and gentle animated elements begin appearing. |
| 7–2 days | Additional lights, ornaments, stars, flowers or other themed details appear. |
| 1 day | The eve: additional details, such as wrapped gifts. |
| Celebration day | Full decorative scene and a large, legible greeting. |

Christmas has a growing set of warm tree lights, a star, snowflakes and presents; Halloween gains bats and glowing details; Easter gains more eggs and flowers; Valentine's Day fills with hearts; St. Patrick's Day, New Year's and custom celebrations also evolve. When the next event is distant, optional **spring, summer, autumn or winter scenery** appears, with southern-hemisphere handling for Australia. The ESP32 generates lightweight vector artwork, not streamed video. Scene-specific accents redraw approximately every 650 milliseconds in the animated views; the screen may show some redraw flicker on physical hardware. The HTML browser storyboard is more detailed than the hardware drawings, and is not an exact device emulator.

### Calendar and regions

- Nine countries: United States, United Kingdom, Ireland, Canada, Australia, Germany, Sweden, Norway and Denmark.
- Local weather from Open-Meteo, updated every 15 minutes.
- Automatic mode selects the next relevant regional occasion plus any saved personal occasion.
- Manual mode normally lists holidays relevant to the selected region. Enable **Show worldwide holidays** to select international celebrations such as U.S. Independence Day from Ireland.
- Irish dates include St. Patrick's Day, St. Brigid's Day, May/June/August/October bank holidays, Easter-related dates and St. Stephen's Day.
- Includes optional cultural/religious observances (a dashboard switch), Boxing Day, and Whit Monday. Whit Monday is *not* today's Republic of Ireland June bank holiday; they appear separately.
- Three customizable annual dates for birthdays/anniversaries, with leap-day events recurring in leap years only.
- Western Easter is calculated each year. **This is a decorative event calendar, not an authoritative statutory public-holiday schedule.** Observed/substitute public holidays, Orthodox Easter and every local jurisdiction's special rules are not modeled.

### Dual displays

**Left:** 12/24-hour international clock; optional seconds; US/international/ISO dates. Automatic location-based time-zone lookup uses Open-Meteo. Manual time zones are available as an offline fallback and include daylight-saving rules where appropriate. The calendar region and time-zone selection are independent.

**Right:** (1) living scene and countdown; (2) large countdown; (3) greeting; (4) next two occasions. Rotate among these every 10/15/20/30/45/60 seconds, or hold one view. Longer trivia/facts are placed on the phone dashboard instead of being reduced to illegibly small text on the circular screen. Text layouts account for the circular clipping boundary.

## Hardware — unchanged display pinout

| GC9A01 signal | Left clock | Right seasonal scene |
| --- | --- | --- |
| GND | GND | GND |
| VCC | **3.3V** | **3.3V** |
| SCL / CLK | GPIO 18 | GPIO 18 |
| SDA / MOSI | GPIO 23 | GPIO 23 |
| RST / RES | GPIO 21 | GPIO 4 |
| DC | GPIO 17 | GPIO 2 |
| CS | GPIO 16 | GPIO 5 |

Use compatible 7-pin 1.28-inch GC9A01 round modules and a 30-pin ESP-WROOM-32 development board. Observe voltage requirements. An **original printable housing is being developed separately** and is *not* included in this source package. No claim is made to any other designer's enclosure.

## First-time Wi-Fi setup

1. After the GitHub build succeeds, use desktop Chrome/Edge to flash the test ESP32 from `https://tikishark777.github.io/SeasonClock/` with a **USB data cable**. Do not overwrite your working SkyOrb/TideLantern hardware unless intentionally repurposing it.
2. From a phone connect to **`SeasonClock-Setup`**, password **`Season2027!`** (case sensitive).
3. Open **`http://192.168.4.1/`**. Enter the SSID of a 2.4 GHz home network and its password. A failed network scan does not prevent manual SSID entry.
4. Return the phone to the home Wi-Fi and open the local IP briefly displayed on Season Clock's left dial, `http://<device-IP>/`.
5. In the phone dashboard, search for a city or manually enter coordinates, and press **Save location**. City search runs through the phone browser (Internet required). Automatic time-zone lookup occurs after location and Internet connection are established.
6. If the clock stays on UTC, select a **manual time-zone preset** under the left-clock settings, and press **Apply all holiday & clock settings**.
7. Select the regional calendar, Automatic or Manual mode, optional Show worldwide holidays, Living scene view/rotation, animation, and custom occasions. Press **Apply all holiday & clock settings** to persist. For a live hardware preview, choose Manual mode, select a holiday, set **Scene stage test** to any of the five stages, and Apply; return it to **Real calendar** after evaluating.

**New product identity:** Preferences use a new `seasonclock` namespace. If you flash over FestiveOrb, plan to enter Wi-Fi, location and preferences again. Flashing may erase other settings depending on the installation option.

## Upload this repository to GitHub (Windows PC)

1. Create a **public, empty repository named `SeasonClock`** at https://github.com/new under `Tikishark777`. Leave README/.gitignore/license unchecked; these are included.
2. Unzip the package in Windows Explorer, open the extracted directory, and select the **contents**: `src`, `web-installer`, `scripts`, `.github`, plus root files. On Windows 11, enable **View → Show → Hidden items** if `.github` is not visible.
3. On the empty GitHub repository click **uploading an existing file** (or **Add file → Upload files**). Drag the contents, **not the ZIP**, and commit to `main`.
4. On the Code page, verify `.github/workflows/build.yml` exists. If missing, use **Add file → Create new file**, enter `.github/workflows/build.yml`, and paste from the `COPY-WORKFLOW.txt` bundled at the root of this repository. Commit it.
5. Open **Settings → Pages → Build and deployment → Source: GitHub Actions**.
6. Open **Actions**. A green checkmark on `Build Season Clock firmware and web installer` indicates the firmware compiled and Pages deployed. A red X means read the error log before flashing.
7. Once green, open https://tikishark777.github.io/SeasonClock/ and confirm the Install button. Use only a separate test ESP32 until you've checked the screens.

**Do not delete the previous FestiveOrb GitHub repository yet.** Keep the old green-build project as a recovery source until you've verified Season Clock's actual clock and display behavior.

## Source layout

- `src/main.cpp` — regional calendar, 5-stage scenes, display rendering, Wi-Fi, time, web endpoints.
- `src/web_ui.h` — local phone-based setup dashboard and holiday settings.
- `web-installer/index.html` — public installation/build website.
- `web-installer/manifest.json` — version and ESP32 firmware offsets.
- `.github/workflows/build.yml` — automatic PlatformIO build and GitHub Pages deploy.
- `scripts/prepare_installer.py` — collects the four ESP32 `.bin` files for ESP Web Tools.
- `COPY-WORKFLOW.txt` — browser-friendly backup of the GitHub Actions workflow if hidden-folder uploading fails.
- `web-installer/scene-preview.html` — browser-based interactive five-stage scene storyboard.
- `TESTING_STATUS.txt` — exactly what was and was not verified before packaging.

## Verification and credits

The firmware source and UI are supplied as a **preview**, not a proven stable build. Date calculations, source checks, and dashboard syntax can be tested here; a real PlatformIO build is carried out by GitHub Actions. Hardware alignment, performance and display appearance require an ESP32/GC9A01 test unit.

**Created and maintained by John Christensen (`@Tikishark777`).** Hardware pin compatibility builds on the original SkyOrb dual-screen concept by **GulfCoastMaker**. This software does not include or confer a license to third-party printed enclosures. Data sources: Open-Meteo (optional location/timezone), standard NTP for time synchronization. Holiday dates are generated locally. MIT license applies to this repository's original code; provider rules/other projects remain separate.

## What's new in 0.4.0

- Six concrete country presets: US, UK, Ireland, Canada, Australia and France; **France replaces the earlier generic-Europe placeholder**. Germany and Nordic countries are planned later; they are not implemented here.
- Expanded local and observance holidays: Christmas Eve, U.S. Memorial and Labor Days, UK/England/Wales/Scotland occasions, Australia ANZAC Day, French Bastille Day/May 1/Armistice, Pentecost, Imbolc and **all four** equinoxes/solstices.
- Separate Whit Monday white flower/petal scene, St. Stephen's candle/holly, national-day symbols, seasonal milestone scenes, Irish countryside/bank-holiday variants, and a visible Halloween pumpkin smile.
- More pronounced frames (about 650 ms between scene refreshes), plus a **scene stage test** dropdown on the phone dashboard so a hardware owner can test all five stages without changing the date.
- Holiday selections are country-filtered, optional observances are switchable, and worldwide choices remain an opt-in for manual selection.
- The browser preview includes the approved v0.5 living-scene storyboard. **It is not pixel-identical to the embedded drawings**; judge the ESP32 output on the actual display before stable release.

**Accuracy limits:** Astronomical equinox/solstice days use approximate Northern/Southern Hemisphere calendar dates. Public holiday substitution laws and regional exceptions (including within the UK, Canada, Australia, and France) are not exhaustively modeled. This is a decorative calendar, not a legal holiday schedule. Some cultural dates vary by community and place.

**No firmware has been flashed or pushed by this package.** Compile through GitHub Actions; then test on a spare ESP32 before repurposing a working clock.
