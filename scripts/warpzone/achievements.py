#!/usr/bin/env python3
"""Warpzone achievements of Zero Hour: the one list of ids, names, descriptions and icons.

Writes
  - the [[achievements]] block of packaging/warpzone/command-conquer-generals.toml
    (between the "# achievements: generated" markers),
  - the names into Core/GameEngine/i18n/<lang>.ftl (the score screen shows them; keys
    cnc-ach-<id>, between "# achievements: generated" markers),
  - the icons packaging/warpzone/achievements/<id>.png (our own art, drawn here: 128x128,
    a medal in the faction's colour with a symbol). The packages ship them in
    cnc-generals/achievements/, which is where the descriptor's icon paths point.
The unlock calls are in ScoreScreen.cpp; the ids there must match ACH below.

Usage: scripts/warpzone/achievements.py   (needs Pillow)
"""
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LANGS = ["en", "de", "fr", "es", "zh-Hans", "ru"]

# id, points, colour, symbol, names (en de fr es zh ru), descriptions (same order)
ACH = [
    ("win-usa", 10, (40, 80, 170), "star",
     ["Stars and Stripes", "Sterne und Streifen", "Bannière étoilée", "Barras y estrellas", "星条旗", "Звёзды и полосы"],
     ["Win a skirmish, LAN or online game as the USA.", "Gewinne ein Gefecht, LAN- oder Online-Spiel als USA.",
      "Gagne une escarmouche, une partie en LAN ou en ligne avec les USA.", "Gana una escaramuza, partida LAN u online con EE. UU.",
      "以美国赢得一场遭遇战、局域网或在线对战。", "Победите в схватке, по сети или онлайн за США."]),
    ("win-china", 10, (180, 30, 30), "star",
     ["Red Dragon", "Roter Drache", "Dragon rouge", "Dragón rojo", "赤龙", "Красный дракон"],
     ["Win a skirmish, LAN or online game as China.", "Gewinne ein Gefecht, LAN- oder Online-Spiel als China.",
      "Gagne une escarmouche, une partie en LAN ou en ligne avec la Chine.", "Gana una escaramuza, partida LAN u online con China.",
      "以中国赢得一场遭遇战、局域网或在线对战。", "Победите в схватке, по сети или онлайн за Китай."]),
    ("win-gla", 10, (150, 120, 50), "star",
     ["Desert Scorpion", "Wüstenskorpion", "Scorpion du désert", "Escorpión del desierto", "沙漠毒蝎", "Пустынный скорпион"],
     ["Win a skirmish, LAN or online game as the GLA.", "Gewinne ein Gefecht, LAN- oder Online-Spiel als GLA.",
      "Gagne une escarmouche, une partie en LAN ou en ligne avec la GLA.", "Gana una escaramuza, partida LAN u online con el GLA.",
      "以全球解放军赢得一场遭遇战、局域网或在线对战。", "Победите в схватке, по сети или онлайн за GLA."]),
    ("win-hard", 20, (120, 40, 40), "skull",
     ["No Mercy", "Keine Gnade", "Sans pitié", "Sin piedad", "毫不留情", "Без пощады"],
     ["Win a skirmish against at least one Hard AI army.", "Gewinne ein Gefecht gegen mindestens eine schwere KI-Armee.",
      "Gagne une escarmouche contre au moins une armée IA difficile.", "Gana una escaramuza contra al menos un ejército IA difícil.",
      "在遭遇战中击败至少一支困难电脑军队。", "Победите в схватке хотя бы одну армию ИИ уровня «Сложный»."]),
    ("win-outnumbered", 50, (90, 20, 60), "three",
     ["Against All Odds", "Allen Widrigkeiten zum Trotz", "Contre toute attente", "Contra todo pronóstico", "以寡敌众", "Вопреки всему"],
     ["Win a skirmish alone against three or more Hard AI armies.", "Gewinne allein ein Gefecht gegen drei oder mehr schwere KI-Armeen.",
      "Gagne seul une escarmouche contre trois armées IA difficiles ou plus.", "Gana solo una escaramuza contra tres o más ejércitos IA difíciles.",
      "在遭遇战中独自击败三支或更多困难电脑军队。", "Победите в одиночку в схватке три или больше армий ИИ уровня «Сложный»."]),
    ("blitz", 25, (200, 140, 20), "bolt",
     ["Blitzkrieg", "Blitzkrieg", "Guerre éclair", "Guerra relámpago", "闪电战", "Блицкриг"],
     ["Win a skirmish, LAN or online game in under 10 minutes of game time.", "Gewinne ein Gefecht, LAN- oder Online-Spiel in weniger als 10 Minuten Spielzeit.",
      "Gagne une escarmouche, une partie en LAN ou en ligne en moins de 10 minutes de jeu.", "Gana una escaramuza, partida LAN u online en menos de 10 minutos de juego.",
      "在 10 分钟游戏时间内赢得遭遇战、局域网或在线对战。", "Победите в схватке, по сети или онлайн менее чем за 10 минут игрового времени."]),
    ("win-versus", 20, (40, 120, 90), "swords",
     ["Commander", "Kommandant", "Commandant", "Comandante", "指挥官", "Командир"],
     ["Win a LAN or online game against another player.", "Gewinne ein LAN- oder Online-Spiel gegen einen anderen Spieler.",
      "Gagne une partie en LAN ou en ligne contre un autre joueur.", "Gana una partida LAN u online contra otro jugador.",
      "在局域网或在线对战中击败另一名玩家。", "Победите другого игрока по сети или онлайн."]),
    ("win-ranked", 30, (30, 100, 150), "chevron",
     ["Ranked Victor", "Ranglistensieger", "Vainqueur classé", "Vencedor clasificado", "排位胜者", "Рейтинговая победа"],
     ["Win a ranked match on the Warpzone ladder.", "Gewinne ein Ranglistenspiel auf der Warpzone-Rangliste.",
      "Gagne un match classé sur le classement Warpzone.", "Gana una partida clasificatoria en la clasificación de Warpzone.",
      "在 Warpzone 天梯上赢得一场排位赛。", "Победите в рейтинговом матче лестницы Warpzone."]),
    ("split-screen-win", 15, (110, 60, 160), "two",
     ["Couch Command", "Sofakommando", "Commandement du canapé", "Mando desde el sofá", "沙发指挥部", "Диванное командование"],
     ["Win a split-screen game against another player on the same computer.", "Gewinne ein Splitscreen-Spiel gegen einen anderen Spieler am selben Computer.",
      "Gagne une partie en écran partagé contre un autre joueur sur le même ordinateur.", "Gana una partida a pantalla dividida contra otro jugador en el mismo ordenador.",
      "在同一台电脑上的分屏对战中击败另一名玩家。", "Победите другого игрока в игре на разделённом экране на одном компьютере."]),
    ("coop-mission", 20, (40, 130, 60), "two",
     ["Brothers in Arms", "Waffenbrüder", "Frères d'armes", "Hermanos de armas", "战友", "Братья по оружию"],
     ["Win a campaign mission in co-op.", "Gewinne eine Kampagnenmission im Koop.",
      "Gagne une mission de campagne en coopération.", "Gana una misión de campaña en cooperativo.",
      "在合作模式中赢得一个战役任务。", "Выполните миссию кампании в кооперативе."]),
    ("mission-win", 10, (90, 110, 60), "chevron",
     ["Field Promotion", "Beförderung im Feld", "Promotion sur le terrain", "Ascenso en campaña", "战地晋升", "Повышение в поле"],
     ["Win a campaign mission.", "Gewinne eine Kampagnenmission.", "Gagne une mission de campagne.", "Gana una misión de campaña.",
      "赢得一个战役任务。", "Выполните миссию кампании."]),
    ("campaign-usa", 40, (40, 80, 170), "laurel",
     ["Operation Liberty", "Operation Freiheit", "Opération Liberté", "Operación Libertad", "自由行动", "Операция «Свобода»"],
     ["Complete the USA campaign.", "Schließe die USA-Kampagne ab.", "Termine la campagne USA.", "Completa la campaña de EE. UU.",
      "完成美国战役。", "Пройдите кампанию США."]),
    ("campaign-china", 40, (180, 30, 30), "laurel",
     ["The Long March", "Der Lange Marsch", "La Longue Marche", "La Larga Marcha", "长征", "Великий поход"],
     ["Complete the China campaign.", "Schließe die China-Kampagne ab.", "Termine la campagne Chine.", "Completa la campaña de China.",
      "完成中国战役。", "Пройдите кампанию Китая."]),
    ("campaign-gla", 40, (150, 120, 50), "laurel",
     ["Scorched Earth", "Verbrannte Erde", "Terre brûlée", "Tierra quemada", "焦土", "Выжженная земля"],
     ["Complete the GLA campaign.", "Schließe die GLA-Kampagne ab.", "Termine la campagne GLA.", "Completa la campaña del GLA.",
      "完成全球解放军战役。", "Пройдите кампанию GLA."]),
    ("campaign-hard", 60, (70, 70, 80), "shield",
     ["Hardened Veteran", "Abgehärteter Veteran", "Vétéran aguerri", "Veterano curtido", "身经百战", "Закалённый ветеран"],
     ["Complete the USA, China or GLA campaign on Hard.", "Schließe die USA-, China- oder GLA-Kampagne auf Schwer ab.",
      "Termine la campagne USA, Chine ou GLA en difficile.", "Completa la campaña de EE. UU., China o GLA en difícil.",
      "以困难难度完成美国、中国或全球解放军战役。", "Пройдите кампанию США, Китая или GLA на уровне «Сложный»."]),
    ("challenge-win", 20, (160, 90, 30), "swords",
     ["Challenger", "Herausforderer", "Challenger", "Aspirante", "挑战者", "Претендент"],
     ["Defeat a general in Generals' Challenge.", "Besiege einen General in der Generals-Herausforderung.",
      "Bats un général dans le Défi des généraux.", "Derrota a un general en el Desafío de generales.",
      "在将军挑战中击败一名将军。", "Победите генерала в «Испытании генералов»."]),
    ("generals-challenge", 100, (200, 160, 40), "fivestar",
     ["Five-Star General", "Fünf-Sterne-General", "Général cinq étoiles", "General de cinco estrellas", "五星上将", "Пятизвёздный генерал"],
     ["Complete Generals' Challenge.", "Schließe die Generals-Herausforderung ab.", "Termine le Défi des généraux.",
      "Completa el Desafío de generales.", "完成将军挑战。", "Пройдите «Испытание генералов»."]),
]

MARK_BEGIN = "# achievements: generated by scripts/warpzone/achievements.py, do not edit by hand"
MARK_END = "# achievements: end"


def toml_str(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def toml_map(values):
    keys = ['"zh-Hans"' if l == "zh-Hans" else l for l in LANGS]
    return "{ " + ", ".join(k + " = " + toml_str(v) for k, v in zip(keys, values)) + " }"


def replace_block(text, block, anchor_before=None):
    pat = re.compile(re.escape(MARK_BEGIN) + r".*?" + re.escape(MARK_END) + r"\n?", re.S)
    if pat.search(text):
        return pat.sub(lambda _m: block, text)
    if anchor_before and anchor_before in text:
        return text.replace(anchor_before, block + "\n" + anchor_before, 1)
    return text.rstrip("\n") + "\n\n" + block


def descriptor():
    out = [MARK_BEGIN,
           "# Earned per seat on the player's own account, offline too (WarpzoneServices.cpp unlockAchievement,",
           "# called from ScoreScreen.cpp). Icons: our own art, shipped in cnc-generals/achievements/."]
    for aid, pts, _c, _s, names, descs in ACH:
        out += ["", "[[achievements]]", f"id = {toml_str(aid)}", f"points = {pts}",
                f"icon = \"cnc-generals/achievements/{aid}.png\"",
                f"name = {toml_map(names)}", f"description = {toml_map(descs)}"]
    out.append(MARK_END)
    return "\n".join(out) + "\n"


def ftl(lang):
    i = LANGS.index(lang)
    unlocked = {"en": "Achievement unlocked: { $names }", "de": "Erfolg freigeschaltet: { $names }",
                "fr": "Succès débloqué : { $names }", "es": "Logro desbloqueado: { $names }",
                "zh-Hans": "成就解锁：{ $names }", "ru": "Достижение получено: { $names }"}[lang]
    lines = [MARK_BEGIN, f"cnc-ach-unlocked = {unlocked}"]
    lines += [f"cnc-ach-{aid} = {names[i]}" for aid, _p, _c, _s, names, _d in ACH]
    lines.append(MARK_END)
    return "\n".join(lines) + "\n"


def icon(path, colour, symbol):
    from PIL import Image, ImageDraw
    S = 4 * 128  # draw large, scale down for smooth edges
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c = S // 2
    gold, dark = (225, 190, 90), tuple(max(0, v - 60) for v in colour)
    d.ellipse([16, 16, S - 16, S - 16], fill=(30, 30, 34), outline=gold, width=20)
    d.ellipse([60, 60, S - 60, S - 60], fill=colour, outline=dark, width=12)
    white = (245, 240, 225)

    def star(cx, cy, r, fill):
        pts = []
        for k in range(10):
            rr = r if k % 2 == 0 else r * 0.42
            a = -math.pi / 2 + k * math.pi / 5
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
        d.polygon(pts, fill=fill)

    if symbol == "star":
        star(c, c + 8, 150, white)
    elif symbol == "fivestar":
        for k in range(5):
            a = -math.pi / 2 + k * 2 * math.pi / 5
            star(c + 110 * math.cos(a), c + 110 * math.sin(a), 52, white)
        star(c, c, 40, gold)
    elif symbol == "skull":
        d.ellipse([c - 110, c - 130, c + 110, c + 70], fill=white)
        d.rectangle([c - 60, c + 40, c + 60, c + 110], fill=white)
        d.ellipse([c - 70, c - 60, c - 20, c - 10], fill=colour)
        d.ellipse([c + 20, c - 60, c + 70, c - 10], fill=colour)
        for x in (-35, 0, 35):
            d.line([c + x, c + 60, c + x, c + 110], fill=colour, width=10)
    elif symbol == "three":
        for k, x in enumerate((-100, 0, 100)):
            star(c + x, c + (20 if k != 1 else -40), 62, white)
    elif symbol == "two":
        star(c - 70, c, 80, white)
        star(c + 70, c, 80, white)
    elif symbol == "bolt":
        d.polygon([(c + 30, c - 170), (c - 90, c + 20), (c - 5, c + 20), (c - 40, c + 170), (c + 90, c - 30), (c + 5, c - 30)], fill=white)
    elif symbol == "swords":
        for sgn in (-1, 1):
            d.line([c - 130 * sgn, c - 130, c + 120 * sgn, c + 120], fill=white, width=30)
            d.line([c + 70 * sgn, c + 140, c + 140 * sgn, c + 70], fill=gold, width=24)
    elif symbol == "chevron":
        for k in range(3):
            y = c - 90 + k * 80
            d.line([c - 120, y, c, y + 60, c + 120, y], fill=white, width=34, joint="curve")
    elif symbol == "laurel":
        star(c, c - 20, 90, white)
        for sgn in (-1, 1):
            for k in range(5):
                a = math.radians(110 + k * 22)
                x, y = c + sgn * 140 * math.cos(a) * -1, c + 10 + 140 * math.sin(a) * -1 + 60
                d.ellipse([x - 22, y - 12, x + 22, y + 12], fill=gold)
    elif symbol == "shield":
        d.polygon([(c - 120, c - 140), (c + 120, c - 140), (c + 120, c), (c, c + 160), (c - 120, c)], fill=white)
        d.polygon([(c - 80, c - 100), (c + 80, c - 100), (c + 80, c - 10), (c, c + 110), (c - 80, c - 10)], fill=dark)
        star(c, c - 20, 56, gold)
    img = img.resize((128, 128), Image.LANCZOS)
    img.save(path, optimize=True)


def main():
    desc = os.path.join(ROOT, "packaging/warpzone/command-conquer-generals.toml")
    t = open(desc, encoding="utf-8").read()
    t = replace_block(t, descriptor(), anchor_before="[features]")
    open(desc, "w", encoding="utf-8").write(t)
    for lang in LANGS:
        p = os.path.join(ROOT, f"Core/GameEngine/i18n/{lang}.ftl")
        t = open(p, encoding="utf-8").read()
        open(p, "w", encoding="utf-8").write(replace_block(t, ftl(lang)))
    icons = os.path.join(ROOT, "packaging/warpzone/achievements")
    os.makedirs(icons, exist_ok=True)
    for aid, _p, colour, symbol, _n, _d in ACH:
        icon(os.path.join(icons, f"{aid}.png"), colour, symbol)
    print(f"{len(ACH)} achievements: descriptor, {len(LANGS)} catalogs, icons in {os.path.relpath(icons, ROOT)}")


if __name__ == "__main__":
    sys.exit(main())
