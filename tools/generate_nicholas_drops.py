import json
import re
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CYCLE_SOURCE = ROOT / "GWToolboxdll/Windows/DailyQuestsWindow.cpp"
MAPS_HEADER = ROOT / "Dependencies/GWCA/include/GWCA/Constants/Maps.h"
OUTPUT = ROOT / "GWToolboxdll/Windows/NicholasDrops.h"
WIKI = "https://wiki.guildwars.com/index.php?title={}&action=raw"

CRAFTED_FROM = {
    "Herring": "Bog Skale Fin",
    "Mandragor Root Cake": "Mandragor Root",
    "Drake Kabob": "Chunk of Drake Flesh",
    "Bowl of Skalefin Soup": "Skale Fin",
    "Pahnai Salad": "Iboga Petal",
    "Bottle of Vabbian Wine": "Sentient Spore",
}
NOT_DROPPED = {"Red Iris Flower", "Dwarven Ale"}
NOT_A_DROP = re.compile(r"collector|trader|craft|salvag|purchas|chest|treasure|reward|quest|sack|no \[\[creature|merchant|bosses|low level", re.I)


def fetch(title):
    url = WIKI.format(urllib.parse.quote(title.replace(" ", "_")))
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "gwtoolbox-nicholas-drops"})) as response:
        text = response.read().decode("utf-8")
    time.sleep(0.3)
    return text


def plain(text):
    text = re.sub(r"\{\{[^}]*\}\}", "", text)
    text = re.sub(r"\[\[([^\]|]+)\|([^\]]+)\]\]", r"\2", text)
    text = re.sub(r"\[\[([^\]]+)\]\]", r"\1", text)
    text = re.sub(r"\(.*?\)", "", text)
    text = re.sub(r"<[^>]+>", "", text)
    return text.strip(" '*:;.")


def droppers(page_text):
    heading = re.search(r"^==\s*(Acquisition|Drops|Dropped by)\s*==\s*$", page_text, re.M)
    if not heading:
        return []
    rest = page_text[heading.end():]
    next_heading = re.search(r"^==[^=]", rest, re.M)
    section = (rest[:next_heading.start()] if next_heading else rest).split("\n===")[0]
    bullets = [line for line in section.splitlines() if line.startswith("*")]
    names, parents = [], []
    for i, line in enumerate(bullets):
        depth = len(line) - len(line.lstrip("*"))
        text = line[depth:].strip()
        parents = parents[:depth - 1] + [text]
        following = bullets[i + 1] if i + 1 < len(bullets) else ""
        if len(following) - len(following.lstrip("*")) > depth or depth < 2:
            continue
        if any(NOT_A_DROP.search(parent) for parent in parents):
            continue
        name = re.sub(r"\s*-\s*level.*$", "", plain(text))
        name = re.sub(r"^\d+\s+", "", re.sub(r"\d+$", "", name)).strip()
        if ":" in name or len(name.split()) > 4 or not name[:1].isupper() or name in names:
            continue
        names.append(name)
    return names


FARM_START = re.compile(r"\b(?:Start(?:ing)?|Enter(?:ing)?|Exit(?:ing)?|Leav(?:e|ing))\s+(?:from\s+|at\s+|in\s+)?(?:the\s+)?(?:\[\[)?"
                        r"([A-Z][^\]|.,;(\n]+?)(?:\]\]|\||[.,;(\n]| and | to | then | head| towards)")


def map_resolver():
    names = set(re.findall(r"^\s+(\w+)(?:\s*=\s*\d+)?,", MAPS_HEADER.read_text(encoding="utf-8"), re.M))

    def resolve(title, want_outpost):
        if not title:
            return None
        kind = re.search(r"\((explorable area|explorable|outpost|mission)\)", title)
        base = re.sub(r"[^A-Za-z0-9 ]", "", title[:kind.start()] if kind else title).strip().replace(" ", "_")
        bases = [base, "The_" + base, base.removeprefix("The_")]
        if kind and kind.group(1).startswith("explorable"):
            suffixes = ["_explorable", ""]
        elif kind:
            suffixes = ["_outpost", "", "_outpost_mission"]
        elif want_outpost:
            suffixes = ["_outpost", "", "_outpost_mission"]
        else:
            suffixes = ["", "_explorable", "_outpost", "_outpost_mission"]
        for candidate_base in bases:
            for suffix in suffixes:
                if candidate_base + suffix in names:
                    return candidate_base + suffix
        if want_outpost:
            longer = sorted(n for n in names if n.startswith(base + "_") and n.endswith("_outpost") and n.count("_outpost") == 1)
            if longer:
                return min(longer, key=len)
        return None

    return resolve


def farm_spot(page_text, resolve):
    heading = re.search(r"^===?\s*Farming\s*===?\s*$", page_text, re.M)
    if not heading:
        return None, None
    rest = page_text[heading.end():]
    end = re.search(r"^==[^=]", rest, re.M)
    section = rest[:end.start()] if end else rest
    first = re.search(r"^(?:;|====?)\s*\[\[([^\]|]+)", section, re.M)
    if not first:
        return None, None
    body = section[first.end():]
    following = re.search(r"^(?:;|====?)\s*\[\[", body, re.M)
    start = FARM_START.search(body[:following.start()] if following else body)
    return resolve(first.group(1), False), resolve(start.group(1).strip() if start else None, True)


def map_id(name):
    return f"MapID::{name}" if name else "MapID::None"


def main():
    resolve = map_resolver()
    cycle_text = fetch("Nicholas the Traveler/Cycle/2")
    wiki_items = [re.search(r"\[\[([^\]|]+)", row).group(1)
                  for row in re.findall(r"\{\{Nicholas the Traveler research\|[^|]*\|\d+\|([^|]*)\|", cycle_text)]
    source = CYCLE_SOURCE.read_text(encoding="utf-8")
    start = source.index("nicholas_cycles[] = {")
    enc_names = re.findall(r"\{GW::EncStrings::(\w+), \d+, MapID::\w+\}", source[start:source.index("};", start)])
    if len(enc_names) != len(wiki_items):
        sys.exit(f"cycle mismatch: {len(enc_names)} in code, {len(wiki_items)} on the wiki")
    rows = []
    for enc_name, item in zip(enc_names, wiki_items):
        page = fetch(CRAFTED_FROM.get(item, item))
        creatures = [] if item in NOT_DROPPED else droppers(page)
        farm, start = farm_spot(page, resolve)
        rows.append(f'        {{GW::EncStrings::{enc_name}, {json.dumps("|".join(creatures), ensure_ascii=True)}, {map_id(farm)}, {map_id(start)}}},')
        print(f"{item}: {', '.join(creatures) or '-'} | farm {farm} from {start}")
    OUTPUT.write_text(
        "// Generated by tools/generate_nicholas_drops.py from the Guild Wars Wiki.\n"
        "#pragma once\n\n"
        "#include <GWCA/Constants/Maps.h>\n\n"
        "#include <Constants/EncStrings.h>\n\n"
        "namespace NicholasDrops {\n"
        "    using GW::Constants::MapID;\n\n"
        "    struct Entry {\n"
        "        const wchar_t* item;\n"
        "        const char* creatures;\n"
        "        MapID farm_map;\n"
        "        MapID farm_outpost;\n"
        "    };\n\n"
        "    inline const Entry entries[] = {\n" + "\n".join(rows) + "\n    };\n}\n",
        encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
