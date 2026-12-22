#!/usr/bin/env python3
"""Bot ladder: headless AI-vs-AI matches between the difficulty levels, rated with Elo.

  scripts/warpzone/bot-ladder.py [--games 60] [--jobs 10] [--install DIR] [--data DIR]
        [--results scratch/ladder/results.jsonl] [--minutes 45] [--write-header]

Runs `cnc-generals -botMatch ...` (see Core/GameEngine/Include/Common/BotMatch.h)
--games times per pairing of easy/medium/hard, random factions (all generals), on
the 1v1 maps below, seeds 1..N, slots swapped every other game. Results go to a
JSONL file (one match per line); a rerun only plays the matches still missing.
The ratings are a maximum-likelihood Elo fit (Bradley-Terry, 400-point scale,
one virtual draw per pairing so a level that always wins stays finite), Easy
anchored at 1000. --write-header writes them into
Core/GameEngine/Include/Common/BotRatings.h, which the skirmish menu and the
player's own skirmish rating use. --rate-only rates an existing results file.
"""
import argparse
import concurrent.futures
import itertools
import json
import math
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LEVELS = ["easy", "medium", "hard"]
MAPS = [
    "maps\\tournament desert\\tournament desert.map",
    "maps\\tournament plains\\tournament plains.map",
    "maps\\dust devil\\dust devil.map",
    "maps\\desert fury\\desert fury.map",
    "maps\\flash fire\\flash fire.map",
    "maps\\killing fields\\killing fields.map",
    "maps\\leipzig lowlands\\leipzig lowlands.map",  # not scorched earth: its AIs never build
    "maps\\winding river\\winding river.map",
    "maps\\winter wolf\\winter wolf.map",
    "maps\\sand serpent\\sand serpent.map",
]
ANCHOR = ("easy", 1000.0)


def match_key(m):
    return (m["a"], m["b"], m["seed"])


def plan(games):
    out = []
    for a, b in itertools.combinations(LEVELS, 2):
        for seed in range(1, games + 1):
            first, second = (a, b) if seed % 2 else (b, a)
            out.append({"a": a, "b": b, "seed": seed, "map": MAPS[seed % len(MAPS)],
                        "slots": [first, second]})
    return out


def play(args, m):
    fd, out = tempfile.mkstemp(prefix="botmatch-", suffix=".json")
    os.close(fd)
    cmd = [os.path.join(args.install, "cnc-generals"), "--data", args.data,
           "-botMatch", m["map"], "-botPlayers", ",".join(s + ":random" for s in m["slots"]),
           "-botSeed", str(m["seed"]), "-botMinutes", str(args.minutes), "-botOut", out]
    env = dict(os.environ, CNC_NO_WARPZONE="1", SDL_AUDIO_DRIVER="dummy")
    if args.xdg:
        env["XDG_DATA_HOME"] = args.xdg
    try:
        rc = subprocess.run(cmd, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                            timeout=args.minutes * 60).returncode
        with open(out) as f:
            r = json.load(f)
    except Exception as e:  # a crash or a hang: no result for this match
        print(f"  {m['slots']} seed {m['seed']}: no result ({e})", file=sys.stderr)
        return None
    finally:
        try:
            os.unlink(out)
        except OSError:
            pass
    r["rc"] = rc
    r.update({"a": m["a"], "b": m["b"]})
    w = r.get("winner")
    if not r.get("decided") or w is None:
        r["result"] = 0.5
    else:
        r["result"] = 1.0 if m["slots"][w["player"]] == m["a"] else 0.0  # score of level a
    return r


def rated(results):
    """Matches that count: on a map where the AIs never build (Scorched Earth) nobody plays."""
    return [r for r in results if all(p["unitsBuilt"] > 2 for p in r["players"])]


def rate(results):
    """Bradley-Terry maximum likelihood on the Elo scale, with one virtual draw per pairing."""
    games = []  # (a, b, score of a)
    for r in rated(results):
        games.append((r["a"], r["b"], r["result"]))
    for a, b in itertools.combinations(LEVELS, 2):
        games.append((a, b, 0.5))
    elo = {lv: 1000.0 for lv in LEVELS}
    for _ in range(5000):  # minorisation-maximisation on the strengths
        strength = {lv: 10 ** (elo[lv] / 400) for lv in LEVELS}
        new = {}
        for lv in LEVELS:
            wins = sum(s if a == lv else 1 - s for a, b, s in games if lv in (a, b))
            denom = sum(1 / (strength[a] + strength[b]) for a, b, s in games if lv in (a, b))
            new[lv] = wins / denom if denom else strength[lv]
        moved = 0.0
        for lv in LEVELS:
            e = 400 * math.log10(new[lv])
            moved = max(moved, abs(e - elo[lv]))
            elo[lv] = e
        shift = ANCHOR[1] - elo[ANCHOR[0]]
        for lv in LEVELS:
            elo[lv] += shift
        if moved < 1e-6:
            break
    return {lv: round(elo[lv]) for lv in LEVELS}


def summary(results, elo):
    lines = []
    lines.append(f"{len(results)} matches, {len(results) - len(rated(results))} not rated (an AI never built)")
    for a, b in itertools.combinations(LEVELS, 2):
        rs = [r for r in rated(results) if (r["a"], r["b"]) == (a, b)]
        if not rs:
            continue
        sa = sum(r["result"] for r in rs)
        draws = sum(1 for r in rs if r["result"] == 0.5)
        mins = sum(r["gameSeconds"] for r in rs) / len(rs) / 60
        real = sum(r["realMillis"] for r in rs) / len(rs) / 1000
        lines.append(f"  {a:>6} vs {b:<6} {sa:5.1f}/{len(rs)}  draws {draws}  "
                     f"avg game {mins:4.1f} min, {real:4.1f} s real")
    for lv in LEVELS:
        lines.append(f"  Elo {lv:<6} {elo[lv]}")
    return "\n".join(lines)


def write_header(elo, results):
    path = os.path.join(ROOT, "Core/GameEngine/Include/Common/BotRatings.h")
    with open(path, "w") as f:
        f.write(f"""// Warpzone: Elo ratings of the skirmish AI difficulty levels.
// Written by scripts/warpzone/bot-ladder.py --write-header from {len(rated(results))} headless
// AI-vs-AI matches (random factions, 1v1 maps); Easy is anchored at 1000.
#pragma once

#define BOT_ELO_EASY {elo['easy']}
#define BOT_ELO_MEDIUM {elo['medium']}
#define BOT_ELO_HARD {elo['hard']}
#define BOT_ELO_MATCHES {len(rated(results))}
""")
    print(f"wrote {os.path.relpath(path, ROOT)}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--games", type=int, default=60, help="matches per pairing")
    p.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    p.add_argument("--install", default=os.path.join(ROOT, "scratch/install/cnc-generals"), help="unpacked Linux release (smoke-linux.sh unpacks dist/<VERSION> there)")
    p.add_argument("--data", default=os.path.join(ROOT, "scratch/zhdata"))
    p.add_argument("--xdg", default=os.path.join(ROOT, "scratch/ladder/xdg"))
    p.add_argument("--results", default=os.path.join(ROOT, "scratch/ladder/results.jsonl"))
    p.add_argument("--minutes", type=int, default=45, help="game-time limit; then a draw")
    p.add_argument("--rate-only", action="store_true")
    p.add_argument("--write-header", action="store_true")
    args = p.parse_args()

    os.makedirs(os.path.dirname(args.results), exist_ok=True)
    results = []
    if os.path.exists(args.results):
        with open(args.results) as f:
            results = [json.loads(line) for line in f if line.strip()]
    done = {(r["a"], r["b"], r["seed"]) for r in results}
    todo = [m for m in plan(args.games) if match_key(m) not in done]
    if not args.rate_only and todo:
        print(f"{len(todo)} matches to play, {args.jobs} at a time")
        with open(args.results, "a") as out, \
                concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            futures = {pool.submit(play, args, m): m for m in todo}
            for n, fut in enumerate(concurrent.futures.as_completed(futures), 1):
                r = fut.result()
                if r is None:
                    continue
                results.append(r)
                out.write(json.dumps(r) + "\n")
                out.flush()
                if n % 10 == 0:
                    print(f"  {n}/{len(todo)}")
    if not results:
        sys.exit("no results")
    elo = rate(results)
    print(summary(results, elo))
    if args.write_header:
        write_header(elo, results)


if __name__ == "__main__":
    main()
