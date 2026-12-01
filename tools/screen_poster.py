"""Compose the Hungarian 1.5.5 screen reference. Requires Pillow."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

DOCS = Path(__file__).resolve().parents[1] / "docs"
IMAGES = DOCS / "images"
ROWS = [
    ("Indulás és vezérlés", [
        ("v155-splash", "Indítóképernyő"), ("menu", "Főmenü"),
        ("v154-saver.gif", "Képernyőpihenő"), ("bench", "USB-s hardverteszt")]),
    ("Légtér", [
        ("v155-airspace-hu", "Forgalmi térkép"), ("v155-aircraft-list-hu", "Géplista"),
        ("plane", "Gépadatlap"), ("follow", "Követés és szűrés")]),
    ("Időjárás és műszerek", [
        ("v155-rain-hu", "Esőradar"), ("v155-heat-hu", "Hőtérkép"),
        ("v155-instruments-hu", "Műszerek"), ("hardware", "Hardveradatok")]),
    ("Beállítások", [
        ("network", "Kapcsolat és rendszer"), ("map-gps", "Térkép és GPS"),
        ("v153-settings-hu", "Kijelző és eszköz"), ("v153-storage-hu", "Tárhely")]),
    ("Wi-Fi beállítása", [
        ("editor", "Hálózatnév szerkesztése"), ("scan-example", "Elérhető hálózatok"),
        ("password", "Jelszó szerkesztése"), ("saved", "Mentett hálózatok")]),
    ("Mentett profilok és firmware", [
        ("profile", "Hálózati profil"), ("forget", "Törlés megerősítése"),
        ("ota", "Firmware-frissítés"), ("versions", "Korábbi verziók")]),
    ("Visszaállítás és térképtár", [
        ("confirm", "Visszaállítás megerősítése"), ("download-example", "Térkép letöltése"),
        ("progress-example", "Letöltési folyamat"), ("v154-sd-copy-hu", "Térképmásolás microSD-re")]),
]

def build():
    margin, gap, card_w, row_h = 72, 32, 664, 662
    width = 2 * margin + 4 * card_w + 3 * gap
    start_y = 232
    poster = Image.new("RGB", (width,start_y + row_h*len(ROWS) + 28), "#102632")
    draw = ImageDraw.Draw(poster)
    font = DOCS / "menu/Barlow-SemiBold.ttf"
    title, section, caption, small = [ImageFont.truetype(str(font), size) for size in (80,42,32,26)]
    mint, text, muted, amber = "#7ce6be", "#f2f5ec", "#acc4c9", "#ffba72"
    draw.text((margin,28), "FlightDeck", font=section, fill=mint)
    draw.text((width-margin,34), "LILYGO T-Deck   /   v1.5.5", font=caption, fill=muted, anchor="ra")
    draw.text((margin,76), "Képernyőtérkép", font=title, fill=text)
    draw.text((margin,178), "Magyar kezelőfelület  ·  Az ábrák a kijelző eredeti képarányát követik.", font=small, fill=muted)
    draw.text((width-margin,178), "A „Minta” felirat szemléltetett állapotot jelöl.", font=small, fill=amber, anchor="ra")
    for row_index,(heading,frames) in enumerate(ROWS):
        y = start_y + row_index * row_h
        draw.line((margin,y,width-margin,y), fill="#35505c", width=2)
        draw.rounded_rectangle((margin,y+21,margin+6,y+55),radius=3,fill=mint)
        draw.text((margin+21,y+8),heading,font=section,fill=mint)
        for col,(stem,label) in enumerate(frames):
            x,top = margin + col*(card_w+gap), y+78
            draw.rounded_rectangle((x,top,x+card_w-1,top+552),radius=14,fill="#1b3442",outline="#35505c",width=2)
            filename = stem if Path(stem).suffix else stem+".png"
            path = IMAGES / filename
            if not path.is_file():
                path = IMAGES / "ui-153" / filename
            with Image.open(path) as frame:
                if frame.size != (320,240):
                    raise ValueError(path)
                poster.paste(frame.resize((640,480),Image.Resampling.NEAREST),(x+12,top+12))
            draw.text((x+16,top+500),label,font=caption,fill=text)
            if stem.endswith("-example"):
                draw.text((x+card_w-16,top+504),"Minta",font=small,fill=amber,anchor="ra")
    poster.save(IMAGES/"flightdeck-v155-overview-hu.png",optimize=True)

if __name__ == "__main__":
    build()
