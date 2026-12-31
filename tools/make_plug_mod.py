#!/usr/bin/env python3
"""Builds the Plug UI mod: Plug as a real app inside GTA VI's phone.

    python make_plug_mod.py <ui> <mod>

<ui>  : where `vicerpf convert` wrote the stock layouts (data.rpf/7586dd004de05e68.rpf/...)
<mod> : the mod folder to write, for `vicerpf mod pack`

Based on ViceHook's examples/phone-app/tools/make_mod.py (MIT): the phone's flow gets a state `app_plug` hosting the
sandbox app's flow, the home screen gets an Accept hotkey and a name pill for the Plug tile, and the sandbox screen
is replaced by Plug's screen. Nothing of the game's is shipped: the stock XML is read and written back with changes.

The screen shows only numbers the Plug.asi plugin publishes under ScriptDatastoreRoot.plugdealerapp (the game's UI
takes no text from scripts): which tab, which card is selected, every digit of every amount, and which of the fixed
names below to show. Equality is built from the GREATER and LESS conversions the game's own layouts use.
"""
import copy
import os
import sys
import xml.etree.ElementTree as ET

ARCHIVE = "data.rpf/7586dd004de05e68.rpf"
LAUNCHER = "9645f8a2a96c09f2.zmt.xml"   # phone/phone_launcher
HOME = "f1a2138fa194fa06.zmt.xml"       # phone/app_homescreen/screens/homescreen_main
SCREEN = "a7e0bb0b4392d007.zmt.xml"     # phone/app_sandbox/screens/app_sandbox_main: Plug's screen
FLOW = "phone/app_sandbox/flow/app_sandbox"
ROOT = "ScriptDatastoreRoot.plugdealerapp."
FOCUS = ROOT + "focus"
NAME = "Plug"

# Must match Plug.asi (same order).
BUYERS = ["Lil Tre", "Marisol", "Dutch", "Kenji", "Big Rosa", "Snake", "Danny V", "Coco", "Rell", "Mona"]
AREAS = ["Vice Beach", "Little Havana", "Port Gellhorn", "Grassrivers", "Downtown", "Ambrosia"]

# Colours from the game's colour table (data/ui/loose/main_colortable).
BG = "COLOR_BACKGROUND_DARK"      # 32,32,44
CARD = "COLOR_PURPLE_DARK"        # 67,43,79
PINK = "COLOR_APP_CRYPTO_PRIMARY" # 249,35,166
CYAN = "COLOR_BLUE_BRIGHT"        # 93,213,240
SUN = "COLOR_YELLOW"              # 255,212,100
WHITE = "COLOR_WHITE"
MUTED = "COLOR_GRAY_LIGHT"
DIM = "COLOR_GRAY"
GREEN = "COLOR_APP_CRYPTO_GREEN"
RED = "COLOR_APP_CRYPTO_RED"

T_TITLE = "MENU_HEADER"
T_BOLD = "PHONE_MESSAGE_HEADER_TEXT"
T_BODY = "PHONE_MESSAGE_APP_CONVERSATION_TEXT"
T_NUM = "CRYPTO_APP_VALUE_TEXT"

_n = [0]


def uid(p):
    _n[0] += 1
    return "%s_%d" % (p, _n[0])


def sub(parent, tag, text=None, **attr):
    e = ET.SubElement(parent, tag, attr)
    if text is not None:
        e.text = text
    return e


def layout(e, w=None, h=None, ha="HALIGN_STRETCH", va="VALIGN_STRETCH", l=None, t=None, r=None, b=None):
    lp = sub(e, "LayoutParams")
    for tag, v in (("leftMargin", l), ("topMargin", t), ("rightMargin", r), ("bottomMargin", b), ("width", w), ("height", h)):
        if v is not None:
            sub(lp, tag, value="float:%.1f" % v)
    sub(lp, "widthContentMode", "CONTENT_MODE_RAW" if w is not None else "CONTENT_MODE_AUTO")
    sub(lp, "heightContentMode", "CONTENT_MODE_RAW" if h is not None else "CONTENT_MODE_AUTO")
    sub(lp, "horizontalAlignment", ha)
    sub(lp, "verticalAlignment", va)


def bind_visible(e, var):
    bs = sub(e, "BindingSet")
    lr = sub(bs, "LinkRequests")
    it = sub(lr, "Item")
    mp = sub(it, "MemberPath")
    sub(mp, "PathType", "PATH_LOCAL")
    sub(mp, "Path", "Visible")
    bsu = sub(it, "BindingSetup")
    sub(bsu, "PathType", "PATH_ABSOLUTE")
    sub(bsu, "Path", ROOT + var)


def item(kind):
    return ET.Element("Item", type=kind)


def panel(children=(), name="PAN", vis=None, **lay):
    e = item("rage__fwuiPanel")
    layout(e, **lay)
    if vis:
        bind_visible(e, vis)
    sub(e, "Name", uid(name))
    ch = sub(e, "Children")
    for c in children:
        ch.append(c)
    cw = max([size_of(c)[0] for c in children] or [0.0])
    chh = max([size_of(c)[1] for c in children] or [0.0])
    SIZE[id(e)] = ((lay.get("w") if lay.get("w") is not None else cw) + (lay.get("l") or 0) + (lay.get("r") or 0),
                   (lay.get("h") if lay.get("h") is not None else chh) + (lay.get("t") or 0) + (lay.get("b") or 0))
    return e


SIZE = {}  # id(element) -> (width, height): estimates, to place elements without StackPanels


def size_of(e):
    return SIZE.get(id(e), (0.0, 0.0))


def set_margin(e, tag, add, align_tag, align):
    lp = e.find("LayoutParams")
    m = lp.find(tag)
    if m is None:
        m = ET.Element(tag, value="float:0.0")
        lp.insert(0, m)
    m.set("value", "float:%.1f" % (float(m.get("value").split(":")[1]) + add))
    lp.find(align_tag).text = align


def stack(children, horizontal=False, pad=0.0, name="STACK", vis=None, **lay):
    """A row or column with each child at a fixed place, set by its own margin. The game's StackPanel moves a
    child to its end whenever anything inside it shows or hides, so none is used, and no wrapper panel either
    (the game's layout code crashed on a deeper, wider screen)."""
    at, cross = 0.0, 0.0
    for c in children:
        w, h = size_of(c)
        if horizontal:
            set_margin(c, "leftMargin", at, "horizontalAlignment", "HALIGN_LEFT")
            at += w + pad
            cross = max(cross, h)
        else:
            set_margin(c, "topMargin", at, "verticalAlignment", "VALIGN_TOP")
            at += h + pad
            cross = max(cross, w)
    total = max(at - pad, 0.0)
    w, h = (total, cross) if horizontal else (cross, total)
    if horizontal:
        lay.setdefault("w", w)
    lay.setdefault("h", h)
    e = panel(children, name, vis=vis, **lay)
    SIZE[id(e)] = (lay.get("w", w) + (lay.get("l") or 0) + (lay.get("r") or 0), lay["h"] + (lay.get("t") or 0) + (lay.get("b") or 0))
    return e


def rect(color, radius=0.0, name="RECT", vis=None, **lay):
    e = item("UIRectangle")
    layout(e, **lay)
    if vis:
        bind_visible(e, vis)
    sub(e, "Name", uid(name))
    sub(e, "Color", color)
    if radius:
        rp = sub(e, "RadiusProperties")
        sub(rp, "RadiusX", value="float:%.1f" % radius)
        sub(rp, "RadiusY", value="float:%.1f" % radius)
    SIZE[id(e)] = (lay.get("w") or 0.0, lay.get("h") or 0.0)
    return e


def image(texture_id, stretch="FILL", name="IMG", vis=None, **lay):
    """A UIImage that paints a tiled texture (packed into ttdb_ui.ttpf from a PNG of the same,
    lower-cased, name). FILL covers the element; the game's own home-screen wallpaper uses this."""
    e = item("UIImage")
    layout(e, **lay)
    if vis:
        bind_visible(e, vis)
    sp = sub(e, "SpecializedLayoutParams", type="rage__fwuiStretchParams")
    sub(sp, "Stretch", stretch)
    sub(e, "Name", uid(name))
    sub(e, "TiledTextureId", texture_id)
    SIZE[id(e)] = (lay.get("w") or 0.0, lay.get("h") or 0.0)
    return e


def text(s, size, color=WHITE, style=T_BODY, name="TXT", ha="HALIGN_LEFT", va="VALIGN_CENTER", vis=None, **lay):
    e = item("UIText")
    layout(e, ha=ha, va=va, **lay)
    if vis:
        bind_visible(e, vis)
    sub(e, "Style", style)
    sub(e, "Name", uid(name))
    sub(e, "RawText", s)
    sub(e, "Color", color)
    sub(e, "PointSize", value="int:%d" % size)
    k = 0.53 if style in (T_BOLD, T_TITLE) else 0.49
    SIZE[id(e)] = (len(s) * size * k + 6, size * 1.25)
    return e


def eq(var, k, child):
    """child shows only while the plugin's bool var_k is on."""
    name = "%s_%d" % (var, k)
    if child.find("BindingSet") is None:
        bs_at = [t.tag for t in child].index("LayoutParams") + 1
        holder = ET.Element("tmp")
        bind_visible(holder, name)
        child.insert(bs_at, holder.find("BindingSet"))
        return child
    return panel([child], "EQ", vis=name, ha=child_ha(child))


def child_ha(c):
    lp = c.find("LayoutParams")
    return lp.findtext("horizontalAlignment") if lp is not None else "HALIGN_STRETCH"


def choice(var, labels, size, color=WHITE, style=T_BODY, ha="HALIGN_LEFT", colors=None):
    """One of several fixed texts, picked by var."""
    return panel([eq(var, i, text(s, size, (colors or {}).get(i, color), style, ha=ha)) for i, s in enumerate(labels)],
                 "CHOICE", ha=ha, va="VALIGN_CENTER")


LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
NAME_LEN = 10


def digits(var, n, size, color=WHITE, style=T_NUM, ha="HALIGN_LEFT"):
    """n fixed slots, var0 the leftmost. Each shows one of 0-9 or $ (var<i>_10), or nothing. Slots never hide (a
    StackPanel moves a child whose content shows or hides), so the plugin places the digits left or right."""
    w = size * 0.58
    slots = []
    for i in range(n):
        v = "%s%d" % (var, i)
        g = [eq(v, d, text(str(d) if d < 10 else "$", size, color, style, ha="HALIGN_CENTER")) for d in range(11)]
        groups = [panel(g[:5], "DG"), panel(g[5:], "DG")]  # no container over 10 children (the game crashed on 27)
        slots.append(panel(groups, "DIGIT", w=w, h=size * 1.25, ha="HALIGN_LEFT", va="VALIGN_CENTER"))
    return stack(slots, horizontal=True, name="NUM", ha=ha, va="VALIGN_CENTER")


def money(var, n, size, color=CYAN, ha="HALIGN_LEFT"):
    return digits(var, n + 1, size, color, ha=ha)  # one more slot for the $


def name_field(var, size, color=WHITE, ha="HALIGN_LEFT", cursor=False):
    """NAME_LEN letter slots (A-Z or blank), var<i>_<k>; with cursor, a pink bar under slot i while <var>cur_<i>."""
    w = size * 0.64
    slots = []
    for i in range(NAME_LEN):
        v = "%s%d" % (var, i)
        g = [eq(v, k, text(ch, size, color, T_BOLD, ha="HALIGN_CENTER")) for k, ch in enumerate(LETTERS)]
        kids = [panel(g[0:9], "CG"), panel(g[9:18], "CG"), panel(g[18:], "CG")]
        if cursor:
            kids.append(eq(var + "cur", i, rect(WHITE, 3, h=6, va="VALIGN_BOTTOM")))
        slots.append(panel(kids, "CHAR", w=w, h=size * 1.3, ha="HALIGN_LEFT", va="VALIGN_CENTER"))
    return stack(slots, horizontal=True, name="NAME", ha=ha, va="VALIGN_CENTER")


def row(*children, pad=10.0, **lay):
    return stack(list(children), horizontal=True, pad=pad, va="VALIGN_CENTER", **lay)


def vlist(items, gap):
    """A column at fixed places: items are (element, height). (A StackPanel moves a child whose content changes.)"""
    kids, y = [], 0.0
    for el, h in items:
        kids.append(panel([el], "AT", t=y, h=h, va="VALIGN_TOP"))
        y += h + gap
    return panel(kids, "LIST", va="VALIGN_TOP")


def card(content, h, selvar=None, k=0):
    """A rounded card; with selvar, a pink outline while selvar == k."""
    kids = []
    if selvar:
        kids.append(eq(selvar, k, rect(PINK, 30, h=h)))
    kids.append(rect(CARD, 26, l=5, t=5, r=5, b=5, h=h - 10))
    kids.append(content)
    return panel(kids, "CARD", h=h)


def option(labels, var, k, h=84):
    bg_on = eq(var, k, rect(PINK, 26, h=h))
    return panel([rect(CARD, 26, h=h), bg_on, row(*labels, ha="HALIGN_CENTER")], "OPT", h=h)


def selbox(content, h, selvar, k, w=None, rad=22):
    """Selection shows as a bright outline (accent behind, dark card inset on top) — never a solid fill over text."""
    outer = eq(selvar, k, rect(PINK, rad + 6, h=h, w=w))
    inner = rect(CARD, rad, w=(w - 10 if w else None), h=h - 10, l=5, t=5) if w else rect(CARD, rad, h=h - 10, l=5, t=5, r=5, b=5)
    return panel([outer, inner, content], "SELB", h=h, w=w)


# ---- Tyrone chat + Order menu, mirrored from plug_tyrone.h (ids must match Plug.asi) ----
ME_A = ["What's good?", 'Yo, you up?', 'Wassup bro.', "How's business?", 'Talk to me.', 'Ayy, you good?', "What's the word?", 'Need a re-up.', "I'm running low.", 'Got anything fresh?', 'Need more product.', 'Clients waiting on me.', 'Shelves empty, bro.', 'Pulling up.', 'Outside.', 'On my way to the crib.', '5 minutes out.', "I'm at the door.", 'Coming through.']
ME_B = ['', '', '', '', '', '', '', '', '', '', '', 'Need a re-up.', '', '', '', '', '', '', '']
TY_A = ['Chillin. Counting paper.', 'Same thing, different day.', 'Bro I just woke up.', 'Cops been circling all day.', 'Dre still owe me money.', 'Making moves. You?', 'Watching the game.', "Who dis? Nah I'm playing.", 'Long day. Talk fast.', 'Ma made oxtail tonight.', 'Business good. Real good.', 'You texting just to chat?', 'Vice too hot today, bro.', 'Ayy, my favorite customer.', 'Bro my phone at 3 percent.', 'Just got a fresh cut.', 'Somebody keyed my car.', "Ain't nothing new.", "Say less. Menu's open.", 'Already? You moving fast.', 'I got you. What you want?', 'Cash first, then we talk.', 'Fresh batch just landed.', 'Bet. Tell me what you need.', 'Running low but I got you.', 'You know the drill.', 'Top shelf is back in stock.', 'Look at you, a real plug.', "Door's open. Come in.", 'Bet. Kitchen counter.', "I'm here. Grab it and go.", 'Come through the back.', 'Hurry up, I got company.', 'Pull up quiet. No horn.', 'Wipe your feet.', "Grab it and don't linger.", 'Pull up for what?', 'You lost? Order first.', "Don't just show up here.", "I ain't got nothing for you.", "Bro it's late.", 'Say less.', 'Bet. Got you.', 'Done. Pull up.', 'Aight, wrapped up.', 'Copy. Come grab it.', 'Good choice.', 'Easy money.', 'Locked in.', 'You got it? Good.', "That's all you now.", 'Bet. Hit me for more.', 'Careful with that.', 'Pleasure doing business.', 'Count it twice.', "Don't get caught slipping.", 'Go get that bread.']
TY_B = ['What you need?', '', 'Talk to me.', 'Keep it quiet.', 'You seen him?', '', 'Heat down by 12 again.', "What's up?", '', 'You missed out.', 'Product moving fast.', 'This a business line.', 'Stay off the main roads.', "What's good with you?", 'Make it quick.', 'Feeling like a million.', 'If you hear something...', 'Money still green.', 'Pick what you need.', 'Check the menu.', 'Order tab. You know how.', 'Pick from the menu.', 'Go look at the menu.', '', 'Hurry up and order.', 'Order, then pull up.', "Don't sleep on it.", 'What we getting?', "It's on the counter.", "Don't touch nothing else.", '', 'Goods on the counter.', 'Counter. Grab it.', "It's waiting on you.", 'Counter, like always.', 'Neighbors nosey.', "You ain't ordered nothing.", '', 'Order first.', 'Hit the menu first.', 'Order first, then pull up.', '', '', '', '', '', '', '', '', 'Move smart out there.', 'Go run it up.', '', "Don't make me read about you.", 'Stay low.', 'Sell it once.', '', "Hit me when you're dry."]
SUFFIX = ['on the counter', 'at the crib', 'ready for you', 'in the kitchen']
QUICK = ["Ask what's good", 'Need a re-up', 'Pulling up']
CATALOG = ['BABY BLUE', 'MOON DUST', 'CHEAP KUSH', 'STREET OG', 'PINK MOLLY', 'ROCK CANDY', 'BLUE DREAM', 'GOLD BARS', 'SNOW WHITE', 'PURPLE OG', 'DOCTOR X', 'PURE WHITE', 'GHOST OG', 'CLOUD NINE', 'VICE ICE']


def choice_big(var, labels, size, color=WHITE, style=T_BODY, ha="HALIGN_LEFT", colors=None, chunk=9):
    """Like choice(), chunked so no container holds >~10 kids (the game crashes otherwise)."""
    opts = [eq(var, i, text(s, size, (colors or {}).get(i, color), style, ha=ha)) for i, s in enumerate(labels)]
    groups = [panel(opts[i:i + chunk], "CHG", ha=ha) for i in range(0, len(opts), chunk)]
    return panel(groups, "BCHOICE", ha=ha, va="VALIGN_CENTER")


def chat_tab():
    # Neon Pulse: Tyrone's bubbles dark + cyan outline, yours bright green; big text anchored INSIDE each bubble.
    SZ, SZ2, R, H, W = 30, 27, 34, 112, 452
    status = panel([text("Tyrone", 40, PINK, T_BOLD, ha="HALIGN_LEFT"),
                    eq("tytyping", 1, text("typing...", 28, MUTED, T_BODY, ha="HALIGN_RIGHT")),
                    eq("tytyping", 0, text("online", 28, GREEN, T_BODY, ha="HALIGN_RIGHT"))], "TYHEAD", h=50)
    rows = [(status, 58)]
    for i in range(4):
        c = "c%d" % i
        # Tyrone (left): cyan-outlined dark bubble, two text lines placed at fixed y so they sit inside
        ty1 = panel([choice_big(c + "t1", TY_A, SZ, WHITE, T_BOLD, ha="HALIGN_LEFT")], "L1", t=16, l=30, r=20, h=44)
        ty2 = panel([eq(c + "dat", 0, choice_big(c + "t2", TY_B, SZ2, CYAN, T_BODY, ha="HALIGN_LEFT")),
                     eq(c + "dat", 1, row(digits(c + "qty", 3, SZ2, CYAN), text("x", SZ2, MUTED),
                                          name_field(c + "prod", SZ2, WHITE), choice(c + "suf", SUFFIX, SZ2 - 3, CYAN),
                                          pad=5.0, ha="HALIGN_LEFT"))], "L2", t=64, l=30, r=20, h=44)
        ty_in = panel([rect(CYAN, R, h=H), rect(BG, R - 4, l=5, t=5, r=5, b=5, h=H - 10), ty1, ty2], "TYIN", h=H, w=W)
        ty_b = panel([ty_in], "TYW", ha="HALIGN_LEFT")
        # Me (right): solid green bubble, dark text
        me1 = panel([choice_big(c + "m1", ME_A, SZ, BG, T_BOLD, ha="HALIGN_LEFT")], "L1", t=16, l=30, r=20, h=44)
        me2 = panel([choice_big(c + "m2", ME_B, SZ2, BG, T_BODY, ha="HALIGN_LEFT")], "L2", t=64, l=30, r=20, h=44)
        me_in = panel([rect(GREEN, R, h=H), me1, me2], "MEIN", h=H, w=W)
        me_b = panel([me_in], "MEW", ha="HALIGN_RIGHT")
        bub = eq(c, 1, panel([eq(c + "me", 0, ty_b), eq(c + "me", 1, me_b)], "BUB", h=H))
        rows.append((bub, H + 10))
    for k in range(3):
        btn = panel([rect(CARD, 28, h=58), eq("qsel", k, rect(GREEN, 28, h=58)),
                     text(QUICK[k], 31, WHITE, T_BOLD, ha="HALIGN_CENTER", vis="qselw_%d" % k),
                     eq("qsel", k, text(QUICK[k], 31, BG, T_BOLD, ha="HALIGN_CENTER"))], "QR", h=58)
        rows.append((btn, 64))
    return panel([vlist(rows, 8.0)], "CHAT")


def order_tab():
    head = text("Tyrone's menu   -   A: set qty,  buy at the bottom", 27, MUTED, T_BODY, ha="HALIGN_LEFT")
    cells = []
    for k in range(15):
        name = panel([eq("ochkn_%d" % k, 1, text(CATALOG[k], 25, WHITE, T_BOLD)),
                      eq("ochk_%d" % k, 1, text(CATALOG[k], 25, GREEN, T_BOLD))], "ONM")
        cost = row(text("$", 23, MUTED), digits("op%d" % k, 3, 23, CYAN),
                   eq("ochk_%d" % k, 1, row(text("x", 23, MUTED), digits("oq%d" % k, 2, 23, GREEN), pad=1.0, ha="HALIGN_LEFT")),
                   pad=6.0, ha="HALIGN_LEFT")
        inner = stack([name, cost], pad=5.0, l=14, t=12, r=8, va="VALIGN_TOP")
        cell = selbox(inner, 92, "osel", k, w=212)
        cells.append(cell)
    grid_rows = []
    for rr in range(5):
        trio = row(*[cells[rr * 3 + cc] for cc in range(3)], pad=10.0, ha="HALIGN_CENTER")
        grid_rows.append((trio, 100))
    buy = selbox(row(text("Buy checked", 30, WHITE, T_BOLD), digits("ocnt", 2, 30, CYAN), text("for", 27, MUTED),
                     money("otot", 6, 30, CYAN), pad=9.0, ha="HALIGN_CENTER"), 70, "osel", 15)
    body = [(panel([head], "OHEAD", h=42), 42)] + grid_rows + [(buy, 78)]
    return panel([vlist(body, 9.0)], "ORDER")


# ------------------------------------------------------------------ the screen
def plug_screen():
    title = text("PLUG", 92, PINK, T_TITLE)
    wallet = stack([text("Wallet", 30, MUTED, T_BODY, ha="HALIGN_RIGHT"), money("w", 7, 48, CYAN, ha="HALIGN_RIGHT")],
                   ha="HALIGN_RIGHT", va="VALIGN_TOP")
    header = panel([title, wallet], "HEADER", h=130)

    tabs = []
    for tid, label in [(0, "Buyers"), (2, "Chat"), (4, "Order"), (1, "Stock"), (3, "Stats")]:  # kTabOrder
        tabs.append(panel([eq("tab", tid, rect(CYAN, 26, w=120, h=56)),
                           eq("tab", tid, text(label, 28, BG, T_BOLD, ha="HALIGN_CENTER")),
                           text(label, 28, MUTED, T_BOLD, ha="HALIGN_CENTER", vis="tabw_%d" % tid)],
                          "TAB", w=124, h=60))
    tabrow = row(*tabs, pad=6.0, ha="HALIGN_CENTER")
    rule = row(rect(SUN, 0, w=214, h=6), rect(PINK, 0, w=214, h=6), rect(CYAN, 0, w=214, h=6), pad=0.0, ha="HALIGN_CENTER")

    # Buyers: three cards (the plugin pages through the rest)
    kinds = ["Lowball", "Your price", "Over ask", "Cancel ▸"]
    items = []
    for i in range(3):
        b = "b%d" % i
        line1 = panel([choice(b + "name", BUYERS, 42, WHITE, T_BOLD), money(b + "off", 6, 46, CYAN, ha="HALIGN_RIGHT")], "L1")
        line2 = panel([row(digits(b + "qty", 1, 34, WHITE), text("x", 34, WHITE), name_field(b + "prod", 32), pad=8.0, ha="HALIGN_LEFT"),
                       choice(b + "kind", kinds, 32, MUTED, T_BOLD, ha="HALIGN_RIGHT", colors={0: SUN, 2: GREEN, 3: PINK})], "L2")
        line3 = panel([row(choice(b + "pl", ["Profit", "Loss", "Not enough stock", "En route"], 32, colors={0: GREEN, 1: RED, 2: RED, 3: CYAN}, style=T_BOLD),
                           money(b + "pla", 6, 32, WHITE), pad=12.0, ha="HALIGN_LEFT"),
                       choice(b + "area", AREAS, 28, DIM, ha="HALIGN_RIGHT")], "L3")
        content = stack([line1, line2, line3], pad=10.0, l=34, t=22, r=34, va="VALIGN_TOP")
        items.append((eq(b, 1, card(content, 220, "bsel", i)), 220))
    empty = eq("bnone", 1, stack([text("No buyers right now.", 40, MUTED, T_BOLD, ha="HALIGN_CENTER"),
                                  text("List a product in Orders and set your price.", 30, DIM, T_BODY, ha="HALIGN_CENTER")],
                                 pad=12.0, t=120, ha="HALIGN_CENTER", va="VALIGN_TOP"))
    buyers_tab = panel([empty, vlist(items, 16.0)], "BUYERS")

    # Stock: four rows, then "List a new product" right under the last one shown (one of five places)
    items = []
    for i in range(4):
        r = "r%d" % i
        top = panel([name_field(r + "prod", 38),
                     row(digits(r + "qty", 3, 40, CYAN), text("left", 32, CYAN), pad=8.0, ha="HALIGN_RIGHT")], "R1")
        bottom = row(text("Price", 30, MUTED), money(r + "ask", 5, 30, MUTED), text("Cost", 30, DIM),
                     money(r + "cost", 5, 30, DIM), pad=8.0, ha="HALIGN_LEFT")
        content = stack([top, bottom], pad=8.0, l=34, t=20, r=34, va="VALIGN_TOP")
        items.append((eq(r, 1, card(content, 140, "rsel", i)), 140))
    newrow = card(text("+  List a new product", 38, PINK, T_BOLD, ha="HALIGN_CENTER"), 100, "newsel", 1)
    rows = vlist(items, 14.0)
    news = panel([eq("newat", k, panel([newrow], "AT", t=k * 154.0, h=100, va="VALIGN_TOP")) for k in range(5)], "NEWROW", va="VALIGN_TOP")
    stock_tab = panel([rows, news], "STOCK")

    # Stats
    def stat(label, value):
        return panel([card(stack([text(label, 30, MUTED), value], pad=6.0, l=30, t=22, r=20, va="VALIGN_TOP"), 160)], "STAT", w=332)
    profit = row(choice("pls", ["+", "-"], 46, colors={0: GREEN, 1: RED}, style=T_NUM), money("prof", 7, 46, WHITE), pad=2.0)
    LEVELS = ["Rookie", "Corner Boy", "Hustler", "Plug", "Kingpin"]
    # Online toggle (sel 0): status + level + today's cap; A switches it
    status_line = row(choice("online", ["OFFLINE", "ONLINE"], 32, colors={0: MUTED, 1: GREEN}, style=T_BOLD),
                      text("·", 30, DIM), choice("lvl", LEVELS, 30, SUN, T_BOLD),
                      eq("nocap", 0, row(money("capleft", 7, 26, CYAN), text("left", 26, DIM), pad=4.0)),
                      pad=14.0, ha="HALIGN_LEFT", l=30)
    online_row = selbox(status_line, 76, "onsel", 1)
    scooter_row = selbox(text("Call a scooter", 32, WHITE, T_BOLD, ha="HALIGN_CENTER"), 64, "scsel", 1)
    stats_tab = stack([
        row(stat("Profit made", profit), stat("Deals done", digits("deals", 5, 46, WHITE)), pad=16.0),
        row(stat("Units moved", digits("units", 5, 46, WHITE)),
            stat("Street rep", row(digits("rep", 3, 46, PINK), text("/100", 36, MUTED), pad=4.0)), pad=16.0),
        online_row, scooter_row,
    ], pad=16.0, va="VALIGN_TOP")

    lists = panel([eq("tab", 0, buyers_tab), eq("tab", 1, stock_tab), eq("tab", 2, chat_tab()),
                   eq("tab", 3, stats_tab), eq("tab", 4, order_tab())], "LISTS")

    # Deal menu (a buyer picked)
    deal = vlist([
        (row(choice("shname", BUYERS, 46, WHITE, T_BOLD), text("wants", 36, MUTED), digits("shqty", 1, 36, WHITE), text("x", 36, WHITE),
             pad=10.0, ha="HALIGN_LEFT"), 60),
        (name_field("shprod", 36), 50),
        (row(text("Offer", 32, MUTED), money("shoff", 6, 32, CYAN), text("Your price", 32, MUTED), money("shask", 6, 32, WHITE),
             pad=8.0, ha="HALIGN_LEFT"), 46),
        (row(choice("shpl", ["Profit", "Loss"], 34, colors={0: GREEN, 1: RED}, style=T_BOLD), money("shpla", 6, 34, WHITE), pad=10.0,
             ha="HALIGN_LEFT"), 50),
        (option([text("Accept offer", 38, WHITE, T_BOLD)], "shsel", 0), 84),
        (option([text("Counter   <", 38, WHITE, T_BOLD), money("shcnt", 6, 38, WHITE), text(">", 38, WHITE, T_BOLD)], "shsel", 1), 84),
        (option([text("Decline", 38, WHITE, T_BOLD)], "shsel", 2), 84),
        (option([text("Back", 38, WHITE, T_BOLD)], "shsel", 3), 84),
    ], 16.0)

    # Product menu
    prod = vlist([
        (name_field("shprod", 44), 64),
        (row(text("Cost", 32, MUTED), money("shcost", 5, 32, WHITE), text("Margin", 32, MUTED),
             choice("shms", ["+", "-"], 32, colors={0: GREEN, 1: RED}, style=T_NUM), money("shmar", 5, 32, WHITE), pad=8.0,
             ha="HALIGN_LEFT"), 46),
        (row(text("Demand", 32, MUTED), choice("shdem", ["Hot", "OK", "Cold", "Too pricey"], 34, colors={0: GREEN, 1: CYAN, 2: SUN, 3: RED},
                                                  style=T_BOLD), pad=12.0, ha="HALIGN_LEFT"), 50),
        (option([text("Price   <", 38, WHITE, T_BOLD), money("shask", 6, 38, WHITE), text(">", 38, WHITE, T_BOLD)], "shsel", 0), 84),
        (option([text("Restock 5 for", 38, WHITE, T_BOLD), money("shrc", 6, 38, WHITE)], "shsel", 1), 84),
        (option([text("Remove product", 38, WHITE, T_BOLD)], "shsel", 2), 84),
        (option([text("Back", 38, WHITE, T_BOLD)], "shsel", 3), 84),
    ], 16.0)

    # New product
    editor = vlist([
        (text("List a new product", 46, WHITE, T_BOLD), 60),
        (option([text("Name", 34, MUTED, T_BOLD), name_field("ename", 34, cursor=True)], "efield", 0, 80), 80),
        (option([text("You pay  <", 36, WHITE, T_BOLD), money("ecost", 5, 36, WHITE), text(">", 36, WHITE, T_BOLD)], "efield", 1, 76), 76),
        (option([text("Price  <", 36, WHITE, T_BOLD), money("eprice", 5, 36, WHITE), text(">", 36, WHITE, T_BOLD)], "efield", 2, 76), 76),
        (option([text("Quantity  <", 36, WHITE, T_BOLD), digits("eqty", 3, 36, WHITE), text(">", 36, WHITE, T_BOLD)], "efield", 3, 76), 76),
        (option([text("Buy for", 36, WHITE, T_BOLD), money("ebuy", 6, 36, WHITE)], "efield", 4, 76), 76),
        (option([text("Cancel", 36, WHITE, T_BOLD)], "efield", 5, 76), 76),
    ], 14.0)

    body = panel([eq("sheet", 0, lists), eq("sheet", 1, deal), eq("sheet", 2, prod), eq("sheet", 3, editor)], "BODY")

    hints = panel([eq("hint", 0, text("<  >  Tabs      A  Pick      B  Back", 28, DIM, ha="HALIGN_CENTER")),
                   eq("hint", 1, text("<  >  Change      A  Select      B  Back", 28, DIM, ha="HALIGN_CENTER")),
                   eq("hint", 2, text("Up/Down  Letter     <  >  Move     A  Done", 28, DIM, ha="HALIGN_CENTER")),
                   eq("hint", 3, text("Up/Down  Reply      A  Send      B  Back", 28, DIM, ha="HALIGN_CENTER")),
                   eq("hint", 4, text("D-pad  Move      A  Check      B  Back", 28, DIM, ha="HALIGN_CENTER"))],
                  "HINTS", ha="HALIGN_CENTER", va="VALIGN_BOTTOM", b=30)

    content = stack([header, tabrow, rule, body], pad=22.0, l=40, t=40, r=40, va="VALIGN_TOP")
    # rect(BG) is the safe base (shows if the texture ever fails to pack/load); the wallpaper sits on
    # top of it and under the content, so the Plug screen shows the photo behind everything.
    return panel([rect(BG, 32), image("PLUG_BG_GLOSS"), content, hints], "PLUG_ROOT")


def screen(src, dst):
    tree = ET.parse(src)
    ui = tree.getroot().find("UIScreen")
    assert ui is not None and ui.findtext("Name") == "SCRN_App_Sandbox_Main", "the sandbox screen"
    # Back: the flow link home (the stock one sends EXIT, which would close the whole phone), enabled by the plugin
    # only while no deal or product menu is open (Back closes those).
    back = [b for b in ui.iter("Item") if b.get("type") == "uiScreenHotkeyBehavior" and b.findtext("Name") == "back"]
    assert len(back) == 1, "the screen's Back"
    op = back[0].find("ScriptEventOp")
    assert op is not None and op.findtext("HashParameter") == "EXIT"
    idx = list(back[0]).index(op)
    back[0].remove(op)
    flow = ET.Element("FlowOp")
    sub(flow, "Link", "exit_app")
    back[0].insert(idx, flow)
    bs = ET.Element("BindingSet")
    lr = sub(bs, "LinkRequests")
    it = sub(lr, "Item")
    mp = sub(it, "MemberPath")
    sub(mp, "PathType", "PATH_LOCAL")
    sub(mp, "Path", "BehaviorSet.Behaviors.back.Enabled")
    bsu = sub(it, "BindingSetup")
    sub(bsu, "PathType", "PATH_ABSOLUTE")
    sub(bsu, "Path", ROOT + "allowback")
    kids = list(ui)
    ui.insert(kids.index(ui.find("BehaviorSet")) + 1, bs)
    ui.find("Name").text = "SCRN_Plug_Main"
    ch = ui.find("Children")
    for c in list(ch):
        ch.remove(c)
    ch.append(plug_screen())
    tree.write(dst, encoding="UTF-8", xml_declaration=True)


# ------------------------------------------------------------------ phone flow and home screen (as the example)
def once(text_, old):
    assert text_.count(old) == 1, "expected exactly once in the stock file: " + old.strip()[:70]
    return text_.index(old)


def launcher(src, dst):
    tree = ET.parse(src)
    root = tree.getroot()
    parent = {c: p for p in root.iter() for c in p}

    def one(what, test):
        found = [e for e in root.iter("Item") if test(e)]
        assert len(found) == 1, "expected exactly once in the launcher: " + what
        return found[0]

    res = one("the weather app's resource", lambda e: e.get("type") == "rage__fwuiFlowBlockStreamingDependencyResource"
              and e.findtext("Name") == "phone/app_weather/flow/app_weather")
    ours = copy.deepcopy(res)
    ours.find("Name").text = FLOW
    parent[res].append(ours)
    icon = one("the AI assistant app's icon", lambda e: e.get("type") == "rage__fwuiTiledTextureDependencyResource"
               and e.findtext("TiledTextureId") == "APP_ICON_AI_ASSISTANT")
    ours = copy.deepcopy(icon)
    ours.find("TiledTextureId").text = "APP_ICON_PLUG"  # added to data/ttdb/ui/ttdb_ui.ttpf by the mod
    parent[icon].append(ours)
    home = one("app_homescreen_view", lambda e: e.findtext("ID") == "app_homescreen_view")
    links = home.find("LinkMap")
    link = copy.deepcopy(next(e for e in links if e.get("key") == "to_app_weather"))
    link.set("key", "to_app_plug")
    target = link.findall(".//pathElements/Item")[-1]
    assert target.text == "app_weather"
    target.text = "app_plug"
    links.append(link)
    app = one("app_weather", lambda e: e.findtext("ID") == "app_weather")
    ours = copy.deepcopy(app)
    ours.find("ID").text = "app_plug"
    ours.find("State/Name").text = FLOW
    parent[app].append(ours)
    ET.indent(tree, "  ")
    tree.write(dst, encoding="UTF-8", xml_declaration=True)


def home_screen(src, dst):
    x = open(src, encoding="utf-8").read()
    # --- home-screen wallpaper: force our packed photo (PLUG_BG_GLOSS) in place of the game's
    #     selected wallpaper, so the desktop behind the app icons/reminders shows it too.
    #     Done first, before any index math below, so it can't shift the pill offsets.
    wp = "UiHomeScreenApp._wallpaperTiledTextureId"
    if wp in x:
        pos = x.index(wp)
        bstart = x.rindex("<BindingSet>", 0, pos)
        bend = x.index("</BindingSet>", pos) + len("</BindingSet>")
        x = x[:bstart] + "<TiledTextureId>PLUG_BG_GLOSS</TiledTextureId>" + x[bend:]
    i = x.index("      </Behaviors>")
    x = x[:i] + """        <Item type="uiScreenHotkeyBehavior">
          <Name>plugOpen</Name>
          <FlowOp>
            <Link>to_app_plug</Link>
          </FlowOp>
          <HintText>IB_SELECT</HintText>
          <HintVisible value="bool:false" />
          <Message>rage__fwuiInputMessageAccept</Message>
        </Item>
""" + x[i:]
    j = x.index("      <LinkRequests>\n") + len("      <LinkRequests>\n")
    x = x[:j] + """        <Item>
          <MemberPath>
            <PathType>PATH_LOCAL</PathType>
            <Path>BehaviorSet.Behaviors.plugOpen.Enabled</Path>
          </MemberPath>
          <BindingSetup>
            <PathType>PATH_ABSOLUTE</PathType>
            <Path>%s</Path>
          </BindingSetup>
        </Item>
""" % FOCUS + x[j:]
    a = x.index('          <Item type="rage__fwuiGrid">', once(x, "<Name>WPAN_AppList</Name>"))
    b = x.index("\n          </Item>\n", once(x, "<Name>TXT_AppName</Name>")) + len("\n          </Item>\n")
    pill = x[a:b]
    for old, new in (("UiHomeScreenApp._showAppName", FOCUS), ("<Name>GRD_AppName</Name>", "<Name>GRD_PlugName</Name>"),
                     ("RECT_AppNameBG", "RECT_PlugNameBG"),
                     ("<Name>TXT_AppName</Name>", "<Name>TXT_PlugName</Name>\n                <RawText>%s</RawText>" % NAME)):
        once(pill, old)
        pill = pill.replace(old, new)
    i = pill.index("                <BindingSet>", pill.index('<Item type="UIText">'))
    j = pill.index("                </BindingSet>\n", i) + len("                </BindingSet>\n")
    pill = pill[:i] + pill[j:]
    open(dst, "w", encoding="utf-8").write(x[:b] + pill + x[b:])


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = os.path.join(sys.argv[1], ARCHIVE), os.path.join(sys.argv[2], ARCHIVE)
    os.makedirs(dst, exist_ok=True)
    for name, make in ((LAUNCHER, launcher), (HOME, home_screen), (SCREEN, screen)):
        try:
            make(os.path.join(src, name), os.path.join(dst, name))
        except (AssertionError, ValueError, StopIteration) as e:
            sys.exit(f"{name}: not as this script expects (another game build?): {e or 'a place to edit is missing'}")
        print("wrote", os.path.join(dst, name), os.path.getsize(os.path.join(dst, name)), "bytes")
