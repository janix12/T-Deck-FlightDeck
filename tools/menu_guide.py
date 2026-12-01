"""Render the bilingual menu guide from the firmware's menu order and labels."""
import argparse
from html import escape
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
FW = ROOT / "FlightDeck"
TRANSLATION = r'tr\(\s*"([^"]+)"\s*,\s*"([^"]+)"\s*\)'

# Explanations are keyed by firmware IDs so moving a row preserves its description.
FIELDS = {
    "SSID": ("Hálózatnév beírása vagy közeli hálózatok keresése.", "Enter a network name or scan for nearby networks."),
    "PASS": ("A kiválasztott hálózat jelszava. Nyílt hálózatnál üresen hagyható.", "Password for the selected network. Leave empty for an open network."),
    "WIFI_LIST": ("Új hálózat hozzáadása, profil megnyitása, csatlakozás vagy törlés megerősítéssel. Induláskor a készülék keres az elérhető mentett hálózatok között.", "Add a network, open a profile, connect or confirm removal. At startup the device scans for available saved networks."),
    "ZONE": ("A helyi idő kijelzése Budapest, UTC vagy saját POSIX időzóna szerint.", "Display local time using Budapest, UTC or a custom POSIX time zone."),
    "CLOCK": ("Az UTC dátum és idő kézi beállítása.", "Set the UTC date and time manually."),
    "FW_UPDATE": ("Ellenőrzés és telepítés Wi-Fi-n. A Korábbi verziók listából kiválasztott kiadás a Visszaállítás ablakban erősíthető meg.", "Check for and install firmware over Wi-Fi. Select a previous version and confirm in Restore firmware."),
    "LAT": ("A térkép középpontjának szélessége GPS-pozíció hiányában.", "Latitude of the map centre when no GPS fix is available."),
    "LON": ("A térkép középpontjának hosszúsága GPS-pozíció hiányában.", "Longitude of the map centre when no GPS fix is available."),
    "RANGE": ("A repülőforgalom keresési sugara tengeri mérföldben.", "Aircraft search radius in nautical miles."),
    "PERIOD": ("Az ADS-B-lekérések közötti idő másodpercben.", "Interval between ADS-B requests in seconds."),
    "BAUD": ("A GPS soros sebessége. A 0 automatikus felismerést választ.", "GPS serial baud rate. Set to 0 for automatic detection."),
    "GPS_PIN": ("A GPS vevőbemenetének kiválasztása a 43-as és 44-es GPIO közül.", "Select GPIO 43 or 44 as the GPS receive pin."),
    "LANG": ("Magyar vagy angol kezelőfelület.", "Select the Hungarian or English interface."),
    "THEME": ("Óceán, Papír vagy Alkony színvilág.", "Select the Ocean, Paper or Dusk palette."),
    "LIGHT": ("A kijelző háttérvilágítása 1–16 fokozatban.", "Set display backlight from 1 to 16."),
    "KEY_LIGHT": ("A billentyűzet háttérvilágítása 0–100% között.", "Set keyboard backlight from 0 to 100%."),
    "SAVER": ("Az óra megjelenítése a megadott inaktív idő után. A 0 kikapcsolja az időzítést.", "Show the clock after this many idle minutes. Set to 0 to disable the timer."),
    "MAP_STORAGE": ("Automatikus, Belső vagy SD. Automatikus módban a belső térkép írható kártyára másolódik. Az Adatmásolás ablak mutatja a másolás és a visszaellenőrzés százalékát. Az × elrejti az ablakot.", "Automatic, Internal or SD. Automatic copies the internal map to a writable card. The Copying data window shows copy and verification progress. Tap × to hide it."),
    "LOGGING": ("Környezeti mérések és akkufeszültség mentése percenként a kártya flightdeck-env.csv fájljába.", "Write environmental readings and battery voltage to flightdeck-env.csv on the card every minute."),
}

# Each item is a navigable action or a display on the corresponding screen.
PAGES = {
    0: [("Forgalmi térkép", "Traffic map", "ADS-B gépek, nagyítás, pásztázás és visszaközpontosítás a lapcímre koppintva.", "View ADS-B aircraft, zoom, pan and tap the title to recentre."),
        ("Géplista → adatlap", "Aircraft list → details", "Válassz járatot a hívójel, a közeli település, a magasság, a sebesség és a távolság megtekintéséhez.", "Select a flight to see its callsign, nearest settlement, altitude, speed and distance."),
        ("Követés / Csak ez a gép", "Follow / Solo aircraft", "Görgess az adatlap aljára. A Követés középen tartja a gépet, a Csak ez a gép elrejti a többi forgalmat.", "Scroll to the bottom of the details. Follow keeps the aircraft centred. Solo hides other traffic.")],
    3: [("Csapadékréteg", "Precipitation layer", "RainViewer-radarképek a térkép felett. A nézet mozgatható és nagyítható.", "Pan and zoom RainViewer radar frames over the map."),
        ("Lejátszás / szünet", "Play / pause", "Az időbélyegre koppintva állíthatod meg vagy folytathatod az animációt.", "Tap the timestamp to pause or resume the animation.")],
    4: [("Hőmérséklet és színskála", "Temperature and colour scale", "Az Open-Meteo kétméteres léghőmérséklete °C-ban. Mozgatáskor és nagyításkor a színskála az adott nézethez igazodik.", "Explore Open-Meteo air temperatures at two metres in °C. The colour scale adjusts to the current view.")],
    1: [("Mérések és tárhely", "Sensors and storage", "Hőmérséklet, páratartalom, légnyomás, RAM, PSRAM, CPU-magonkénti terhelés, microSD-hely és térképmásolási állapot.", "Check temperature, humidity, pressure, RAM, PSRAM, per-core CPU load, microSD space and map-copy progress."),
        ("Hardveradatok", "Hardware details", "GPS, I²C, tápellátás, bevitel, LoRa, mikrofon, Wi-Fi és napi ADS-B-keret.", "Inspect GPS, I²C, power, input, LoRa, microphone, Wi-Fi and the daily ADS-B quota."),
        ("Hangpróba [B] / SD újra [R]", "Speaker [B] / Retry SD [R]", "Hangjelzés lejátszása vagy a kártya újrapróbálása. Hiányzó térképnél innen újranyitható a letöltés.", "Play a test tone or retry the card. Reopen the map download here if the map is missing.")],
    2: [],
    -1: [("Óra és ébresztés", "Clock and wake", "Két kis repülő járja be a teljes kijelzőt az óra mögött. A szélekről visszapattannak. Érintés, billentyű vagy trackball-mozdulat visszahozza az előző lapot.", "Two small planes fly behind the clock, crossing the whole display and bouncing off its edges. Touch the screen, press a key or move the trackball to return.")],
}

def read(name):
    return (FW / name).read_text(encoding="utf8")

def declaration(source, pattern):
    match = re.search(pattern + r"\s*\{([^}]+)\}", source, re.S)
    if not match:
        raise ValueError("Firmware declaration changed: " + pattern)
    return match[1]

def csv_items(body):
    return [item.strip() for item in body.split(",")]

def render(lang):
    i = 0 if lang == "hu" else 1
    def t(hu, en):
        return (hu, en)[i]
    main, panel, appearance = map(read, ("main.cpp", "panel_ui.h", "appearance.h"))
    menu = list(map(int, csv_items(declaration(main, r"menuPages\[\]\s*="))))
    titles = {}
    block = main.split("const char *pageTitle(int p){")[1].split("static const int menuPages")[0]
    for branch, hu, en in re.findall(r"(case\s+\d+|default):\s*return\s+" + TRANSLATION, block):
        titles[int(branch.split()[1]) if branch != "default" else 0] = t(hu,en)
    titles[-1] = t(*re.findall(TRANSLATION, main.split("*menuTitle(int i)")[1])[0])
    if set(menu) != set(PAGES) or set(menu) != set(titles):
        raise ValueError("Update PAGES for the new main menu")
    for source, enum, documented in [
        (main, "WifiScreen", {"closed","list","detail","forget"}),
        (read("firmware_update.h"), "UpdatePage", {"status","versions","confirm"}),
    ]:
        if set(csv_items(declaration(source, "enum class " + enum))) != documented:
            raise ValueError(f"Review the {enum} paths in the feature list")
    keys = csv_items(declaration(main, "enum Field"))
    keys.remove("FIELDS")
    labels = re.findall(r'"([^"]+)"', declaration(main if i == 0 else appearance, (r"labels" if i == 0 else r"en") + r"\[\]\s*="))
    if len(keys) != len(labels):
        raise ValueError("Missing setting label")
    names = dict(zip(keys, labels))
    names["LOGGING"] = t(*re.findall(TRANSLATION, panel.split("const char *name=f==LOGGING?")[1])[0])
    order = csv_items(declaration(panel, r"settingsOrder\[\]\s*="))
    if set(order) != set(FIELDS) or set(keys) != set(order):
        raise ValueError("Update FIELDS for the new settings menu")
    limits = [len(keys) if x=="FIELDS" else int(x) for x in csv_items(declaration(panel,r"settingsStart\[\]\s*="))]
    groups = [t(*pair) for pair in re.findall(TRANSLATION, panel.split("const char *title=group==0?")[1].split(";")[0])]
    if len(groups) + 1 != len(limits) or limits[0] != 0 or limits[-1] != len(order):
        raise ValueError("Settings group layout changed")
    version = re.search(r'#define FW_VERSION "([^"]+)"',read("firmware_version.h"))[1]
    colors = re.findall(r'0x([\da-fA-F]{6})', appearance.split("palettes[]={")[1].split("}")[0])
    props = ";".join(f"--{key}:#{value}" for key,value in zip(("bg","ink","muted","line","accent","amber","card"),colors))
    title = t("Menütérkép","Menu map")
    previews = {
        0: t("v155-airspace-hu","wifi131-traffic-en"),
        1: t("v155-instruments-hu","v153-instruments-en"), 2: "v153-settings-" + lang,
        3: t("v155-rain-hu","wifi131-rain-en"), 4: t("v155-heat-hu","wifi131-heat-en"),
        -1: "v154-saver",
    }
    nav, sections = [], []
    for key in menu:
        name = escape(titles[key])
        href = "page-" + (str(key) if key>=0 else "sleep")
        shortcut = f"<kbd>{key+1}</kbd>" if key>=0 else ""
        nav.append(f'<li><a href="#{href}">{name}{shortcut}</a>')
        body = []
        if key == 2:
            nav.append("<ul>")
            for n,group in enumerate(groups):
                group = escape(group)
                nav.append(f'<li><a href="#group-{n}">{group}</a></li>')
                body.append(f'<h3 id="group-{n}">{group}</h3><dl>')
                for field in order[limits[n]:limits[n+1]]:
                    body.append(f'<dt>{escape(names[field])}</dt><dd>{escape(FIELDS[field][i])}</dd>')
                body.append("</dl>")
            nav.append("</ul>")
        else:
            body.append("<dl>")
            for item in PAGES[key]:
                body.append(f"<dt>{escape(item[i])}</dt><dd>{escape(item[i+2])}</dd>")
            body.append("</dl>")
        nav.append("</li>")
        filename = previews[key] + (".gif" if key == -1 else ".png")
        image = f'<a class="preview" href="../images/{filename}"><img src="../images/{filename}" width="320" height="240" loading="lazy" alt="{name}"></a>'
        sections.append(f'<section id="{href}"><h2>{name}{shortcut}</h2>{image}{"".join(body)}</section>')
    startup=t("Indulás és térképletöltés","Startup and map download")
    startup_text=t("Az indítóképernyő mutatja a verziót és a GitHub QR-kódját. Hiányzó világtérképnél a Letöltés gomb indítja az átvitelt, a Később gombbal továbbléphetsz a Wi-Fi beállításához. A folyamatjelző mutatja a letöltést.", "The startup screen shows the version and GitHub QR code. If the world map is missing, choose Download to transfer it or Later to set up Wi-Fi first. A progress indicator shows the transfer.")
    return f'''<!doctype html>
<html lang="{lang}" style="{props}">
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>FlightDeck · {title}</title><link rel="stylesheet" href="menu.css">
<header><a href="../../?lang={lang}" class="brand">✈ FlightDeck</a><nav aria-label="Language"><a href="hu.html" lang="hu">Magyar</a> · <a href="en.html" lang="en">English</a></nav></header>
<main><div class="hero"><div><p class="ver">FlightDeck v{version}</p><h1>{title}</h1>
<p>{t("A ☰ gomb vagy az M nyitja meg a főmenüt. A lapok mellett a közvetlen gyorsbillentyűjük látható.", "Open the main menu with ☰ or M. The key beside each page opens it directly.")}</p>
<p>{t("A felső sávban az akkumulátor töltöttsége vagy az USB-táp jelzése és a helyi idő látható. A Légtér, az Esőradar és a Hőtérkép lapján az óra melletti körív a következő adatfrissítésig fogy. A borostyánszínű középpont folyamatban lévő lekérést jelez.", "The top bar shows battery charge or USB power and the local time. On Airspace, Rain radar and Heat map, the arc beside the clock shrinks until the next data refresh. An amber dot marks a request in progress.")}</p>
<a class="poster" href="../images/flightdeck-v155-overview-hu.png">{t("Összes képernyő egy képen · v1.5.5", "All screens in one image · v1.5.5, Hungarian")} ↗</a></div>
<img src="../images/v155-splash.png" width="320" height="240" alt="{t("Az 1.5.5 indítóképernyője","The v1.5.5 startup screen")}"></div>
<div class="layout"><aside><h2>☰ &nbsp;{t("Főmenü","Main menu")}</h2><nav aria-label="{title}"><ul>{''.join(nav)}</ul></nav></aside>
<article>{''.join(sections)}<section><h2>{startup}</h2><p>{startup_text}</p></section></article></div></main></html>
'''

def generate(check=False):
    for lang in ("hu","en"):
        path = ROOT / "docs" / "menu" / (lang + ".html")
        content = render(lang)
        if path.exists() and path.read_text(encoding="utf8") == content:
            continue
        if check:
            raise SystemExit(f"{path.name} is stale. Run python tools/menu_guide.py")
        path.write_text(content,encoding="utf8")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    generate(parser.parse_args().check)
