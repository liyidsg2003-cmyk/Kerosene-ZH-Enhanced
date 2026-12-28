"""Offline coverage checks for the Chinese release. Run with python tests/zh_locale_test.py."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
sys.path.insert(0, str(ROOT / "tools"))
from validate_locales import FORMAT, read


def text_key(source):
    value = 14695981039346656037
    for byte in source.encode("utf-8"):
        value = ((value ^ byte) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return f"text.{value:016X}"


def main():
    english, en_duplicates = read(DATA / "locales/en-US.ini")
    chinese, zh_duplicates = read(DATA / "locales/zh-CN.ini")
    assert not en_duplicates and not zh_duplicates
    for key, source in english.items():
        assert chinese.get(key, "").strip(), key
        if key.startswith("text."):
            assert key == text_key(source), (key, source)
        assert FORMAT.findall(source) == FORMAT.findall(chinese[key]), key
    for key in chinese.keys() - english.keys():
        assert not FORMAT.findall(chinese[key]), key
    for table, domain, column in (("peds", "ped", 1), ("vehicles", "vehicle", 1), ("locations", "location", 0)):
        rows = (DATA / (table + ".txt")).read_text(encoding="utf-8-sig").splitlines()
        labels = {}
        for row in rows:
            if not row.strip() or row.lstrip().startswith("#"):
                continue
            identifier = row.split("|")[column].strip()
            label = chinese[f"name.{domain}.{identifier}"]
            if domain == "ped":
                assert labels.setdefault(label, identifier) == identifier, (label, identifier)
    # The editor loads its own catalog outside the normal menu text table.
    objects = {}
    for row in (DATA / "objects.txt").read_text(encoding="utf-8-sig").splitlines():
        if not row.strip() or row.lstrip().startswith("#"):
            continue
        category, model, *_ = (part.strip() for part in row.split("|"))
        for domain, identifier in (("object_category", category), ("object", model)):
            key = f"name.{domain}.{identifier}"
            assert english[key] == identifier, key
            assert any("\u4e00" <= c <= "\u9fff" for c in chinese[key]), key
        label = chinese["name.object." + model]
        assert objects.setdefault(label, model) == model, (label, model)
    print(f"PASS: {len(objects)} distinct Chinese object labels")
    for source in ("SPOONER", "Hit ’N Run VC", "Animal Crackers", "Thrillbilly", "] faster", "] slower",
                   "Num +/- speed", "PASS", "STALL", "READY", "LAUNCH", "JAKE", "AUTO", "MANUAL"):
        assert any("\u4e00" <= c <= "\u9fff" for c in chinese[text_key(source)]), source
    print(f"PASS: {len(english)} locale keys, model and location tables, HUD and race labels")


if __name__ == "__main__":
    main()
