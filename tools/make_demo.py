"""
Citadel -- writes the demonstration data the screenshots show: three conversations and two
memories in English, Spanish or Japanese, in the folder layout of --data (data/conversations,
data/memories, config/settings.ini), and shot.json with the state Ollama is shown in (its models,
the one loaded) and the memory the model drafts after /save, so the pictures need no Ollama.
Nothing of the computer it runs on goes into them.
Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
Date: November 30, 2026
SPDX-License-Identifier: GPL-2.0-only

    python3 tools/make_demo.py <folder> <en|es|ja> [--empty]

--empty leaves the conversations out (the welcome screen).
"""

import json
import sys
from pathlib import Path

TEXT = {
    "en": {
        "sort_title": "Sorting names in Python",
        "q1": "How do I sort a list of names in Python, ignoring upper and lower case?",
        "a1": "Use `sorted()` with `str.casefold` as the key:\n\n```python\nnames = [\"bob\", \"Alice\", \"carol\"]\nprint(sorted(names, key=str.casefold))\n```\n\n"
              "- `sorted()` returns a **new** list; `names.sort(key=str.casefold)` sorts in place.\n"
              "- `casefold()` is stronger than `lower()` for letters such as the German ß.",
        "q2": "How many times does the letter r appear in the word strawberry? Only the number.",
        "t2": "The word is s-t-r-a-w-b-e-r-r-y. The r is in position 3, 8 and 9.\nThat makes three.",
        "a2": "3",
        "trip_title": "Kyoto trip in March",
        "q3": "Which day is better for the Fushimi Inari shrine?",
        "a3": "A weekday early in the morning: the gates are quieter before 8 am.",
        "readme_title": "Translate the README intro",
        "q4": "Translate into Spanish: `make check` runs the tests.",
        "a4": "`make check` ejecuta las pruebas.",
        "mem1": ("python-style.md", "How I like Python code: style and tools",
                 "# Python style\n_Updated: 2026-11-28 | Model: qwen3-8b-32k:latest_\n\n- Type hints on public functions.\n- f-strings, never `%`.\n- Tests with pytest.\n"),
        "draft": ("sorting-names-python.md", "Sorting names in Python: str.casefold as the key",
                  "# Sorting names in Python\n_Updated: 2026-11-29 | Model: qwen3-8b-32k:latest_\n\n"
                  "- `sorted(names, key=str.casefold)` sorts ignoring upper and lower case and returns a new list.\n"
                  "- `names.sort(key=str.casefold)` sorts the same list in place.\n"
                  "- `casefold()` handles letters such as the German ß better than `lower()`.\n"),
        "mem2": ("kyoto-trip.md", "Kyoto trip in March: dates and bookings",
                 "# Kyoto trip\n_Updated: 2026-11-26 | Model: qwen3-8b-32k:latest_\n\n- March 3 to 9.\n- Hotel near Kyoto station.\n"),
    },
    "es": {
        "sort_title": "Ordenar nombres en Python",
        "q1": "¿Cómo ordeno una lista de nombres en Python sin distinguir mayúsculas y minúsculas?",
        "a1": "Usa `sorted()` con `str.casefold` como clave:\n\n```python\nnombres = [\"bea\", \"Ana\", \"carla\"]\nprint(sorted(nombres, key=str.casefold))\n```\n\n"
              "- `sorted()` devuelve una lista **nueva**; `nombres.sort(key=str.casefold)` ordena la misma lista.\n"
              "- `casefold()` es más completo que `lower()` para letras como la ß alemana.",
        "q2": "¿Cuántas veces aparece la letra r en la palabra ferrocarril? Solo el número.",
        "t2": "La palabra es f-e-r-r-o-c-a-r-r-i-l. Hay r en las posiciones 3, 4, 8 y 9.\nSon cuatro.",
        "a2": "4",
        "trip_title": "Viaje a Kioto en marzo",
        "q3": "¿Qué día conviene para el santuario Fushimi Inari?",
        "a3": "Un día de semana temprano: antes de las 8 los portales están más tranquilos.",
        "readme_title": "Traducir la introducción del README",
        "q4": "Traduce al inglés: `make check` ejecuta las pruebas.",
        "a4": "`make check` runs the tests.",
        "mem1": ("estilo-python.md", "Cómo me gusta el código Python: estilo y herramientas",
                 "# Estilo Python\n_Updated: 2026-11-28 | Model: qwen3-8b-32k:latest_\n\n- Anotaciones de tipo en las funciones públicas.\n- f-strings, nunca `%`.\n- Pruebas con pytest.\n"),
        "draft": ("ordenar-nombres-python.md", "Ordenar nombres en Python: str.casefold como clave",
                  "# Ordenar nombres en Python\n_Updated: 2026-11-29 | Model: qwen3-8b-32k:latest_\n\n"
                  "- `sorted(nombres, key=str.casefold)` ordena sin distinguir mayúsculas y minúsculas y devuelve una lista nueva.\n"
                  "- `nombres.sort(key=str.casefold)` ordena la misma lista.\n"
                  "- `casefold()` trata mejor que `lower()` letras como la ß alemana.\n"),
        "mem2": ("viaje-kioto.md", "Viaje a Kioto en marzo: fechas y reservas",
                 "# Viaje a Kioto\n_Updated: 2026-11-26 | Model: qwen3-8b-32k:latest_\n\n- Del 3 al 9 de marzo.\n- Hotel cerca de la estación.\n"),
    },
    "ja": {
        "sort_title": "Python で名前を並べ替える",
        "q1": "Python で名前のリストを、大文字と小文字を区別せずに並べ替えるには?",
        "a1": "`sorted()` のキーに `str.casefold` を指定します:\n\n```python\nnames = [\"bob\", \"Alice\", \"carol\"]\nprint(sorted(names, key=str.casefold))\n```\n\n"
              "- `sorted()` は**新しい**リストを返します。`names.sort(key=str.casefold)` は元のリストを並べ替えます。\n"
              "- `casefold()` は、ドイツ語の ß のような文字にも `lower()` より強く対応します。",
        "q2": "strawberry という単語に r は何回出てきますか? 数字だけで答えてください。",
        "t2": "単語は s-t-r-a-w-b-e-r-r-y。r は 3、8、9 番目にあります。\nつまり 3 回です。",
        "a2": "3",
        "trip_title": "3 月の京都旅行",
        "q3": "伏見稲荷大社に行くなら何曜日がいいですか?",
        "a3": "平日の早朝がおすすめです。朝 8 時前なら鳥居の道も空いています。",
        "readme_title": "README の導入部を翻訳",
        "q4": "英語に翻訳してください: `make check` でテストを実行します。",
        "a4": "`make check` runs the tests.",
        "mem1": ("python-style.md", "Python コードの好み: スタイルとツール",
                 "# Python のスタイル\n_Updated: 2026-11-28 | Model: qwen3-8b-32k:latest_\n\n- 公開関数には型ヒント。\n- f-string を使い、`%` は使わない。\n- テストは pytest。\n"),
        "draft": ("python-sort-names.md", "Python で名前を並べ替える: キーに str.casefold",
                  "# Python で名前を並べ替える\n_Updated: 2026-11-29 | Model: qwen3-8b-32k:latest_\n\n"
                  "- `sorted(names, key=str.casefold)` は大文字と小文字を区別せずに並べ替え、新しいリストを返す。\n"
                  "- `names.sort(key=str.casefold)` は元のリストを並べ替える。\n"
                  "- `casefold()` はドイツ語の ß のような文字を `lower()` よりうまく扱う。\n"),
        "mem2": ("kyoto-trip.md", "3 月の京都旅行: 日程と予約",
                 "# 京都旅行\n_Updated: 2026-11-26 | Model: qwen3-8b-32k:latest_\n\n- 3 月 3 日から 9 日。\n- 京都駅近くのホテル。\n"),
    },
}

MODEL = "qwen3-8b-32k:latest"
MODELS = [MODEL, "gemma3:12b"]          # what the status line and the model list show


def message(i, role, content, date, **extra):
    m = {"id": f"00000000-0000-4000-8000-{i:012d}", "role": role, "content": content, "thinking": "",
         "attachments": [], "reasoned": False, "stopped": False, "date": date}
    m.update(extra)
    return m


def stats(tokens, tps, seconds):
    return {"model": MODEL, "tokens": tokens, "tokensPerSecond": tps, "seconds": seconds}


def conversation(n, title, created, updated, messages):
    return {"id": f"00000000-0000-4000-9000-{n:012d}", "title": title, "created": created, "updated": updated, "messages": messages}


def main():
    root, lang = Path(sys.argv[1]), sys.argv[2]
    t = TEXT[lang]
    conv = root / "data" / "conversations"
    mem = root / "data" / "memories"
    conv.mkdir(parents=True, exist_ok=True)
    mem.mkdir(parents=True, exist_ok=True)
    (root / "config").mkdir(parents=True, exist_ok=True)
    (root / "config" / "settings.ini").write_text(f"[settings]\nModel={MODEL}\n", encoding="utf-8")
    index = []
    for file, topic, body in (t["mem1"], t["mem2"]):
        (mem / file).write_text(body, encoding="utf-8")
        index.append(f"`{file}` — {topic}")
    (mem / "_index.md").write_text("\n".join(index) + "\n", encoding="utf-8")
    file, topic, body = t["draft"]
    shot = {"models": MODELS, "loaded": MODEL, "draft": {"file": file, "index": topic, "content": body}}
    (root / "shot.json").write_text(json.dumps(shot, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    if "--empty" in sys.argv:
        return
    day = "2026-11-29T"
    convs = [
        conversation(1, t["sort_title"], day + "10:00:00Z", day + "10:06:00Z", [
            message(1, "Memory", t["mem1"][2], day + "10:00:00Z", memoryFile=t["mem1"][0]),
            message(2, "User", t["q1"], day + "10:01:00Z"),
            message(3, "Assistant", t["a1"], day + "10:01:09Z", stats=stats(118, 17.4, 8.3)),
            message(4, "User", t["q2"], day + "10:05:00Z"),
            message(5, "Assistant", t["a2"], day + "10:05:41Z", thinking=t["t2"], reasoned=True, stats=stats(402, 17.1, 41.2)),
        ]),
        conversation(2, t["trip_title"], "2026-11-26T08:00:00Z", "2026-11-26T08:02:00Z", [
            message(6, "User", t["q3"], "2026-11-26T08:00:00Z"),
            message(7, "Assistant", t["a3"], "2026-11-26T08:00:05Z", stats=stats(31, 17.9, 2.4)),
        ]),
        conversation(3, t["readme_title"], "2026-11-24T15:00:00Z", "2026-11-24T15:01:00Z", [
            message(8, "User", t["q4"], "2026-11-24T15:00:00Z"),
            message(9, "Assistant", t["a4"], "2026-11-24T15:00:02Z", stats=stats(9, 18.2, 0.9)),
        ]),
    ]
    for c in convs:
        (conv / (c["id"].upper() + ".json")).write_text(json.dumps(c, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


main()
