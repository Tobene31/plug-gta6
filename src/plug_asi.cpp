// Plug.asi - a dealer app on Jason's in-game phone (GTA 6 under LarpCity), as a ViceHook plugin.
//
// - Adds a "Plug" tile to the phone's home screen (ViceHook phoneAppAdd). Open the phone (d-pad up), scroll to the
//   tile, press A: Plug opens where the phone is. B goes back, and closes Plug.
// - Everything is driven with the d-pad, A and B (the pad buttons ViceHook can keep from the game), or the keyboard:
//   arrows, Enter, Backspace/Esc.
// - Products have a cost and an asking price you set; buyers lowball, pay fair or over ask, and you can counter.
// - Deals pay into Jason's real wallet (moneyAdd), restocking takes real cash out of it.
// - New buyers come in as the game's own toast notices.
// - F6 (plug.ini) opens Plug anywhere, too.
// Needs ViceHook 0.14.0 or newer. All ViceHook calls are looked up at run time, so an older ViceHook gets a notice
// instead of a crash.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define _USE_MATH_DEFINES
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <algorithm>

// ------------------------------------------------------------------ ViceHook API (by GetProcAddress)
typedef void (*KeyboardHandler)(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL);
typedef void (*NativeWatcher)(uint64_t, const uint64_t*, int, const uint64_t*);
struct VhPad { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
#pragma pack(push, 8)
struct Entity { uint64_t a, b; };              // a game handle: two cells
struct Vector3 { float x, y, z, _w; };         // the VM's 16-byte vector: two cells
#pragma pack(pop)

static struct Vh {
    void (*scriptRegister)(HMODULE, void (*)());
    void (*scriptUnregister)(HMODULE);
    void (*scriptWait)(DWORD);
    void (*keyboardHandlerRegister)(KeyboardHandler);
    void (*keyboardHandlerUnregister)(KeyboardHandler);
    void (*blockGameInput)(uint32_t);
    void (*blockGameKey)(int);
    int (*keyToText)(DWORD, char*, int);
    int (*getPadKind)();
    void (*drawRect)(float, float, float, float, uint32_t);
    void (*drawText)(const char*, float, float, float, uint32_t, int);
    void (*drawTextFont)(const char*, float, float, float, uint32_t, int, int);
    void (*drawPoly)(const float*, int, uint32_t);
    void (*drawLine)(float, float, float, float, float, uint32_t);
    float (*getTextWidth)(const char*, float);
    void (*showNotification)(const char*);
    int (*hudNotice)(int, const char*, float);
    int (*hudHint)(const char*, const char*, float);
    void (*nativeInit)(uint64_t);
    void (*nativePush64)(uint64_t);
    uint64_t* (*nativeCall)();
    BOOL (*nativeExists)(uint64_t);
    int64_t (*moneyGet)(int);
    BOOL (*moneyAdd)(int, int64_t);
    BOOL (*nativeWatch)(uint64_t, NativeWatcher);
    BOOL (*phoneAppAdd)(uint32_t, uint64_t);
    BOOL (*phoneAppRemove)(uint32_t);
    int (*phoneAppShown)(uint32_t);
    BOOL (*memRead)(const void*, void*, size_t);
    void (*logLine)(const char*);
    BOOL (*gameInView)();
    int (*worldGetAll)(int, Entity*, int);
    int (*mapMarkerAddForEntity)(Entity, uint32_t);
    int (*mapMarkerAdd)(Vector3, uint32_t);
    BOOL (*mapMarkerRemove)(int);
    BOOL (*hudObjective)(const char*, int);
    BOOL (*hudObjectiveClear)();
    int (*hudPrompt)(const char*);
    BOOL (*hudPromptPressed)(int);
    BOOL (*hudPromptShown)(int);
    void (*hudPromptDelete)(int);
    BOOL (*giveWeapon)(Entity, uint32_t);
    uint32_t (*hudSubtitle)(const char*, int);
    BOOL (*spawnObject)(uint64_t, Vector3, Entity*);
    BOOL (*spawnVehicle)(uint64_t, Vector3, float, Entity*);
    BOOL (*spawnPed)(uint64_t, Vector3, float, Entity*);
    int (*createTexture)(const char*);
    void (*drawImage)(int, float, float, float, float, float);
} vh;

static bool LoadVh(HMODULE m) {
#define VHF(n) vh.n = reinterpret_cast<decltype(vh.n)>(GetProcAddress(m, #n))
    VHF(scriptRegister); VHF(scriptUnregister); VHF(scriptWait); VHF(keyboardHandlerRegister);
    VHF(keyboardHandlerUnregister); VHF(blockGameInput); VHF(blockGameKey); VHF(keyToText); VHF(getPadKind);
    VHF(drawRect); VHF(drawText); VHF(drawTextFont); VHF(drawPoly); VHF(drawLine); VHF(getTextWidth);
    VHF(showNotification); VHF(hudNotice); VHF(hudHint); VHF(nativeInit); VHF(nativePush64); VHF(nativeCall); VHF(nativeExists); VHF(moneyGet); VHF(moneyAdd); VHF(nativeWatch); VHF(phoneAppAdd);
    VHF(phoneAppRemove); VHF(phoneAppShown); VHF(memRead); VHF(logLine); VHF(gameInView); VHF(worldGetAll); VHF(mapMarkerAddForEntity); VHF(mapMarkerAdd); VHF(mapMarkerRemove); VHF(hudObjective); VHF(hudObjectiveClear);
    VHF(hudPrompt); VHF(hudPromptPressed); VHF(hudPromptShown); VHF(hudPromptDelete);
    VHF(giveWeapon); VHF(hudSubtitle); VHF(spawnObject); VHF(spawnVehicle); VHF(spawnPed); VHF(createTexture); VHF(drawImage);
#undef VHF
    return vh.scriptRegister && vh.scriptWait && vh.drawRect && vh.drawText && vh.keyboardHandlerRegister;
}
static void Log(const std::string& s) { if (vh.logLine) vh.logLine(("[Plug] " + s).c_str()); }
static void AppNotify(const std::string& title, const std::string& body) {  // the game's one-line toast: never holds the player
    if (vh.hudNotice && vh.hudNotice(11, (title + ": " + body).c_str(), 6.0f)) return;
    if (vh.showNotification) vh.showNotification((title + ": " + body).c_str());
}
static void Notify(const std::string& s) {
    if (vh.hudNotice && vh.hudNotice(11 /*VH_NOTICE_TOAST*/, s.c_str(), 5.0f)) return;
    if (vh.showNotification) vh.showNotification(s.c_str());
}

// ------------------------------------------------------------------ constants
#ifndef VK_GAMEPAD_A
#define VK_GAMEPAD_A 0xC3
#define VK_GAMEPAD_B 0xC4
#define VK_GAMEPAD_X 0xC5
#define VK_GAMEPAD_Y 0xC6
#define VK_GAMEPAD_RIGHT_SHOULDER 0xC7
#define VK_GAMEPAD_LEFT_SHOULDER 0xC8
#define VK_GAMEPAD_DPAD_UP 0xCB
#define VK_GAMEPAD_DPAD_DOWN 0xCC
#define VK_GAMEPAD_DPAD_LEFT 0xCD
#define VK_GAMEPAD_DPAD_RIGHT 0xCE
#endif
#define VH_BLOCK_KEYBOARD 1
#define VH_BLOCK_PAD_NAV 2
#define VH_BLOCK_MOUSE 4
#define VH_MONEY_WALLET 0

constexpr uint32_t joaat(const char* t) {
    uint32_t h = 0;
    for (; *t; t++) h += static_cast<unsigned char>(*t), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
constexpr uint32_t kApp = joaat("plugdealerapp");
constexpr uint64_t kIconDefault = 0x7F76BAFA77B67264ull;  // APP_ICON_DEFAULT, the game's grey tile picture
constexpr uint64_t kIconPlug = 0x7E8C043D60746989ull;     // APP_ICON_PLUG, the pill the Plug UI mod adds to ttdb_ui.ttpf
constexpr uint64_t kPeek = 0x0D8086C86FDC8EFCull;  // EVENTS_UI_PEEK_MESSAGE(channel, out)
constexpr uint32_t kCellphone = joaat("cellphone"), kItemFocused = joaat("item_focused");
constexpr uint32_t kItemSelected = joaat("item_selected"), kTempExitScreen = joaat("temp_exit_screen");

// colours 0xRRGGBBAA
static const uint32_t BG = 0x0D0820F4, CARD = 0x1A1033FF, CARD_SEL = 0x2A1A52FF, LINE = 0x2E1F52FF, TEXT = 0xF6F0FFFF,
                      MUTED = 0xB7A8D6FF, DIM = 0x8576A8FF, PINK = 0xFF3D9AFF, CYAN = 0x2EE6FFFF, SUN = 0xFFB35CFF,
                      RED = 0xFF7A7AFF, DARK = 0x0D0820FF;
static const uint32_t kProductColors[] = { 0xB98CFFFF, 0x2EE6FFFF, 0xFFB35CFF, 0xFF3D9AFF, 0x7CF29CFF, 0xFFE27AFF };

// ------------------------------------------------------------------ state
struct Product { std::string name; int cost, price, qty, color, value; int sup = 2, quality = 80; };  // cost: what you paid a unit; price: what you ask; value: what the street thinks it is worth (hidden)
struct Request {
    std::string name, area, note, item;
    int qty, offer, maxPay, trust, counters;
    DWORD at = 0;  // when the text came in (online buyers give up after a while)
    long long atMin = -1; int patience = 0;  // in-game minute it came in, and how many in-game minutes they'll wait
};
struct LogLine { std::string text, amount; bool plus; };

static std::vector<Product> products;
static std::vector<Request> requests;
static std::vector<LogLine> logLines;
// Chats: what each buyer said or did, newest first. verb 0 wants, 1 bought, 2 too pricey, 3 bailed
struct Chat { int buyer, area, verb, qty; std::string item; int amount; bool met; };
static std::vector<Chat> chats;
static const size_t kMaxChats = 30;
// The message card in the corner (like a text from WhatUp): who, what, until when
struct Msg { std::string from, text; };
static bool goodsBagOk = true;
static bool goodsBag = false;  // picked up at Tyrone's: the duffel stays on while there's product
#include "plug_tyrone.h"
struct TyMsg { bool me; int id; int qty; std::string prod; int suf; };  // a line in the chat with Tyrone
static std::vector<TyMsg> tyChat;
static int tyReplyId = -1, tyReplyQty = 0, tyReplySuf = 0; static std::string tyReplyProd; static DWORD tyReplyAt = 0;
static std::vector<std::pair<std::string, int>> soldDay;  // who you sold to, and on which in-game day: once a day each
static std::vector<Msg> msgQueue;
static Msg msgNow; static DWORD msgShownAt = 0, msgUntil = 0;
static DWORD jumpUntil = 0;   // while set, A on the phone's home screen opens Plug at Chats
static bool jumpArmed = false;  // the home screen's own select is switched off for that
static long long ownCash = 0;  // used only when the game's wallet can't be read
static int sales = 0, units = 0, rep = 50;
static long long totalProfit = 0;
static std::string savePath, iniPath, playerName = "Jason";
// The phone's screen as four corners (top-left, top-right, bottom-right, bottom-left), as parts of the game window.
// Measured from the game's own phone (it's held tilted); fit offsets and scales on top.
static float quad[8] = { 0.4221f, 0.1514f, 0.6103f, 0.1667f, 0.5587f, 0.8415f, 0.3666f, 0.7937f };
static float fitDx = 0, fitDy = 0, fitSx = 1, fitSy = 1;
static float slideV = 0;  // opening animation, in phone heights
static bool fitted = false;
static int hotkey = VK_F6;
static int maxPerDay = 10, minGapSec = 60;
static int curDay = -1, todayCount = 0;
// Online: buyers text in fast (3-5 a minute). Offline: nobody texts. Each in-game day has a cash cap that grows with your level.
static bool online = false;
static long long todayEarned = 0;
static const int kLevels = 5;
static const char* kLevelNames[kLevels] = { "Rookie", "Corner Boy", "Hustler", "Plug", "Kingpin" };
static const int kLevelDeals[kLevels] = { 0, 15, 40, 80, 150 };            // deals done to reach each level
static const long long kLevelCap[kLevels] = { 10000, 25000, 50000, 100000, -1 };  // -1: no cap
static DWORD nextOnlineAt = 0;
static long long lastBuyerGameMin = -1, nextGapGameMin = 0;
static DWORD lastBuyerTick = 0;
static bool realMoney = true;
static bool phoneUi = true;   // the Plug UI mod is installed: the tile opens Plug inside the phone
static bool inPhone = false;  // this time Plug is open inside the phone (else drawn over the game)

static std::atomic<uint32_t> g_focused{0};
static bool open = false;
static DWORD openedAt = 0;
static int tab = 0, sel = 0, sheetSel = 0;
static int oqty[15] = {};  // the Order grid: units to buy per product (0 = not ordered)
static bool renameOpen = false, orderFromTab = false; static std::string renameBuf; static int renameCur = 0;
static bool sheetOpen = false;
static int counterValue = 0;
static bool counterTouched = false;  // the price on the deal sheet was changed: Accept sends that price
static bool fitMode = false;
static int fitPart = 0;  // 0 move, 1 size
static int editField = 0;  // new product: 0 name, 1 cost, 2 price, 3 qty, 4 add, 5 cancel
static bool editorOpen = false;
static int editNameIdx = 0, editCost = 40, editPrice = 100, editQty = 5, editSup = 1, editItem = 0, editPage = 0;  // editPage 0: the dealers, 1: one dealer's menu
static std::string editName;
static bool editTyped = false;
static std::string toast; static DWORD toastUntil = 0;
static DWORD nextBuyerAt = 0;
static std::vector<DWORD> keyQueue;  // presses since the last frame (script thread only)
static HMODULE g_module;
static HANDLE g_mutex;

static const char* kBuyerNames[] = { "Lil Tre", "Marisol", "Dutch", "Kenji", "Big Rosa", "Snake", "Danny V", "Coco", "Rell", "Mona" };
static const char* kAreas[] = { "Vice Beach", "Little Havana", "Port Gellhorn", "Grassrivers", "Downtown", "Ambrosia" };
static const char* kPresetNames[] = { "Purple Haze", "Blue Magic", "Vice Dust", "Gator Green", "Ocean Ice", "Neon Kush",
                                      "Leonida Gold", "Sunset Rocks", "Keys Candy", "Swamp Smoke" };

static int BuyerNo(const std::string& n) { for (int i = 0; i < 10; ++i) if (n == kBuyerNames[i]) return i; return 0; }
static int AreaNo(const std::string& n) { for (int i = 0; i < 6; ++i) if (n == kAreas[i]) return i; return 0; }
static void AddChat(const std::string& buyer, const std::string& area, int verb, int qty, const std::string& item, int amount, bool met = false) {
    chats.insert(chats.begin(), Chat{ BuyerNo(buyer), AreaNo(area), verb, qty, item, amount, met });
    if (chats.size() > kMaxChats) chats.resize(kMaxChats);
}
static void Message(const std::string& from, const std::string& text) {  // a text from a buyer: the card in the corner
    msgQueue.push_back({ from, text });
    if (msgQueue.size() > 4) msgQueue.erase(msgQueue.begin());
}
static uint32_t joaatRT_lower(const char* t) {
    uint32_t h = 0;
    for (; *t; ++t) { char c = *t; if (c >= 'A' && c <= 'Z') c += 32; h += (uint8_t)c; h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15; return h;
}
static int Rnd(int n) { return n > 0 ? rand() % n : 0; }
// ---- the chat with Tyrone: lines from plug_tyrone.h; he answers a moment later ("typing...")
static void TyPush(bool me, int id, int qty = 0, const std::string& prod = "", int suf = 0) {
    tyChat.push_back({ me, id, qty, prod, suf });
    if (tyChat.size() > 40) tyChat.erase(tyChat.begin());
}
static std::string TyText(const TyMsg& t) {
    const TyLine& l = t.me ? kMeLines[t.id] : kTyLines[t.id];
    std::string s = l.a;
    if (!t.me && !l.b) s += " " + std::to_string(t.qty) + "x " + t.prod + " " + kSuffix[t.suf] + ".";
    else if (l.b && *l.b) s += std::string(" ") + l.b;
    return s;
}
static int TyPick(int first, int n) {  // a line of the group, not the same as his last one
    int last = -1;
    for (int i = (int)tyChat.size() - 1; i >= 0; --i) if (!tyChat[i].me) { last = tyChat[i].id; break; }
    int id = first + rand() % n;
    if (id == last && n > 1) id = first + (id - first + 1) % n;
    return id;
}
static void TyLater(int first, int n, int qty = 0, const std::string& prod = "", DWORD delay = 1800) {  // Tyrone answers after a beat
    tyReplyId = TyPick(first, n); tyReplyQty = qty; tyReplyProd = prod; tyReplySuf = rand() % kSuffixCount;
    tyReplyAt = GetTickCount() + delay + rand() % 1500;
}
static float RndF(float a, float b) { return a + (b - a) * (rand() % 1001) / 1000.0f; }
static std::string Money(long long v) {
    char raw[32]; snprintf(raw, sizeof raw, "%lld", v < 0 ? -v : v);
    std::string s = raw, out; int c = 0;
    for (int i = (int)s.size() - 1; i >= 0; --i) { out.insert(out.begin(), s[i]); if (++c % 3 == 0 && i > 0) out.insert(out.begin(), ','); }
    return (v < 0 ? "-$" : "$") + out;
}
static std::string Signed(long long v) { return (v >= 0 ? "+" : "") + Money(v); }
static int RoundTo(double v, int step) { return (int)(lround(v / step) * step); }
// ---- suppliers: who you buy from. Cheap ones sell fakes and cut stuff buyers can tell; the pricey ones sell the real thing.
struct Supplier { const char* name; int quality; float price; };  // quality 0-100; price: times the base price of a unit
static const Supplier kSuppliers[] = {  // same order as SUPPLIERS in make_plug_mod.py
    { "Budget pack", 25, 0.45f }, { "Street pack", 55, 0.75f }, { "House pack", 80, 1.0f }, { "Premium pack", 95, 1.45f }, { "Top shelf", 100, 1.75f } };  // all Tyrone's
static const int kSupCount = 5, kBaseUnit = 40;
static int QualityTier(int q) { return q < 40 ? 0 : q < 70 ? 1 : q < 90 ? 2 : 3; }  // Fake, Cut, Good, Pure
static const char* kTierName[] = { "Fake", "Cut", "Good", "Pure" };
// What each dealer sells: names fit the phone's 10-letter field (A-Z and spaces). base: a unit's price at "Good" quality.
struct CatItem { const char* name; int base; };
static const CatItem kCatalog[5][3] = {
    { { "BABY BLUE", 45 }, { "MOON DUST", 80 }, { "CHEAP KUSH", 30 } },     // Lil Cuz: fakes
    { { "STREET OG", 30 }, { "PINK MOLLY", 45 }, { "ROCK CANDY", 80 } },    // Tito: cut
    { { "BLUE DREAM", 30 }, { "GOLD BARS", 45 }, { "SNOW WHITE", 80 } },    // Mama G: good
    { { "PURPLE OG", 30 }, { "DOCTOR X", 45 }, { "PURE WHITE", 80 } },      // El Doctor: pure
    { { "GHOST OG", 30 }, { "CLOUD NINE", 45 }, { "VICE ICE", 80 } } };     // Ghost: the best
static const int kItemsEach = 3;
static int ItemBase(const std::string& name) {
    for (auto& row : kCatalog) for (auto& it : row) if (name == it.name) return it.base;
    return kBaseUnit;
}
static int ItemCost(int s, int i) {  // what a unit costs today: each dealer's prices move a little from day to day
    uint32_t h = (uint32_t)(curDay * 2654435761u) ^ (uint32_t)(s * 40503u + i * 977u);
    float swing = 0.88f + (h % 25) / 100.0f;  // 0.88 to 1.12
    int c = RoundTo(kCatalog[s][i].base * kSuppliers[s].price * swing, 1);
    return c < 5 ? 5 : c;
}
static int SupplierCost(int s, const std::string& name = "") {  // today's unit price at dealer s for that product
    for (int i = 0; i < kItemsEach; ++i) if (name == kCatalog[s][i].name) return ItemCost(s, i);
    int c = RoundTo(ItemBase(name) * kSuppliers[s].price, 1); return c < 5 ? 5 : c;
}
static int StreetValue(int quality, int base = kBaseUnit) { return RoundTo(base * (0.8f + 1.8f * quality / 100.0f) * RndF(0.92f, 1.08f), 5); }
static void AfterSale(const std::string& buyer, const std::string& item, int quality);
static int PriceStep(int v) { return v < 100 ? 5 : v < 1000 ? 10 : v < 10000 ? 50 : 250; }
static void Toast(const std::string& t) { toast = t; toastUntil = GetTickCount() + 3500; }
static void AddLog(const std::string& t, long long amt, bool plus) {
    logLines.insert(logLines.begin(), { t, (plus ? "+" : "-") + Money(amt), plus });
    if (logLines.size() > 8) logLines.resize(8);
}
static long long Wallet() {
    if (realMoney && vh.moneyGet) { int64_t v = vh.moneyGet(VH_MONEY_WALLET); if (v >= 0) return v; }
    return ownCash;
}
static DWORD ownPayAt = 0;  // Plug moved money just now: the crib guard leaves that alone
static bool Pay(long long amount) {  // + into the wallet, - out of it
    ownPayAt = GetTickCount();
    if (realMoney && vh.moneyAdd && vh.moneyGet && vh.moneyGet(VH_MONEY_WALLET) >= 0) return vh.moneyAdd(VH_MONEY_WALLET, amount) != 0;
    if (ownCash + amount < 0) return false;
    ownCash += amount; return true;
}

// ------------------------------------------------------------------ save / config
static std::string Clean(std::string s) { for (auto& ch : s) if (ch == '|' || ch == '\n' || ch == '\r') ch = ' '; return s; }
// ---- re-ups: what you order from Tyrone waits at his kitchen counter till you pick it up
struct Order { std::string name; int qty, cost, price, sup, quality, value; };
static std::vector<Order> orders;
static float cribH = 3.70f;  // the way you face the counter
static Vector3 crib{ -812.77f, 1423.10f, 7.09f, 0 };  // Tyrone's counter (plug_phone.ini crib_x/y/z)
static void Save() {
    FILE* f = fopen(savePath.c_str(), "wb"); if (!f) return;
    fprintf(f, "PLUGASI3\n%lld|%d|%d|%d|%lld|%d|%d|%d|%lld\n", ownCash, sales, units, rep, totalProfit, curDay, todayCount, online ? 1 : 0, todayEarned);
    for (auto& p : products) fprintf(f, "P|%s|%d|%d|%d|%d|%d|%d|%d\n", Clean(p.name).c_str(), p.cost, p.price, p.qty, p.color, p.value, p.sup, p.quality);
    for (auto it = chats.rbegin(); it != chats.rend(); ++it)
        fprintf(f, "C|%d|%d|%d|%d|%s|%d|%d\n", it->buyer, it->area, it->verb, it->qty, Clean(it->item).c_str(), it->amount, it->met ? 1 : 0);
    if (goodsBag) fprintf(f, "G|1\n");
    for (auto& d : soldDay) fprintf(f, "D|%s|%d\n", d.first.c_str(), d.second);
    for (size_t i = tyChat.size() > 20 ? tyChat.size() - 20 : 0; i < tyChat.size(); ++i) {
        const TyMsg& t = tyChat[i];
        fprintf(f, "Y|%d|%d|%d|%s|%d\n", t.me ? 1 : 0, t.id, t.qty, t.prod.empty() ? "-" : t.prod.c_str(), t.suf);
    }
    for (auto& o : orders) fprintf(f, "O|%s|%d|%d|%d|%d|%d|%d\n", Clean(o.name).c_str(), o.qty, o.cost, o.price, o.sup, o.quality, o.value);
    fclose(f);
}
static std::vector<std::string> Split(const std::string& s, size_t from) {
    std::vector<std::string> parts; size_t a = from, b;
    while ((b = s.find('|', a)) != std::string::npos) { parts.push_back(s.substr(a, b - a)); a = b + 1; }
    parts.push_back(s.substr(a));
    return parts;
}
static void Load() {  // a save of an older Plug starts fresh: no products, no stats
    products.clear(); chats.clear(); orders.clear();
    FILE* f = fopen(savePath.c_str(), "rb");
    std::vector<std::string> lines;
    if (f) { char line[256]; while (fgets(line, sizeof line, f)) { std::string s = line; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); lines.push_back(s); } fclose(f); }
    sales = units = 0; rep = 50; totalProfit = 0; ownCash = 2500; curDay = -1; todayCount = 0; todayEarned = 0; int onl = 0;
    if (lines.size() >= 2 && lines[0] == "PLUGASI3") {
        sscanf(lines[1].c_str(), "%lld|%d|%d|%d|%lld|%d|%d|%d|%lld", &ownCash, &sales, &units, &rep, &totalProfit, &curDay, &todayCount, &onl, &todayEarned);
        online = onl != 0;
        for (size_t i = 2; i < lines.size(); ++i) {
            if (lines[i].rfind("C|", 0) == 0) {  // oldest first in the file
                auto c = Split(lines[i], 2);
                if (c.size() == 7) chats.insert(chats.begin(), Chat{ atoi(c[0].c_str()) % 10, atoi(c[1].c_str()) % 6, atoi(c[2].c_str()) & 3,
                                                                    atoi(c[3].c_str()), c[4], atoi(c[5].c_str()), c[6] == "1" });
                continue;
            }
            if (lines[i].rfind("G|1", 0) == 0) { goodsBag = true; continue; }
            if (lines[i].rfind("D|", 0) == 0) {
                size_t bar = lines[i].find('|', 2);
                if (bar != std::string::npos) soldDay.push_back({ lines[i].substr(2, bar - 2), atoi(lines[i].c_str() + bar + 1) });
                continue;
            }
            if (lines[i].rfind("Y|", 0) == 0) {
                int me = 0, id = 0, qty = 0, suf = 0; char prod[64] = { 0 };
                if (sscanf(lines[i].c_str() + 2, "%d|%d|%d|%63[^|]|%d", &me, &id, &qty, prod, &suf) == 5) {
                    int lim = me ? kMeCount : kTyCount;
                    if (id >= 0 && id < lim) tyChat.push_back({ me != 0, id, qty, strcmp(prod, "-") ? prod : "", suf % kSuffixCount });
                }
                continue;
            }
            if (lines[i].rfind("O|", 0) == 0) {
                auto o = Split(lines[i], 2);
                if (o.size() == 7) orders.push_back({ o[0], atoi(o[1].c_str()), atoi(o[2].c_str()), atoi(o[3].c_str()), atoi(o[4].c_str()) % kSupCount, atoi(o[5].c_str()), atoi(o[6].c_str()) });
                continue;
            }
            if (lines[i].rfind("P|", 0) != 0) continue;
            auto p = Split(lines[i], 2);
            if (p.size() == 6 || p.size() == 8) {
                Product q{ p[0], atoi(p[1].c_str()), atoi(p[2].c_str()), atoi(p[3].c_str()), atoi(p[4].c_str()) % 6, atoi(p[5].c_str()) };
                if (p.size() == 8) { q.sup = atoi(p[6].c_str()) % kSupCount; q.quality = atoi(p[7].c_str()); }
                products.push_back(q);
            }
        }
    }
    for (auto& p : products) { if (p.cost < 1) p.cost = 1; if (p.value < 1) p.value = p.cost * 2; }
    if (chats.size() > kMaxChats) chats.resize(kMaxChats);
}
static int ParseKey(const char* s) {
    if ((s[0] == 'F' || s[0] == 'f') && atoi(s + 1) >= 1 && atoi(s + 1) <= 24) return VK_F1 + atoi(s + 1) - 1;
    if (!_stricmp(s, "home")) return VK_HOME; if (!_stricmp(s, "end")) return VK_END;
    if (!_stricmp(s, "pageup")) return VK_PRIOR; if (!_stricmp(s, "pagedown")) return VK_NEXT;
    if (!_stricmp(s, "none")) return -1;
    return 0;
}
static float IniF(const char* k, float d) { char b[32]; GetPrivateProfileStringA("plug", k, "", b, sizeof b, iniPath.c_str()); return b[0] ? (float)atof(b) : d; }
static int IniI(const char* k, int d) { return GetPrivateProfileIntA("plug", k, d, iniPath.c_str()); }
static void WriteF(const char* k, float v) { char b[32]; snprintf(b, sizeof b, "%.4f", v); WritePrivateProfileStringA("plug", k, b, iniPath.c_str()); }
static void SaveFit() {
    WriteF("fit_x", fitDx); WriteF("fit_y", fitDy); WriteF("fit_w", fitSx); WriteF("fit_h", fitSy);
    fitted = true;
}
static std::string IniS(const char* k, const std::string& d) { char b[160]; GetPrivateProfileStringA("plug", k, "", b, sizeof b, iniPath.c_str()); return b[0] ? std::string(b) : d; }
static int robChance = 12;
static bool chimeOn = true;
static bool autoOpen = false; static DWORD autoEnterAt = 0, jumpArmedAt = 0;  // auto_open=0: D-pad up opens the phone only, A then opens the order  // phone_sound=0: no phone sound on a new text
static bool nativeCardOn = false;  // native_card=1: the game's own card (top right, where the game puts it)
static int farChance = 60; static float farMax = 1600.0f;  // buyers across town (1600 m is about a mile)
static int farDenseMin = 5;  // a far spot needs this many road nodes within ~70 m to count as built-up (not a highway)
static bool voicesOn = true;  // plug_phone.ini voices
static bool ttsOn = true;     // plug_phone.ini tts  // percent of meet-ups that are a set-up (plug_phone.ini setup_chance)
// ---- the product bag on Jason's back while online (plug_phone.ini [plug] bag=0 turns it off; the rest tunes its place)
static bool bagWanted = true; static std::string bagBone = "SKEL_Spine3"; static int bagTint = -1;
static bool spawnBuyers = true;  // spawn_buyers: every buyer is a fresh ped (the game draws those for sure)
static bool cribNoSell = true;  // crib_no_sell: no selling Tyrone's goods back to him
static bool gameLoot = true;  // plug_phone.ini game_loot=1: the game's own Y pick-up at Tyrone's stays on, so the game puts its own carry bag on you
static float bagOff[6] = { 0.07f, -0.13f, 0.0f, 0.0f, 90.0f, 175.0f };
static uint64_t bagModel = 0xCBC44C77A3DF5B86ull;  // prop_am_bag_player_rucksack_leather_01a
static float bagSpawnZ = 2.5f;
static uint64_t scooterModel = 0x5CC62112F58B4E42ull;  // ragno: the moped
static void ReadBagConfig() {
    bagWanted = IniI("bag", 1) != 0;
    goodsBagOk = IniI("goods_bag", 1) != 0;  // goods_bag=0: no bag after a pickup (to try outfits)
    bagSpawnZ = IniF("bag_spawn_z", 2.5f);
    crib.x = IniF("crib_x", crib.x); crib.y = IniF("crib_y", crib.y); crib.z = IniF("crib_z", crib.z); cribH = IniF("crib_heading", cribH);
    {   // scooter_model: fane (the Shift-E FAN-E stand-up e-scooter, default), ragno (the moped), sanchez, bmx, or a model key in hex
        std::string m = IniS("scooter_model", "fane");
        scooterModel = 0x8EA8FC103C513F9Aull;
        if (_stricmp(m.c_str(), "ragno") == 0) scooterModel = 0x5CC62112F58B4E42ull;
        else if (_stricmp(m.c_str(), "sanchez") == 0) scooterModel = 0x10D323D555AC74DBull;
        else if (_stricmp(m.c_str(), "bmx") == 0) scooterModel = 0x70D54E4D43616BCBull;
        else if (_stricmp(m.c_str(), "fane") != 0 && m.size() > 8) scooterModel = strtoull(m.c_str(), nullptr, 16);
    }
    {   // bag_model: duffle (the player's duffel, default), duffle2, gym, rucksack, lucia, jason, or a model key in hex
        std::string m = IniS("bag_model", "rucksack");
        static const struct { const char* n; uint64_t k; } kBags[] = {
            { "duffle", 0xCC8B2EC5037E818Dull }, { "duffle2", 0x419A2B6C5F4CEA18ull }, { "gym", 0xEA4BEE3A1CE77FE8ull },
            { "rucksack", 0xCBC44C77A3DF5B86ull }, { "lucia", 0xB7B9DEEF1177FF3Eull }, { "jason", 0x42C5FCE203A038F5ull } };
        bagModel = 0xCBC44C77A3DF5B86ull;
        bool named = false;
        for (auto& b : kBags) if (_stricmp(m.c_str(), b.n) == 0) { bagModel = b.k; named = true; }
        if (!named && m.size() > 8) bagModel = strtoull(m.c_str(), nullptr, 16);
    }
    bagTint = IniI("bag_tint", -1);
    gameLoot = IniI("game_loot", 1) != 0;
    cribNoSell = IniI("crib_no_sell", 1) != 0;
    spawnBuyers = IniI("spawn_buyers", 1) != 0;  // the bag's color variant (the scan shows it); -1 leaves the model's own
    bagBone = IniS("bag_bone", "SKEL_Spine3");  // her upper back; empty: the ped's root (the hips)
    static const char* k[6] = { "bag_x", "bag_y", "bag_z", "bag_rot_x", "bag_rot_y", "bag_rot_z" };
    static const float d[6] = { 0.32f, -0.2f, 0.0f, 180.0f, 90.0f, 0.0f };  // on SKEL_Spine3, tuned live on Lucia 2026-12-19
    for (int i = 0; i < 6; ++i) bagOff[i] = IniF(k[i], d[i]);
}
static void ReadConfig() {
    if (GetFileAttributesA(iniPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        FILE* f = fopen(iniPath.c_str(), "wb");
        if (f) {
            fputs("[plug]\n"
                  "; Opens Plug anywhere (the phone tile works too): F1-F12, Home, End, PageUp, PageDown, or none\n"
                  "hotkey=F6\n"
                  "; Pay deals into Jason's real wallet (1) or keep Plug's own cash (0)\n"
                  "real_money=1\n"
                  "; 1: the Plug UI mod is installed, the phone tile opens Plug inside the phone. 0: drawn over the game\n"
                  "phone_ui=1\n"
                  "; Most buyers in one in-game day (they're spread over the day), and the fewest real seconds between two\n"
                  "max_per_day=10\nmin_gap_seconds=60\n"
                  "; Plug sits on the phone's screen. Stats > Fit Plug to the phone nudges it and saves fit_x/fit_y/fit_w/fit_h.\n"
                  "; phone_quad (optional): the screen's corners TL,TR,BR,BL as x,y parts of the window\n", f);
            fclose(f);
        }
    }
    char b[32]; GetPrivateProfileStringA("plug", "hotkey", "F6", b, sizeof b, iniPath.c_str());
    int k = ParseKey(b); hotkey = k == 0 ? VK_F6 : k;
    realMoney = IniI("real_money", 1) != 0;
    phoneUi = IniI("phone_ui", 1) != 0;
    maxPerDay = IniI("max_per_day", 10); minGapSec = IniI("min_gap_seconds", 60);
    voicesOn = IniI("voices", 1) != 0;
    ttsOn = IniI("tts", 1) != 0;
    ReadBagConfig();
    farChance = IniI("far_chance", 60); farMax = IniF("far_max_m", 1600.0f); if (farMax < 200) farMax = 200; farDenseMin = IniI("far_dense_min", 5);
    chimeOn = IniI("phone_sound", 1) != 0;
    nativeCardOn = IniI("native_card", 0) != 0;
    autoOpen = IniI("auto_open", 0) != 0;
    robChance = IniI("setup_chance", 12); if (robChance < 0) robChance = 0; if (robChance > 100) robChance = 100;
    if (maxPerDay < 1) maxPerDay = 1; if (maxPerDay > 50) maxPerDay = 50; if (minGapSec < 10) minGapSec = 10;
    fitted = IniI("fitted", 0) != 0;
    char q[160]; GetPrivateProfileStringA("plug", "phone_quad", "", q, sizeof q, iniPath.c_str());
    float t[8];
    if (q[0] && sscanf(q, "%f,%f,%f,%f,%f,%f,%f,%f", &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6], &t[7]) == 8) memcpy(quad, t, sizeof quad);
    fitDx = IniF("fit_x", 0); fitDy = IniF("fit_y", 0); fitSx = IniF("fit_w", 1); fitSy = IniF("fit_h", 1);
    fitted = true;  // the phone's place is known; Stats > Fit adjusts it
}

// ------------------------------------------------------------------ game logic
static int CallInt(uint64_t id) {
    if (!vh.nativeInit || !vh.nativeCall) return -1;
    vh.nativeInit(id); uint64_t* r = vh.nativeCall();
    return r ? (int)(int32_t)r[0] : -1;
}
// The game's clock: an absolute minute count and the day it falls on. FALSE when it can't be read.
static bool GameClock(long long& minute, int& day) {
    static int ok = -1;
    if (ok < 0) ok = vh.nativeExists && vh.nativeExists(0x3D4E6E6637D30DF7ull) && vh.nativeExists(0x47DC2440B1E9DDCEull) &&
                     vh.nativeExists(0x3ABB7F5A20D02869ull) ? 1 : 0;
    if (!ok) return false;
    int h = CallInt(0x3D4E6E6637D30DF7ull), m = CallInt(0x47DC2440B1E9DDCEull), d = CallInt(0x3ABB7F5A20D02869ull);
    int mo = CallInt(0x86154E53D2BB1703ull), y = CallInt(0x73B5B7451EC9235Dull);
    if (h < 0 || h > 23 || m < 0 || m > 59 || d < 1 || d > 31) return false;
    if (mo < 0 || mo > 11) mo = 0; if (y < 0 || y > 9999) y = 0;
    day = (y * 12 + mo) * 31 + d;
    minute = (long long)day * 1440 + h * 60 + m;
    return true;
}
static long long NowGameMin() {  // the game's clock in minutes; 1 in-game minute per 2 real seconds when it can't be read
    long long gm; int day;
    if (GameClock(gm, day)) return gm;
    return GetTickCount() / 2000;
}
static void NewGap() { nextGapGameMin = (long long)(1440.0 / maxPerDay * RndF(0.6f, 1.4f)); }
static void ScheduleBuyer() { nextBuyerAt = GetTickCount() + 1000u; }
static Product* FindProduct(const std::string& n) { for (auto& p : products) if (p.name == n) return &p; return nullptr; }
static int AskTotal(const Request& r) { Product* p = FindProduct(r.item); return p ? p->price * r.qty : r.offer; }
static int CostTotal(const Request& r) { Product* p = FindProduct(r.item); return p ? p->cost * r.qty : 0; }
static const char* OfferKind(const Request& r) {
    int ask = AskTotal(r);
    if (r.offer < ask * 0.97) return "Lowball";
    if (r.offer > ask * 1.03) return "Over ask";
    return "Your price";
}
static int Demand(const Product& p) {  // 0 hot, 1 ok, 2 cold, 3 too pricey: your price against the street value
    float k = p.value > 0 ? p.price / (float)p.value : 9.0f;
    return k <= 0.9f ? 0 : k <= 1.1f ? 1 : k <= 1.35f ? 2 : 3;
}
static const char* kDemand[] = { "Hot", "OK", "Cold", "Too pricey" };
static int BuyerMsg();
static int Level() { int l = 0; for (int i = 0; i < kLevels; ++i) if (sales >= kLevelDeals[i]) l = i; return l; }
static long long Cap() { return kLevelCap[Level()]; }
static int PendingCash();
static long long CapLeft() {  // what you can still take in today, counting deals already on their way
    long long c = Cap(); if (c < 0) return 1LL << 40;
    long long left = c - todayEarned - PendingCash(); return left > 0 ? left : 0;
}
static bool HasStock() { for (auto& p : products) if (p.qty > 0) return true; return false; }
static int BuyerMsg() { return online ? 1 : (Cap() >= 0 && CapLeft() <= 0) ? 2 : !HasStock() ? 3 : 0; }
static void GoOnline(bool on);
// A buyer looks at one of your products: buys at your price, lowballs when it's a bit high, or turns it down.
static int GameDay() { return (int)(NowGameMin() / 1440); }
static bool SoldToday(const std::string& n) { int d = GameDay(); for (auto& x : soldDay) if (x.first == n && x.second == d) return true; return false; }
static void MarkSold(const std::string& n) {
    int d = GameDay();
    for (auto& x : soldDay) if (x.first == n) { x.second = d; return; }
    soldDay.push_back({ n, d });
}
static bool MeetingWith(const std::string& n);
static std::string FreeBuyer() {  // a buyer who hasn't bought today and isn't already texting or meeting you
    std::vector<std::string> ok;
    for (int i = 0; i < 10; ++i) {
        std::string n = kBuyerNames[i];
        bool busy = SoldToday(n);
        for (auto& r : requests) if (r.name == n) busy = true;
        if (MeetingWith(n)) busy = true;
        if (!busy) ok.push_back(n);
    }
    return ok.empty() ? "" : ok[Rnd((int)ok.size())];
}
static void MakeRequest() {
    if (products.empty() || requests.size() >= (online ? 8u : 5u)) return;
    std::vector<int> pick;
    for (int i = 0; i < (int)products.size(); ++i) if (products[i].qty > 0) pick.push_back(i);
    if (pick.empty()) { if (online) return; for (int i = 0; i < (int)products.size(); ++i) pick.push_back(i); }
    const Product& p = products[pick[Rnd((int)pick.size())]];
    std::string who = FreeBuyer();
    if (who.empty()) return;  // everyone bought today: new buyers tomorrow (in-game)
    Request r{ who, kAreas[Rnd(6)], "", p.name, 1 + Rnd(4), 0, 0, 1 + Rnd(5), 2 };
    float most = p.value * RndF(0.75f, 1.30f) * (1.0f + (rep - 50) / 500.0f);  // what this buyer would pay a unit
    int ask = p.price * r.qty;
    if (p.price <= most) {
        r.offer = ask;
        if (most > p.price * 1.2f && Rnd(100) < 20) r.offer = RoundTo(ask * RndF(1.05f, 1.15f), 5);  // keen: a tip on top
        r.maxPay = RoundTo(std::max((float)r.offer, most * r.qty) * 1.02f, 5);
    } else if (p.price <= most * 1.3f) {
        r.offer = RoundTo(most * r.qty, 5);
        r.maxPay = RoundTo(most * r.qty * RndF(1.05f, 1.15f), 5);
    } else {
        Message(r.name, Money(p.price) + " a piece for " + p.name + "? Nah, that's way too much.");
        AddChat(r.name, r.area, 2, r.qty, p.name, p.price * r.qty);
        rep = rep > 0 ? rep - 1 : 0;
        return;
    }
    if (r.offer < 5) r.offer = 5;
    if (r.maxPay < r.offer) r.maxPay = r.offer;
    r.at = GetTickCount(); r.atMin = NowGameMin(); r.patience = 420 + Rnd(181);  // 7-10 in-game hours (about 14-20 real minutes)
    requests.push_back(r);
    static const char* hi[] = { "yo", "ayy", "wassup", "hey" };
    std::string say = std::string(hi[Rnd(4)]) + ", you got " + std::to_string(r.qty) + "x " + r.item + "? ";
    say += r.offer < ask ? "I can do " + Money(r.offer) + "." : r.offer > ask ? Money(r.offer) + ", keep the change." : Money(r.offer) + " like you said.";
    Message(r.name, say);
    AddChat(r.name, r.area, 0, r.qty, r.item, r.offer);
}

// ------------------------------------------------------------------ meet-ups: hand the product over in person
#include <type_traits>
template <typename T> static void PushArg(const T& v) {
    if constexpr (std::is_same_v<T, bool>) vh.nativePush64(v ? 1 : 0);
    else if constexpr (sizeof(T) <= 8) { uint64_t c = 0; memcpy(&c, &v, sizeof(T)); vh.nativePush64(c); }
    else { uint64_t c[2] = { 0, 0 }; memcpy(c, &v, sizeof(T)); vh.nativePush64(c[0]); vh.nativePush64(c[1]); }
}
template <typename R, typename... A> static R Call(uint64_t id, A... args) {
    vh.nativeInit(id);
    (PushArg(args), ...);
    uint64_t* ret = vh.nativeCall();
    if constexpr (!std::is_void_v<R>) { R out{}; if (ret) memcpy(&out, ret, sizeof(R)); return out; }
}
static bool B(uint32_t v) { return (v & 0xFF) != 0; }
static Entity PlayerPed() { return Call<Entity>(0x6471F11FF69D8A77ull); }
static Vector3 Pos(Entity e) { return Call<Vector3>(0x6C660BB25792A0F9ull, e, (uint64_t)1); }
static bool Exists(Entity e) { return B(Call<uint32_t>(0xD1F0E9882BD42914ull, e)); }
static bool Dead(Entity e) { return B(Call<uint32_t>(0x18AFB44582A4E077ull, e)); }
static bool InVehicle(Entity e) { return B(Call<uint32_t>(0xE2DA35F466854298ull, e, (uint64_t)0, (uint64_t)0, (uint64_t)0)); }
static float Dist(const Vector3& a, const Vector3& b) { float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z; return sqrtf(dx * dx + dy * dy + dz * dz); }
static bool SameEntity(const Entity& a, const Entity& b) { return a.a == b.a && a.b == b.b; }
static bool Seen(const Entity& e) {  // drawn in the world: visible, not faded out
    if (!B(Call<uint32_t>(0x805BFB3500369134ull, e))) return false;   // IS_ENTITY_VISIBLE
    int a = Call<int>(0xB050D415E44AFE9Dull, e);                       // GET_ENTITY_ALPHA
    return a < 0 || a >= 200;
}
static void ShowPed(const Entity& e) {
    Call<void>(0x37B27ED0E86B4B03ull, e, (uint64_t)1);   // SET_ENTITY_VISIBLE
    Call<void>(0xB88626548BB4610Bull, e);                // RESET_ENTITY_ALPHA
}

struct Meet { Entity ped; int marker; std::string name, area, item; int qty, amount, cost; DWORD started, lastTask; bool close; int prompt; DWORD handing; int stage;
               uint32_t origGroup = 0; bool robber = false; int rob = 0; DWORD robAt = 0;
               int talk = 0; DWORD closeSince = 0, lastLine = 0; bool go = false; bool fake = false; bool copsDone = false; bool handHint = false;
               int sex = -1;  // the ped actually standing there: 0 a man, 1 a woman, -1 not known
               bool away = false; Vector3 spot{}; DWORD spawnTry = 0;
               int car = 0; Entity veh{}; int seat = -2; bool window = false; DWORD carAt = 0; DWORD hornHint = 0; DWORD invisSince = 0; };  // car: 1 walking over, 2 in the seat / at the window  // far: waiting at a spot across town, no ped yet
static std::vector<Meet> meets;
static bool MeetingWith(const std::string& n) { for (auto& m : meets) if (m.name == n) return true; return false; }
static int PendingCash() { int t = 0; for (auto& m : meets) t += m.amount; return t; }
static std::string CapText() { long long c = Cap(); return c < 0 ? std::string("no limit") : Money((int)c); }
static void GoOnline(bool on) {
    if (on == online) return;
    if (on && Cap() >= 0 && CapLeft() <= 0) { Toast("Daily cap hit (" + CapText() + "). Back online tomorrow."); return; }
    if (on && !HasStock()) { Toast("You got nothing to sell. Buy from a dealer first."); return; }
    online = on;
    if (on) { nextOnlineAt = GetTickCount() + 4000u; AppNotify("PLUG", "You're online. Buyers incoming."); }
    else AppNotify("PLUG", "You're offline.");
    Save();
}
// Cash from a finished deal: counts toward today's cap, and deals done push your level up.
static void Earned(int amount) {
    todayEarned += amount;
    int l = Level();
    if (l > 0 && sales == kLevelDeals[l]) {
        AppNotify("PLUG", std::string("Level up: ") + kLevelNames[l] + (Cap() < 0 ? std::string(". No daily cap anymore.") : ". Daily cap " + CapText() + "."));
        Message("The Connect", std::string("Word is you're a ") + kLevelNames[l] + " now. Keep it moving.");
    }
    if (online && Cap() >= 0 && CapLeft() <= 0) {
        online = false;
        AppNotify("PLUG", "Daily cap hit: " + CapText() + ". You're offline till tomorrow.");
    }
}
static bool g_meetOk = false;  // the natives and ViceHook calls a meet-up needs are all there
static const int kMaxMeets = 3;
static const DWORD kMeetTimeout = 8 * 60 * 1000;

static bool MeetInit() {
    if (!vh.nativeInit || !vh.nativeCall || !vh.nativeExists || !vh.worldGetAll || !vh.mapMarkerAddForEntity || !vh.mapMarkerRemove) return false;
    const uint64_t need[] = { 0x6471F11FF69D8A77ull, 0x6C660BB25792A0F9ull, 0xD1F0E9882BD42914ull, 0x18AFB44582A4E077ull, 0xE2DA35F466854298ull,
                              0x566D8862467FF9E2ull, 0x73934974EDACB3CBull, 0xB24B442EEC7E6F09ull, 0x126CE6A66E641EC1ull, 0xEEACAC53A52DC2BFull,
                              0xD8B095E444631F88ull, 0x9268240B607556B2ull, 0xE9500D321E10C3EDull };
    for (uint64_t n : need) if (!vh.nativeExists(n)) { Log("meet-ups off: a native is missing"); return false; }
    return true;
}
// A free-roam person 25-110 m away: human, alive, on foot, not a player, not anyone a mission or story script holds.
static bool IsExiting(const Entity& e);
static void ReleasePed(Entity e) {  // the deal's over: the game may tidy the buyer away again
    if (!(e.a | e.b) || !Exists(e) || IsExiting(e)) return;
    Entity c = e;
    Call<void>(0xC9AB631CDA6A22BDull, (uint64_t)(uintptr_t)&c);  // SET_PED_AS_NO_LONGER_NEEDED
}
static int PedSex(Entity e) {  // IS_PED_MALE: 0 a man, 1 a woman, -1 when the game can't say
    if (!vh.nativeExists(0x8B7745B99260A055ull)) return -1;
    return B(Call<uint32_t>(0x8B7745B99260A055ull, e)) ? 0 : 1;
}
#include "plug_peds.h"
static bool RealPed(const Entity& e) {  // a named street-person model, not one of the game's never-drawn fillers
    uint64_t m = Call<uint64_t>(0x6DEF2C9A2589560Cull, e);
    return std::binary_search(std::begin(kRealPeds), std::end(kRealPeds), m);
}
static bool PickBuyer(Entity& out, int wantSex = -1, const Vector3* center = nullptr, float lo = 25.0f, float hi = 110.0f) {
    static Entity peds[768];
    int n = vh.worldGetAll(0 /*VH_WORLD_PEDS*/, peds, 768);
    if (n <= 0) return false;
    if (n > 768) n = 768;
    Entity me = PlayerPed();
    Vector3 mp = center ? *center : Pos(me);
    std::vector<int> good;
    for (int i = 0; i < n; ++i) {
        const Entity& e = peds[i];
        if (SameEntity(e, me) || !Exists(e)) continue;
        bool taken = false; for (auto& m : meets) if (SameEntity(m.ped, e)) taken = true;
        if (taken) continue;
        if (!B(Call<uint32_t>(0x566D8862467FF9E2ull, e)) || B(Call<uint32_t>(0x73934974EDACB3CBull, e))) continue;  // human, not a player
        if (B(Call<uint32_t>(0xB24B442EEC7E6F09ull, e)) || Dead(e) || InVehicle(e)) continue;                        // not a mission/story ped
        if (!Seen(e)) continue;
        if (vh.nativeExists && vh.nativeExists(0x2107BA504071A6BBull) && Call<int>(0x2107BA504071A6BBull, e) != 0) continue;  // not someone standing inside a shop/building
        if (spawnBuyers && !RealPed(e)) continue;                                                                       // only kinds the game draws                                                                                          // no hidden or faded-out peds
        float d = Dist(Pos(e), mp);
        if (d >= lo && d <= hi) good.push_back(i);
    }
    if (good.empty()) return false;
    if (wantSex >= 0) {  // a man for a man's name, a woman for a woman's, when there's one around
        std::vector<int> match; for (int i : good) if (PedSex(peds[i]) == wantSex) match.push_back(i);
        if (!match.empty()) good.swap(match);
    }
    out = peds[good[Rnd((int)good.size())]];
    // Some of the game's street people never get drawn (you hear them, the marker's there, nobody's standing there).
    // So the buyer is a fresh ped of the same kind, made right beside the one picked: one the game always draws.
    if (spawnBuyers && vh.spawnPed) {
        uint64_t model = Call<uint64_t>(0x6DEF2C9A2589560Cull, out);   // GET_ENTITY_MODEL
        Vector3 at = Call<Vector3>(0x4F1ED7B7E7660CD7ull, out, Vector3{ 0.8f, 0.0f, 0.0f, 0 });  // beside them
        float h = Call<float>(0x91D0AAF83DCF226Aull, out);
        Entity fresh{};
        if (model && vh.spawnPed(model, at, h, &fresh) && (fresh.a | fresh.b) && Exists(fresh)) {
            Call<uint32_t>(0x11DF055CA757AF15ull, fresh, (uint64_t)0, (uint64_t)0);  // onto the ground, in case
            ShowPed(fresh);
            Log("meet: fresh buyer made beside a street ped");
            out = fresh;
        }
    }
    return true;
}
static void Hold(Meet& m) {  // wait here, don't run off, don't pick fights
    if (vh.nativeExists && vh.nativeExists(0xAA5DC05579D60BD9ull)) Call<void>(0xAA5DC05579D60BD9ull, m.ped);  // CLEAR_PED_TASKS_IMMEDIATELY: drop any shopping/leaning scenario so he doesn't slide or freeze mid-pose
    Call<void>(0x9268240B607556B2ull, m.ped, (uint64_t)1);           // SET_BLOCKING_OF_NON_TEMPORARY_EVENTS
    Call<void>(0xF043FD1068E2C789ull, m.ped, (uint64_t)1);           // SET_PED_KEEP_TASK
    if (m.close) Call<void>(0xEEACAC53A52DC2BFull, m.ped, PlayerPed(), (uint64_t)(uint32_t)5000, 0.0f, 0.0f, 0.0f);  // face Jason
    else Call<void>(0x126CE6A66E641EC1ull, m.ped, (uint64_t)(uint32_t)6000);  // TASK_STAND_STILL 6 s, renewed
    m.lastTask = GetTickCount();
}
static void MakeFriendly(Meet& m) {  // in Jason's own relationship group: the game won't have him start a fight
    m.origGroup = Call<uint32_t>(0x9D26A0FB82422FB7ull, m.ped);
    uint32_t mine = Call<uint32_t>(0x9D26A0FB82422FB7ull, PlayerPed());
    if (mine) Call<void>(0x7D62226D37F58B53ull, m.ped, (uint64_t)mine);
    Call<void>(0x16F545DA2066C11Aull, m.ped, (uint64_t)0);  // no ragdoll when Jason bumps him
}
// The buyer's own voice, through the game's ambient speech. Experimental: the native takes a block of arguments laid
// out as in Rockstar's RDR2 engine; the line names are guesses, tried in turn, and the first one the game plays is kept.
// plug_phone.ini voices=0 turns it off. Each kind: a few candidate line names.
// ---- Windows' own speech (SAPI) as the buyer's voice when the game's lines don't play, on a thread of its own
//      (its own COM apartment), one line at a time. A woman's voice for the women. plug_phone.ini tts=0 turns it off.
#include <sapi.h>
static CRITICAL_SECTION ttsLock; static HANDLE ttsEvent = nullptr; static std::vector<std::pair<std::wstring, bool>> ttsQueue;
static bool ttsStarted = false;
static std::wstring Wide(const std::string& s) { std::wstring w; for (char c : s) w += (wchar_t)(unsigned char)c; return w; }
static DWORD WINAPI TtsThread(LPVOID) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 0;
    static const GUID clsid = { 0x96749377, 0x3391, 0x11D2, { 0x9E, 0xE3, 0x00, 0xC0, 0x4F, 0x79, 0x73, 0x96 } };  // SpVoice
    static const GUID iid = { 0x6C44DF74, 0x72B9, 0x4992, { 0xA1, 0xEC, 0xEF, 0x99, 0x6E, 0x04, 0x22, 0xD4 } };    // ISpVoice
    ISpVoice* v = nullptr;
    if (FAILED(CoCreateInstance(clsid, nullptr, CLSCTX_ALL, iid, (void**)&v)) || !v) { CoUninitialize(); return 0; }
    v->SetVolume(100);
    for (;;) {
        WaitForSingleObject(ttsEvent, INFINITE);
        for (;;) {
            std::pair<std::wstring, bool> line;
            EnterCriticalSection(&ttsLock);
            bool any = !ttsQueue.empty();
            if (any) { line = ttsQueue.front(); ttsQueue.erase(ttsQueue.begin()); }
            LeaveCriticalSection(&ttsLock);
            if (!any) break;
            // SAPI's XML: pick a man's or a woman's voice when the PC has one, a little lower and quicker, street style
            std::wstring xml = std::wstring(L"<voice optional='Gender=") + (line.second ? L"Female" : L"Male") +
                               L"'><pitch middle='" + (line.second ? L"0" : L"-4") + L"'><rate speed='1'>" + line.first + L"</rate></pitch></voice>";
            v->Speak(xml.c_str(), SPF_IS_XML, nullptr);  // waits for the line to end: one at a time
        }
    }
}
static void Speak(const std::string& text, bool female) {
    if (!ttsOn) return;
    if (!ttsStarted) {
        ttsStarted = true;
        InitializeCriticalSection(&ttsLock);
        ttsEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
        HANDLE h = CreateThread(nullptr, 0, TtsThread, nullptr, 0, nullptr);
        if (h) CloseHandle(h);
    }
    std::string clean;  // no XML in the text
    for (char c : text) clean += (c == '<' || c == '>' || c == '&') ? ' ' : c;
    EnterCriticalSection(&ttsLock);
    if (ttsQueue.size() < 3) ttsQueue.push_back({ Wide(clean), female });
    LeaveCriticalSection(&ttsLock);
    SetEvent(ttsEvent);
}
static bool Female(const std::string& buyer) { return buyer == "Marisol" || buyer == "Big Rosa" || buyer == "Coco" || buyer == "Mona"; }
// The deal's done: a cash register's "ka-ching" (mods\plug_cash.wav), as any sound Windows plays
static std::string cashWav;
static DWORD cashPlayedAt = 0;
static void CashSound() {
    if (cashWav.empty() || GetFileAttributesA(cashWav.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    PlaySoundA(cashWav.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    cashPlayedAt = GetTickCount(); if (!cashPlayedAt) cashPlayedAt = 1;
}

enum VoiceKind { V_HI, V_ASK, V_NAG, V_THANKS, V_ROB, V_FAKE, V_INSULT, V_COUNT };
static const char* const kVoiceLines[V_COUNT][4] = {
    { "GENERIC_HI", "GREET_GENERAL_STRANGER", "GREET_STRANGER", "HELLO" },
    { "GENERIC_HOWS_IT_GOING", "CHAT_STATE", "GENERIC_HI", "HELLO" },
    { "GENERIC_WHATEVER", "GENERIC_CURSE_MED", "GENERIC_INSULT_MED", "GENERIC_SHOCKED_MED" },
    { "GENERIC_THANKS", "THANKS", "GENERIC_BYE", "GOODBYE" },
    { "GENERIC_INSULT_HIGH", "CHALLENGE_THREATEN", "GENERIC_CURSE_HIGH", "FIGHT" },
    { "GENERIC_CURSE_HIGH", "GENERIC_SHOCKED_HIGH", "GENERIC_INSULT_HIGH", "GENERIC_WHATEVER" },
    { "GENERIC_INSULT_HIGH", "GENERIC_INSULT_MED", "GENERIC_CURSE_HIGH", "GENERIC_CURSE_MED" } };
static int voiceWorks[V_COUNT] = { -1, -1, -1, -1, -1, -1, -1 };
// ---- Real game voice clips: mods\plug_voices\<kind>_<m|f>_<anything>.wav (kinds: hi ask nag thanks rob fake insult),
//      pulled from the game's own speech. A random one of the buyer's gender plays; none of it, subtitles only.
static const char* const kClipKind[V_COUNT] = { "hi", "ask", "nag", "thanks", "rob", "fake", "insult" };
static std::vector<std::string> clips[V_COUNT][2];  // [kind][0 male, 1 female]
static std::string clipDir;
static std::string pendingClip; static DWORD pendingClipAt = 0;
static void LoadClips() {
    for (auto& k : clips) for (auto& g : k) g.clear();
    if (clipDir.empty()) return;
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA((clipDir + "\\*.wav").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    int n = 0;
    do {
        std::string f = fd.cFileName, lo = f;
        for (auto& c : lo) c = (char)tolower((unsigned char)c);
        for (int k = 0; k < V_COUNT; ++k) {
            std::string pre = std::string(kClipKind[k]) + "_";
            if (lo.rfind(pre, 0) != 0 || lo.size() < pre.size() + 2) continue;
            char g = lo[pre.size()];
            if ((g == 'm' || g == 'f') && lo[pre.size() + 1] == '_') { clips[k][g == 'f'].push_back(clipDir + "\\" + f); n++; }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    Log("voice clips: " + std::to_string(n));
}
static bool PlayClip(int kind, bool female) {
    if (kind < 0 || kind >= V_COUNT) return false;
    auto& set = clips[kind][female ? 1 : 0];  // only a voice of the buyer's own gender
    if (set.empty()) return false;
    const std::string& f = set[Rnd((int)set.size())];
    DWORD now = GetTickCount();
    if (cashPlayedAt && now - cashPlayedAt < 1700) { pendingClip = f; pendingClipAt = cashPlayedAt + 1700; return true; }  // after the ka-ching
    PlaySoundA(f.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    return true;
}
static void TickClips() {
    if (!pendingClip.empty() && (int)(GetTickCount() - pendingClipAt) >= 0) {
        PlaySoundA(pendingClip.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
        pendingClip.clear();
    }
}  // which candidate played, -1 not known yet, -2 none did
static bool Voice(Entity ped, VoiceKind k) {  // TRUE when the game played one of its own lines
    if (!voicesOn || voiceWorks[k] == -2 || !vh.nativeExists(0xD72BDB9D71FB0122ull)) return false;
    int first = voiceWorks[k] >= 0 ? voiceWorks[k] : 0, last = voiceWorks[k] >= 0 ? voiceWorks[k] : 3;
    for (int c = first; c <= last; ++c) {
        alignas(16) static uint64_t a[16];
        memset(a, 0, sizeof a);
        a[0] = (uint64_t)(uintptr_t)kVoiceLines[k][c];          // the line
        a[1] = 0;                                               // the ped's own voice
        a[3] = joaatRT_lower("speech_params_force");            // play it even if the ped spoke a moment ago
        bool ok = B(Call<uint32_t>(0xD72BDB9D71FB0122ull, ped, (uint64_t)(uintptr_t)a));
        if (voiceWorks[k] == -1) Log(std::string("voice ") + kVoiceLines[k][c] + (ok ? ": played" : ": not played"));
        if (ok) { voiceWorks[k] = c; return true; }
    }
    if (voiceWorks[k] == -1) voiceWorks[k] = -2;
    return false;
}
// ---- Recorded lines: mods\\plug_lines\\<n|s><m|f>_<fnv1a of the line, 8 hex>.wav, made by Plug-make-voices (ElevenLabs).
//      n = a normal buyer's voice, s = a street voice (set-ups); m / f = the person standing there.
static std::string linesDir;
static uint32_t Fnv(const std::string& t) { uint32_t h = 2166136261u; for (unsigned char c : t) { h ^= c; h *= 16777619u; } return h; }
static bool PlayLine(const std::string& line, bool street, bool woman) {
    if (linesDir.empty()) return false;
    char f[64]; snprintf(f, sizeof f, "\\%c%c_%08x.wav", street ? 's' : 'n', woman ? 'f' : 'm', Fnv(line));
    std::string path = linesDir + f;
    if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    DWORD now = GetTickCount();
    if (cashPlayedAt && now - cashPlayedAt < 1700) { pendingClip = path; pendingClipAt = cashPlayedAt + 1700; return true; }  // after the ka-ching
    PlaySoundA(path.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    return true;
}
static void Talk(Meet& m, const std::string& line, int ms = 3500, int kind = -1, const std::string& extra = "") {  // a subtitle, and the line out loud
    m.lastLine = GetTickCount();
    if (vh.hudSubtitle) vh.hudSubtitle((m.name + ": " + line + extra).c_str(), ms);
    bool woman = m.sex >= 0 ? m.sex == 1 : Female(m.name);  // the voice of whoever is standing there
    if (PlayLine(line, m.robber, woman)) return;      // the recorded line,
    if (kind >= 0 && PlayClip(kind, woman)) return;   // or a clip of the game's speech,
    bool game = kind >= 0 && Voice(m.ped, (VoiceKind)kind);  // else the game's own voice for the gist,
    if (!game) Speak(line, woman);                    // or the words themselves, by Windows' voice
}
// ---- Buyer voice lines (the user's ElevenLabs recordings), picked by the buyer's sex ----
static const char* const kGreetM[] = { "Psst, yeah you.", "There you are, come here real quick.", "Hold up, who's that over there?", "Yo, hold up, who's that over there?" };
static const char* const kGreetF[] = { "Come here real quick.", "Who's that over there?", "Something ain't right about this place." };
static const char* const kAskM[] = { "Yo, you got the goods right?", "You got the good, yo.", "Come on bro, you got it or what?" };
static const char* const kAskF[] = { "You got the goods?" };
static const char* const kThxM[] = { "Damn, that's some good shit.", "Oh hell yeah, that's what I'm talking about.", "Sheesh, you weren't playing around huh.", "Ay dawg, I'm out. Catch you later.", "Aight bet, I'll hit you up, man.", "My guy, you already know I'm coming back." };
static const char* const kThxF[] = { "Damn, that's some good shit.", "Oh hell yeah, that's what I'm talking about.", "Catch you later, bro." };
static const char* const kFakeM[] = { "Wasted my damn time." };
static const char* const kFakeF[] = { "Man, you really wasted my damn time.", "What the hell is this, man?", "Bro, you serious right now?" };
static const char* const kCopsM[] = { "Oh shit, we gotta go now.", "Oh shit, pigs everywhere, we gotta go, dawg." };
static const char* const kCopsF[] = { "Oh shit, not good, pigs are everywhere." };
static bool MeetWoman(const Meet& m) { return m.sex >= 0 ? m.sex == 1 : Female(m.name); }
static const char* PickSex(const char* const* mm, int nm, const char* const* ff, int nf, bool woman) {
    if (woman && nf > 0) return ff[Rnd(nf)];
    if (nm > 0) return mm[Rnd(nm)];
    return nf > 0 ? ff[Rnd(nf)] : "";
}
#define PICK_SEX(MM, FF, woman) PickSex(MM, (int)(sizeof(MM)/sizeof(*MM)), FF, (int)(sizeof(FF)/sizeof(*FF)), woman)

struct Exiting { Entity ped, veh; DWORD at; };
static std::vector<Exiting> exiting;  // buyers getting out of your car after the deal
static void TickExiting() {
    DWORD now = GetTickCount();
    for (size_t i = 0; i < exiting.size();) {
        Exiting& x = exiting[i];
        bool in = Exists(x.ped) && B(Call<uint32_t>(0x124601077D955A79ull, x.ped));  // IS_PED_SITTING_IN_ANY_VEHICLE
        if (!Exists(x.ped) || (!in && now - x.at > 1500) || now - x.at > 9000) {
            if (Exists(x.ped) && !Dead(x.ped)) {
                Call<void>(0xD8B095E444631F88ull, x.ped, 10.0f, (uint64_t)10);  // TASK_WANDER_STANDARD
                Entity c = x.ped; Call<void>(0xC9AB631CDA6A22BDull, (uint64_t)(uintptr_t)&c);
            }
            exiting.erase(exiting.begin() + i);
        } else ++i;
    }
}
static bool IsExiting(const Entity& e) { for (auto& x : exiting) if (x.ped.a == e.a && x.ped.b == e.b) return true; return false; }
static void Release(Meet& m) {
    if (m.marker) vh.mapMarkerRemove(m.marker);
    m.marker = 0;
    if (Exists(m.ped) && !Dead(m.ped) && B(Call<uint32_t>(0x124601077D955A79ull, m.ped))) {  // in your car: open the door, get out
        if (m.origGroup && !m.robber) Call<void>(0x7D62226D37F58B53ull, m.ped, (uint64_t)m.origGroup);
        Call<void>(0x16F545DA2066C11Aull, m.ped, (uint64_t)1);
        Call<void>(0x9268240B607556B2ull, m.ped, (uint64_t)0);
        Entity none{};
        Call<void>(0x5B6F41FD2C24319Eull, m.ped, m.veh, (uint64_t)0, none, (uint64_t)0, (uint64_t)0);  // TASK_LEAVE_VEHICLE
        exiting.push_back({ m.ped, m.veh, GetTickCount() });
        return;
    }
    if (Exists(m.ped) && !Dead(m.ped)) {
        if (m.origGroup && !m.robber) Call<void>(0x7D62226D37F58B53ull, m.ped, (uint64_t)m.origGroup);
        Call<void>(0x16F545DA2066C11Aull, m.ped, (uint64_t)1);
        Call<void>(0x9268240B607556B2ull, m.ped, (uint64_t)0);
        Call<void>(0xE9500D321E10C3EDull, m.ped, (uint64_t)0, (uint64_t)0);
        float speed = 10.0f;
        Call<void>(0xD8B095E444631F88ull, m.ped, speed, (uint64_t)10);  // TASK_WANDER_STANDARD
    }
}
static void ShowObjective() {
    if (!vh.hudObjective) return;
    if (meets.empty()) { if (vh.hudObjectiveClear) vh.hudObjectiveClear(); return; }
    const Meet& m = meets.front();
    std::string t = "Meet " + m.name + " at the pink marker: " + std::to_string(m.qty) + "x " + m.item;
    if (meets.size() > 1) t += "  (+" + std::to_string(meets.size() - 1) + " more)";
    vh.hudObjective(t.c_str(), 0);
}
// ---- the hand-over animation: the game's own gesture clips, played as its scripts play them (as ViceMenu does)
static bool g_animOk = false;
static std::string clipDictM = "gameplay@gestures@amb@male@common@standing", clipM = "m_pos_greet_frontmid_r_001";
static std::string clipDictF = "gameplay@gestures@amb@female@common@standing", clipF = "f_pos_greet_frontmid_r_001";
static bool AnimInit() {
    const uint64_t need[] = { 0xCDE06B4B579D5D52ull, 0xFF64BF35D8009017ull, 0xB818030E885E113Aull, 0x2BF15FF56800C95Eull, 0x8B7745B99260A055ull };
    for (uint64_t n : need) if (!vh.nativeExists(n)) return false;
    clipDictM = IniS("handoff_dict_m", clipDictM); clipM = IniS("handoff_clip_m", clipM);
    clipDictF = IniS("handoff_dict_f", clipDictF); clipF = IniS("handoff_clip_f", clipF);
    return true;
}
static int DictId(const std::string& d) { return (int)joaatRT_lower(d.c_str()); }
static bool Male(Entity e) { return B(Call<uint32_t>(0x8B7745B99260A055ull, e)); }
static void RequestClips() {
    if (!g_animOk) return;
    Call<void>(0xCDE06B4B579D5D52ull, (uint64_t)(uint32_t)DictId(clipDictM));
    Call<void>(0xCDE06B4B579D5D52ull, (uint64_t)(uint32_t)DictId(clipDictF));
}
static bool PlayClip(Entity ped) {  // the reach-out gesture once, for a man or a woman
    if (!g_animOk || !Exists(ped)) return false;
    bool male = Male(ped);
    const std::string& dict = male ? clipDictM : clipDictF; const std::string& clip = male ? clipM : clipF;
    const int d = DictId(dict), c = (int)joaatRT_lower(clip.c_str());
    if (!B(Call<uint32_t>(0xFF64BF35D8009017ull, (uint64_t)(uint32_t)d))) { Call<void>(0xCDE06B4B579D5D52ull, (uint64_t)(uint32_t)d); return false; }
    alignas(16) static uint8_t b[0x100];
    memset(b, 0, sizeof b);
    auto put = [&](int at, const void* v, size_t n) { memcpy(b + 8 + at, v, n); };
    const uint32_t ids[] = { (uint32_t)d, (uint32_t)c };
    const float one = 1.f, blend = 0.125f, minusOne = -1.f;
    const int32_t forever = -1;
    const uint64_t flags[] = { 0, 1, 0x8000 };  // play once
    put(0, ids, 8); put(12, &one, 4); put(16, &one, 4); put(24, &blend, 4); put(28, &blend, 4); put(32, &forever, 4);
    put(48, flags, 24); put(72, &minusOne, 4);
    Call<void>(0xE9500D321E10C3EDull, ped, (uint64_t)1, (uint64_t)0);  // CLEAR_PED_TASKS
    Call<void>(0xB818030E885E113Aull, ped, (uint64_t)(uintptr_t)b);  // PLAY_ENTITY_SCRIPTED_ANIM
    return true;
}
static void FaceEachOther(Meet& m, Entity me) {
    Call<void>(0xEEACAC53A52DC2BFull, m.ped, me, (uint64_t)(uint32_t)1200, 0.0f, 0.0f, 0.0f);
    Call<void>(0xEEACAC53A52DC2BFull, me, m.ped, (uint64_t)(uint32_t)900, 0.0f, 0.0f, 0.0f);
}

// TRUE when a meet-up was set up (the product is put aside for it)
// How built-up a spot is: count the road nodes packed within ~70 m. A city block has many (a grid of
// streets); a highway is one lonely line with almost none. Uses only the one vehicle-node call this build has.
static int NodeDensity(const Vector3& c) {
    int hits = 0;
    for (int n = 2; n <= 9; ++n) {
        float vv[8] = { 0 }, hh[4] = { 0 };
        if (!B(Call<uint32_t>(0x34DBCCABDC3002B3ull, c, (uint64_t)(uintptr_t)vv, (uint64_t)(uintptr_t)hh, (uint64_t)n, 3.0f, (uint64_t)0))) continue;
        Vector3 nd{ vv[0], vv[1], vv[2], 0 };
        if (vv[1] == 0.0f && vv[2] != 0.0f) nd = Vector3{ vv[0], vv[2], vv[4], 0 };
        float ddx = nd.x - c.x, ddy = nd.y - c.y, dd = sqrtf(ddx * ddx + ddy * ddy);
        if (dd > 1.0f && dd < 70.0f) hits++;
    }
    return hits;
}
// A meeting spot across town: a built-up road point (250 m to far_max_m away), chosen by road density so
// buyers land in neighborhoods, not on highways. Falls back to the densest spot found so a deal never stalls.
static bool FarSpot(const Vector3& from, Vector3& out) {
    if (!vh.nativeExists || !vh.nativeExists(0x34DBCCABDC3002B3ull)) { Log("FarSpot: vehicle-node native missing"); return false; }
    static int farLog = 0; bool lg = (farLog < 6); if (lg) { farLog++; char b[96]; snprintf(b, sizeof b, "FarSpot start: from=(%.0f,%.0f) denseMin=%d", from.x, from.y, farDenseMin); Log(b); }
    Vector3 best{}; int bestD = -1; bool haveBest = false;
    for (int t = 0; t < 26; ++t) {
        float a = RndF(0, 6.2831853f), d = RndF(250.0f, farMax);
        Vector3 want{ from.x + cosf(a) * d, from.y + sinf(a) * d, from.z, 0 };
        float v[8] = { 0 }, head[4] = { 0 };
        if (!B(Call<uint32_t>(0x34DBCCABDC3002B3ull, want, (uint64_t)(uintptr_t)v, (uint64_t)(uintptr_t)head, (uint64_t)1, 3.0f, (uint64_t)0))) continue;
        Vector3 got{ v[0], v[1], v[2], 0 };
        if (v[1] == 0.0f && v[2] != 0.0f) got = Vector3{ v[0], v[2], v[4], 0 };  // one float per 8-byte cell
        float dx = got.x - want.x, dy = got.y - want.y, df = sqrtf((got.x - from.x) * (got.x - from.x) + (got.y - from.y) * (got.y - from.y));
        if (sqrtf(dx * dx + dy * dy) > 400.0f || df < 200.0f || fabsf(got.z) > 2000.0f || (got.x == 0 && got.y == 0)) continue;
        int dens = NodeDensity(got);
        if (lg) { char b[128]; snprintf(b, sizeof b, "FarSpot try %d: node=(%.0f,%.0f,%.0f) df=%.0f density=%d", t, got.x, got.y, got.z, df, dens); Log(b); }
        if (dens >= farDenseMin) { out = got; if (lg) { char b[96]; snprintf(b, sizeof b, "FarSpot PICK built-up (%.0f,%.0f,%.0f) density=%d", got.x, got.y, got.z, dens); Log(b); } return true; }
        if (dens > bestD) { bestD = dens; best = got; haveBest = true; }  // keep the densest as a fallback
    }
    if (haveBest) { out = best; if (lg) { char b[112]; snprintf(b, sizeof b, "FarSpot PICK densest-of-26 (%.0f,%.0f,%.0f) density=%d", best.x, best.y, best.z, bestD); Log(b); } return true; }
    if (lg) Log("FarSpot: no spot found in 26 tries");
    return false;
}
static bool StartMeet(const Request& r, int amount, Product& p) {
    if (!g_meetOk || (int)meets.size() >= kMaxMeets) return false;
    {   // across town: a pink marker on a road, the buyer shows up when you get there
        Vector3 spot, mp = Pos(PlayerPed());
        if (Rnd(100) < farChance && vh.mapMarkerAdd && FarSpot(mp, spot)) {
            Meet m{ Entity{}, 0, r.name, r.area, r.item, r.qty, amount, p.cost * r.qty, GetTickCount(), 0, false, 0, 0, 0 };
            m.away = true; m.spot = spot;
            m.marker = vh.mapMarkerAdd(spot, 0x1857A152u);
            m.robber = vh.giveWeapon && Rnd(100) < robChance;
            p.qty -= r.qty;
            meets.push_back(m);
            ShowObjective();
            float d = Dist(mp, spot);
            char miles[32]; snprintf(miles, sizeof miles, "%.1f mi", d / 1609.0f);
            Message(r.name, std::string("Bet. I'm ") + miles + " out, pink marker on your map. Bring " + std::to_string(r.qty) + "x " + r.item + ".");
            Save();
            return true;
        }
    }
    Entity ped;
    if (!PickBuyer(ped, Female(r.name) ? 1 : 0)) {
        // No reachable buyer right here (too few peds loaded): make it a travel-to-marker deal, never pay on the spot.
        Vector3 fspot, fmp = Pos(PlayerPed());
        if (vh.mapMarkerAdd && FarSpot(fmp, fspot)) {
            Meet fm{ Entity{}, 0, r.name, r.area, r.item, r.qty, amount, p.cost * r.qty, GetTickCount(), 0, false, 0, 0, 0 };
            fm.away = true; fm.spot = fspot;
            fm.marker = vh.mapMarkerAdd(fspot, 0x1857A152u);
            fm.robber = vh.giveWeapon && Rnd(100) < robChance;
            p.qty -= r.qty;
            meets.push_back(fm);
            ShowObjective();
            Message(r.name, "Bet, pull up to the pink marker. Bring " + std::to_string(r.qty) + "x " + r.item + ".");
            Save();
            return true;
        }
        return false;
    }
    Meet m{ ped, 0, r.name, r.area, r.item, r.qty, amount, p.cost * r.qty, GetTickCount(), 0, false, 0, 0, 0 };
    m.sex = PedSex(ped);
    Call<void>(0xF7D1A79123E63D77ull, ped, (uint64_t)1, (uint64_t)1);  // SET_ENTITY_AS_MISSION_ENTITY: the game keeps the buyer while you drive around
    m.marker = vh.mapMarkerAddForEntity(ped, 0x1857A152u /*VH_MARKER_OBJECTIVE: a pink dot*/);
    m.robber = vh.giveWeapon && Rnd(100) < robChance;  // some of them are a set-up
    MakeFriendly(m);
    Hold(m);
    RequestClips();
    p.qty -= r.qty;  // in the bag, for this buyer
    meets.push_back(m);
    ShowObjective();
    Message(r.name, "Bet. Pull up, I'm by the pink marker. Bring " + std::to_string(r.qty) + "x " + r.item + ".");
    Save();
    return true;
}
static void FinishMeet(size_t i, bool handedOver, const char* why);
static void FakeCaught(size_t i) {  // caught selling a fake: no cash, he hands it back, word gets around
    Meet m = meets[i];
    Product* p = FindProduct(m.item); if (p) p->qty += m.qty;
    rep = rep > 4 ? rep - 5 : 0;
    AddChat(m.name, m.area, 3, m.qty, m.item, m.amount, true);
    Message(m.name, "Don't ever hit my line again with that fake shit.");
    if (m.marker) vh.mapMarkerRemove(m.marker);
    Release(m);
    ReleasePed(meets[i].ped);
    meets.erase(meets.begin() + i);
    ShowObjective();
    Save();
}
static void FinishMeet(size_t i, bool handedOver, const char* why) {
    Meet m = meets[i];
    if (handedOver) {
        CashSound();
        static const char* bye[] = { "That's good shit. I'll hit you back.", "Bet. You'll hear from me again.", "Good looking out. I'll hit you back, for real.", "Appreciate you. Same time next week.", "Aight, we good. Stay safe out here.", "You a real one. I'm telling my people.", "Pleasure doing business. Don't be a stranger.", "Yeah, this smell right. I'll be back.", "Ooh, that's gas. You the plug fr.", "Bet, bet. Say less. I'm locked in with you.", "Facts. You ain't never steer me wrong." };
        Talk(meets[i], PICK_SEX(kThxM, kThxF, MeetWoman(meets[i])), 3500, V_THANKS);
        Call<void>(0xEEACAC53A52DC2BFull, m.ped, PlayerPed(), (uint64_t)(uint32_t)1500, 0.0f, 0.0f, 0.0f);  // face Jason
        if (!Pay(m.amount)) Notify("Plug: the wallet didn't take the cash.");
        int profit = m.amount - m.cost;
        sales++; units += m.qty; totalProfit += profit;
        MarkSold(m.name);
        rep += profit >= 0 ? 2 : 1; if (rep > 100) rep = 100;
        meets[i].amount = 0; Earned(m.amount);
        AddLog(std::to_string(m.qty) + "x " + m.item + " to " + m.name, m.amount, true);
        AddChat(m.name, m.area, 1, m.qty, m.item, m.amount, true);
        Message(m.name, "Good looking out. Hit me up again.");
        { Product* pq = FindProduct(m.item); if (pq && QualityTier(pq->quality) >= 2) AfterSale(m.name, m.item, pq->quality); }  // fakes were checked at the hand-over
        AppNotify("PLUG", "+" + Money(m.amount) + (profit >= 0 ? "  (profit " : "  (loss ") + Money(profit >= 0 ? profit : -profit) + ")");
    } else {
        Product* p = FindProduct(m.item);
        if (p) p->qty += m.qty;  // back in stock
        rep = rep > 2 ? rep - 3 : 0;
        AddChat(m.name, m.area, 3, m.qty, m.item, m.amount);
        Message(m.name, std::string(why) + " Deal's off.");
    }
    if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt);
    Release(m);
    ReleasePed(meets[i].ped);
    meets.erase(meets.begin() + i);
    ShowObjective();
    Save();
}
// ---- the bag: spawned and pinned to Jason's back while online; dropped on the ground for a robber
static Entity bag{}; static bool bagOn = false; static DWORD bagRetryAt = 0; static int bagTries = 0;
static Entity groundBag{};  // a dropped bag waiting for the robber
static void DeleteObj(Entity& e) {
    if (!(e.a | e.b) || !Exists(e)) { e = Entity{}; return; }
    Call<void>(0x4071352C9B321629ull, e, (uint64_t)0, (uint64_t)0);   // DETACH_ENTITY
    Call<void>(0x42E65B68B32C7387ull, (uint64_t)(uintptr_t)&e);       // DELETE_ENTITY (a pointer to the handle)
    e = Entity{};
}
static uint32_t Joaat(const std::string& t) {  // the game's name hash (case does not matter)
    uint32_t h = 0;
    for (unsigned char c : t) { h += (uint32_t)tolower(c); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15; return h;
}
static int BagBone(Entity me) {  // bag_bone: a bone name (SKEL_Spine3), a bone index (110), or empty for the hips
    if (bagBone.empty()) return -1;
    if (bagBone[0] >= '0' && bagBone[0] <= '9') return atoi(bagBone.c_str());
    return Call<int32_t>(0x3893EDB145357016ull, me, (uint64_t)Joaat(bagBone));  // GET_ENTITY_BONE_INDEX_BY_NAME takes the hash
}
static Entity pendingBag{}; static int attachTries = 0;
static bool TryAttach(Entity me) {
    int bone = BagBone(me);
    Vector3 off{ bagOff[0], bagOff[1], bagOff[2], 0 }, rot{ bagOff[3], bagOff[4], bagOff[5], 0 };
    Call<void>(0x54F86920946442C7ull, pendingBag, me, (uint64_t)(uint32_t)(bone < 0 ? 0 : bone), off, rot,
               (uint64_t)0, (uint64_t)0, (uint64_t)0, (uint64_t)0, (uint64_t)2);   // ATTACH_ENTITY_TO_ENTITY
    return B(Call<uint32_t>(0x40A63F48119529C5ull, pendingBag));                      // IS_ENTITY_ATTACHED
}
static void PutBagOn() {  // make the bag, then pin it on (tried a few times: the object can take a moment to exist)
    if (bagOn || (!bagWanted && !(goodsBag && goodsBagOk)) || !vh.spawnObject || bagTries >= 3) return;
    Entity me = PlayerPed(); if (!Exists(me)) return;
    if (!(pendingBag.a | pendingBag.b)) {
        Vector3 at = Pos(me); at.z += bagSpawnZ;  // made over her head, out of her way
        if (!vh.spawnObject(bagModel, at, &pendingBag) || !(pendingBag.a | pendingBag.b)) { bagTries++; pendingBag = Entity{}; Log("bag: spawn failed"); return; }
        attachTries = 0;
    }
    if (Exists(pendingBag)) Call<void>(0xF6BAC47309907DF6ull, pendingBag, (uint64_t)0, (uint64_t)0, (uint64_t)0);  // no collision
    bool stuck = Exists(pendingBag) && TryAttach(me);
    attachTries++;
    if (stuck) { bag = pendingBag; pendingBag = Entity{}; bagOn = true;
                 if (bagTint >= 0) Call<void>(0xACDB2FCC68E25FFAull, bag, (uint64_t)(uint32_t)bagTint);  // SET_OBJECT_TINT_INDEX
 Log("bag: on bone " + bagBone + " = " + std::to_string(BagBone(me)) + " (try " + std::to_string(attachTries) + ")"); return; }
    if (attachTries >= 12) { Log("bag: would not attach"); DeleteObj(pendingBag); bagTries++; }
}
static void TakeBagOff() { if (bag.a | bag.b) DeleteObj(bag); if (pendingBag.a | pendingBag.b) DeleteObj(pendingBag); bagOn = false; }
static uint64_t IniStamp() {
    WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExA(iniPath.c_str(), GetFileExInfoStandard, &a)) return 0;
    return ((uint64_t)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
}
static void TickBag() {  // online with product: the bag stays on (again after a robbery, after a respawn)
    DWORD now = GetTickCount();
    static DWORD lastCheck = 0; static uint64_t stamp = 0;
    if (now - lastCheck > 1000) {  // plug_phone.ini changed: the bag's place is read again and the bag put back on, live
        lastCheck = now;
        uint64_t st = IniStamp();
        if (stamp && st && st != stamp) {
            ReadBagConfig(); bagTries = 0;
            if (bagOn) TakeBagOff();
            bagRetryAt = 0;
            Log("bag: settings read again");
        }
        if (st) stamp = st;
    }
    if (bagOn && !Exists(bag)) { bagOn = false; bag = Entity{}; }
    Entity me = PlayerPed();
    bool caught = B(Call<uint32_t>(0x436EF97A8B1AA64Cull, me)) || B(Call<uint32_t>(0xBA0129776F5F60C5ull, me)) || Dead(me);  // IS_PED_CUFFED, IS_PED_BEING_ARRESTED
    if (!HasStock()) goodsBag = false;
    bool want = ((online && bagWanted) || (goodsBag && goodsBagOk)) && HasStock() && !caught;
    if (want && !bagOn && now >= bagRetryAt) { bagRetryAt = now + ((pendingBag.a | pendingBag.b) ? 250 : 3000); PutBagOn(); }
    if (!want && bagOn) TakeBagOff();
}
// The bag hits the ground: made over a few frames (a model can take a moment to load, so one try isn't enough),
// first the ini's bag, then the rucksack that always loads. The robber walks to it once it's there.
static Entity dropFor{}; static Vector3 dropAt{}; static DWORD dropStart = 0; static bool dropping = false;
static void DropBag(Meet& m, Entity me) {
    TakeBagOff(); bagRetryAt = GetTickCount() + 20000;
    if (groundBag.a | groundBag.b) DeleteObj(groundBag);
    Vector3 a = Pos(me), b = Pos(m.ped);
    dropAt = Vector3{ a.x + (b.x - a.x) * 0.3f, a.y + (b.y - a.y) * 0.3f, a.z, 0 };
    dropFor = m.ped; dropStart = GetTickCount(); dropping = true;
}
static void TickDrop() {
    if (!dropping) return;
    DWORD t = GetTickCount() - dropStart;
    if (t > 4000) { dropping = false; Log("bag drop: no bag would spawn"); return; }
    if (!vh.spawnObject) { dropping = false; return; }
    uint64_t model = t < 1500 ? bagModel : 0xCBC44C77A3DF5B86ull;
    Entity e{};
    if (!vh.spawnObject(model, dropAt, &e) || !(e.a | e.b) || !Exists(e)) return;  // not loaded yet: again next frame
    groundBag = e; dropping = false;
    Call<uint32_t>(0x11DF055CA757AF15ull, groundBag, (uint64_t)0, (uint64_t)0);  // PLACE_OBJECT_ON_GROUND_PROPERLY
    if (Exists(dropFor)) Call<void>(0x14F2E77D95F8EDBAull, dropFor, groundBag, (uint64_t)(uint32_t)-1, 0.6f, 1.0f);  // TASK_GO_TO_ENTITY
    char h[24]; snprintf(h, sizeof h, "%llX", (unsigned long long)model);
    Log(std::string("bag drop: on the ground (model ") + h + ", after " + std::to_string(t) + " ms)");
}
// ---- a scooter from the phone, next to you, with you on it (only one at a time: the last one goes)
static Entity scooter{}; static bool wantScooter = false; static DWORD scooterAt = 0;
static Entity pickBags[3]{}; static int pickMarker = 0, pickPrompt = 0; static DWORD pickSpawnAt = 0;
static DWORD g_interactAt = 0;  // last A/E/Enter press while the phone is closed (world "pick up")
static bool AnyBrick() { for (auto& e : pickBags) if (e.a | e.b) return true; return false; }
static void PickupCleanup() {
    for (auto& e : pickBags) if (e.a | e.b) { DeleteObj(e); e = Entity{}; }
    if (pickMarker && vh.mapMarkerRemove) vh.mapMarkerRemove(pickMarker);
    if (pickPrompt && vh.hudPromptDelete) vh.hudPromptDelete(pickPrompt);
    pickMarker = pickPrompt = 0;
}
static void CollectOrders() {
    int total = 0;
    goodsBag = true; bagTries = 0; bagRetryAt = 0;
    for (auto& o : orders) {
        Product* have = FindProduct(o.name);
        if (have) {
            have->cost = RoundTo(((double)have->cost * have->qty + (double)o.cost * o.qty) / (have->qty + o.qty), 1);
            have->qty += o.qty; have->sup = o.sup; have->quality = o.quality;
        } else {
            Product np{ o.name, o.cost, o.price, o.qty, (int)(products.size() % 6), o.value }; np.sup = o.sup; np.quality = o.quality;
            products.push_back(np);
        }
        total += o.qty;
    }
    orders.clear();
    PickupCleanup();
    static const char* bye[] = { "You got it? Good. Move smart out there.", "That's all you. Go run it up.", "Bet. Hit me when you need more.",
                                 "Careful with that. Don't make me read about you.", "Pleasure doing business. Stay low." };
    (void)bye; TyPush(false, TyPick(kTy_bye, kTy_bye_n)); Message("Tyrone", TyText(tyChat.back()));
    AppNotify("PLUG", "Picked up " + std::to_string(total) + " units. It's in your Stock.");
    Save();
    if (requests.empty() && todayCount < maxPerDay) nextGapGameMin = std::min(nextGapGameMin, (long long)30);  // first buyer soon
}
// The counter top near x,y: the game's surface height there, looked for from just above Tyrone's counter.
static bool SurfaceZ(float x, float y, float from, float& z) {
    float out[4] = { 0, 0, 0, 0 }, norm[8] = { 0 };
    bool ok = B(Call<uint32_t>(0x9CE61954D5D63565ull, Vector3{ x, y, from, 0 }, (uint64_t)(uintptr_t)out, (uint64_t)(uintptr_t)norm));  // GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD
    z = out[0]; return ok;
}
// Finds a spot on the counter: around where you stood, the nearest surface that's waist high (not the floor), facing the way you faced.
static bool FindCounter(float& ox, float& oy, float& oz, float& dirx, float& diry) {
    float h = cribH * 3.14159265f / 180.0f, best = 1e9f; bool found = false;
    for (int r = 0; r < 6; r++) {
        float rad = 0.35f + r * 0.12f;
        for (int a = 0; a < 24; a++) {
            float ang = a * 15.0f * 3.14159265f / 180.0f;
            float fx = -sinf(ang), fy = cosf(ang), z;
            if (!SurfaceZ(crib.x + fx * rad, crib.y + fy * rad, crib.z + 0.6f, z)) continue;
            if (z < crib.z - 0.55f || z > crib.z + 0.35f) continue;  // the floor (about 1 m down) or a shelf over her head
            float off = fabsf(remainderf(ang - h, 6.2831853f));
            float score = rad + off * 0.6f;
            if (score < best) { best = score; found = true; ox = crib.x + fx * (rad + 0.12f); oy = crib.y + fy * (rad + 0.12f); oz = z; dirx = fx; diry = fy; }
        }
    }
    return found;
}
static void TakeOutOfGame(Entity e) {  // the game's own "COCAINE" pick-up (Y): off. Only Plug's prompt takes the goods.
    if (gameLoot) { Call<void>(0x294E68AB82610485ull, e, true); return; }  // FREEZE_ENTITY_POSITION only: Y works like any drugs you find
    Call<void>(0xF0A5027E758C6E96ull, e, false);         // SET_OBJECT_TARGETTABLE
    Call<void>(0xB8E55F715DD8ED17ull, e, false, false);  // _SET_OBJECT_TARGETTABLE_FOCUS
    Call<void>(0x294E68AB82610485ull, e, true);          // FREEZE_ENTITY_POSITION: stays on the counter
    Call<void>(0x700167729430A0C2ull, e, true);          // _SET_ENTITY_FULLY_LOOTED: nothing left for the game's Y loot
    Call<void>(0x0DE5F3C56D17809Full, e, true);          // SET_PICKUP_NOT_LOOTABLE
    Call<uint32_t>(0xA1F17A1773FC3294ull, e, (uint64_t)0);  // SCRIPT_OVERRIDE_ENTITY_LOOT_TABLE_PERMANENT: an empty loot table, so no cash from it
}
static int bricksMade = 0;
// The game's Y pick-up on Tyrone's bricks can pay out cash: watch the wallet a few seconds after and take that back.
static long long lootWalletBefore = -1; static DWORD lootCheckUntil = 0;
static long long RealWallet() { return vh.moneyGet ? (long long)vh.moneyGet(VH_MONEY_WALLET) : -1; }
static void TickLootCash() {
    if (!lootCheckUntil) return;
    long long w = RealWallet();
    if (w >= 0 && lootWalletBefore >= 0 && w > lootWalletBefore && vh.moneyAdd) {
        long long extra = w - lootWalletBefore;
        if (extra <= 500000) { vh.moneyAdd(VH_MONEY_WALLET, -extra); Log("pickup: took back $" + std::to_string(extra) + " the game paid for Tyrone's bricks"); }
    }
    if (GetTickCount() > lootCheckUntil) { lootCheckUntil = 0; lootWalletBefore = -1; }
}
// At Tyrone's crib the game would buy those bricks back from you: any money that turns up there that Plug didn't pay
// (wallet or the stash), goes back. plug_phone.ini crib_no_sell=0 turns it off.
// (cribNoSell is declared with the other settings)
static void TickCribGuard() {
    static long long base[2] = { -1, -1 };
    if (!cribNoSell || !vh.moneyGet || !vh.moneyAdd) return;
    Entity me = PlayerPed(); if (!Exists(me)) return;
    bool atCrib = Dist(Pos(me), crib) < 15.0f;
    for (int k = 0; k < 2; ++k) {
        int kind = k == 0 ? VH_MONEY_WALLET : 1 /*VH_MONEY_STASH*/;
        long long w = atCrib ? (long long)vh.moneyGet(kind) : -1;
        if (w < 0) { base[k] = -1; continue; }
        if (base[k] >= 0 && w > base[k] && GetTickCount() - ownPayAt > 1500 && w - base[k] <= 2000000) {
            long long extra = w - base[k];
            vh.moneyAdd(kind, -extra);
            Log("crib: Tyrone tried to pay $" + std::to_string(extra) + " for the goods, taken back");
            Toast("Tyrone don't buy back his own work.");
            w = vh.moneyGet(kind);
        }
        base[k] = w;
    }
}
static void TickPickup() {
    TickLootCash();
    if (orders.empty()) { if (pickMarker || pickPrompt || AnyBrick()) PickupCleanup(); bricksMade = 0; return; }
    if (!pickMarker && vh.mapMarkerAdd) pickMarker = vh.mapMarkerAdd(crib, 0x1857A152u);  // a pink objective dot on the map
    Entity me = PlayerPed();
    float d = Dist(Pos(me), crib);
    int alive = 0, gone = 0;
    for (auto& e : pickBags) if (e.a | e.b) { if (Exists(e)) alive++; else { e = Entity{}; gone++; } }
    if (alive && d < 8.0f && !lootCheckUntil) lootWalletBefore = RealWallet();  // what you had before the game's Y pick-up
    if (gone && bricksMade && d < 6.0f) { bricksMade = 0; if (lootWalletBefore >= 0) lootCheckUntil = GetTickCount() + 4000; for (auto& e : pickBags) if (e.a | e.b) { DeleteObj(e); e = Entity{}; } CollectOrders(); return; }  // the game let you grab one anyway
    if (!alive && d < 25.0f && vh.spawnObject && GetTickCount() - pickSpawnAt > 1000) {  // the goods: bricks on the counter top (close, so the counter's loaded)
        pickSpawnAt = GetTickCount();
        static int tries = 0;
        static const uint64_t models[] = { 0x700A7B9C80F38305ull, 0x016D1AEB8A3E48D9ull, 0xCBC44C77A3DF5B86ull };  // coke_bagged_01a, 01b, else the rucksack
        uint64_t model = models[std::min(tries++ / 3, 2)];
        int n = model == 0xCBC44C77A3DF5B86ull ? 1 : 3;
        float h = cribH * 3.14159265f / 180.0f;
        float cx, cy, cz, fx = -sinf(h), fy = cosf(h);
        bool onTop = FindCounter(cx, cy, cz, fx, fy);
        if (!onTop) { cx = crib.x + fx * 0.6f; cy = crib.y + fy * 0.6f; cz = crib.z; }
        float rx = fy, ry = -fx;  // along the counter
        int got = 0;
        for (int i = 0; i < n; i++) {
            float side = (i - (n - 1) * 0.5f) * 0.22f, x = cx + rx * side, y = cy + ry * side, z = cz;
            if (onTop) { float zz; if (SurfaceZ(x, y, crib.z + 0.6f, zz) && fabsf(zz - cz) < 0.15f) z = zz; }
            Entity e{};
            if (vh.spawnObject(model, Vector3{ x, y, z + 0.04f, 0 }, &e) && (e.a | e.b) && Exists(e)) {
                pickBags[got++] = e;
                Call<void>(0xBA3B9AE430D463F9ull, e, atan2f(-fx, fy) * 180.0f / 3.14159265f + 15.0f * (i - 1));  // SET_ENTITY_HEADING: a bit loose, like they were set down
                if (!onTop) Call<uint32_t>(0x11DF055CA757AF15ull, e, (uint64_t)0, (uint64_t)0);  // PLACE_OBJECT_ON_GROUND_PROPERLY
                TakeOutOfGame(e);
            }
        }
        if (got) { tries = 0; bricksMade = got; }
    }
    if (alive && d > 150.0f) { for (auto& e : pickBags) if (e.a | e.b) { DeleteObj(e); e = Entity{}; } bricksMade = 0; }
    bool inCar = B(Call<uint32_t>(0xE2DA35F466854298ull, me, (uint64_t)1, (uint64_t)0, (uint64_t)0));
    if (d < 3.0f && !inCar) {
        if (!pickPrompt && vh.hudPrompt) pickPrompt = vh.hudPrompt("Grab the goods");
        // Collect on a real press: the world prompt's button, or A / E / Enter caught directly (the prompt API
        // isn't always there). No auto-grab, so you can look at the goods on the counter first.
        bool pressed = (pickPrompt && vh.hudPromptPressed && vh.hudPromptPressed(pickPrompt))
                       || (g_interactAt && GetTickCount() - g_interactAt < 500);
        if (pressed) { g_interactAt = 0; bricksMade = 0; CollectOrders(); }
    } else {
        if (pickPrompt && d > 3.5f) { if (vh.hudPromptDelete) vh.hudPromptDelete(pickPrompt); pickPrompt = 0; }
    }
}

// ---- backpack test (F8): puts a real game backpack on Jason through the game's outfit system. Logs to ViceHook.log.
static bool wantPackTest = false; static int packIdx = -1;
static bool wantBagScan = false;
static std::string Hex64(uint64_t v) { char b[24]; snprintf(b, sizeof b, "0x%016llX", (unsigned long long)v); return b; }
// F9: log every object stuck to the current character (a mission bag, say): model, and where it sits on the back,
// as plug_phone.ini's bag_* values, so Plug can put the same thing on any character.
static void BagScan() {
    Entity me = PlayerPed(); if (!Exists(me)) return;
    static Entity objs[4096];
    int n = vh.worldGetAll(2 /*VH_WORLD_OBJECTS*/, objs, 4096); if (n > 4096) n = 4096;
    int bone = Call<int>(0x41A551CEC0BD72F7ull, me, (uint64_t)0x60F2);    // GET_PED_BONE_INDEX: SKEL_Spine3
    Vector3 bp = Call<Vector3>(0xCB97E35A7D305AF1ull, me, (uint64_t)(uint32_t)bone);
    Vector3 mp = Pos(me); Vector3 mr = Call<Vector3>(0x3CD34B701F635079ull, me, (uint64_t)2);
    Log("bagscan: player model " + Hex64(Call<uint64_t>(0x6DEF2C9A2589560Cull, me)) + " objects " + std::to_string(n));
    int found = 0;
    for (int i = 0; i < n; ++i) {
        const Entity& e = objs[i];
        if (!B(Call<uint32_t>(0x6B68FAC1EAB5C3ADull, e, me))) continue;   // IS_ENTITY_ATTACHED_TO_ENTITY
        Vector3 p = Pos(e), r = Call<Vector3>(0x3CD34B701F635079ull, e, (uint64_t)2);
        Vector3 off = Call<Vector3>(0xD3651963B68394E5ull, me, p);        // in her own space: x right, y forward, z up
        int tint = Call<int>(0x04745BDC452B1AF1ull, e);  // GET_OBJECT_TINT_INDEX
        bool mine = SameEntity(e, bag);
        char b[400];
        snprintf(b, sizeof b, "bagscan: %s tint=%d attached model=%s offset_from_body=(%.3f %.3f %.3f) above_spine3=%.3f rot=(%.1f %.1f %.1f) body_rot=(%.1f %.1f %.1f)",
                 mine ? "PLUG'S OWN" : "GAME'S", tint, Hex64(Call<uint64_t>(0x6DEF2C9A2589560Cull, e)).c_str(), off.x, off.y, off.z, p.z - bp.z, r.x, r.y, r.z, mr.x, mr.y, mr.z);
        Log(b); ++found;
    }
    Toast(found ? "Bag scan: " + std::to_string(found) + " thing(s) on you, saved to the log" : "Bag scan: nothing stuck to you");
}
static void PackTest() {
    static const struct { uint32_t h; const char* n; } packs[] = {
        { 0x23A7D962u, "Backpack #05" }, { 0xD28A15ABu, "Backpack #06" }, { 0x0D04898Du, "Tank Backpack" },
        { 0x1CB4EF9Cu, "Backpack #01" }, { 0x1F0413A1u, "Backpack #02" }, { 0xA12B21D8u, "Backpack #03" }, { 0xA31DF94Au, "Backpack #04" } };
    const int N = 7;
    packIdx = (packIdx + 1) % N;
    Entity me = PlayerPed(); if (!Exists(me)) return;
    uint32_t c = Call<uint32_t>(0xF3C87E2F9F2FF6B1ull);                                   // _REQUEST_OUTFIT_COLLECTION
    bool copied = B(Call<uint32_t>(0xB50C7619AE6B8700ull, me, (uint64_t)c));              // _COPY_PED_OUTFIT_TO_COLLECTION: what he's wearing
    uint64_t pair = ((uint64_t)0x44E21C90u << 32) | packs[packIdx].h;                      // the item, state "base"
    bool inserted = B(Call<uint32_t>(0x702229C7017811F7ull, (uint64_t)c, pair));           // _INSERT_OUTFIT_COLLECTION_ITEM
    if (!inserted) inserted = B(Call<uint32_t>(0x702229C7017811F7ull, (uint64_t)c, (uint64_t)packs[packIdx].h));
    bool applied = B(Call<uint32_t>(0x445E49C55E96BD9Eull, (uint64_t)c, pair, me, (uint64_t)0));  // _FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED, the bag also as the extra item
    Call<void>(0x8D7FC24751107432ull, (uint64_t)c);
    Log(std::string("pack: test ") + std::to_string(packIdx + 1) + " " + packs[packIdx].n + " copied=" + std::to_string(copied) +
        " inserted=" + std::to_string(inserted) + " applied=" + std::to_string(applied));
    Toast(std::string("Backpack test ") + std::to_string(packIdx + 1) + "/7: " + packs[packIdx].n + (inserted ? (applied ? " put on" : " refused") : " not found"));
    AppNotify("PLUG", std::string("Backpack test ") + std::to_string(packIdx + 1) + ": " + packs[packIdx].n);
}
static void TickScooter() {
    if (!wantScooter) return;
    wantScooter = false;
    DWORD now = GetTickCount();
    if (scooterAt && now - scooterAt < 5000) { Toast("Hold up, your ride's on the way."); return; }
    if (!vh.spawnVehicle) { Toast("No scooter: this ViceHook can't spawn vehicles."); return; }
    Entity me = PlayerPed(); if (!Exists(me) || Dead(me)) return;
    if (B(Call<uint32_t>(0xE2DA35F466854298ull, me, (uint64_t)1, (uint64_t)0, (uint64_t)0))) { Toast("Get out of the car first."); return; }  // IS_PED_IN_ANY_VEHICLE
    if ((scooter.a | scooter.b) && Exists(scooter)) { Entity c = scooter; Call<void>(0x73B58F071DF56F62ull, (uint64_t)(uintptr_t)&c); }  // DELETE_VEHICLE
    scooter = Entity{};
    Vector3 at = Call<Vector3>(0x4F1ED7B7E7660CD7ull, me, Vector3{ 1.8f, 0.6f, 0.0f, 0 });  // GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS: beside her
    float heading = Call<float>(0x91D0AAF83DCF226Aull, me);
    if (!vh.spawnVehicle(scooterModel, at, heading, &scooter) || !(scooter.a | scooter.b)) { Toast("Couldn't get a scooter here. Try in the open."); scooter = Entity{}; return; }
    scooterAt = now;
    Call<uint32_t>(0xFE1F80AD8D9CCCDAull, scooter, (uint64_t)0, (uint64_t)0, (uint64_t)0);  // SET_VEHICLE_ON_GROUND_PROPERLY
    Call<void>(0x61E3F9C208A4F29Dull, me, scooter, (uint64_t)(uint32_t)-1);               // SET_PED_INTO_VEHICLE: the driver's seat
    if (!inPhone) open = false;
    AppNotify("PLUG", "Your scooter's here. Go make that money.");
}
// A set-up: the buyer pulls a gun and wants the bag. Drop it (you lose that deal's product, you live), shoot him (you keep
// it and take his cash), or get far away (you keep it). Wait too long, or hit him, and he starts shooting.
static void StartRobbery(Meet& m, Entity me) {
    m.rob = 1; m.robAt = GetTickCount();
    if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt);
    m.prompt = 0;
    static const char* lines[] = { "Nah, run that bag. Now!", "Surprise. Hand it over, slow.", "You really thought I was paying? Give it up!", "Don't move! Drop the bag and back up!", "Free product today, homie. Hand it over!", "Run it! Everything, right now!", "Try something stupid. I dare you.", "You got set up, dummy. Give it here!", "Up it! Up that pack, now!", "This a lick, twin. Run that shit!", "Caught you lacking. Hand it over!" };
    Talk(m, lines[Rnd((int)(sizeof lines / sizeof *lines))], 4000, V_ROB);
    if (m.origGroup) Call<void>(0x7D62226D37F58B53ull, m.ped, (uint64_t)m.origGroup);
    Call<void>(0x9268240B607556B2ull, m.ped, (uint64_t)0);
    vh.giveWeapon(m.ped, 0x63701876u);  // WEAPONSPEC_PISTOL_SERVICE_DEFAULT, the Duke 1922
    Call<void>(0xEEACAC53A52DC2BFull, m.ped, me, (uint64_t)(uint32_t)-1, 0.0f, 0.0f, 0.0f);  // stand and face Jason, gun out
    if (vh.hudPrompt) m.prompt = vh.hudPrompt("Drop the bag");
    m.go = false;
    if (vh.hudObjective) vh.hudObjective(("Set up! Drop the bag, take out " + m.name + ", or get away").c_str(), 0);
    Message(m.name, "Should've checked who you were meeting.");
}
static void Attack(Meet& m, Entity me) {  // no more talking
    m.rob = 3;
    if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt);
    m.prompt = 0;
    Call<void>(0xF8453B7B0E991B7Bull, m.ped, me, (uint64_t)0, (uint64_t)16, (uint64_t)0, (uint64_t)0);  // TASK_COMBAT_PED
}
static void EndRobbery(size_t i, bool won, bool escaped = false) {
    Meet m = meets[i];
    if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt);
    if (groundBag.a | groundBag.b) DeleteObj(groundBag);
    dropping = false;
    if (escaped) {
        Product* p = FindProduct(m.item); if (p) p->qty += m.qty;  // you got away with it
        rep = rep > 0 ? rep - 1 : 0;
        AddChat(m.name, m.area, 3, m.qty, m.item, m.amount, true);
        Message(m.name, "You lucky I ain't catch you. Watch your back.");
        AppNotify("PLUG", "You got away with your " + std::to_string(m.qty) + "x " + m.item + ".");
    } else if (won) {
        Product* p = FindProduct(m.item); if (p) p->qty += m.qty;  // got the bag back
        int loot = 40 + Rnd(160);
        if (Pay(loot)) AppNotify("PLUG", "You kept your " + std::to_string(m.qty) + "x " + m.item + " and took " + Money(loot) + " off him.");
        rep += 3; if (rep > 100) rep = 100;
        AddChat(m.name, m.area, 3, m.qty, m.item, m.amount, true);
    } else {
        rep = rep > 2 ? rep - 3 : 0;
        AddChat(m.name, m.area, 3, m.qty, m.item, m.amount, true);
        Message(m.name, "Appreciate the free product.");
        AppNotify("PLUG", "Robbed: " + std::to_string(m.qty) + "x " + m.item + " gone.");
    }
    if (m.marker) vh.mapMarkerRemove(m.marker);
    if (!won && !escaped && Exists(m.ped) && !Dead(m.ped)) {  // he takes off with it
        Call<void>(0xE9500D321E10C3EDull, m.ped, (uint64_t)0, (uint64_t)0);
        Call<void>(0xD8B095E444631F88ull, m.ped, 10.0f, (uint64_t)10);
    }
    ReleasePed(meets[i].ped);
    meets.erase(meets.begin() + i);
    ShowObjective();
    Save();
}

static void TickMeets() {  // every frame: the hand-over press is never missed
    TickClips();
    TickBag();
    TickExiting();
    if (meets.empty()) return;
    Entity me = PlayerPed();
    Vector3 mp = Pos(me);
    bool onFoot = !InVehicle(me);
    bool onBike = !onFoot && B(Call<uint32_t>(0x94C74948338D2A83ull, me));  // IS_PED_ON_ANY_BIKE: scooter, bike, motorbike: sell from it
    Entity myCar{}; if (!onFoot && !onBike) myCar = Call<Entity>(0xE5D157829F6B52FEull, me, (uint64_t)0);  // GET_VEHICLE_PED_IS_USING
    DWORD now = GetTickCount();
    for (size_t i = 0; i < meets.size(); ++i) {
        Meet& m = meets[i];
        if (m.away && !(m.ped.a | m.ped.b)) {
            if (now - m.started > 30u * 60u * 1000u) { FinishMeet(i, false, "Took you too long."); return; }
            float dx = mp.x - m.spot.x, dy = mp.y - m.spot.y, d = sqrtf(dx * dx + dy * dy);
            if (d < 75.0f && now - m.spawnTry > 1500) {
                m.spawnTry = now;
                if (!m.closeSince) m.closeSince = now;
                Entity ped;
                bool got = PickBuyer(ped, Female(m.name) ? 1 : 0, &m.spot, 0.0f, 60.0f);
                if (!got && now - m.closeSince > 45000) got = PickBuyer(ped, Female(m.name) ? 1 : 0);  // nobody at the spot: anyone near you
                if (got) {
                    m.ped = ped; m.sex = PedSex(ped); m.closeSince = 0; m.started = now; m.invisSince = 0;
                    ShowPed(ped);
                    Call<void>(0xF7D1A79123E63D77ull, ped, (uint64_t)1, (uint64_t)1);  // SET_ENTITY_AS_MISSION_ENTITY
                    if (m.marker) vh.mapMarkerRemove(m.marker);
                    m.marker = vh.mapMarkerAddForEntity(ped, 0x1857A152u);
                    MakeFriendly(m);
                    Hold(m);
                    RequestClips();
                    Message(m.name, "I see you. Over here.");
                }
            }
            continue;
        }
        if (m.rob) {  // a set-up in progress: 1 gun out, wants the bag; 2 bag dropped, he's grabbing it; 3 shooting
            if (!Exists(m.ped) || Dead(m.ped)) { EndRobbery(i, true); return; }
            if (Dead(me)) { EndRobbery(i, false); return; }
            float rd = Dist(Pos(m.ped), mp);
            if (m.rob != 2 && rd > 60.0f) { EndRobbery(i, false, true); return; }   // Jason got away with it
            bool hurt = B(Call<uint32_t>(0xEEBC537984918413ull, m.ped, me, (uint64_t)1, (uint64_t)0));  // HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY
            if (m.rob == 1) {
                if (m.prompt && vh.hudPromptPressed && vh.hudPromptPressed(m.prompt)) m.go = true;
                if (m.go) {
                    m.go = false; m.rob = 2; m.robAt = now;
                    if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt);
                    m.prompt = 0;
                    DropBag(m, me);
                    if (vh.hudObjective) vh.hudObjective(("You dropped the bag. " + m.name + " is taking it. Shoot him to keep it").c_str(), 0);
                } else if (hurt || now - m.robAt > 12000) { Attack(m, me); }
                continue;
            }
            if (m.rob == 2) {
                if (hurt) { Attack(m, me); continue; }
                bool reached = (groundBag.a | groundBag.b) && Exists(groundBag) && Dist(Pos(m.ped), Pos(groundBag)) < 1.6f;
                if (reached || now - m.robAt > 9000) { EndRobbery(i, false); return; }  // he grabs it and runs
                continue;
            }
            if (now - m.robAt > 120000) { EndRobbery(i, false); return; }
            continue;
        }
        if (!Exists(m.ped) || Dead(m.ped)) { FinishMeet(i, false, "Buyer's gone."); return; }
        if (!m.car && !m.handing && InVehicle(m.ped)) {  // buyer boarded a bus/train/car (not our car-deal): can't reach them, drop it
            Log("meet: buyer in a vehicle, dropping");
            FinishMeet(i, false, "Had to move, couldn't wait. Hit me again."); return;
        }
        if (!m.handing && !m.car && Dist(Pos(m.ped), mp) < 60.0f && !Seen(m.ped)) {  // a buyer you can hear but can't see
            if (!m.invisSince) { m.invisSince = now; ShowPed(m.ped); }
            else if (now - m.invisSince > 2500) {  // still not drawn: someone else at the same spot takes the deal
                Log("meet: buyer not visible, swapping ped");
                m.spot = Pos(m.ped);
                if (m.marker) vh.mapMarkerRemove(m.marker);
                m.marker = vh.mapMarkerAdd ? vh.mapMarkerAdd(m.spot, 0x1857A152u) : 0;
                ReleasePed(m.ped); m.ped = Entity{}; m.away = true; m.close = false; m.spawnTry = 0; m.closeSince = now; m.invisSince = 0;
                if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt);
                m.prompt = 0;
                continue;
            }
        } else m.invisSince = 0;
        if (m.handing) {  // the hand-over: turn to each other, Jason reaches out, the buyer takes it, then the cash
            DWORD t = now - m.handing;
            if (m.stage == 0 && t > 450) { m.stage = 1; if (!m.car) PlayClip(me); }
            if (m.stage == 1 && t > 800) { m.stage = 2; if (!m.car || m.window) PlayClip(m.ped); }
            if (m.fake && m.stage == 2 && t > 1700) {  // he looks at it...
                m.stage = 3;
                static const char* wtf[] = { "What the fuck? Wait... this shit is fake!", "Yo, what is this? This is baking soda, bro!", "Nah, nah. This is fake. You tried to play me?", "Hold up. This ain't it. You stepped on this!", "Bro, you got me fucked up. This is garbage!", "You really sold me fake shit? To my face?" };
                Talk(m, PICK_SEX(kFakeM, kFakeF, MeetWoman(m)), 4000, V_FAKE);
            }
            if (m.fake && t > 4200) { FakeCaught(i); return; }
            if (!m.fake && t > 2700) { FinishMeet(i, true, ""); return; }
            continue;
        }
        if (now - m.started > kMeetTimeout) { FinishMeet(i, false, "Took too long, I'm out."); return; }
        float d = Dist(Pos(m.ped), mp);
        if (!m.copsDone && m.talk >= 1 && m.car == 0 && !m.handing && d < 7.0f && Rnd(2000) < 1) {  // cops roll by mid on-foot deal: buyer spooks and bails (never during a car deal, or he drives off)
            m.copsDone = true;
            Talk(m, PICK_SEX(kCopsM, kCopsF, MeetWoman(m)), 3000, -1);
            FinishMeet(i, false, "Cops rolling by. I'm out."); return;
        }
        std::string bag = std::to_string(m.qty) + "x " + m.item;
        // what they say as Jason walks up
        if (d < 14.0f && m.talk == 0) {  // close enough to hear
            m.talk = 1;
            if (m.robber) {  // a set-up starts with mouth
                static const char* diss[] = { "Look at this clown walking up like he runs shit.", "Damn, they sent YOU? Man, fuck outta here.", "Ayy, look at this motherfucker. Come here.", "Yeah, keep walking. Real slow, big dog.", "This the plug? Man, he look like a snack.", "Ayy, pretty boy. Come closer.", "Look at him. Walking in here all comfortable.", "You lost, homie? Nah, you right where you need to be.", "Look at this lil' opp walking up on the block.", "Bro really pulled up by himself. That's crazy.", "You slipping, twin. Real bad." };
                Talk(m, diss[Rnd((int)(sizeof diss / sizeof *diss))], 3500, V_INSULT);
            } else {
                static const char* hey[] = { "Ayy, over here!", "Hey boy! Over here.", "Yo! This way, this way.", "Ayy, that you? Come through.", "There he go. Over here, bro.", "Psst. Yo. Right here.", "Finally! I been waiting on you.", "Yo, over here. Don't be loud about it.", "Wassup twin! Over here, over here.", "Ayy plug! Pull up, pull up.", "Yo, slide over here, I'm right here." };
                Talk(m, PICK_SEX(kGreetM, kGreetF, MeetWoman(m)), 3500, V_HI);
            }
        }
        // In a car: the buyer comes to you. Front passenger seat, the back if that's taken (Lucia), the driver's
        // window on a two-door. Scooter or bike: sell from it like on foot. On foot: he stands and waits.
        bool carDeal = false;
        if ((myCar.a | myCar.b) && !m.robber) {
            if (m.car && !(m.veh.a == myCar.a && m.veh.b == myCar.b)) { m.car = 0; }  // a different car
            bool horn = B(Call<uint32_t>(0x6A8DA5B50C5DE432ull, (uint64_t)0, (uint64_t)0x63A0D258u));  // IS_CONTROL_PRESSED INPUT_VEH_HORN
            if (!m.car && d < 30.0f && !horn && now - m.hornHint > 8000) {  // tell him to honk
                m.hornHint = now;
                std::string tip = "Honk the horn to call " + m.name + " over";
                if (vh.hudNotice) vh.hudNotice(4 /*VH_NOTICE_TIP*/, tip.c_str(), 5.0f); else Toast(tip);
            }
            if (!m.car && d < 30.0f && horn) {
                m.veh = myCar; m.car = 1; m.carAt = now; m.window = false; m.seat = -2;
                int pass = Call<int32_t>(0xEA19D1F9563AA0E3ull, myCar);  // GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS
                int doors = vh.nativeExists(0x187C68171888220Cull) ? Call<int32_t>(0x187C68171888220Cull, myCar) : 6;
                bool twoDoor = pass <= 1 || (doors > 0 && doors <= 4);
                // the front passenger seat if it's free (two-door or not); taken (Lucia): the back on a four-door,
                // the driver's window on a two-door
                if (pass >= 1 && B(Call<uint32_t>(0x355B131B1FAD3E4Eull, myCar, (uint64_t)0))) m.seat = 0;  // IS_VEHICLE_SEAT_FREE
                else if (!twoDoor) {
                    for (int sIdx : { 1, 2 }) if (B(Call<uint32_t>(0x355B131B1FAD3E4Eull, myCar, (uint64_t)(uint32_t)sIdx))) { m.seat = sIdx; break; }
                }
                Call<void>(0x9268240B607556B2ull, m.ped, (uint64_t)1);
                if (m.seat >= 0) Call<void>(0xB92F63573DF1AF55ull, m.ped, myCar, (uint64_t)(uint32_t)20000, (uint64_t)(uint32_t)m.seat, 1.0f, (uint64_t)1);  // TASK_ENTER_VEHICLE
                else { m.window = true; Call<void>(0x14F2E77D95F8EDBAull, m.ped, me, (uint64_t)(uint32_t)-1, 1.3f, 1.2f); }  // TASK_GO_TO_ENTITY: to your window
            }
            if (m.car) {
                carDeal = true;
                bool ready = m.window ? d < 2.4f : B(Call<uint32_t>(0xD86446245C11B5F8ull, m.ped, myCar, (uint64_t)0, (uint64_t)0, (uint64_t)0));  // IS_PED_IN_VEHICLE
                if (!ready && now - m.carAt > 6000 && now - m.lastTask > 6000) {  // nudge him again
                    m.lastTask = now;
                    if (m.seat >= 0) Call<void>(0xB92F63573DF1AF55ull, m.ped, myCar, (uint64_t)(uint32_t)20000, (uint64_t)(uint32_t)m.seat, 1.0f, (uint64_t)1);
                    else Call<void>(0x14F2E77D95F8EDBAull, m.ped, me, (uint64_t)(uint32_t)-1, 1.3f, 1.2f);
                }
                if (ready) {
                    if (!m.handHint && !(vh.hudPrompt && vh.hudPromptPressed)) { m.handHint = true; Toast("Press A to hand over."); }
                    bool go = m.go;
                    if (vh.hudPrompt && vh.hudPromptPressed) {
                        if (!m.prompt) m.prompt = vh.hudPrompt(("Hand over " + bag).c_str());
                        if (m.prompt && vh.hudPromptPressed(m.prompt)) go = true;
                    }
                    if (g_interactAt && GetTickCount() - g_interactAt < 600) { go = true; g_interactAt = 0; }
                    if (go) {
                        if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt);
                        m.prompt = 0; m.go = false; m.handing = now; m.stage = 0;
                        { Product* pq = FindProduct(m.item); int tq = QualityTier(pq ? pq->quality : 80);
                          m.fake = (tq == 0 && Rnd(100) < 55) || (tq == 1 && Rnd(100) < 10); }
                    }
                }
                continue;
            }
        } else if (m.car) {  // you got out: he gets out too and waits on foot
            if (B(Call<uint32_t>(0x124601077D955A79ull, m.ped))) { Entity none{}; Call<void>(0x5B6F41FD2C24319Eull, m.ped, m.veh, (uint64_t)0, none, (uint64_t)0, (uint64_t)0); }
            m.car = 0; m.window = false; m.lastTask = 0;
        }
        (void)carDeal;
        if (m.robber && d < 8.0f && onFoot) { StartRobbery(m, me); continue; }
        if (d < 5.0f && m.talk == 1) { m.talk = 2; m.closeSince = now; static const char* ask[] = { "Hey boy, you got my product?", "You got my stuff? Let me see it.", "That's you? You got the work?", "What's good? You got that for me?", "Talk to me. You got it on you?", "Aight, let's do this quick. You got it?", "My guy! Tell me you brought it.", "We good? Let me get that real quick.", "Wassup gang, you got that pack?", "Say less. Run it, let me see the pack.", "You got that gas or nah?" };
            Talk(m, PICK_SEX(kAskM, kAskF, MeetWoman(m)), 3500, V_ASK, "  (" + bag + ")"); }
        if (d < 5.0f && m.talk == 2 && now - m.closeSince > 25000) { m.talk = 3; static const char* nag[] = { "Yo, you gonna hand it over or what? I ain't got all day.", "Bro, what you waiting on? Cops gonna roll by.", "Come on, man. Hand it over.", "You just gonna stand there? Let's go." };
            Talk(m, nag[Rnd((int)(sizeof nag / sizeof *nag))], 3500, V_NAG); }
        if (d >= 8.0f && m.talk >= 2) m.talk = 1;
        if (d < 2.6f && (onFoot || onBike)) {
            if (!m.handHint && !(vh.hudPrompt && vh.hudPromptPressed)) { m.handHint = true; Toast("Walk up and press A to hand over."); }
            bool go = m.go;
            if (vh.hudPrompt && vh.hudPromptPressed) {
                if (!m.prompt) m.prompt = vh.hudPrompt(("Hand over " + bag).c_str());
                if (m.prompt && vh.hudPromptPressed(m.prompt)) go = true;
            }
            if (g_interactAt && GetTickCount() - g_interactAt < 600) { go = true; g_interactAt = 0; }  // press A at the buyer; never auto-complete on arrival
            if (go) {
                if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt);
                m.prompt = 0; m.go = false; m.handing = now; m.stage = 0;
                Call<void>(0x9268240B607556B2ull, m.ped, (uint64_t)1);
                FaceEachOther(m, me);
                // fakes: the buyer can tell, more often the worse it is
                { Product* pq = FindProduct(m.item); int t = QualityTier(pq ? pq->quality : 80);
                  m.fake = (t == 0 && Rnd(100) < 55) || (t == 1 && Rnd(100) < 10); }
                continue;
            }
        } else {
            m.go = false;
            if (m.prompt && d > 4.0f) { if (vh.hudPromptDelete) vh.hudPromptDelete(m.prompt); m.prompt = 0; }
        }
        bool close = d < 15.0f;
        if (close != m.close) { m.close = close; m.lastTask = 0; }
        if (now - m.lastTask > 4000) Hold(m);  // keep him put and calm, close or not
    }
}
static void DropMeets() {  // on unload: everything back in stock, nobody left held
    while (!meets.empty()) { Meet m = meets.back(); Product* p = FindProduct(m.item); if (p) p->qty += m.qty; if (m.prompt && vh.hudPromptDelete) vh.hudPromptDelete(m.prompt); Release(m); meets.pop_back(); }
    if (vh.hudObjectiveClear) vh.hudObjectiveClear();
}

// After a sale: buyers can tell fakes and cut stuff. Pure product gets them talking you up.
static void AfterSale(const std::string& buyer, const std::string& item, int quality) {
    int t = QualityTier(quality);
    if (t == 0 && Rnd(100) < 45) {
        static const char* l[] = { "Yo this shit is FAKE. Don't ever hit my line again.", "Bro what did you sell me? This is baking soda.",
                                   "Everybody's gonna know you sell fakes, watch." };
        Message(buyer, l[Rnd(3)]); rep = rep > 3 ? rep - 4 : 0;
    } else if (t == 1 && Rnd(100) < 15) {
        Message(buyer, "That " + item + " was stepped on heavy. Do better next time."); rep = rep > 0 ? rep - 1 : 0;
    } else if (t == 3 && Rnd(100) < 30) {
        Message(buyer, "Yo that " + item + " is the real deal. I'm telling everybody."); rep += 2; if (rep > 100) rep = 100;
    }
}
static void CloseDeal(int i, int amount) {
    Request r = requests[i];
    Product* p = FindProduct(r.item);
    if (!p) { Toast(r.item + " isn't listed anymore."); requests.erase(requests.begin() + i); return; }
    if (Cap() >= 0 && amount > CapLeft()) {
        long long left = CapLeft();
        Toast(left > 0 ? "Daily cap: only " + Money((int)left) + " left today." : "Daily cap hit (" + CapText() + "). Come back tomorrow.");
        return;
    }
    if (p->qty < r.qty) { Toast("Not enough " + p->name + ": have " + std::to_string(p->qty) + ", need " + std::to_string(r.qty)); return; }
    if (StartMeet(r, amount, *p)) {  // the cash comes at the hand-over
        Toast("Meet " + r.name + " at the pink marker.");
        requests.erase(requests.begin() + i);
        if (sel >= (int)requests.size() && sel > 0) sel--;
        return;
    }
    if (!Pay(amount)) { Toast("The wallet didn't take the cash."); return; }  // nobody to meet nearby: they came to you
    int profit = amount - p->cost * r.qty;
    p->qty -= r.qty; sales++; units += r.qty; totalProfit += profit;
    rep += profit >= 0 ? 2 : 1; if (rep > 100) rep = 100;
    Earned(amount);
    AddLog(std::to_string(r.qty) + "x " + p->name + " (" + Signed(profit) + ")", amount, true);
    AddChat(r.name, r.area, 1, r.qty, p->name, amount);
    AfterSale(r.name, p->name, p->quality);
    Toast("Sold to " + r.name + " for " + Money(amount) + ". " + (profit >= 0 ? "Profit " : "Loss ") + Money(profit >= 0 ? profit : -profit));
    requests.erase(requests.begin() + i);
    if (sel >= (int)requests.size() && sel > 0) sel--;
    Save();
}
static void Decline(int i) {
    Toast("Declined " + requests[i].name + ".");
    requests.erase(requests.begin() + i);
    if (sel >= (int)requests.size() && sel > 0) sel--;
    rep = rep > 0 ? rep - 1 : 0;
    Save();
}
static void Counter(int i) {
    Request& r = requests[i];
    int c = counterValue;
    if (c <= r.offer) { CloseDeal(i, c); return; }  // asking less than they offered: they take it
    if (c <= r.maxPay) { Message(r.name, "Bet. " + Money(c) + " it is."); CloseDeal(i, c); return; }
    if (c > r.maxPay * 1.6) {  // way over: insulted, gone
        static const char* mad[] = { "Yo, what are you doing?! I ain't paying %s for that. Lose my number.",
                                     "%s?? You must be smoking your own product. Deal's off.",
                                     "Nah bro, %s is crazy. I'm good, find somebody else." };
        char b[200]; snprintf(b, sizeof b, mad[Rnd(3)], Money(c).c_str());
        Message(r.name, b);
        AddChat(r.name, r.area, 2, r.qty, r.item, c);
        requests.erase(requests.begin() + i);
        if (sel >= (int)requests.size() && sel > 0) sel--;
        rep = rep > 2 ? rep - 3 : 0;
        sheetOpen = false;
        Save();
        return;
    }
    if (r.counters > 0 && c <= r.maxPay * 1.25) {
        r.counters--;
        int meet = RoundTo((r.offer + r.maxPay) / 2.0 + (r.maxPay - r.offer) * 0.25, 5);
        if (meet <= r.offer) meet = r.maxPay;
        r.offer = meet;
        counterValue = r.offer;
        Message(r.name, "Too much. I can do " + Money(meet) + ", that's final.");
        return;
    }
    Toast(r.name + " walked. Too pricey.");
    AddChat(r.name, r.area, 3, r.qty, r.item, c);
    Message(r.name, Money(c) + "? Nah, I'm good.");
    requests.erase(requests.begin() + i);
    if (sel >= (int)requests.size() && sel > 0) sel--;
    rep = rep > 1 ? rep - 2 : 0;
    sheetOpen = false;
    Save();
}
static void TyroneOrdered(int qty, const std::string& name) {  // his answer lands in the chat (and the corner card) a beat later
    TyLater(kTy_ordered, kTy_ordered_n, qty, name, 1200);
    Toast("Ordered " + std::to_string(qty) + " " + name + ". Pick it up at Tyrone's crib (marked on the map).");
}
static void CribWaypoint() {  // Tyrone's location. The SET_NEW_WAYPOINT native is unverified on GTA VI 1.0.2.1 and
    // hard-crashed the game on the first order confirmation, so don't call it; just tell the player where to go.
    Toast("Tyrone dropped his location: his crib at Vice Beach (the pink marker on your map).");
}
static void SendQuick(int k) {  // a quick reply in the chat: your line now, his a moment later
    static const int first[] = { kMe_greet, kMe_reup, kMe_pull }, count[] = { kMe_greet_n, kMe_reup_n, kMe_pull_n };
    if (k < 0 || k > 2) return;
    if (tyReplyAt) return;  // he's still typing
    TyPush(true, first[k] + rand() % count[k]);
    if (k == 0) TyLater(kTy_greet, kTy_greet_n);
    else if (k == 1) TyLater(kTy_reup, kTy_reup_n);
    else if (orders.empty()) TyLater(kTy_pull_none, kTy_pull_none_n);
    else { TyLater(kTy_pull_have, kTy_pull_have_n); CribWaypoint(); }
    Save();
}
static void TickTyrone() {
    if (!tyReplyAt || GetTickCount() < tyReplyAt) return;
    tyReplyAt = 0;
    TyPush(false, tyReplyId, tyReplyQty, tyReplyProd, tyReplySuf);
    Message("Tyrone", TyText(tyChat.back()) + (tyReplyId >= kTy_ordered && tyReplyId < kTy_ordered + kTy_ordered_n ? " Location sent." : ""));
    if (tyReplyId >= kTy_ordered && tyReplyId < kTy_ordered + kTy_ordered_n) CribWaypoint();  // he drops his location with the order
    Save();
}
static void Restock(Product& p) {
    int unit = SupplierCost(p.sup, p.name);
    long long cost = (long long)unit * 5;
    if (!Pay(-cost)) { Toast("Not enough cash to restock (" + Money(cost) + ")."); return; }
    orders.push_back({ p.name, 5, unit, p.price, p.sup, p.quality, p.value });
    AddLog("Ordered 5x " + p.name + " from Tyrone", cost, false);
    TyroneOrdered(5, p.name);
    Save();
}

// ------------------------------------------------------------------ drawing in phone units (0..1 of Plug's screen)
static float Aspect() { return 16.0f / 9.0f; }   // window width / height; LarpCity's window is close to 16:9
static void Corner(int i, float& x, float& y) {
    float cx = (quad[0] + quad[2] + quad[4] + quad[6]) / 4, cy = (quad[1] + quad[3] + quad[5] + quad[7]) / 4;
    x = cx + (quad[i * 2] - cx) * fitSx + fitDx;
    y = cy + (quad[i * 2 + 1] - cy) * fitSy + fitDy;
}
static void Map(float u, float v, float& x, float& y) {  // phone units (0..1 across, 0..1 down) to the window
    v += slideV;
    float c[8]; for (int i = 0; i < 4; ++i) Corner(i, c[i * 2], c[i * 2 + 1]);
    float a = (1 - u) * (1 - v), b = u * (1 - v), d = u * v, e = (1 - u) * v;
    x = a * c[0] + b * c[2] + d * c[4] + e * c[6];
    y = a * c[1] + b * c[3] + d * c[5] + e * c[7];
}
static float ScreenH() { float c[8]; for (int i = 0; i < 4; ++i) Corner(i, c[i * 2], c[i * 2 + 1]); return ((c[7] - c[1]) + (c[5] - c[3])) / 2; }
static float ScreenW() { float c[8]; for (int i = 0; i < 4; ++i) Corner(i, c[i * 2], c[i * 2 + 1]); return ((c[2] - c[0]) + (c[4] - c[6])) / 2; }
static float TS(float v) { return v * ScreenH(); }  // text size: a part of the phone screen's height
static void QR(float u, float v, float w, float h, uint32_t c) {  // a rectangle in phone units, tilted with the phone
    float p[8];
    Map(u, v, p[0], p[1]); Map(u + w, v, p[2], p[3]); Map(u + w, v + h, p[4], p[5]); Map(u, v + h, p[6], p[7]);
    if (vh.drawPoly) vh.drawPoly(p, 4, c);
    else vh.drawRect(p[0], p[1], p[4] - p[0], p[5] - p[1], c);
}
static void RoundRect(float u, float v, float w, float h, float r, uint32_t c) {
    if (!vh.drawPoly) { QR(u, v, w, h, c); return; }
    float pts[48]; int n = 0;
    float ru = r, rv = r * (ScreenW() * Aspect()) / ScreenH();  // round corners in pixels
    if (ru * 2 > w) ru = w / 2; if (rv * 2 > h) rv = h / 2;
    const float cus[4] = { u + w - ru, u + ru, u + ru, u + w - ru }, cvs[4] = { v + rv, v + rv, v + h - rv, v + h - rv };
    for (int k = 0; k < 4; ++k)
        for (int s = 0; s < 6; ++s) {
            float a = (float)(-M_PI / 2 * k - M_PI / 2 * s / 5.0f);
            Map(cus[k] + cosf(a) * ru, cvs[k] + sinf(a) * rv, pts[n], pts[n + 1]); n += 2;
        }
    vh.drawPoly(pts, 24, c);
}
static void Txt(const std::string& s, float u, float v, float size, uint32_t c, int align = 0, int font = 0) {
    float x, y; Map(u, v, x, y);
    if (font && vh.drawTextFont) vh.drawTextFont(s.c_str(), x, y, TS(size), c, align, font);
    else vh.drawText(s.c_str(), x, y, TS(size), c, align);
}
static void Glow(const std::string& s, float u, float v, float size, uint32_t c, uint32_t glow, int align, int font) {
    const float d = 0.004f;
    uint32_t g = (glow & 0xFFFFFF00) | 0x40;
    for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) if (dx || dy) Txt(s, u + dx * d, v + dy * d * 0.5f, size, g, align, font);
    Txt(s, u, v, size, c, align, font);
}
static void Rule(float v) {  // sunset -> pink -> cyan line
    const int n = 24; uint32_t cs[3] = { SUN, PINK, CYAN };
    for (int i = 0; i < n; ++i) {
        float t = i / (float)(n - 1); int a = t < 0.5f ? 0 : 1; float f = t < 0.5f ? t * 2 : (t - 0.5f) * 2;
        uint32_t c0 = cs[a], c1 = cs[a + 1], c = 0xFF;
        for (int sh = 24; sh >= 8; sh -= 8) { int x0 = (c0 >> sh) & 255, x1 = (c1 >> sh) & 255; c |= (uint32_t)(x0 + (x1 - x0) * f) << sh; }
        QR(0.06f + 0.88f * i / n, v, 0.88f / n + 0.0005f, 0.003f, c);
    }
}
static std::string Btn(char which) {  // button names for the pad in use
    bool ps = vh.getPadKind && vh.getPadKind() == 2;
    switch (which) { case 'A': return ps ? "Cross" : "A"; case 'B': return ps ? "Circle" : "B"; }
    return "";
}
static uint32_t ProfitColour(long long v) { return v >= 0 ? 0x7CF29CFF : RED; }

// ------------------------------------------------------------------ screens
static const char* kTabs[] = { "Buyers", "Stash", "Chat", "Stats", "Order" };  // by tab id
static const int kTabOrder[] = { 0, 2, 4, 1, 3 };  // left to right

static void DrawHeader() {
    RoundRect(0, 0, 1, 1, 0.10f, BG);
    Glow("PLUG", 0.07f, 0.035f, 0.050f, TEXT, PINK, 0, 2);
    Txt("Wallet", 0.93f, 0.032f, 0.020f, MUTED, 2);
    Txt(Money(Wallet()), 0.93f, 0.056f, 0.032f, CYAN, 2, 2);
    for (int j = 0; j < 5; ++j) {
        int i = kTabOrder[j];
        float u = 0.03f + j * 0.188f;
        bool on = tab == i;
        if (on) RoundRect(u, 0.110f, 0.18f, 0.048f, 0.06f, CARD_SEL);
        std::string label = kTabs[i];
        if (i == 0 && !requests.empty()) label += " " + std::to_string(requests.size());
        Txt(label, u + 0.09f, 0.120f, 0.020f, on ? CYAN : DIM, 1, 3);
    }
    Rule(0.170f);
}

static void DrawFooter(const std::string& hints) {
    if (!toast.empty() && GetTickCount() < toastUntil) {
        RoundRect(0.04f, 0.855f, 0.92f, 0.055f, 0.05f, 0x251645FF);
        Txt(toast, 0.5f, 0.868f, 0.021f, TEXT, 1);
    }
    QR(0.06f, 0.925f, 0.88f, 0.002f, LINE);
    Txt(hints, 0.5f, 0.940f, 0.020f, DIM, 1);
}

static void DrawBuyers() {
    if (requests.empty()) {
        int m = BuyerMsg();
        static const char* a[] = { "You're offline.", "You're online.", "Daily cap hit.", "Nothing to sell." };
        static const char* b[] = { "Press A to go online.", "Buyers will text any second.", "Back online tomorrow.", "Buy from a dealer in Stock." };
        Txt(a[m], 0.5f, 0.40f, 0.026f, m == 1 ? CYAN : MUTED, 1); Txt(b[m], 0.5f, 0.45f, 0.021f, DIM, 1); return;
    }
    if (sel >= (int)requests.size()) sel = (int)requests.size() - 1;
    const int per = 3; const float h = 0.205f, gap = 0.012f;
    int first = sel > per - 1 ? sel - (per - 1) : 0;
    for (int i = first; i < (int)requests.size() && i < first + per; ++i) {
        const Request& r = requests[i]; float v = 0.188f + (i - first) * (h + gap);
        bool on = i == sel;
        RoundRect(0.04f, v, 0.92f, h, 0.06f, on ? CARD_SEL : CARD);
        if (on) QR(0.04f, v + 0.03f, 0.014f, (h - 0.06f), PINK);
        Txt(r.name, 0.09f, v + 0.014f, 0.028f, TEXT, 0, 3);
        Txt(Money(r.offer), 0.91f, v + 0.012f, 0.032f, CYAN, 2, 2);
        Txt(std::to_string(r.qty) + "x " + r.item, 0.09f, v + 0.054f, 0.022f, 0xE4DBF5FF);
        const char* kind = OfferKind(r);
        uint32_t kc = kind[0] == 'L' ? SUN : kind[0] == 'O' ? 0x7CF29CFF : MUTED;
        Txt(kind, 0.91f, v + 0.056f, 0.020f, kc, 2, 3);
        Txt("Your ask " + Money(AskTotal(r)) + "  -  " + r.area, 0.09f, v + 0.088f, 0.019f, MUTED);
        long long profit = r.offer - CostTotal(r);
        Product* p = FindProduct(r.item);
        if (p && p->qty < r.qty) Txt("Not enough stock (" + std::to_string(p->qty) + " left)", 0.09f, v + 0.124f, 0.021f, RED, 0, 3);
        else Txt((profit >= 0 ? "Profit " : "Loss ") + Money(profit >= 0 ? profit : -profit) + " on this deal", 0.09f, v + 0.124f, 0.021f, ProfitColour(profit), 0, 3);
        Txt("\"" + r.note + "\"", 0.09f, v + 0.162f, 0.018f, DIM);
    }
}

static void DrawStock() {
    int n = (int)products.size() + 1;  // + "List a new product"
    if (sel >= n) sel = n - 1;
    const int per = 5; const float h = 0.118f, gap = 0.012f;
    int first = sel > per - 1 ? sel - (per - 1) : 0;
    for (int i = first; i < n && i < first + per; ++i) {
        float v = 0.188f + (i - first) * (h + gap); bool on = i == sel;
        RoundRect(0.04f, v, 0.92f, h, 0.05f, on ? CARD_SEL : CARD);
        if (i == (int)products.size()) { Txt("+  List a new product", 0.5f, v + 0.040f, 0.026f, on ? PINK : MUTED, 1, 3); continue; }
        const Product& p = products[i];
        QR(0.08f, v + 0.024f, 0.02f, 0.07f, kProductColors[p.color % 6]);
        Txt(p.name, 0.13f, v + 0.014f, 0.027f, TEXT, 0, 3);
        Txt("Ask " + Money(p.price) + "  -  Cost " + Money(p.cost), 0.13f, v + 0.050f, 0.019f, MUTED);
        int margin = p.price - p.cost;
        Txt("Margin " + Signed(margin) + " each", 0.13f, v + 0.080f, 0.019f, ProfitColour(margin));
        Txt(p.qty ? std::to_string(p.qty) + " left" : "Sold out", 0.92f, v + 0.040f, 0.025f, p.qty ? CYAN : RED, 2, 2);
    }
}

static const char* kVerb[] = { "Wants", "Bought", "Too pricey:", "Bailed on" };
static void DrawTyrone() {
    Txt(tyReplyAt ? "Tyrone  typing..." : "Tyrone  online", 0.08f, 0.185f, 0.026f, CYAN, 0, 3);
    int n = (int)tyChat.size(), first = n > 4 ? n - 4 : 0;
    for (int i = 0; first + i < n; ++i) {
        const TyMsg& t = tyChat[first + i];
        float v = 0.235f + i * 0.085f;
        RoundRect(t.me ? 0.30f : 0.04f, v, 0.66f, 0.075f, 0.05f, t.me ? 0x6A4FB0FF : CARD);
        Txt(TyText(t), t.me ? 0.33f : 0.07f, v + 0.025f, 0.017f, TEXT, 0, 3);
    }
    for (int k = 0; k < 3; ++k) {
        float v = 0.60f + k * 0.075f;
        RoundRect(0.06f, v, 0.88f, 0.062f, 0.05f, sel == k ? CARD_SEL : CARD);
        Txt(kQuick[k], 0.5f, v + 0.018f, 0.022f, sel == k ? CYAN : TEXT, 1, 3);
    }
}
static long long CheckedTotal(int* count);
static void DrawOrder() {  // the floating version of the grid
    Txt("Tyrone's menu  (A: check 5,  bottom: buy)", 0.06f, 0.185f, 0.022f, TEXT, 0, 3);
    for (int k = 0; k < 15; ++k) {
        float u = 0.04f + (k % 3) * 0.31f, v = 0.225f + (k / 3) * 0.085f;
        RoundRect(u, v, 0.29f, 0.075f, 0.04f, sel == k ? CARD_SEL : CARD);
        Txt(kCatalog[k / 3][k % 3].name, u + 0.02f, v + 0.012f, 0.019f, oqty[k] ? 0x3DDC84FF : TEXT, 0, 3);
        Txt("$" + std::to_string(ItemCost(k / 3, k % 3)) + "/u" + (oqty[k] ? "   x" + std::to_string(oqty[k]) : ""), u + 0.02f, v + 0.042f, 0.016f, MUTED, 0);
    }
    int n = 0; long long t = CheckedTotal(&n);
    RoundRect(0.04f, 0.66f, 0.92f, 0.07f, 0.05f, sel == 15 ? CARD_SEL : CARD);
    Txt("Buy checked (" + std::to_string(n) + ")  " + Money(t), 0.5f, 0.68f, 0.024f, sel == 15 ? CYAN : TEXT, 1, 3);
}
static void DrawChats() {
    if (chats.empty()) { Txt("No messages yet.", 0.5f, 0.30f, 0.026f, MUTED, 1, 3); return; }
    int first = sel > 4 ? sel - 4 : 0;
    for (int i = 0; i < 5 && first + i < (int)chats.size(); ++i) {
        const Chat& c = chats[first + i];
        float v = 0.190f + i * 0.110f;
        bool on = first + i == sel;
        RoundRect(0.04f, v, 0.92f, 0.098f, 0.05f, on ? CARD_SEL : CARD);
        Txt(kBuyerNames[c.buyer], 0.08f, v + 0.012f, 0.026f, TEXT, 0, 3);
        Txt(std::string(c.met ? "Met in " : "") + kAreas[c.area], 0.92f, v + 0.016f, 0.018f, DIM, 2);
        uint32_t vc = c.verb == 1 ? 0x7CF29CFF : c.verb == 2 ? SUN : c.verb == 3 ? RED : MUTED;
        Txt(std::string(kVerb[c.verb]) + " " + std::to_string(c.qty) + "x " + c.item + (c.verb == 2 ? " at " : " for ") + Money(c.amount),
            0.08f, v + 0.054f, 0.020f, vc, 0, 3);
    }
}

static void DrawStats() {
    struct S { const char* l; std::string v; uint32_t c; } st[4] = { {"Profit made", Signed(totalProfit), ProfitColour(totalProfit)},
        {"Deals done", std::to_string(sales), TEXT}, {"Units moved", std::to_string(units), TEXT}, {"Street rep", std::to_string(rep) + "/100", PINK} };
    for (int i = 0; i < 4; ++i) {
        float u = 0.04f + (i % 2) * 0.47f, v = 0.188f + (i / 2) * 0.122f;
        RoundRect(u, v, 0.45f, 0.11f, 0.05f, CARD);
        Txt(st[i].l, u + 0.05f, v + 0.016f, 0.020f, MUTED);
        Txt(st[i].v, u + 0.05f, v + 0.046f, 0.034f, st[i].c, 0, 2);
    }
    {
        long long c = Cap();
        std::string st = std::string(online ? "ONLINE" : "OFFLINE") + "   " + kLevelNames[Level()] + "   " +
                         (c < 0 ? std::string("no daily cap") : Money((int)CapLeft()) + " left today");
        RoundRect(0.04f, 0.432f, 0.92f, 0.050f, 0.04f, sel == 0 ? 0x3A2466FF : CARD);
        Txt(st, 0.07f, 0.446f, 0.020f, online ? CYAN : MUTED);
        Txt("A  switch", 0.93f, 0.446f, 0.018f, DIM, 2);
    }
    Txt("Recent activity", 0.06f, 0.500f, 0.022f, MUTED, 0, 3);
    if (logLines.empty()) Txt("Nothing yet. Go make some money.", 0.06f, 0.538f, 0.020f, DIM);
    for (size_t i = 0; i < logLines.size() && i < 4; ++i) {
        float v = 0.536f + i * 0.050f;
        Txt(logLines[i].text, 0.06f, v, 0.019f, 0xE4DBF5FF);
        Txt(logLines[i].amount, 0.94f, v, 0.019f, logLines[i].plus ? CYAN : RED, 2);
        QR(0.06f, v + 0.040f, 0.88f, 0.0015f, 0x241640FF);
    }
    bool on = sel == 0;
    RoundRect(0.04f, 0.760f, 0.92f, 0.070f, 0.05f, on ? CARD_SEL : CARD);
    Txt("Fit Plug to the phone screen", 0.5f, 0.780f, 0.023f, on ? PINK : MUTED, 1, 3);
}

static std::vector<std::string> SheetOptions() {
    if (tab == 0 && sel < (int)requests.size()) {
        const Request& r = requests[sel];
        return { "Accept " + Money(r.offer), "Counter  <  " + Money(counterValue) + "  >", "Decline", "Back" };
    }
    if (tab == 1 && sel < (int)products.size()) {
        const Product& p = products[sel];
        return { "Asking price  <  " + Money(p.price) + "  >", "Restock 5 (" + Money((long long)SupplierCost(p.sup, p.name) * 5) + ")", "Rename", "Remove product", "Back" };
    }
    return {};
}
static void DrawSheet() {
    auto opts = SheetOptions(); if (opts.empty()) { sheetOpen = false; return; }
    float h = 0.15f + 0.072f * opts.size(), v = 0.848f - h;
    QR(0, 0.18f, 1, 0.74f, 0x0D0820AA);
    RoundRect(0.03f, v, 0.94f, h - 0.01f, 0.07f, 0x22144AFF);
    std::string title, line1, line2; uint32_t c2 = MUTED;
    if (tab == 0) {
        const Request& r = requests[sel];
        int cost = CostTotal(r), ask = AskTotal(r);
        title = r.name + "  -  " + std::to_string(r.qty) + "x " + r.item;
        line1 = "Offer " + Money(r.offer) + "   Your ask " + Money(ask) + "   Cost " + Money(cost);
        long long pr = (sheetSel == 1 ? counterValue : r.offer) - cost;
        line2 = std::string(sheetSel == 1 ? "At your counter: " : "If you accept: ") + (pr >= 0 ? "profit " : "loss ") + Money(pr >= 0 ? pr : -pr);
        c2 = ProfitColour(pr);
        if (r.counters == 0) line2 += "  (last chance)";
    } else {
        const Product& p = products[sel];
        title = p.name;
        line1 = "Cost " + Money(p.cost) + " each   " + std::to_string(p.qty) + " in stock";
        int m = p.price - p.cost;
        line2 = "Margin " + Signed(m) + " each (" + std::to_string(p.cost ? m * 100 / p.cost : 0) + "%)";
        c2 = ProfitColour(m);
    }
    Txt(title, 0.08f, v + 0.018f, 0.026f, TEXT, 0, 2);
    Txt(line1, 0.08f, v + 0.058f, 0.018f, MUTED);
    Txt(line2, 0.08f, v + 0.088f, 0.021f, c2, 0, 3);
    for (size_t i = 0; i < opts.size(); ++i) {
        float y = v + 0.13f + i * 0.072f; bool on = (int)i == sheetSel;
        RoundRect(0.07f, y, 0.86f, 0.060f, 0.05f, on ? PINK : 0x2E1F52FF);
        Txt(opts[i], 0.5f, y + 0.016f, 0.023f, on ? DARK : TEXT, 1, 3);
    }
}

static void DrawEditor() {
    QR(0, 0.18f, 1, 0.74f, 0x0D0820CC);
    RoundRect(0.03f, 0.20f, 0.94f, 0.70f, 0.07f, 0x22144AFF);
    Txt("List a new product", 0.08f, 0.218f, 0.028f, TEXT, 0, 2);
    editCost = ItemCost(editSup, editItem); editName = kCatalog[editSup][editItem].name;
    const char* labels[] = { "Dealer", "Product", "You ask (each)", "Quantity" };
    std::string vals[] = { std::string(kSuppliers[editSup].name) + "  " + kTierName[QualityTier(kSuppliers[editSup].quality)],
                           editName + "  " + Money(editCost) + " ea", Money(editPrice), std::to_string(editQty) };
    for (int i = 0; i < 4; ++i) {
        float v = 0.268f + i * 0.098f; bool on = editField == i;
        Txt(labels[i], 0.08f, v, 0.019f, MUTED);
        RoundRect(0.07f, v + 0.027f, 0.86f, 0.058f, 0.05f, on ? 0x3A2470FF : CARD);
        if (on) QR(0.07f, v + 0.037f, 0.014f, 0.038f, PINK);
        Txt(on ? "<  " + vals[i] + "  >" : vals[i], 0.5f, v + 0.041f, 0.024f, TEXT, 1, 3);
    }
    int m = editPrice - editCost;
    Txt("Margin " + Signed(m) + " each", 0.08f, 0.664f, 0.020f, ProfitColour(m), 0, 3);
    std::string addLabel = "Buy " + std::to_string(editQty) + " for " + Money((long long)editCost * editQty);
    const std::string b[] = { addLabel, "Cancel" };
    for (int i = 0; i < 2; ++i) {
        float v = 0.700f + i * 0.072f; bool on = editField == 4 + i;
        RoundRect(0.07f, v, 0.86f, 0.060f, 0.05f, on ? PINK : 0x2E1F52FF);
        Txt(b[i], 0.5f, v + 0.016f, 0.023f, on ? DARK : TEXT, 1, 3);
    }
}

static void DrawFit() {
    QR(0, 0, 1, 1, 0x0D082070);
    float t = 0.004f;
    QR(0, 0, 1, t, PINK); QR(0, 1 - t, 1, t, PINK);
    QR(0, 0, t * 1.8f, 1, PINK); QR(1 - t * 1.8f, 0, t * 1.8f, 1, PINK);
    Txt("Fit Plug to the phone", 0.5f, 0.30f, 0.032f, TEXT, 1, 2);
    Txt("Line this box up with the", 0.5f, 0.37f, 0.022f, MUTED, 1);
    Txt("phone's screen.", 0.5f, 0.405f, 0.022f, MUTED, 1);
    RoundRect(0.12f, 0.47f, 0.76f, 0.065f, 0.05f, PINK);
    Txt(fitPart == 0 ? "D-pad: MOVE" : "D-pad: SIZE", 0.5f, 0.487f, 0.024f, DARK, 1, 3);
    Txt(Btn('A') + ": switch move / resize", 0.5f, 0.57f, 0.020f, TEXT, 1);
    Txt(Btn('B') + ": save", 0.5f, 0.61f, 0.020f, TEXT, 1);
    Txt("Keyboard: arrows, Enter, Esc", 0.5f, 0.66f, 0.018f, DIM, 1);
}

static void Draw() {
    if (fitMode) { DrawFit(); return; }
    // a short slide-up as the app opens, like the phone's own apps
    DWORD age = GetTickCount() - openedAt;
    float k = age < 160 ? 1.0f - age / 160.0f : 0.0f;
    slideV = k * k * 0.05f;
    DrawHeader();
    if (tab == 0) DrawBuyers(); else if (tab == 1) DrawStock(); else if (tab == 2) DrawTyrone(); else if (tab == 4) DrawOrder(); else DrawStats();
    std::string a = Btn('A'), b = Btn('B');
    std::string hints;
    if (editorOpen) hints = "< > Change   " + a + " Next   " + b + " Cancel";
    else if (sheetOpen) { bool priceRow = (tab == 0 && sheetSel == 1) || (tab == 1 && sheetSel == 0); hints = (priceRow ? "< > Price   " : "") + a + " Select   " + b + " Back"; }
    else if (tab == 0) hints = "< > Tabs   " + a + " Deal   " + b + " Close";
    else if (tab == 1) hints = "< > Tabs   " + a + " Manage   " + b + " Close";
    else hints = "< > Tabs   " + a + " Fit   " + b + " Close";
    if (sheetOpen && !renameOpen) DrawSheet();
    if (renameOpen) {
        RoundRect(0.04f, 0.40f, 0.92f, 0.20f, 0.05f, CARD);
        Txt("Rename product", 0.08f, 0.415f, 0.026f, TEXT, 0, 3);
        std::string shown = renameBuf; while ((int)shown.size() < 10) shown += '_';
        shown.insert(renameCur + 1, "]"); shown.insert(renameCur, "[");
        Txt(shown, 0.5f, 0.47f, 0.032f, CYAN, 1, 3);
        Txt("Up/Down letter   Left/Right move   A save   B cancel", 0.5f, 0.54f, 0.017f, MUTED, 1);
    }
    if (editorOpen) DrawEditor();
    DrawFooter(hints);
    slideV = 0;
}


// ------------------------------------------------------------------ the in-phone screen (Plug UI mod): values it shows
// The game's UI takes no text from scripts, so the screen holds every name and digit already and shows the ones whose
// on/off value (ScriptDatastoreRoot.plugdealerapp.<name>) is on. Names must match make_plug_mod.py.
#include <unordered_map>
#include "plug_names.h"
static uint32_t JoaatRT(const char* t) {  // as written, no lower-casing (the UI hashes binding paths that way)
    uint32_t h = 0;
    for (; *t; t++) h += static_cast<unsigned char>(*t), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
static uint64_t Native(uint64_t id, std::initializer_list<uint64_t> args) {
    vh.nativeInit(id);
    for (uint64_t a : args) vh.nativePush64(a);
    uint64_t* r = vh.nativeCall();
    return r ? r[0] : 0;
}
static uint32_t g_box = 0;
static bool g_bindOk = false;
struct BoolSlot { uint32_t handle; int value; };
static std::unordered_map<std::string, BoolSlot> g_bools;
static bool BindInit() {
    if (!vh.nativeInit || !vh.nativePush64 || !vh.nativeCall || !vh.nativeExists) return false;
    if (!vh.nativeExists(0x8717141B28246B54ull) || !vh.nativeExists(0xD1358F29436A2C51ull) || !vh.nativeExists(0x6EFB988F547774B4ull)) return false;
    g_box = (uint32_t)Native(0x8717141B28246B54ull, { 0, JoaatRT("plugdealerapp") });  // _DATABINDING_ADD_DATA_CONTAINER_FROM_PATH_BY_HASH
    g_bools.clear();
    for (const char* n : kUiNames) {
        uint32_t h = (uint32_t)Native(0xD1358F29436A2C51ull, { g_box, JoaatRT(n), 0 });
        g_bools[n] = { h, 0 };
    }
    return true;
}
static void SetBool(const std::string& name, bool v) {
    if (!g_bindOk) return;
    auto it = g_bools.find(name);
    if (it == g_bools.end()) {
        uint32_t h = (uint32_t)Native(0xD1358F29436A2C51ull, { g_box, JoaatRT(name.c_str()), (uint64_t)(v ? 1 : 0) });  // _ADD_DATA_BOOL_BY_HASH
        g_bools[name] = { h, v ? 1 : 0 };
        return;
    }
    if (it->second.value == (v ? 1 : 0)) return;
    it->second.value = v ? 1 : 0;
    Native(0x6EFB988F547774B4ull, { it->second.handle, (uint64_t)(v ? 1 : 0) });  // _DATABINDING_WRITE_DATA_BOOL
}
static void SetChoice(const std::string& var, int idx, int count) { for (int k = 0; k < count; ++k) SetBool(var + "_" + std::to_string(k), k == idx); }
// A number in N fixed slots: each slot shows 0-9 (<var><i>_<d>), $ (<var><i>_10) or nothing. DOLLAR puts a $ before
// the digits; RIGHT packs them against the last slot (for fields drawn right-aligned), else against the first.
static void SetNum(const std::string& var, int n, long long value, bool dollar, bool right) {
    if (value < 0) value = -value;
    std::string d = std::to_string(value);
    if (dollar) d = "$" + d;
    if ((int)d.size() > n) d = std::string(dollar ? "$" : "") + std::string(n - (dollar ? 1 : 0), '9');
    int lead = right ? n - (int)d.size() : 0;
    for (int i = 0; i < n; ++i) {
        int j = i - lead;
        int g = j >= 0 && j < (int)d.size() ? (d[j] == '$' ? 10 : d[j] - '0') : -1;
        std::string v = var + std::to_string(i);
        for (int k = 0; k <= 10; ++k) SetBool(v + "_" + std::to_string(k), k == g);
    }
}
static void SetBlank(const std::string& var, int n) { for (int i = 0; i < n; ++i) for (int k = 0; k <= 10; ++k) SetBool(var + std::to_string(i) + "_" + std::to_string(k), false); }
static void SetMoney(const std::string& var, int digits, long long value, bool right = false) { SetNum(var, digits + 1, value, true, right); }
static const int kNameLen = 10;
static void SetName(const std::string& var, const std::string& name) {  // A-Z in kNameLen slots (anything else blank)
    for (int i = 0; i < kNameLen; ++i) {
        char c = i < (int)name.size() ? name[i] : ' ';
        if (c >= 'a' && c <= 'z') c -= 32;
        int g = c >= 'A' && c <= 'Z' ? c - 'A' : -1;
        std::string v = var + std::to_string(i);
        for (int k = 0; k < 26; ++k) SetBool(v + "_" + std::to_string(k), k == g);
    }
}
static int BuyerIdx(const std::string& n) { for (int i = 0; i < 10; ++i) if (n == kBuyerNames[i]) return i; return -1; }
static int AreaIdx(const std::string& n) { for (int i = 0; i < 6; ++i) if (n == kAreas[i]) return i; return -1; }
static bool nameEdit = false;  // the new product's name is being typed
static int nameCursor = 0;
// B that closed one of Plug's own menus must not also reach the phone (it would go to the home screen):
// the phone's Back stays off while B is held and a moment after it's let go
static volatile bool backDown = false;
static volatile DWORD backUpAt = 0;
static bool backSwallow = false;
static bool IsBackKey(DWORD k) { return k == VK_GAMEPAD_B || k == VK_ESCAPE || k == VK_BACK; }
static bool BackHeld() { return backDown || GetTickCount() - backUpAt < 400; }

static void Publish() {
    if (!g_bindOk) return;
    SetMoney("w", 7, Wallet(), true);
    SetChoice("tab", tab, 5);
    for (int i = 0; i < 5; ++i) SetBool("tabw_" + std::to_string(i), tab != i);
    int sheet = renameOpen ? 5 : editorOpen ? (editPage == 0 ? 3 : 4) : sheetOpen ? (tab == 0 ? 1 : 2) : 0;
    SetChoice("sheet", sheet, 6);
    SetChoice("hint", sheet == 3 ? 2 : sheet ? 1 : tab == 2 ? 3 : tab == 4 ? 4 : 0, 5);
    // the chat with Tyrone: the last three lines, newest at the bottom
    SetBool("tytyping_1", tyReplyAt != 0); SetBool("tytyping_0", tyReplyAt == 0);
    {
        int n = (int)tyChat.size();
        for (int i = 0; i < 4; ++i) {
            std::string c = "c" + std::to_string(i);
            int k = n - 4 + i; bool on = k >= 0;
            SetBool(c + "_1", on);
            if (!on) continue;
            const TyMsg& t = tyChat[k];
            SetChoice(c + "me", t.me ? 1 : 0, 2);
            if (t.me) {
                SetChoice(c + "m1", t.id, kMeCount); SetChoice(c + "m2", t.id, kMeCount);
            } else {
                bool data = kTyLines[t.id].b == nullptr;
                SetChoice(c + "t1", t.id, kTyCount); SetChoice(c + "dat", data ? 1 : 0, 2);
                SetChoice(c + "t2", data ? -1 : t.id, kTyCount);
                if (data) { SetNum(c + "qty", 3, t.qty, false, false); SetName(c + "prod", t.prod); SetChoice(c + "suf", t.suf, kSuffixCount); }
            }
        }
        SetChoice("qsel", tab == 2 && sheet == 0 ? sel : -1, 3);
        for (int k = 0; k < 3; ++k) SetBool("qselw_" + std::to_string(k), !(tab == 2 && sheet == 0 && sel == k));
        SetChoice("osel", tab == 4 && sheet == 0 ? sel : -1, 16);
        int cnt = 0; long long tot = CheckedTotal(&cnt);
        for (int k = 0; k < 15; ++k) {
            SetBool("ochk_" + std::to_string(k), oqty[k] > 0); SetBool("ochkn_" + std::to_string(k), oqty[k] == 0);
            SetNum("oq" + std::to_string(k), 2, oqty[k], false, false);
            SetNum("op" + std::to_string(k), 3, ItemCost(k / 3, k % 3), false, false);
        }
        SetNum("ocnt", 2, cnt, false, false);
        SetMoney("otot", 6, tot);
        int waiting = 0; for (auto& o : orders) waiting += o.qty;
        SetNum("opend", 3, waiting, false, false);
    }
    if (renameOpen) {
        SetName("rn", renameBuf);
        SetChoice("rncur", renameCur, 10);
    }
    if (backSwallow && !BackHeld()) backSwallow = false;
    SetBool("allowback", sheet == 0 && !backSwallow);
    // buyers: three cards around the selection
    SetBool("bnone_1", requests.empty() && meets.empty());
    int nreq = (int)requests.size(); int nb = nreq + (int)meets.size();
    int fb = tab == 0 && sel > 2 ? sel - 2 : 0;
    for (int i = 0; i < 3; ++i) {
        std::string b = "b" + std::to_string(i);
        int k = fb + i; bool on = k < nb;
        SetBool(b + "_1", on);
        if (!on) continue;
        if (k < nreq) {
            const Request& r = requests[k];
            Product* p = FindProduct(r.item);
            long long pr = r.offer - CostTotal(r);
            int pl = !p || p->qty < r.qty ? 2 : pr >= 0 ? 0 : 1;
            SetChoice(b + "name", BuyerIdx(r.name), 10);
            SetChoice(b + "area", AreaIdx(r.area), 6);
            SetName(b + "prod", r.item);
            SetNum(b + "qty", 1, r.qty, false, false);
            SetMoney(b + "off", 6, r.offer, true);
            const char* kind = OfferKind(r);
            SetChoice(b + "kind", kind[0] == 'L' ? 0 : kind[0] == 'Y' ? 1 : 2, 4);
            SetChoice(b + "pl", pl, 4);
            if (pl < 2) SetMoney(b + "pla", 6, pr); else SetBlank(b + "pla", 7);
        } else {
            const Meet& mm = meets[k - nreq];
            SetChoice(b + "name", BuyerIdx(mm.name), 10);
            SetChoice(b + "area", AreaIdx(mm.area), 6);
            SetName(b + "prod", mm.item);
            SetNum(b + "qty", 1, mm.qty, false, false);
            SetMoney(b + "off", 6, mm.amount, true);
            SetChoice(b + "kind", 3, 4);
            SetChoice(b + "pl", 3, 4);
            SetBlank(b + "pla", 7);
        }
    }
    SetChoice("bsel", tab == 0 ? sel - fb : -1, 3);
    // stock: four rows around the selection, then "List a new product" under the last one
    int np = (int)products.size(), fr = tab == 1 && sel > 3 && sel < np ? sel - 3 : (tab == 1 && sel >= np && np > 4 ? np - 4 : 0);
    int shown = 0;
    for (int i = 0; i < 4; ++i) {
        std::string r = "r" + std::to_string(i);
        int k = fr + i; bool on = k < np;
        SetBool(r + "_1", on);
        if (!on) continue;
        shown++;
        const Product& p = products[k];
        SetName(r + "prod", p.name);
        SetNum(r + "qty", 3, p.qty, false, true);
        SetMoney(r + "ask", 5, p.price);
        SetMoney(r + "cost", 5, p.cost);
    }
    SetChoice("newat", shown, 5);
    SetChoice("rsel", tab == 1 && sel < np ? sel - fr : -1, 4);
    SetBool("newsel_1", tab == 1 && sel >= np);
    // chats: five messages around the selection, newest first
    SetBool("mnone_1", chats.empty());
    int nc = (int)chats.size(), fc = tab == 2 && sel > 4 ? sel - 4 : 0;
    for (int i = 0; i < 5; ++i) {
        std::string m = "m" + std::to_string(i);
        int k = fc + i; bool on = k < nc;
        SetBool(m + "_1", on);
        if (!on) continue;
        const Chat& c = chats[k];
        SetChoice(m + "name", c.buyer, 10);
        SetChoice(m + "area", c.met ? c.area : 6 + c.area, 12);
        SetChoice(m + "verb", c.verb, 4);
        SetNum(m + "qty", 1, c.qty > 9 ? 9 : c.qty, false, false);
        SetName(m + "prod", c.item);
        SetChoice(m + "join", c.verb == 2 ? 1 : 0, 2);
        SetMoney(m + "amt", 6, c.amount);
    }
    SetChoice("msel", tab == 2 ? sel - fc : -1, 5);
    // stats
    SetChoice("pls", totalProfit >= 0 ? 0 : 1, 2);
    SetMoney("prof", 7, totalProfit);
    SetNum("deals", 5, sales, false, false);
    SetNum("units", 5, units, false, false);
    SetNum("rep", 3, rep, false, false);
    SetChoice("online", online ? 1 : 0, 2);
    SetBool("onsel_1", tab == 3 && sheet == 0 && sel == 0);
    SetBool("scsel_1", tab == 3 && sheet == 0 && sel == 1);
    SetChoice("bmsg", BuyerMsg(), 4);
    SetChoice("lvl", Level(), kLevels);
    SetChoice("nocap", Cap() < 0 ? 1 : 0, 2);
    SetMoney("capleft", 7, Cap() < 0 ? 0 : CapLeft());
    SetMoney("today", 7, todayEarned);
    // the open menu
    SetChoice("shsel", sheetOpen && !renameOpen ? sheetSel : -1, 5);
    if (sheet == 1 && sel < nb) {
        const Request& r = requests[sel];
        int cost = CostTotal(r);
        long long pr = (sheetSel == 1 ? counterValue : r.offer) - cost;
        SetChoice("shname", BuyerIdx(r.name), 10);
        SetName("shprod", r.item);
        SetNum("shqty", 1, r.qty, false, false);
        SetMoney("shoff", 6, r.offer);
        SetMoney("shask", 6, AskTotal(r));
        SetChoice("shpl", pr >= 0 ? 0 : 1, 2);
        SetMoney("shpla", 6, pr);
        SetMoney("shcnt", 6, counterValue);
    } else if (sheet == 2 && sel < np) {
        const Product& p = products[sel];
        int m = p.price - p.cost;
        SetName("shprod", p.name);
        SetMoney("shcost", 5, p.cost);
        SetChoice("shms", m >= 0 ? 0 : 1, 2);
        SetMoney("shmar", 5, m);
        SetChoice("shdem", Demand(p), 4);
        SetMoney("shask", 6, p.price);
        SetMoney("shrc", 6, (long long)SupplierCost(p.sup, p.name) * 5);
    } else if (sheet == 3) {  // the dealers
        SetChoice("dsel", editSup, kSupCount);
    } else if (sheet == 4) {  // one dealer's menu
        SetChoice("dlr", editSup, kSupCount);
        SetChoice("dq", QualityTier(kSuppliers[editSup].quality), 4);
        for (int i = 0; i < kItemsEach; ++i) {
            SetChoice("dpn" + std::to_string(i), editSup, kSupCount);
            SetMoney("dpc" + std::to_string(i), 4, ItemCost(editSup, i));
        }
        SetChoice("mfield", editField, 7);
        SetNum("eqty", 3, editQty, false, false);
        SetMoney("eprice", 5, editPrice);
        SetMoney("ebuy", 6, (long long)ItemCost(editSup, editItem) * editQty);
    }
}

// ------------------------------------------------------------------ input
enum Key { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_OK, K_BACK };
static Key Map(DWORD vk) {
    switch (vk) {
    case VK_GAMEPAD_DPAD_UP: case VK_UP: return K_UP;
    case VK_GAMEPAD_DPAD_DOWN: case VK_DOWN: return K_DOWN;
    case VK_GAMEPAD_DPAD_LEFT: case VK_LEFT: return K_LEFT;
    case VK_GAMEPAD_DPAD_RIGHT: case VK_RIGHT: return K_RIGHT;
    case VK_GAMEPAD_A: case VK_RETURN: return K_OK;
    case VK_GAMEPAD_B: case VK_ESCAPE: case VK_BACK: return K_BACK;
    }
    return K_NONE;
}
static void OpenPlug(bool phone = false) {
    open = true; inPhone = phone && g_bindOk; tab = 0; openedAt = GetTickCount(); sheetOpen = editorOpen = false; sel = 0;
    if (!fitted && !inPhone) { fitMode = true; fitPart = 0; }
}
static DWORD backOffAt = 0;  // a moment after Plug closes, the phone's Back goes off (SoundLounge shares this screen)
static void ClosePlug() { if (inPhone) backOffAt = GetTickCount() + 600; open = false; inPhone = false; sheetOpen = editorOpen = fitMode = false; }

static void HandleFit(Key k) {
    const float step = 0.0025f;
    float ar = Aspect();
    if (k == K_OK) { fitPart = 1 - fitPart; return; }
    if (k == K_BACK) { SaveFit(); fitMode = false; Toast("Saved. Plug opens right here now."); return; }
    if (fitPart == 0) {
        if (k == K_LEFT) fitDx -= step; else if (k == K_RIGHT) fitDx += step;
        else if (k == K_UP) fitDy -= step * ar; else if (k == K_DOWN) fitDy += step * ar;
    } else {
        if (k == K_LEFT) fitSx -= 0.01f; else if (k == K_RIGHT) fitSx += 0.01f;
        else if (k == K_UP) fitSy -= 0.01f; else if (k == K_DOWN) fitSy += 0.01f;
    }
    if (fitSx < 0.4f) fitSx = 0.4f; if (fitSx > 2.5f) fitSx = 2.5f;
    if (fitSy < 0.4f) fitSy = 0.4f; if (fitSy > 2.5f) fitSy = 2.5f;
    if (fitDx < -0.5f) fitDx = -0.5f; if (fitDx > 0.5f) fitDx = 0.5f;
    if (fitDy < -0.5f) fitDy = -0.5f; if (fitDy > 0.5f) fitDy = 0.5f;
}

static const char kLetters[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ";  // up/down cycles through these
static void SetNameChar(int at, char c) {
    while ((int)editName.size() <= at) editName += ' ';
    editName[at] = c;
    while (!editName.empty() && editName.back() == ' ') editName.pop_back();
}
static std::string Trimmed(std::string n) {
    while (!n.empty() && n.back() == ' ') n.pop_back();
    while (!n.empty() && n[0] == ' ') n.erase(0, 1);
    return n;
}
static void PickItem() {  // the dealer's product under the cursor: its name, today's price, a fair asking price
    editName = kCatalog[editSup][editItem].name;
    editCost = ItemCost(editSup, editItem);
    editPrice = RoundTo(kCatalog[editSup][editItem].base * (0.8f + 1.8f * kSuppliers[editSup].quality / 100.0f), 5);
}
static long long CheckedTotal(int* count = nullptr) {
    long long t = 0; int n = 0;
    for (int k = 0; k < 15; ++k) if (oqty[k] > 0) { t += (long long)ItemCost(k / 3, k % 3) * oqty[k]; n++; }
    if (count) *count = n;
    return t;
}
static void BuyChecked() {  // one order to Tyrone for everything checked, 5 of each, one pickup at the crib
    int n = 0; long long pay = CheckedTotal(&n);
    if (!n) { Toast("Check a product first (A on a tile)."); return; }
    if (!Pay(-pay)) { Toast("Not enough cash (" + Money(pay) + ")."); return; }
    int units = 0; std::string first;
    for (int k = 0; k < 15; ++k) if (oqty[k] > 0) {
        editSup = k / 3; editItem = k % 3; PickItem();
        Product* had = FindProduct(editName);
        int sell = had ? had->price : editPrice;
        int qn = oqty[k];
        int q = kSuppliers[editSup].quality;
        orders.push_back({ editName, qn, editCost, sell, editSup, q, StreetValue(q, kCatalog[editSup][editItem].base) });
        units += qn; if (first.empty()) first = editName;
        oqty[k] = 0;
    }
    AddLog("Ordered " + std::to_string(units) + " units from Tyrone", pay, false);
    TyroneOrdered(units, n == 1 ? first : "THE GOODS");
    Save();
    tab = 2; sel = 0;  // to the chat, where Tyrone answers
}
static void HandleEditor(Key k, DWORD vk) {
    nameEdit = false;
    if (editPage == 0) {  // the dealers: up/down, A opens one
        if (k == K_BACK) { editorOpen = false; return; }
        if (k == K_UP || k == K_LEFT) editSup = (editSup + kSupCount - 1) % kSupCount;
        else if (k == K_DOWN || k == K_RIGHT) editSup = (editSup + 1) % kSupCount;
        else if (k == K_OK) { editPage = 1; editField = 0; editItem = 0; PickItem(); }
        return;
    }
    // one dealer's menu: 0-2 the products, 3 quantity, 4 your price, 5 buy, 6 back
    if (k == K_BACK) { if (orderFromTab) editorOpen = false; else editPage = 0; return; }
    if (k == K_UP) { editField = (editField + 6) % 7; if (editField < 3) { editItem = editField; PickItem(); } }
    else if (k == K_DOWN) { editField = (editField + 1) % 7; if (editField < 3) { editItem = editField; PickItem(); } }
    else if (k == K_LEFT || k == K_RIGHT) {
        int d = k == K_LEFT ? -1 : 1;
        if (editField == 3) { editQty += d; if (editQty < 1) editQty = 1; if (editQty > 999) editQty = 999; }
        else if (editField == 4) { editPrice += d * PriceStep(editPrice + (d < 0 ? -1 : 0)); if (editPrice < 5) editPrice = 5; if (editPrice > 100000) editPrice = 100000; }
    } else if (k == K_OK) {
        if (editField < 3) { editItem = editField; PickItem(); editField = 3; }
        else if (editField < 5) editField++;
        else if (editField == 6) { if (orderFromTab) editorOpen = false; else editPage = 0; }
        else {
            int keepPrice = editPrice;
            PickItem(); editPrice = keepPrice;
            std::string n = editName;
            int q = kSuppliers[editSup].quality;
            long long pay = (long long)editCost * editQty;
            if (!Pay(-pay)) { Toast("Not enough cash (" + Money(pay) + ")."); Notify("Plug: not enough cash for that (" + Money(pay) + ")."); return; }
            orders.push_back({ n, editQty, editCost, editPrice, editSup, q, StreetValue(q, kCatalog[editSup][editItem].base) });  // at Tyrone's till picked up
            AddLog("Ordered " + std::to_string(editQty) + "x " + n + " from Tyrone", pay, false);
            TyroneOrdered(editQty, n);
            editorOpen = false; Save();
            if (orderFromTab) { tab = 2; sel = 0; }  // to the chat, where Tyrone answers
        }
    }

}

static void HandleRename(Key k) {  // up/down: the letter under the cursor; left/right: the cursor; A saves, B cancels
    while ((int)renameBuf.size() < 10) renameBuf += ' ';
    if (k == K_BACK) { renameOpen = false; return; }
    if (k == K_LEFT) renameCur = (renameCur + 9) % 10;
    else if (k == K_RIGHT) renameCur = (renameCur + 1) % 10;
    else if (k == K_UP || k == K_DOWN) {
        const char* at = strchr(kLetters, renameBuf[renameCur]); int i = at ? (int)(at - kLetters) : 0, n = (int)strlen(kLetters);
        i = (i + (k == K_UP ? 1 : n - 1)) % n;
        renameBuf[renameCur] = kLetters[i];
    } else if (k == K_OK) {
        std::string n = Trimmed(renameBuf);
        renameOpen = false;
        if (n.empty() || sel >= (int)products.size()) return;
        if (FindProduct(n) && FindProduct(n) != &products[sel]) { Toast("You already have a " + n + "."); return; }
        std::string old = products[sel].name;
        for (auto& o : orders) if (o.name == old) o.name = n;  // an order on its way keeps going to this product
        products[sel].name = n;
        Toast(old + " is now " + n + ".");
        Save();
    }
}
static void HandleSheet(Key k) {
    if (renameOpen) { HandleRename(k); return; }
    auto opts = SheetOptions(); int n = (int)opts.size();
    if (!n) { sheetOpen = false; return; }
    if (k == K_UP) { sheetSel = (sheetSel + n - 1) % n; return; }
    if (k == K_DOWN) { sheetSel = (sheetSel + 1) % n; return; }
    if (k == K_BACK) { sheetOpen = false; return; }
    if (tab == 0) {
        Request& r = requests[sel];
        if ((k == K_LEFT || k == K_RIGHT) && sheetSel == 1) {
            int d = k == K_LEFT ? -1 : 1;
            counterValue += d * PriceStep(counterValue + (d < 0 ? -1 : 0));
            if (counterValue < 5) counterValue = 5;
            counterTouched = true;
            (void)r;
            return;
        }
        if (k == K_OK) {
            if (sheetSel == 0 && counterTouched && counterValue != r.offer) { counterTouched = false; Counter(sel); }  // a new price: they answer it
            else if (sheetSel == 0) { sheetOpen = false; CloseDeal(sel, r.offer); }
            else if (sheetSel == 1) { counterTouched = false; Counter(sel); }
            else if (sheetSel == 2) { sheetOpen = false; Decline(sel); }
            else sheetOpen = false;
        }
    } else if (tab == 1) {
        Product& p = products[sel];
        if ((k == K_LEFT || k == K_RIGHT) && sheetSel == 0) {
            int d = k == K_LEFT ? -1 : 1;
            p.price += d * PriceStep(p.price + (d < 0 ? -1 : 0));
            if (p.price < 5) p.price = 5; if (p.price > 100000) p.price = 100000;
            Save();
            return;
        }
        if (k == K_OK) {
            if (sheetSel == 1) Restock(p);
            else if (sheetSel == 2) { renameOpen = true; renameBuf = p.name.substr(0, 10); for (auto& ch : renameBuf) ch = (char)toupper((unsigned char)ch); renameCur = 0; }
            else if (sheetSel == 3) { Toast(p.name + " removed."); products.erase(products.begin() + sel); sheetOpen = false; Save(); }
            else if (sheetSel == 4 || sheetSel == 0) sheetOpen = false;
        }
    }
}

static void JumpToOrder() {
    if (open) return;
    Log("jump: opening the order from " + msgNow.from);
    OpenPlug(phoneUi); jumpUntil = 0;
    if (msgNow.from == "Tyrone") { tab = 2; sel = 2; if (!orders.empty()) CribWaypoint(); }  // his chat, "Pulling up" picked, and his location
    else {
        tab = 0; sel = 0;
        for (int i = (int)requests.size() - 1; i >= 0; --i) if (requests[i].name == msgNow.from) { sel = i; break; }
        if (sel < (int)requests.size() && requests[sel].name == msgNow.from) {
            const Request& r = requests[sel]; int ask = AskTotal(r);
            counterValue = ask > r.offer ? RoundTo((r.offer + ask) / 2.0, 5) : RoundTo(r.offer * 1.1, 5);
            sheetOpen = true; sheetSel = 0; counterTouched = false;
        }
    }
}
static void CancelMeet(int idx) {  // user drops an accepted deal from the Buyers tab
    if (idx < 0 || idx >= (int)meets.size()) return;
    Meet m = meets[idx];
    Toast("Cancelled the deal with " + m.name + ".");
    if (m.marker) vh.mapMarkerRemove(m.marker);
    Release(m);
    ReleasePed(meets[idx].ped);
    meets.erase(meets.begin() + idx);
    ShowObjective();
    if (sel > 0) sel--;
    Save();
}
static void HandleKey(DWORD vk) {

    if (vk == VK_F9) { wantBagScan = true; return; }
    if (vk == (DWORD)hotkey) { if (open && !inPhone) ClosePlug(); else if (!open) OpenPlug(false); return; }
    Key k = Map(vk);
    if (!open) {
        if (vk == VK_GAMEPAD_A || vk == 'E')  // the hand-over prompt's button, caught here too so one press is enough
            for (auto& m : meets) if (m.prompt && !m.handing && (m.rob == 0 || m.rob == 1)) m.go = true;
        bool a = k == K_OK && (vk == VK_GAMEPAD_A || vk == VK_RETURN);
        if (a && g_focused == kApp) OpenPlug(phoneUi);
        else if (a && jumpArmed && g_focused != 0) JumpToOrder();  // a buyer's text: straight to that buyer's order, ready to accept
        return;
    }
    if (k == K_BACK && (fitMode || editorOpen || sheetOpen || renameOpen)) backSwallow = true;
    if (fitMode) { if (k != K_NONE) HandleFit(k); return; }
    if (editorOpen) { HandleEditor(k, vk); return; }
    if (k == K_NONE) return;
    if (sheetOpen) { HandleSheet(k); return; }
    int count = tab == 0 ? (int)requests.size() + (int)meets.size() : tab == 1 ? (int)products.size() + 1 : tab == 2 ? 3 : tab == 4 ? kSupCount : inPhone ? 2 : 3;
    int pos = 0; for (int j = 0; j < 5; ++j) if (kTabOrder[j] == tab) pos = j;
    if (tab == 4 && sheetOpen == false) {  // the grid: left/right inside a row, the edges switch tabs
        if (k == K_LEFT && sel < 15 && sel % 3 > 0) { sel--; return; }
        if (k == K_RIGHT && sel < 15 && sel % 3 < 2) { sel++; return; }
        if (k == K_UP) { sel = sel == 15 ? 13 : sel >= 3 ? sel - 3 : 15; return; }
        if (k == K_DOWN) { sel = sel == 15 ? 1 : sel >= 12 ? 15 : sel + 3; return; }
        if (k == K_OK) { if (sel < 15) { static const int st[5] = {0,5,10,25,50}; int c = 0; for (int j = 0; j < 5; ++j) if (oqty[sel] == st[j]) c = j; oqty[sel] = st[(c + 1) % 5]; } else BuyChecked(); return; }
    }
    if (k == K_LEFT) { tab = kTabOrder[(pos + 4) % 5]; sel = 0; }
    else if (k == K_RIGHT) { tab = kTabOrder[(pos + 1) % 5]; sel = 0; }
    else if (k == K_UP && count) sel = (sel + count - 1) % count;
    else if (k == K_DOWN && count) sel = (sel + 1) % count;
    else if (k == K_BACK) ClosePlug();
    else if (k == K_OK) {
        if (tab == 0 && requests.empty() && meets.empty()) GoOnline(!online);
        else if (tab == 3 && sel == 0) GoOnline(!online);
        else if (tab == 3 && sel == 1) wantScooter = true;
        else if (tab == 0 && sel < (int)requests.size()) {
            const Request& r = requests[sel];
            int ask = AskTotal(r);
            counterValue = ask > r.offer ? RoundTo((r.offer + ask) / 2.0, 5) : RoundTo(r.offer * 1.1, 5);
            sheetOpen = true; sheetSel = 0; counterTouched = false;
        } else if (tab == 0 && sel < (int)requests.size() + (int)meets.size()) { CancelMeet(sel - (int)requests.size()); }
        else if (tab == 1 && sel < (int)products.size()) { sheetOpen = true; sheetSel = 0; }
        else if (tab == 1) { tab = 4; sel = 0; }  // + Order from Tyrone
        else if (tab == 2) SendQuick(sel);

        else if (tab == 3 && !inPhone) { fitMode = true; fitPart = 0; }
    }
}

static void OnKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDownBefore, BOOL isUpNow) {
    if (IsBackKey(key)) { if (isUpNow) { backDown = false; backUpAt = GetTickCount(); } else backDown = true; }
    if (isUpNow) return;
    Key k = Map(key);
    bool repeatable = open && (k == K_UP || k == K_DOWN || key == VK_BACK ||
                               ((k == K_LEFT || k == K_RIGHT) && (fitMode || sheetOpen || editorOpen)));
    if (wasDownBefore && !repeatable) return;  // held keys repeat only where it helps (scrolling, prices, fitting)
    if (!open && (key == VK_GAMEPAD_A || key == 'E' || key == VK_RETURN)) g_interactAt = GetTickCount();  // world pick-up press
    keyQueue.push_back(key);
}

// ------------------------------------------------------------------ phone focus (game threads, from the phone script's own peeks)
static void OnPeek(uint64_t, const uint64_t* args, int argc, const uint64_t* ret) {
    if (argc < 2 || !ret || !(ret[0] & 0xFF) || static_cast<uint32_t>(args[0]) != kCellphone) return;
    uint64_t cell[2];
    if (!vh.memRead || !vh.memRead(reinterpret_cast<const void*>(args[1]), cell, sizeof cell)) return;
    const uint32_t event = static_cast<uint32_t>(cell[0]), param = static_cast<uint32_t>(cell[1]);
    if (event == kItemFocused) g_focused = param;
    else if (event == kItemSelected && param == kTempExitScreen) g_focused = 0;
}


// ------------------------------------------------------------------ a buyer's text: a card in the bottom-right corner
static void Circle(float cx, float cy, float r, uint32_t c) {
    if (!vh.drawPoly) { vh.drawRect(cx - r / Aspect(), cy - r, 2 * r / Aspect(), 2 * r, c); return; }
    float pts[48];
    for (int k = 0; k < 24; ++k) { float a = (float)(k * 2 * M_PI / 24); pts[k * 2] = cx + cosf(a) * r / Aspect(); pts[k * 2 + 1] = cy + sinf(a) * r; }
    vh.drawPoly(pts, 24, c);
}
static std::string Fit(std::string t, float size, float w) {  // cut with "..." to fit W (window widths)
    if (!vh.getTextWidth || vh.getTextWidth(t.c_str(), size) <= w) return t;
    while (t.size() > 3 && vh.getTextWidth((t + "...").c_str(), size) > w) t.pop_back();
    return t + "...";
}
static void Wrap(const std::string& t, float size, float w, std::string& l1, std::string& l2) {
    l1 = t; l2.clear();
    if (!vh.getTextWidth || vh.getTextWidth(t.c_str(), size) <= w) return;
    size_t cut = 0;
    for (size_t i = 0; i < t.size(); ++i) if (t[i] == ' ' && vh.getTextWidth(t.substr(0, i).c_str(), size) <= w) cut = i;
    if (!cut) { l1 = Fit(t, size, w); return; }
    l1 = t.substr(0, cut); l2 = Fit(t.substr(cut + 1), size, w);
}
static const float kCardSeconds = 9.0f;
// ---- VISE (0.9.5+): Tyrone as a real Contacts row with his picture, and texts as the game's own message card
#include "vise/vise.h"
#include "vise/game_ui.hpp"
static vise_gameui_api_v1 gui{}; static bool guiOk = false; static uint64_t tyKey = 0; static uint32_t tyContact = 0;
static std::string vodkaDir;
static void ViseTick() {
    static DWORD nextTry = 0; static int tries = 0;
    DWORD now = GetTickCount();
    if (!guiOk) {
        if (tries >= 30 || now < nextTry) return;
        nextTry = now + 4000; tries++;
        HMODULE core = GetModuleHandleA("vise_core.dll");
        if (!core) return;
        auto get = reinterpret_cast<int(VISE_CALL*)(void*, uint32_t)>(GetProcAddress(core, "vise_core_get_gameui_api"));
        if (!get) return;
        vise_gameui_api_v1 t{}; t.size = sizeof t;
        if (!get(&t, sizeof t) || !t.ctx || !t.available) return;
        gui = t; guiOk = true;
        Log("vise: game UI table, size " + std::to_string(t.size));
    }
    if (!tyKey && gui.picture_load && gui.size > offsetof(vise_gameui_api_v1, picture_load)) {
        static int pt = 0;
        if (pt < 5 && now >= nextTry) {
            nextTry = now + 3000; pt++;
            std::string path = vodkaDir + "\\scripts\\plug_tyrone.png";
            uint64_t k = 0; vise_status_t st = gui.picture_load(gui.ctx, path.c_str(), "plug_tyrone", &k);
            Log("vise: Tyrone's picture " + std::to_string((int)st));
            if (st == VISE_OK && k) tyKey = k;
        }
    }
    if (!tyContact && gui.phone_contact_add && (tyKey || now > nextTry + 20000)) {
        static int ct = 0;
        if (ct < 5) {
            ct++;
            uint32_t id = 0; vise_status_t st = gui.phone_contact_add(gui.ctx, 0, "Tyrone", "Plug - text him in the Plug app", tyKey, &id);
            Log("vise: Tyrone's contact " + std::to_string((int)st) + " id " + std::to_string(id));
            if (st == VISE_OK && id) tyContact = id;
        }
    }
    if (tyContact && gui.phone_contact_poll) {
        uint32_t called = 0;
        if (gui.phone_contact_poll(gui.ctx, tyContact, &called) == VISE_OK && called)
            Toast("Text Tyrone from Plug: open Plug, then the Chat tab.");
    }
}
static bool NativeCard(const std::string& from, const std::string& text) {  // the game's own card, Tyrone's photo on his
    if (!nativeCardOn || !guiOk || !gui.notice_show) return false;
    std::string t = text.size() > 250 ? text.substr(0, 250) : text, f = from.size() > 60 ? from.substr(0, 60) : from;
    uint32_t id = 0;
    vise_status_t st = gui.notice_show(gui.ctx, VISE_GAMEUI_NOTICE_CARD, f.c_str(), t.c_str(), from == "Tyrone" ? tyKey : 0, 6.0f, nullptr, 0, &id);
    static int logged = 0; if (logged < 3) { logged++; Log("vise: message card " + std::to_string((int)st)); }
    return st == VISE_OK;
}
static bool msgNative = false;
// ---- the game's own phone "new message" sound (Phone_SoundSet_Default / notification), as VISE plays it
static int chimeBank = -1, chimeSound = -1; static DWORD chimeAt = 0;
static void ChimeCleanup() {
    if (chimeSound >= 0) { Call<void>(0x39C7B1995522E6E6ull, (uint64_t)(uint32_t)chimeSound, (uint64_t)0); Call<void>(0x06400395719392FDull, (uint64_t)(uint32_t)chimeSound); }
    if (chimeBank >= 0) Call<void>(0x8CEF1452C8BFAFA2ull, (uint64_t)(uint32_t)chimeBank);
    chimeSound = chimeBank = -1; chimeAt = 0;
}
static void PhoneChime() {
    if (!chimeOn || !vh.nativeExists || !vh.nativeExists(0x75974C32670BA685ull) || !vh.nativeExists(0x8EC3AB43B3C128B2ull)) { CashSound(); return; }
    ChimeCleanup();
    alignas(16) static uint64_t opt[12];
    memset(opt, 0, sizeof opt);
    const uint64_t cue = 0x175D347Aull;  // "notification"
    int bank = Call<int32_t>(0x75974C32670BA685ull, (uint64_t)0x028C8633u, (uint64_t)0);  // _AUDIO_SOUNDBANK_CREATE
    if (bank < 0) return;
    chimeBank = bank;
    if (!B(Call<uint32_t>(0xD98399CEB2DD4D4Bull, (uint64_t)(uint32_t)bank, cue))) { ChimeCleanup(); return; }
    int snd = Call<int32_t>(0xEA8BDD2E7DA931BAull, (uint64_t)(uint32_t)bank, cue, (uint64_t)(uintptr_t)(opt + 1));
    if (snd < 0) { ChimeCleanup(); return; }
    chimeSound = snd;
    Call<void>(0x7D02B81E75B54F63ull, (uint64_t)(uint32_t)snd);                               // prepare
    Call<void>(0x8EC3AB43B3C128B2ull, (uint64_t)(uint32_t)snd, (uint64_t)(uintptr_t)(opt + 1));  // play
    chimeAt = GetTickCount();
}
static void TickChime() { if (chimeAt && GetTickCount() - chimeAt > 3000) ChimeCleanup(); }

// ---- the text card, bottom right, laid out like the phone's own message notification
static int tyroneTex = -1;
static std::string texDir;
static void RRect(float x, float y, float w, float h, float r, uint32_t c) {  // rounded box in screen units; r in heights
    float rx = r / Aspect();
    vh.drawRect(x + rx, y, w - 2 * rx, h, c);
    vh.drawRect(x, y + r, rx, h - 2 * r, c);
    vh.drawRect(x + w - rx, y + r, rx, h - 2 * r, c);
    Circle(x + rx, y + r, r, c); Circle(x + w - rx, y + r, r, c); Circle(x + rx, y + h - r, r, c); Circle(x + w - rx, y + h - r, r, c);
}
static void TextF(const std::string& t, float x, float y, float size, uint32_t c, int align, int font) {
    if (vh.drawTextFont) vh.drawTextFont(t.c_str(), x, y, size, c, align, font); else vh.drawText(t.c_str(), x, y, size, c, align);
}
static void TickMessageCard(bool phoneOpen) {
    DWORD now = GetTickCount();
    TickChime();
    if (now >= msgUntil && !msgQueue.empty() && !phoneOpen) {
        msgNow = msgQueue.front(); msgQueue.erase(msgQueue.begin());
        msgShownAt = now; msgUntil = now + (DWORD)(kCardSeconds * 1000);
        jumpUntil = msgUntil + 4000;  // a little longer than the card: time to pull the phone out
        PhoneChime();
        msgNative = NativeCard(msgNow.from, msgNow.text);
        if (msgNative) msgUntil = now + 6000;
    }
    if (now >= msgUntil || phoneOpen) { if (phoneOpen) msgUntil = now < msgUntil ? now : msgUntil; return; }
    if (msgNative) return;  // the game draws it
    float t = (now - msgShownAt) / 1000.0f, left = (msgUntil - now) / 1000.0f;
    float slide = t < 0.25f ? 1 - t / 0.25f : left < 0.25f ? 1 - left / 0.25f : 0;
    slide = slide * slide;
    const float S = 0.78f;  // smaller than before, and up off the bottom (the hand-over prompts sit down there)
    const float w = 0.20f, h = 0.072f;
    float x = 0.985f - w + slide * (w + 0.03f), y = 0.70f - h;
    RRect(x - 0.002f, y - 0.003f, w + 0.004f, h + 0.006f, 0.016f, 0x00000050);  // soft shadow
    RRect(x, y, w, h, 0.014f, 0x1C1D26EC);                                        // the card
    // the sender: Tyrone's photo, else a circle with the first letter
    bool ty = msgNow.from == "Tyrone";
    float ar = 0.021f * S * 1.2f, ax = x + 0.010f + ar / Aspect(), ay = y + h / 2;
    if (ty && tyroneTex < 0 && vh.createTexture && !texDir.empty()) { tyroneTex = vh.createTexture((texDir + "\\plug_tyrone.png").c_str()); if (tyroneTex < 0) tyroneTex = -2; }
    if (ty && tyroneTex >= 0 && vh.drawImage) vh.drawImage(tyroneTex, ax - ar / Aspect(), ay - ar, 2 * ar / Aspect(), 2 * ar, 1.0f);
    else {
        static const uint32_t pal[] = { 0xF923A6FF, 0x5DD5F0FF, 0xFFD464FF, 0x3DDC84FF, 0x9B6BF2FF, 0xFF7A45FF };
        uint32_t hsh = 0; for (char ch : msgNow.from) hsh = hsh * 31 + (unsigned char)ch;
        Circle(ax, ay, ar, pal[hsh % 6]);
        std::string ini(1, msgNow.from.empty() ? '?' : msgNow.from[0]);
        TextF(ini, ax, ay - 0.013f, 0.022f, 0x15151CFF, 1, 2);
    }
    float tx = x + 0.020f + 2 * ar / Aspect(), tw = x + w - 0.010f - tx;
    TextF(msgNow.from, tx, y + 0.008f, 0.017f, 0xFFFFFFFF, 0, 3);
    std::string l1, l2; Wrap(msgNow.text, 0.0145f, tw, l1, l2);
    vh.drawText(l1.c_str(), tx, y + 0.029f, 0.0145f, 0xD9DBE3FF, 0);
    if (!l2.empty()) vh.drawText(l2.c_str(), tx, y + 0.046f, 0.0145f, 0xD9DBE3FF, 0);
}

// ------------------------------------------------------------------ main
static void ScriptMain() {
    srand((unsigned)time(nullptr) ^ GetCurrentThreadId());
    bool tile = false;
    if (vh.phoneAppAdd && vh.nativeWatch && vh.memRead) {
        bool watched = vh.nativeWatch(kPeek, &OnPeek) != 0;
        tile = watched && vh.phoneAppAdd(kApp, phoneUi ? kIconPlug : kIconDefault);
    }
    if (!tile) Notify("Plug: no phone tile with this ViceHook (needs 0.14). F6 opens Plug.");
    else Log("tile added to the phone");
    if (!vh.moneyAdd || !vh.moneyGet || vh.moneyGet(VH_MONEY_WALLET) < 0) Log("the wallet can't be read: Plug keeps its own cash");
    g_bindOk = phoneUi && BindInit();
    if (g_bindOk) {
        Publish(); SetBool("focus", false);
        SetBool("nojump", true);  // made on, before the phone first opens: the home screen's own select works as always
    }  // every value exists before the screen first opens
    Log(g_bindOk ? "in-phone screen: values published under ScriptDatastoreRoot.plugdealerapp" : "in-phone screen off (phone_ui=0 or no UI data natives)");
    g_meetOk = MeetInit();
    g_animOk = g_meetOk && AnimInit();
    Log(g_animOk ? "hand-over animation on" : "hand-over animation off (natives missing)");
    Log(g_meetOk ? "meet-ups on" : "meet-ups off: deals pay at once");
    if (vh.nativeExists) {
        struct { const char* n; uint64_t h; } np[] = {
            { "GET_SAFE_COORD_FOR_PED 0xB61C8E878A4199CA", 0xB61C8E878A4199CAull },
            { "GET_VEHICLE_NODE_PROPERTIES 0x0568566ACBB5DEDC", 0x0568566ACBB5DEDCull },
            { "IS_POINT_ON_ROAD 0x125BB4D8C0CB7E17", 0x125BB4D8C0CB7E17ull },
            { "GET_CLOSEST_VEHICLE_NODE_WITH_HEADING 0xFF071FB798B803B0", 0xFF071FB798B803B0ull },
            { "GET_NTH_CLOSEST_VEHICLE_NODE_FAVOUR_DIRECTION 0x45905BE8654AE067", 0x45905BE8654AE067ull },
            { "GET_CLOSEST_MAJOR_VEHICLE_NODE 0x2EABE3B06F58C1BE", 0x2EABE3B06F58C1BEull },
            { "node-native-in-use 0x34DBCCABDC3002B3", 0x34DBCCABDC3002B3ull },
            { "GET_INTERIOR_FROM_ENTITY 0x2107BA504071A6BB", 0x2107BA504071A6BBull },
            { "CLEAR_PED_TASKS_IMMEDIATELY 0xAA5DC05579D60BD9", 0xAA5DC05579D60BD9ull },
            { "CLEAR_PED_TASKS 0xE1EF3C1216AFF2CD", 0xE1EF3C1216AFF2CDull },
            { "IS_PED_USING_ANY_SCENARIO 0x57AB4A3080F85143", 0x57AB4A3080F85143ull },
        };
        for (auto& p : np) Log(std::string("native probe: ") + (vh.nativeExists(p.h) ? "YES " : "no  ") + p.n);
    }
    vh.keyboardHandlerRegister(OnKey);
    ScheduleBuyer();
    bool wasFocused = false;
    DWORD focusHintAt = 0;
    for (;;) {
        // keys
        std::vector<DWORD> keys; keys.swap(keyQueue);
        for (DWORD k : keys) HandleKey(k);

        // our tile has focus on the phone: say what it is (the game shows no name for it)
        bool focused = g_focused == kApp;
        if (focused && !wasFocused && !open && GetTickCount() - focusHintAt > 4000) {
            focusHintAt = GetTickCount();
            if (vh.hudNotice) vh.hudNotice(4 /*VH_NOTICE_TIP*/, ("Plug - press " + Btn('A') + " to open").c_str(), 3.0f);
        }
        if (!focused && wasFocused && open && g_focused == 0) ClosePlug();  // the phone was put away
        if (open && inPhone && g_focused == 0 && GetTickCount() - openedAt > 1500) ClosePlug();
        // a buyer's text is up (or was just now): the phone's home screen opens Plug on A instead of the focused app
        bool phoneOpen = g_focused != 0;
        bool wantJump = g_bindOk && !open && GetTickCount() < jumpUntil;
        static DWORD phoneOpenedAt = 0; static bool wasPhoneOpen = false;
        if (phoneOpen && !wasPhoneOpen) phoneOpenedAt = GetTickCount();
        wasPhoneOpen = phoneOpen;
        if (wantJump && phoneOpen && !jumpArmed && GetTickCount() - phoneOpenedAt > 350) {
            jumpArmed = true;
            SetBool("nojump", false);
            jumpArmedAt = GetTickCount();
            if (autoOpen) autoEnterAt = GetTickCount() + 450;
            Log("jump: phone opened on a text from " + msgNow.from);
            if (vh.hudNotice) vh.hudNotice(4 /*VH_NOTICE_TIP*/, ("Plug - press " + Btn('A') + " to read " + msgNow.from + "'s text").c_str(), 4.0f);
        }
        if (autoEnterAt && GetTickCount() >= autoEnterAt) {  // the phone's Accept, as if you pressed it: opens Plug on the order
            autoEnterAt = 0;
            bool viaVise = false;
            if (guiOk && gui.size > offsetof(vise_gameui_api_v1, phone_open_app) && gui.phone_open_app && gui.phone_home_apps && jumpArmed && phoneOpen && !open) {
                static vise_gameui_phone_home_v1 home; memset(&home, 0, sizeof home);
                vise_status_t hs = gui.phone_home_apps(gui.ctx, &home);
                uint32_t pid = 0;
                if (hs == VISE_OK) for (uint32_t k = 0; k < home.count && k < VISE_GAMEUI_PHONE_HOME_MAX; ++k) if (_stricmp(home.apps[k].display_name, "Plug") == 0) pid = home.apps[k].id;
                vise_status_t os = pid ? gui.phone_open_app(gui.ctx, pid, nullptr) : VISE_ERR_NOT_FOUND;
                Log("jump: vise home " + std::to_string((int)hs) + " apps " + std::to_string(home.count) + " plug id " + std::to_string(pid) + " open " + std::to_string((int)os));
                viaVise = os == VISE_OK;
                if (viaVise) JumpToOrder();
            }
            Log(std::string("jump: armed ") + (jumpArmed ? "1" : "0") + " phone " + (phoneOpen ? "1" : "0") + " focus " + std::to_string(g_focused));
            if (!viaVise && jumpArmed && phoneOpen && !open) {
                INPUT in[2] = {};  // Enter as a scan code too: the game reads keys by scan code
                in[0].type = in[1].type = INPUT_KEYBOARD;
                in[0].ki.wVk = in[1].ki.wVk = VK_RETURN; in[0].ki.wScan = in[1].ki.wScan = 0x1C;
                in[0].ki.dwFlags = KEYEVENTF_SCANCODE; in[1].ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
                UINT sent = SendInput(2, in, sizeof(INPUT));
                Log("jump: sent Enter (" + std::to_string(sent) + ")");
            }
        }
        // keep the phone's Accept pointed at Plug a moment after Plug opens itself: the game reads the key a frame or two later
        if (jumpArmed && (!phoneOpen || (!wantJump && GetTickCount() - jumpArmedAt > 2000))) { jumpArmed = false; SetBool("nojump", true); }
        ViseTick();
        TickMessageCard(phoneOpen || open);
        wasFocused = focused;

        // buyers
        if (GetTickCount() >= nextBuyerAt) {  // once a second: is a buyer due?
            ScheduleBuyer();
            long long gm; int day;
            bool clock = GameClock(gm, day);
            if (!clock) { day = (int)(GetTickCount() / (48u * 60u * 1000u)); gm = GetTickCount() / 2000; }  // 48 real minutes a day
            if (day != curDay) {
                bool fresh = curDay >= 0; curDay = day; todayCount = 0; lastBuyerGameMin = -1;
                if (fresh && todayEarned > 0) { todayEarned = 0; AppNotify("PLUG", "New day. Your daily cap is back: " + CapText() + "."); }
                todayEarned = 0; Save();
            }
            if (lastBuyerGameMin < 0 || gm < lastBuyerGameMin) { lastBuyerGameMin = gm; if (!nextGapGameMin) NewGap(); }
            bool due = gm - lastBuyerGameMin >= nextGapGameMin && GetTickCount() - lastBuyerTick >= (DWORD)minGapSec * 1000u;
            if (online) {
                DWORD now = GetTickCount();
                for (size_t q = requests.size(); q-- > 0;) {  // nobody waits forever: 7-10 in-game hours and they move on
                    Request& rq = requests[q];
                    if (rq.atMin < 0 || gm < rq.atMin) { rq.atMin = gm; continue; }  // clock went back (a load): start over
                    if (gm - rq.atMin > rq.patience) {
                        Message(rq.name, "Nvm, I found somebody else.");
                        requests.erase(requests.begin() + q);
                        if (sel >= (int)requests.size() && sel > 0) sel--;
                    }
                }
                if (!HasStock()) { online = false; AppNotify("PLUG", "You're out of product. Gone offline."); Save(); }
                else if (Cap() >= 0 && CapLeft() <= 0) { online = false; AppNotify("PLUG", "Daily cap hit: " + CapText() + ". You're offline till tomorrow."); Save(); }
                else if (now >= nextOnlineAt) {  // 3-5 buyers a minute
                    nextOnlineAt = now + 12000u + (DWORD)Rnd(8000);
                    size_t before = requests.size();
                    MakeRequest();
                    if (requests.size() > before) { todayCount++; Save(); }
                }
            }
        }

        static DWORD meetTick = 0;
        if (g_meetOk) TickMeets();
        TickScooter();
        TickTyrone();
        if (wantPackTest) { wantPackTest = false; PackTest(); }
        if (wantBagScan) { wantBagScan = false; BagScan(); }
        TickPickup();
        TickCribGuard();
        TickDrop();
        if (backOffAt && GetTickCount() >= backOffAt) { backOffAt = 0; if (!open) SetBool("allowback", true); }
        if (g_bindOk) {
            SetBool("focus", focused || jumpArmed);  // the home screen's name pill and Accept hotkey for the tile
            SetBool("on", open && inPhone);  // Plug's screen shows only while Plug is open: the game's own apps share it
            if (open && inPhone) Publish();
        }
        if (open && !inPhone) {
            if (vh.blockGameInput) vh.blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV | VH_BLOCK_MOUSE);
            Draw();
        }
        vh.scriptWait(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        // Only the copy ViceHook loads runs (LarpCity loads .asi files from mods too, before ViceHook is up).
        // The full ViceHook beside Plug first: VISE puts a smaller ViceHook.dll (its bridge) in the game's folder too.
        HMODULE hook = nullptr;
        {
            wchar_t me[MAX_PATH]; GetModuleFileNameW(module, me, MAX_PATH);
            std::wstring d = me; d = d.substr(0, d.find_last_of(L"\\/")) + L"\\ViceHook.dll";
            hook = GetModuleHandleW(d.c_str());
            if (hook && !GetProcAddress(hook, "phoneAppAdd")) hook = nullptr;
        }
        if (!hook) hook = GetModuleHandleW(L"ViceHook.dll");
        if (!hook || !LoadVh(hook)) return TRUE;
        char name[64]; snprintf(name, sizeof name, "Local\\PlugAsi_%lu", GetCurrentProcessId());
        g_mutex = CreateMutexA(nullptr, FALSE, name);
        if (!g_mutex || GetLastError() == ERROR_ALREADY_EXISTS) { if (g_mutex) CloseHandle(g_mutex); g_mutex = nullptr; return TRUE; }
        g_module = module;
        char path[MAX_PATH]; GetModuleFileNameA(module, path, MAX_PATH);
        std::string dir = path; dir = dir.substr(0, dir.find_last_of("\\/"));
        savePath = dir + "\\plug_phone_save.txt";
        iniPath = dir + "\\plug_phone.ini";
        texDir = dir;
        vodkaDir = dir.substr(0, dir.find_last_of("\\/"));
        cashWav = dir + "\\plug_cash.wav";
        linesDir = dir + "\\plug_lines";  // the game clips (plug_voices) are no longer used
        ReadConfig();
        Load();
        vh.scriptRegister(module, ScriptMain);
    } else if (reason == DLL_PROCESS_DETACH && g_module) {
        for (auto& m : meets) { Product* p = FindProduct(m.item); if (p) p->qty += m.qty; }
        meets.clear();
        Save();
        if (vh.keyboardHandlerUnregister) vh.keyboardHandlerUnregister(OnKey);
        if (vh.phoneAppRemove) vh.phoneAppRemove(kApp);
        if (vh.scriptUnregister) vh.scriptUnregister(module);
        if (g_mutex) CloseHandle(g_mutex);
    }
    return TRUE;
}
