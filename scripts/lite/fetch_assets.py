import io
import json
import os
import re
import sys
import time
import urllib.parse
import urllib.request

from PIL import Image

API = "https://wiki.guildwars.com/api.php"
AGENT = "GWToolboxLite-assets/1.0 (github.com/MLDesign-Max/GWToolboxpp)"
CATEGORIES = ["Outposts", "Towns", "Missions", "Explorable areas", "Challenge missions", "Elite missions", "Dungeons"]
EXTRA_TITLES = ["Kamadan, Jewel of Istan", "Embark Beach", "Great Temple of Balthazar", "Doomlore Shrine", "Lion's Arch", "Temple of the Ages", "Kaineng Center"]
PROFESSIONS = {"warrior": "8/87/Warrior", "ranger": "e/e8/Ranger", "monk": "5/53/Monk", "necromancer": "b/b1/Necromancer", "mesmer": "b/b1/Mesmer", "elementalist": "4/47/Elementalist", "assassin": "2/2b/Assassin", "ritualist": "5/5b/Ritualist", "paragon": "5/5e/Paragon", "dervish": "3/38/Dervish"}
FLAGS = ["fr", "gb", "us", "de", "it", "es", "pl", "ru", "kr", "tw", "jp"]
SKIPPED_KEYS = {"outpost", "town", "mission", "explorablearea", "hiddenoutpost", "challengemission", "elitemission", "dungeon"}
WIDTH = 220
WEAPON_TITLES = ["Fellblade", "Crystalline Sword", "Eternal Blade", "Destroyer Sword", "Zodiac Sword", "Dragon Sword", "Bone Dragon Staff", "Zodiac Staff", "Destroyer Staff", "Chaos Axe", "Destroyer Axe", "Zodiac Axe", "Destroyer Bow", "Eternal Bow", "Zodiac Bow", "Destroyer Daggers", "Zodiac Daggers", "Destroyer Hammer", "Zodiac Hammer", "Destroyer Scythe", "Zodiac Scythe", "Destroyer Spear", "Zodiac Spear", "Destroyer Wand", "Zodiac Rod", "Tormented Shield", "Zodiac Shield", "Echovald Shield", "Destroyer Focus", "Zodiac Focus"]
UI_FILES = {"xunlaichest": "Wooden chest.jpg", "goldzaishencoin": "Gold Zaishen Coin.png", "compass": "Compass.png", "passagescroll": "Passage Scroll to the Deep.png", "maptravel": "Map Travel Icon.png", "areamap": "Area Map icon.png", "mappiece": "Map Piece.jpg", "asuragate": "Asura Gate map icon.jpg"}
UI_FILES.update({"armor_elitekurzick_mask": "Assassin Elite Kurzick Mask m.png", "armor_elitekurzick_guise": "Assassin Elite Kurzick Guise m.png", "armor_elitekurzick_gloves": "Assassin Elite Kurzick Gloves m.png", "armor_elitekurzick_leggings": "Assassin Elite Kurzick Leggings m.png", "armor_elitekurzick_shoes": "Assassin Elite Kurzick Shoes m.png", "armor_obsidian_mask": "Assassin Obsidian Mask m.png", "armor_obsidian_guise": "Assassin Obsidian Guise m.png", "armor_obsidian_gloves": "Assassin Obsidian Gloves m.png", "armor_obsidian_leggings": "Assassin Obsidian Leggings m.png", "armor_obsidian_shoes": "Assassin Obsidian Shoes m.png", "armor_eliteluxon_mask": "Assassin Elite Luxon Mask m.png", "armor_eliteluxon_guise": "Assassin Elite Luxon Guise m.png", "armor_eliteluxon_gloves": "Assassin Elite Luxon Gloves m.png", "armor_eliteluxon_leggings": "Assassin Elite Luxon Leggings m.png", "armor_eliteluxon_shoes": "Assassin Elite Luxon Shoes m.png", "armor_eliteexotic_mask": "Assassin Elite Exotic Mask m.png", "armor_eliteexotic_guise": "Assassin Elite Exotic Guise m.png", "armor_eliteexotic_gloves": "Assassin Elite Exotic Gloves m.png", "armor_eliteexotic_leggings": "Assassin Elite Exotic Leggings m.png", "armor_eliteexotic_shoes": "Assassin Elite Exotic Shoes m.png", "armor_imperial_mask": "Assassin Imperial Mask m.png", "armor_imperial_guise": "Assassin Imperial Guise m.png", "armor_imperial_gloves": "Assassin Imperial Gloves m.png", "armor_imperial_leggings": "Assassin Imperial Leggings m.png", "armor_imperial_shoes": "Assassin Imperial Shoes m.png", "armor_seitung_mask": "Assassin Seitung Mask m.png", "armor_seitung_guise": "Assassin Seitung Guise m.png", "armor_seitung_gloves": "Assassin Seitung Gloves m.png", "armor_seitung_leggings": "Assassin Seitung Leggings m.png", "armor_seitung_shoes": "Assassin Seitung Shoes m.png", "armor_body_elitekurzick": "Male Assassin Elite Kurzick armor.jpg"})
UI_URLS = {"wikilogo.png": "https://wiki.guildwars.com/images/Logo.png"}


def get(url):
    request = urllib.request.Request(url, headers={"User-Agent": AGENT})
    for attempt in range(4):
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                return response.read()
        except Exception as error:
            if attempt == 3:
                raise
            print(f"retry {url}: {error}", file=sys.stderr)
            time.sleep(30 * (attempt + 1) if "429" in str(error) or "403" in str(error) else 3)


def api(params):
    return json.loads(get(API + "?" + urllib.parse.urlencode({**params, "format": "json"})))


PLACE_WORDS = ("outpost", "town", "cities", "city", "mission", "explorable", "dungeon")


def category_titles(category, depth=0, seen=None):
    seen = seen if seen is not None else set()
    if category in seen:
        return []
    seen.add(category)
    titles = []
    params = {"action": "query", "list": "categorymembers", "cmtitle": "Category:" + category, "cmlimit": "500", "cmnamespace": "0|14"}
    while True:
        data = api(params)
        for member in data["query"]["categorymembers"]:
            if member["ns"] == 0:
                titles.append(member["title"])
                continue
            subcategory = member["title"].split(":", 1)[1]
            if depth < 2 and any(word in subcategory.lower() for word in PLACE_WORDS) and "map" not in subcategory.lower():
                titles += category_titles(subcategory, depth + 1, seen)
        if "continue" not in data:
            return titles
        params.update(data["continue"])


def place_key(title):
    name = re.sub(r"\s*\(.*?\)", "", title).strip()
    name = re.sub(r"^the\s+", "", name, flags=re.IGNORECASE)
    return "".join(chr for chr in name.lower() if "a" <= chr <= "z")


def main(out_dir):
    places_dir = os.path.join(out_dir, "places")
    flags_dir = os.path.join(out_dir, "flags")
    os.makedirs(places_dir, exist_ok=True)
    os.makedirs(flags_dir, exist_ok=True)

    chosen = {}
    for category in CATEGORIES if len(os.listdir(places_dir)) < 300 else []:
        members = category_titles(category)
        print(f"{category}: {len(members)}")
        for title in members:
            key = place_key(title)
            if not key or key in SKIPPED_KEYS or title.startswith("List of"):
                continue
            qualified = "(" in title
            if key not in chosen or (chosen[key][1] and not qualified):
                chosen[key] = (title, qualified)

    for title in EXTRA_TITLES:
        chosen.setdefault(place_key(title), (title, False))

    key_by_title = {title: key for key, (title, _) in chosen.items()}
    titles = list(key_by_title)
    missing = []
    not_fetched = []
    for start in range(0, len(titles), 50):
        batch = [title for title in titles[start:start + 50] if not os.path.exists(os.path.join(places_dir, key_by_title[title] + ".jpg"))]
        if not batch:
            continue
        try:
            data = api({"action": "query", "titles": "|".join(batch), "prop": "pageimages", "pithumbsize": str(WIDTH), "redirects": "1"})
        except Exception as error:
            print(f"failed batch: {error}", file=sys.stderr)
            not_fetched += batch
            continue
        query = data["query"]
        back = {entry["to"]: entry["from"] for entry in query.get("normalized", []) + query.get("redirects", [])}
        for page in query["pages"].values():
            title = page.get("title", "")
            original = title
            while original in back and original not in key_by_title:
                original = back[original]
            key = key_by_title.get(original)
            if not key:
                continue
            source = page.get("thumbnail", {}).get("source")
            if not source:
                missing.append(original)
                continue
            time.sleep(1.5)
            try:
                image = Image.open(io.BytesIO(get(source))).convert("RGB")
            except Exception as error:
                print(f"failed {original}: {error}", file=sys.stderr)
                not_fetched.append(original)
                continue
            if "_map" in source.lower():
                image = image.crop((0, 0, image.width, int(image.height * 0.74)))
            image.save(os.path.join(places_dir, key + ".jpg"), quality=82)
        time.sleep(1)

    professions_dir = os.path.join(out_dir, "professions")
    os.makedirs(professions_dir, exist_ok=True)
    for name, path in PROFESSIONS.items():
        target = os.path.join(professions_dir, name + ".png")
        if not os.path.exists(target):
            time.sleep(1.5)
            with open(target, "wb") as file:
                file.write(get(f"https://wiki.guildwars.com/images/{path}-tango-icon-48.png"))

    ui_dir = os.path.join(out_dir, "ui")
    os.makedirs(ui_dir, exist_ok=True)
    names = list(UI_FILES.values())
    url_by_title = {}
    for start in range(0, len(names), 40):
        data = api({"action": "query", "titles": "|".join("File:" + name for name in names[start:start + 40]), "prop": "imageinfo", "iiprop": "url"})
        url_by_title.update({page["title"]: page["imageinfo"][0]["url"] for page in data["query"]["pages"].values() if "imageinfo" in page})
    for key, name in UI_FILES.items():
        url = url_by_title.get("File:" + name)
        if os.path.exists(os.path.join(ui_dir, key + os.path.splitext(name)[1].lower())):
            continue
        if not url:
            print(f"ui missing: {name}")
            continue
        time.sleep(1.5)
        with open(os.path.join(ui_dir, key + os.path.splitext(url)[1].lower()), "wb") as file:
            file.write(get(url))

    for file_name, url in UI_URLS.items():
        with open(os.path.join(ui_dir, file_name), "wb") as file:
            file.write(get(url))

    for start in range(0, len(WEAPON_TITLES), 50):
        data = api({"action": "query", "titles": "|".join(WEAPON_TITLES[start:start + 50]), "prop": "pageimages", "pithumbsize": "160", "redirects": "1"})
        for page in data["query"]["pages"].values():
            source = page.get("thumbnail", {}).get("source")
            key = "weapon_" + re.sub(r"[^a-z]", "", page.get("title", "").lower())
            if not source:
                print(f"weapon missing: {page.get('title')}")
                continue
            time.sleep(1.5)
            with open(os.path.join(ui_dir, key + os.path.splitext(source)[1].lower()), "wb") as file:
                file.write(get(source))

    weapons_dir = os.path.join(ui_dir, "weapons")
    os.makedirs(weapons_dir, exist_ok=True)
    for title in WEAPON_TITLES:
        try:
            data = api({"action": "query", "titles": title, "prop": "images", "imlimit": "50", "redirects": "1"})
        except Exception as error:
            print(f"weapon images failed {title}: {error}", file=sys.stderr)
            continue
        files = [image["title"] for page in data["query"]["pages"].values() for image in page.get("images", []) if image["title"].lower().endswith(".png")]
        if not files:
            continue
        info = api({"action": "query", "titles": "|".join(files), "prop": "imageinfo", "iiprop": "url"})
        key = re.sub(r"[^a-z]", "", title.lower())
        for page in info["query"]["pages"].values():
            if "imageinfo" not in page:
                continue
            name = re.sub(r"[^a-z0-9]", "", page["title"].lower().removeprefix("file:").removesuffix(".png"))
            target = os.path.join(weapons_dir, f"{key}__{name}.png")
            if os.path.exists(target):
                continue
            time.sleep(1.5)
            with open(target, "wb") as file:
                file.write(get(page["imageinfo"][0]["url"]))
        time.sleep(1)

    for code in FLAGS:
        with open(os.path.join(flags_dir, code + ".png"), "wb") as file:
            file.write(get(f"https://flagcdn.com/w40/{code}.png"))

    with open(os.path.join(out_dir, "places_missing.txt"), "w" if missing else "a", encoding="utf-8") as file:
        file.write("\n".join(sorted(missing)) + "\n" if missing else "")
    print(f"images: {len(os.listdir(places_dir))}, missing: {len(missing)}, not fetched (rerun to retry): {len(not_fetched)}")


if __name__ == "__main__":
    main(sys.argv[1])
