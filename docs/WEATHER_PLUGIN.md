# Weather plugin

Add **Weather** from Preferences → Add item → Plugin. Its executable is
`Plugins/Weather`, ID `WEATHER`, and its independent plugin version is 0.4.

## Location and forecasts

Right-click the tile and choose **Edit settings...**. Enter a city and country,
for example `Stockholm, Sweden`, and choose Celsius or Fahrenheit. Save or Use
these settings. An empty location leaves network fetching disabled.

The tile shows the current modelled temperature and a weather symbol. Its
pixel-art icon changes automatically for clear skies, partial cloud, overcast,
fog, drizzle, rain, sleet, snow and thunderstorms, without animation timers. Click
it for today's conditions and five daily forecasts labelled with local weekday
names, with low/high temperatures
and rain probability. **Refresh** asks for an update; manual requests are
limited to one a minute. Close or Escape dismisses the window.

Automatic updates run every 30 minutes by default. Downloads take place in a
separate process so the dock and forecast controls remain responsive. Failed
updates retain the last successful data; a star badge marks stale cached
conditions. The window shows the observation time and update status.

## Requirements

An internet connection and an HTTPS-capable downloader are required.
Weather, Download and the dock updater use the downloader selected under
**NovaDock Preferences > Tools**. NovaDock identifies curl, Wget or bebboget from the executable name. Downloads set **Tool Path** to the bundled executable. An empty path uses NovaDock's downloaded tool,
with compatible executables in `C:` as a fallback when needed. A downloader with current TLS and certificate support
is needed; certificate checks are not disabled. Only one download runs at a
time. HTTPS connections allow up to 90 seconds for DNS, connection and TLS
setup, and up to 120 seconds for the complete transfer. The dock stops waiting
after 150 seconds; the independent downloader cleans up when it exits. The
downloader runs below normal task priority. Failed updates retry after five
minutes.

For Classic AmigaOS, use a TLS-enabled CPU build of
[curl](https://aminet.net/package/comm/tcp/curl-8.23.0) and the
[AmiSSL version required by that build](https://github.com/jens-maus/amissl/releases).
The 68000 curl build has no TLS; choose a 68020 or later build on a matching CPU.
In NovaDock Preferences, open **Tools** and select **Download** on the
Downloader row. NovaDock checks that Aminet is reachable and verifies the
archive before extracting it. On a 68020 or newer with working AmiSSL and
certificates, it can install curl 8.23.0. Otherwise it installs the
68000-compatible [bebboget00](https://github.com/AmigaPorts/bebboget).
NovaDock stores the tools in `NovaDock:Dependencies`, bootstraps a compatible
LhA when needed, and copies the ISRG Root X1 certificate to `ENVARC:certs` for
bebboget if the certificate is missing.

The Installer points to Preferences > Tools in its completion summary.
On a 68020 or newer, NovaDock downloads and verifies AmiSSL, then opens
the official AmiSSL Installer for the system libraries and certificates.
Follow its prompts and reboot when it asks. **Download and install everything**
also includes AmiSSL on supported CPUs.

The NovaDock installer checks the system command drawers in `C:` for an
existing downloader, LhA and UnZip. It saves usable paths for tools with no
configured choice. Preferences detects the installed AmiSSL library
through the system library path.

You can also install a downloader separately and let Weather discover it in
`C:`. Existing settings are kept when upgrading. A Wget build that
reports “Unsupported scheme” cannot fetch HTTPS URLs, even when ping and ordinary
web downloads work. Weather reports this limitation in its forecast window.
Do not disable certificate checks; ensure the Amiga's date is correct and its
certificate bundle is current.

The last successful forecast is saved in `ENVARC:NovaDock/Weather.cache`,
keyed by location and units. A cached forecast can be shown after restarting
or when offline. Invalid or partial responses never replace valid data.

## Settings

| Setting | Meaning | Default |
|---|---|---|
| Location | City and country used for lookup | Empty |
| Temperature units | Celsius or Fahrenheit | C |
| Refresh minutes | Automatic interval, 15–360 minutes | 30 |

## Weather data

Data is provided by [Open-Meteo](https://open-meteo.com/) under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Current conditions
are weather-model estimates. The free API is for non-commercial use; see
[Open-Meteo's terms](https://open-meteo.com/en/terms) for service details.
The city entered in settings is sent for geocoding, then its coordinates are
used to request a forecast. No precise device-location detection is used.

The weather test fixture in the source tree is an Open-Meteo Stockholm
response and retains this attribution.

The forecast window separates the weekday, condition, low/high temperatures,
precipitation chance and a combined rain/snow amount column. Rain (including
showers) is shown in millimetres, snowfall in centimetres, and mixed days show
both amounts. Dry days show `None`, rather than an irrelevant zero snowfall.
The chance percentage covers rain or snow and is separate from the amount.
Snow and snow showers have their own condition icons. `--` means an older
cached forecast lacks the amounts; Refresh obtains the newer format.
On narrow screens unusually large mixed amounts are rounded to whole units
so both rain and snow remain visible.
