#!/usr/bin/env python3
"""The Easy Chat picker's word order, computed from pret's tables and the catalog.

pret files every Easy Chat word under the English initial and sorts it by the
English text (the `gEasyChatWordsByLetter_*` lists for the alphabetical mode,
`alphabeticalOrder` for a group). In PT-BR (patch 0262) the picker orders by the
Portuguese text instead, ignoring case and accents. This script is the
independent oracle for that code: it reads the same tables and the catalog,
orders them with Python's Unicode rules (src/easy_chat.c folds with the
charmap's codes), and prints the word IDs the picker should list.

  easychat_order.py list PRET --lang en|pt-BR [--catalog DIR]
      the expected lists, in the game's dump format ("easychat: letter 3: 0123 ...")
  easychat_order.py check PRET --lang en|pt-BR LOG [--catalog DIR]
      every picker opening in LOG (a boot.log or a run's stderr, written with
      ESMERALDA_EASYCHAT_DUMP set) must list exactly the expected words
  easychat_order.py summary PRET [--catalog DIR]
      how many words each letter holds in English and in Portuguese

The expected lists are for a save with every group unlocked (game cleared, every
Pokemon seen, the National Pokedex), except the trendy sayings, which a save
unlocks one by one. IDs are (group << 9) | index, as in the save.
"""
from __future__ import annotations

import argparse
import re
import sys
import unicodedata
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import catalog  # noqa: E402

HERE = Path(__file__).resolve().parents[2]
MASK_BITS = 9
GROUP_POKEMON, GROUP_MOVE_1, GROUP_MOVE_2, GROUP_TRENDY, GROUP_NATIONAL = 0, 18, 19, 20, 21
NUM_LETTERS = 27  # Others, A to Z


def defines(*paths: Path) -> dict[str, str]:
    names: dict[str, str] = {}
    for path in paths:
        for m in re.finditer(r'^#define[ \t]+(\w+)[ \t]+(.+?)[ \t]*(?://.*)?$', path.read_text(), re.M):
            names[m.group(1)] = m.group(2)
    return names


def evaluate(names: dict[str, str], name: str) -> int:
    expr = names[name]
    for _ in range(12):
        expr = re.sub(r'\b[A-Za-z_]\w*\b', lambda w: f'({names[w.group(0)]})' if w.group(0) in names else w.group(0), expr)
    return int(eval(expr, {}))


class Tables:
    """Every Easy Chat word of the pret tree, by ID."""

    def __init__(self, pret: Path, lang: str, catalog_dir: Path):
        self.lang = lang
        names = defines(pret / 'include/constants/easy_chat.h', pret / 'include/constants/species.h',
                        pret / 'include/constants/moves.h')
        self.names = names
        data = pret / 'src/data/easy_chat'
        recs = catalog.load(catalog_dir) if lang == 'pt-BR' else {}

        def translated(key: str, english: str) -> str:
            rec = recs.get(key)
            return rec.pt if rec is not None and rec.has_pt else english

        # id -> (english text, text in the language)
        self.text: dict[int, tuple[str, str]] = {}
        self.enabled: dict[int, bool] = {}
        self.group_order: dict[int, list[int]] = {}   # a word group: ids in the English order
        self.group_values: dict[int, list[int]] = {}  # species and move groups: ids in list order

        sources = {f.name: f.read_text() for f in sorted(data.glob('easy_chat_group_*.h'))}
        english = {m.group(1): m.group(2) for text in sources.values()
                   for m in re.finditer(r'const u8 (gEasyChatWord_\w+)\[\] = _\("(.*?)"\);', text)}
        groups_h = (data / 'easy_chat_groups.h').read_text()
        group_array = {}
        for m in re.finditer(r'\[(EC_GROUP_\w+)\]\s*=\s*\{\s*\.wordData = \{\.(words|valueList) = (\w+)\}', groups_h):
            group_array[evaluate(names, m.group(1))] = (m.group(2), m.group(3))

        for number, (kind, array) in sorted(group_array.items()):
            if kind == 'valueList':
                body = next(t for t in sources.values() if f'{array}[]' in t)
                body = body.split(f'{array}[] = {{', 1)[1].split('};', 1)[0]
                ids = []
                for sym in re.findall(r'\b(SPECIES_\w+|MOVE_\w+)\b', body):
                    ids.append((number << MASK_BITS) | evaluate(names, sym))
                self.group_values[number] = ids
                continue
            body = next(t for t in sources.values() if f'{array}[]' in t)
            body = body.split(f'{array}[] = {{', 1)[1].split('\n};', 1)[0]
            alphabetical: dict[int, int] = {}
            for m in re.finditer(r'\[EC_INDEX\((EC_WORD_\w+)\)\]\s*=\s*\{\s*\.text = (\w+),\s*'
                                 r'\.alphabeticalOrder = EC_INDEX\((EC_WORD_\w+)\),\s*\.enabled = (\w+),', body):
                word = evaluate(names, m.group(1))
                index = word & ((1 << MASK_BITS) - 1)
                alphabetical[index] = evaluate(names, m.group(3)) & ((1 << MASK_BITS) - 1)
                self.text[word] = (english[m.group(2)], translated(m.group(2), english[m.group(2)]))
                self.enabled[word] = m.group(4) == 'TRUE'
            self.group_order[number] = [(number << MASK_BITS) | alphabetical[i] for i in range(len(alphabetical))]

        species = {m.group(1): m.group(2) for m in re.finditer(
            r'\[(SPECIES_\w+)\] = _\("(.*?)"\)', (pret / 'src/data/text/species_names.h').read_text())}
        moves = {m.group(1): m.group(2) for m in re.finditer(
            r'\[(MOVE_\w+)\] = _\("(.*?)"\)', (pret / 'src/data/text/move_names.h').read_text())}
        species_by_value = {evaluate(names, name): text for name, text in species.items()}
        move_by_value = {evaluate(names, name): (name, text) for name, text in moves.items()}
        for number in (GROUP_POKEMON, GROUP_NATIONAL):
            for word in self.group_values[number]:
                en = species_by_value[word & 0x1FF]
                self.text[word] = (en, en)
        for number in (GROUP_MOVE_1, GROUP_MOVE_2):
            for word in self.group_values[number]:
                name, en = move_by_value[word & 0x1FF]
                self.text[word] = (en, translated(f'gMoveNames[{name}]', en))

        # The alphabetical lists, as SetUnlockedWordsByAlphabet reads them.
        lists = {}
        for m in re.finditer(r'const u16 gEasyChatWordsByLetter_(\w+)\[\] = \{(.*?)\n\};',
                             (data / 'easy_chat_words_by_letter.h').read_text(), re.S):
            lists[m.group(1)] = m.group(2)
        self.by_letter: list[list[list[int]]] = []  # letter -> entries -> candidate ids
        for letter in ['Others'] + [chr(c) for c in range(ord('A'), ord('Z') + 1)]:
            tokens = [t.strip() for t in lists[letter].replace('DOUBLE_SPECIES_NAME', 'DOUBLE,').split(',') if t.strip()]
            entries, i = [], 0
            while i < len(tokens):
                if tokens[i] == 'DOUBLE':
                    entries.append([self.word_id(tokens[i + 1]), self.word_id(tokens[i + 2])])
                    i += 3
                else:
                    entries.append([self.word_id(tokens[i])])
                    i += 1
            self.by_letter.append(entries)

    def word_id(self, token: str) -> int:
        m = re.fullmatch(r'EC_(POKEMON_NATIONAL|POKEMON|MOVE2|MOVE)\((\w+)\)', token)
        if not m:
            return evaluate(self.names, token)
        group = {'POKEMON': GROUP_POKEMON, 'POKEMON_NATIONAL': GROUP_NATIONAL, 'MOVE': GROUP_MOVE_1,
                 'MOVE2': GROUP_MOVE_2}[m.group(1)]
        prefix = 'SPECIES_' if group in (GROUP_POKEMON, GROUP_NATIONAL) else 'MOVE_'
        return (group << MASK_BITS) | evaluate(self.names, prefix + m.group(2))

    def shown(self, word: int) -> str:
        return self.text[word][1 if self.lang == 'pt-BR' else 0]

    def unlocked(self, word: int) -> bool:
        """With every group but the trendy sayings unlocked and every species seen."""
        group = word >> MASK_BITS
        if group == GROUP_TRENDY:
            return False
        if group in (GROUP_POKEMON, GROUP_NATIONAL, GROUP_MOVE_1, GROUP_MOVE_2):
            return True
        return self.enabled[word]


def fold(text: str) -> list[int]:
    """The sort key: case and accents ignored, a space (1) and other punctuation (2) before
    digits and letters, the end of the text (0) before everything. {PK} and {POKEBLOCK} sort as P."""
    text = text.replace('{PK}', 'P').replace('{POKEBLOCK}', 'P')
    key = []
    for ch in text:
        base = unicodedata.normalize('NFD', ch)[0].upper()
        if ch == ' ':
            key.append(1)
        elif 'A' <= base <= 'Z' or '0' <= base <= '9':
            key.append(ord(base))
        else:
            key.append(2)
    return key


def letter_of(text: str) -> int:
    key = fold(text)
    return key[0] - ord('A') + 1 if key and ord('A') <= key[0] <= ord('Z') else 0


def alphabet(t: Tables) -> list[list[int]]:
    """What the picker lists for each letter."""
    english = []  # the English lists, as the game builds them: the first unlocked candidate of each entry
    for entries in t.by_letter:
        letter = []
        for candidates in entries:
            word = next((w for w in candidates if t.unlocked(w)), None)
            if word is not None:
                letter.append(word)
        english.append(letter)
    if t.lang != 'pt-BR':
        return english
    flat = [w for letter in english for w in letter]
    flat.sort(key=lambda w: fold(t.shown(w)))  # stable: equal texts keep the English order
    lists: list[list[int]] = [[] for _ in range(NUM_LETTERS)]
    for w in flat:
        lists[letter_of(t.shown(w))].append(w)
    return lists


def groups(t: Tables) -> dict[int, list[int]]:
    """What the picker lists for each unlocked group in group mode."""
    out = {}
    for number in sorted({*t.group_order, *t.group_values}):
        if number == GROUP_TRENDY:
            continue
        if number in t.group_values:
            words = [w for w in t.group_values[number] if t.unlocked(w)]
        else:
            words = [w for w in t.group_order[number] if t.unlocked(w)]
        if t.lang == 'pt-BR' and number not in (GROUP_POKEMON, GROUP_NATIONAL):
            words.sort(key=lambda w: fold(t.shown(w)))
        out[number] = words
    return out


def render(t: Tables) -> dict[str, str]:
    lines = {}
    for i, words in enumerate(alphabet(t)):
        lines[f'letter {i}'] = ' '.join(f'{w:04x}' for w in words)
    for number, words in groups(t).items():
        lines[f'group {number}'] = ' '.join(f'{w:04x}' for w in words)
    return lines


def parse_log(path: Path) -> list[dict[str, str]]:
    """Each picker opening in a log: its letter and group lines."""
    openings: list[dict[str, str]] = []
    for raw in path.read_text(errors='replace').splitlines():
        m = re.match(r'easychat: (letter|group) (\d+):\s*(.*)$', raw)
        if not m:
            continue
        key = f'{m.group(1)} {m.group(2)}'
        if key == 'letter 0':
            openings.append({})
        if not openings:
            raise SystemExit(f'{path}: {key} before the first letter 0')
        openings[-1][key] = ' '.join(m.group(3).split())
    return openings


def check(t: Tables, log: Path) -> int:
    expected = render(t)
    openings = parse_log(log)
    if not openings:
        print(f'{log}: no easychat dump (was ESMERALDA_EASYCHAT_DUMP set?)')
        return 1
    bad = 0
    for n, opening in enumerate(openings):
        for key in sorted(set(expected) | set(opening), key=lambda k: (k.split()[0], int(k.split()[1]))):
            if opening.get(key) != expected.get(key):
                bad += 1
                got, want = (opening.get(key) or '').split(), (expected.get(key) or '').split()
                first = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
                print(f'opening {n + 1}: {key}: {len(got)} words, expected {len(want)}; first difference at {first}')
    words = sum(len(v.split()) for k, v in expected.items() if k.startswith('letter'))
    print(f'{t.lang}: {len(openings)} opening(s), {words} words in {NUM_LETTERS} letters, '
          f'{sum(1 for k in expected if k.startswith("group"))} groups: '
          f'{"ok" if not bad else f"{bad} list(s) differ"}')
    return 1 if bad else 0


def summary(pret: Path, catalog_dir: Path) -> None:
    en, pt = alphabet(Tables(pret, 'en', catalog_dir)), alphabet(Tables(pret, 'pt-BR', catalog_dir))
    print('letter  English  Portuguese')
    for i in range(NUM_LETTERS):
        print(f'{"Others" if i == 0 else chr(ord("A") + i - 1):>6}  {len(en[i]):7}  {len(pt[i]):10}')
    print(f'{"total":>6}  {sum(map(len, en)):7}  {sum(map(len, pt)):10}')


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('command', choices=['list', 'check', 'summary'])
    ap.add_argument('pret', type=Path)
    ap.add_argument('log', type=Path, nargs='?')
    ap.add_argument('--lang', choices=['en', 'pt-BR'], default='en')
    ap.add_argument('--catalog', type=Path, default=HERE / 'translations/pt-BR')
    args = ap.parse_intermixed_args()
    if args.command == 'summary':
        summary(args.pret, args.catalog)
        return 0
    t = Tables(args.pret, args.lang, args.catalog)
    if args.command == 'list':
        for key, value in render(t).items():
            print(f'easychat: {key}: {value}')
        return 0
    if args.log is None:
        ap.error('check needs a LOG')
    return check(t, args.log)


if __name__ == '__main__':
    sys.exit(main())
