#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/stat.h>

// Dynamic PS5 libScePad & Kernel linking (zero static .so link errors)
extern int sceKernelLoadStartModule(const char* path, size_t args, const void* argp, uint32_t flags, void* opt, int* res);
extern int sceKernelDlsym(int handle, const char* symbol, void** addr);

typedef int (*scePadInit_t)(void);
typedef int (*scePadOpen_t)(int userId, int type, int index, const void* param);
typedef int (*scePadReadState_t)(int handle, void* data);
typedef int (*sceUserServiceGetInitialUser_t)(int* userId);

#define PAD_L1 0x00000400
#define PAD_R1 0x00000800
#define PAD_UP 0x00000010
#define PAD_RIGHT 0x00000020
#define PAD_DOWN 0x00000040
#define PAD_LEFT 0x00000080

struct ScePadData {
    uint32_t buttons;
    uint8_t lx, ly, rx, ry;
    uint8_t l2, r2;
    uint8_t pad[64];
};

struct OrbisNotificationRequest {
    int type;
    int reqId;
    int priority;
    int msgId;
    int targetId;
    int userId;
    int unk1;
    int unk2;
    int appId;
    int errorNum;
    int unk3;
    unsigned char useIconImageUri;
    char message[1024];
    char iconUri[1024];
    char unk[1024];
};

static void Ps5Notify(const char* text) {
    struct OrbisNotificationRequest req;
    memset(&req, 0, sizeof(req));
    snprintf(req.message, sizeof(req.message), "%s", text);
    int fd = open("/dev/notification0", O_WRONLY);
    if (fd >= 0) {
        write(fd, &req, sizeof(req));
        close(fd);
    }
}

struct BusinessState {
    int clean_cash;
    int dirty_cash;
    int revenue;
    int expenses;
    int xp;
    int rank; // 1: Corner Runner -> 5: Cartel Boss
    int reputation; // 0..100
    int supplier_trust; // 0..100
    int heat; // 0..5 Police Attention
    int raw_units;
    int mixer_units;
    int packed_units;
    int quality; // 50..100%
    int dealers;
    int dealer_stock;
};

static struct BusinessState g_Biz = { 1500, 0, 0, 0, 0, 1, 15, 15, 0, 0, 0, 0, 65, 0, 0 };
static const char* SAVE_DIR = "/data/leonida_hustle";
static const char* SAVE_FILE = "/data/leonida_hustle/save.ini";
static const char* BAK_FILE = "/data/leonida_hustle/save.bak";

static const char* RankName(int r) {
    switch (r) {
        case 1: return "Corner Runner";
        case 2: return "Plug Associate";
        case 3: return "Neighborhood Operator";
        case 4: return "Neighborhood Kingpin";
        default: return "Cartel Boss";
    }
}

static int TierForRank(int r) {
    if (r <= 1) return 1;
    if (r <= 3) return 2;
    return 3;
}

static const char* FactionName(int tier) {
    if (tier == 1) return "Vice Side Street Gang";
    if (tier == 2) return "Port Gellhorn Crew";
    return "Vice City Cuban Cartel";
}

static const char* ProductName(int tier) {
    if (tier == 1) return "Street Flower & Mixes";
    if (tier == 2) return "Pressed Tabs & Crystal";
    return "Pure Export Bricks";
}

static int UnitCost(int tier) {
    int base = (tier == 1) ? 40 : ((tier == 2) ? 95 : 210);
    int disc = g_Biz.supplier_trust / 5;
    return (base - disc > 20) ? (base - disc) : 20;
}

static int UnitSellPrice(int tier) {
    int base = (tier == 1) ? 95 : ((tier == 2) ? 220 : 480);
    return base + (g_Biz.quality / 2) + (g_Biz.reputation / 3);
}

static void SaveBusiness(void) {
    mkdir(SAVE_DIR, 0777);
    FILE* old = fopen(SAVE_FILE, "r");
    if (old) {
        char buf[1024];
        size_t n = fread(buf, 1, sizeof(buf), old);
        fclose(old);
        FILE* bak = fopen(BAK_FILE, "w");
        if (bak) { fwrite(buf, 1, n, bak); fclose(bak); }
    }
    FILE* f = fopen(SAVE_FILE, "w");
    if (!f) return;
    fprintf(f,
        "clean_cash=%d\ndirty_cash=%d\nrevenue=%d\nexpenses=%d\nxp=%d\nrank=%d\n"
        "reputation=%d\nsupplier_trust=%d\nheat=%d\nraw_units=%d\nmixer_units=%d\n"
        "packed_units=%d\nquality=%d\ndealers=%d\ndealer_stock=%d\n",
        g_Biz.clean_cash, g_Biz.dirty_cash, g_Biz.revenue, g_Biz.expenses, g_Biz.xp, g_Biz.rank,
        g_Biz.reputation, g_Biz.supplier_trust, g_Biz.heat, g_Biz.raw_units, g_Biz.mixer_units,
        g_Biz.packed_units, g_Biz.quality, g_Biz.dealers, g_Biz.dealer_stock);
    fclose(f);
}

static void LoadBusiness(void) {
    FILE* f = fopen(SAVE_FILE, "r");
    if (!f) f = fopen(BAK_FILE, "r");
    if (!f) { SaveBusiness(); return; }
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        sscanf(line, "clean_cash=%d", &g_Biz.clean_cash);
        sscanf(line, "dirty_cash=%d", &g_Biz.dirty_cash);
        sscanf(line, "revenue=%d", &g_Biz.revenue);
        sscanf(line, "expenses=%d", &g_Biz.expenses);
        sscanf(line, "xp=%d", &g_Biz.xp);
        sscanf(line, "rank=%d", &g_Biz.rank);
        sscanf(line, "reputation=%d", &g_Biz.reputation);
        sscanf(line, "supplier_trust=%d", &g_Biz.supplier_trust);
        sscanf(line, "heat=%d", &g_Biz.heat);
        sscanf(line, "raw_units=%d", &g_Biz.raw_units);
        sscanf(line, "mixer_units=%d", &g_Biz.mixer_units);
        sscanf(line, "packed_units=%d", &g_Biz.packed_units);
        sscanf(line, "quality=%d", &g_Biz.quality);
        sscanf(line, "dealers=%d", &g_Biz.dealers);
        sscanf(line, "dealer_stock=%d", &g_Biz.dealer_stock);
    }
    fclose(f);
}

static void AddXP(int amt) {
    g_Biz.xp += amt;
    int thresholds[6] = { 0, 0, 150, 500, 1200, 2500 };
    for (int r = 5; r >= 1; r--) {
        if (g_Biz.xp >= thresholds[r]) {
            if (r > g_Biz.rank) {
                g_Biz.rank = r;
                int t = TierForRank(r);
                char msg[256];
                snprintf(msg, sizeof(msg),
                    "RANK UP: %s!\nUnlocked %s (%s)",
                    RankName(r), FactionName(t), ProductName(t));
                Ps5Notify(msg);
            }
            break;
        }
    }
}

static void ShowTabBanner(int tab) {
    int tier = TierForRank(g_Biz.rank);
    char msg[256];
    if (tab == 0) {
        int units = 10 + (g_Biz.rank * 4);
        int cost = units * UnitCost(tier);
        snprintf(msg, sizeof(msg),
            "[1/5] SUPPLIER: %s\nL1+R1+Right: Buy %d %s ($%d Clean)",
            FactionName(tier), units, ProductName(tier), cost);
    } else if (tab == 1) {
        snprintf(msg, sizeof(msg),
            "[2/5] COOK & MIX LAB (Raw: %d | Qual: %d%%)\nL1+R1+Right: Mix & Pack Batch",
            g_Biz.raw_units, g_Biz.quality);
    } else if (tab == 2) {
        snprintf(msg, sizeof(msg),
            "[3/5] STREET ORDERS (Packed: %d | Heat: %d/5)\nL1+R1+Right: Run Street Deal / Encounter",
            g_Biz.packed_units, g_Biz.heat);
    } else if (tab == 3) {
        snprintf(msg, sizeof(msg),
            "[4/5] DEALERS (%d Active | Stock: %d)\nL1+R1+Right: Hire ($500) | Left: Give 5 Packs",
            g_Biz.dealers, g_Biz.dealer_stock);
    } else {
        snprintf(msg, sizeof(msg),
            "[5/5] TRAP HOUSE SAFE (Dirty: $%d)\nL1+R1+Right: Launder Cash (85%% Clean)",
            g_Biz.dirty_cash);
    }
    Ps5Notify(msg);
}

static void ExecuteTabAction(int tab) {
    int tier = TierForRank(g_Biz.rank);
    char msg[256];

    if (tab == 0) {
        // Order from Faction Supplier (with delayed/shorted event chance when trust is low)
        int units = 10 + (g_Biz.rank * 4);
        int cost = units * UnitCost(tier);
        if (g_Biz.clean_cash < cost) {
            snprintf(msg, sizeof(msg), "Need $%d Clean Cash for %s. Launder dirty cash first!", cost, FactionName(tier));
            Ps5Notify(msg);
            return;
        }
        int roll = rand() % 100;
        if (g_Biz.supplier_trust < 30 && roll < 15) {
            units -= 3;
            snprintf(msg, sizeof(msg), "%s shorted the drop (-3 units)! Got %d raw units for $%d.", FactionName(tier), units, cost);
        } else {
            snprintf(msg, sizeof(msg), "%s Drop Complete: +%d raw units & mixers (-$%d Clean).", FactionName(tier), units, cost);
        }
        g_Biz.clean_cash -= cost;
        g_Biz.expenses += cost;
        g_Biz.raw_units += units;
        g_Biz.mixer_units += (units / 2);
        if (g_Biz.supplier_trust < 100) g_Biz.supplier_trust += 4;
        AddXP(35);
        SaveBusiness();
        Ps5Notify(msg);

    } else if (tab == 1) {
        // Interactive Mix & Pack Batch
        if (g_Biz.raw_units < 2) {
            Ps5Notify("Need at least 2 raw units to cook & pack. Order from your Plug first!");
            return;
        }
        int batch = (g_Biz.raw_units < 5) ? g_Biz.raw_units : 5;
        g_Biz.raw_units -= batch;
        if (g_Biz.mixer_units > 0) {
            g_Biz.mixer_units -= 1;
            if (g_Biz.quality < 100) g_Biz.quality += 2;
        }
        g_Biz.packed_units += batch;
        AddXP(batch * 10);
        SaveBusiness();
        snprintf(msg, sizeof(msg), "Cook & Lab: Mixed & packed %d units!\nQuality: %d%% | Packed Ready: %d", batch, g_Biz.quality, g_Biz.packed_units);
        Ps5Notify(msg);

    } else if (tab == 2) {
        // Street Customer Order + Dynamic Encounters (Stick-Ups, Dirty Cops, Rival Interference)
        if (g_Biz.packed_units <= 0) {
            Ps5Notify("No packed product ready! Mix & pack at your Lab first.");
            return;
        }
        int units = 1 + (rand() % (g_Biz.rank + 1));
        if (units > g_Biz.packed_units) units = g_Biz.packed_units;
        int cash = units * UnitSellPrice(tier);
        int roll = rand() % 100;

        if (g_Biz.heat >= 3 && roll < 25) {
            int hush = (g_Biz.dirty_cash * 30) / 100;
            g_Biz.dirty_cash -= hush;
            g_Biz.expenses += hush;
            g_Biz.heat = 0;
            SaveBusiness();
            snprintf(msg, sizeof(msg), "DIRTY COP SHAKEDOWN! Paid $%d hush cut. Police Attention cleared to 0/5.", hush);
            Ps5Notify(msg);
        } else if (roll < 18) {
            int lost = (g_Biz.packed_units > 0) ? 1 : 0;
            g_Biz.packed_units -= lost;
            if (g_Biz.heat < 5) g_Biz.heat += 1;
            AddXP(65);
            SaveBusiness();
            Ps5Notify("RIVAL STICK-UP SURVIVED! Fought off ambush (+65 XP, -1 pack).");
        } else {
            g_Biz.packed_units -= units;
            g_Biz.dirty_cash += cash;
            g_Biz.revenue += cash;
            if (g_Biz.reputation < 100) g_Biz.reputation += 2;
            if (g_Biz.heat < 5) g_Biz.heat += 1;
            AddXP(units * 22);
            SaveBusiness();
            snprintf(msg, sizeof(msg), "Street Deal Complete: Sold %dx %s for +$%d Dirty Cash!\nHeat: %d/5 | Rep: %d%%",
                units, ProductName(tier), cash, g_Biz.heat, g_Biz.reputation);
            Ps5Notify(msg);
        }

    } else if (tab == 3) {
        // Hire Street Dealer
        if (g_Biz.clean_cash < 500) {
            Ps5Notify("Need $500 Clean Cash to recruit a Street Dealer.");
            return;
        }
        g_Biz.clean_cash -= 500;
        g_Biz.expenses += 500;
        g_Biz.dealers += 1;
        SaveBusiness();
        snprintf(msg, sizeof(msg), "Recruited Street Dealer #%d!\nPress L1+R1+Left to supply them 5 packs.", g_Biz.dealers);
        Ps5Notify(msg);

    } else {
        // Launder Dirty Cash at Trap House Front
        if (g_Biz.dirty_cash <= 0) {
            Ps5Notify("No Dirty Cash to launder right now.");
            return;
        }
        int clean = (g_Biz.dirty_cash * 85) / 100;
        g_Biz.dirty_cash = 0;
        g_Biz.clean_cash += clean;
        SaveBusiness();
        snprintf(msg, sizeof(msg), "Trap House Front: Laundered +$%d Clean Cash!\nTotal Clean Balance: $%d", clean, g_Biz.clean_cash);
        Ps5Notify(msg);
    }
}

int main(void) {
    srand((unsigned int)time(NULL));
    LoadBusiness();

    // Dynamically resolve PS5 libScePad & libSceUserService
    int pad_mod = sceKernelLoadStartModule("/system/common/lib/libScePad.sprx", 0, NULL, 0, NULL, NULL);
    int usr_mod = sceKernelLoadStartModule("/system/common/lib/libSceUserService.sprx", 0, NULL, 0, NULL, NULL);

    scePadInit_t fnPadInit = NULL;
    scePadOpen_t fnPadOpen = NULL;
    scePadReadState_t fnPadReadState = NULL;
    sceUserServiceGetInitialUser_t fnGetUser = NULL;

    if (pad_mod >= 0) {
        sceKernelDlsym(pad_mod, "scePadInit", (void**)&fnPadInit);
        sceKernelDlsym(pad_mod, "scePadOpen", (void**)&fnPadOpen);
        sceKernelDlsym(pad_mod, "scePadReadState", (void**)&fnPadReadState);
    }
    if (usr_mod >= 0) {
        sceKernelDlsym(usr_mod, "sceUserServiceGetInitialUser", (void**)&fnGetUser);
    }

    int userId = 0;
    if (fnGetUser) fnGetUser(&userId);
    if (fnPadInit) fnPadInit();
    int padHandle = (fnPadOpen) ? fnPadOpen(userId, 0, 0, NULL) : -1;

    char banner[256];
    snprintf(banner, sizeof(banner),
        "Leonida Hustle Stage 1 Online! (Pad: %s)\nHold L1+R1 + D-Pad Up/Right/Left/Down",
        (padHandle >= 0) ? "Ready" : "Active");
    Ps5Notify(banner);

    int tab = 0;
    uint32_t prev_buttons = 0;
    int tick = 0;

    while (true) {
        usleep(50000); // 50ms responsive DualSense poll
        tick++;

        if (fnPadReadState && padHandle >= 0) {
            struct ScePadData pdata;
            memset(&pdata, 0, sizeof(pdata));
            if (fnPadReadState(padHandle, &pdata) == 0) {
                uint32_t b = pdata.buttons;
                uint32_t just = b & ~prev_buttons;
                prev_buttons = b;

                bool combo = ((b & PAD_L1) && (b & PAD_R1));
                if (combo && (just & PAD_UP)) {
                    tab = (tab + 1) % 5;
                    ShowTabBanner(tab);
                } else if (combo && (just & PAD_RIGHT)) {
                    ExecuteTabAction(tab);
                } else if (combo && (just & PAD_LEFT)) {
                    if (g_Biz.dealers <= 0) {
                        Ps5Notify("Hire a Street Dealer first (Tab 4).");
                    } else if (g_Biz.packed_units < 5) {
                        Ps5Notify("Need at least 5 packed units in inventory.");
                    } else {
                        g_Biz.packed_units -= 5;
                        g_Biz.dealer_stock += 5;
                        SaveBusiness();
                        char msg[192];
                        snprintf(msg, sizeof(msg), "Supplied 5 packs to Dealers (Dealer Stock: %d)", g_Biz.dealer_stock);
                        Ps5Notify(msg);
                    }
                } else if (combo && (just & PAD_DOWN)) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                        "%s (%d XP) | Heat %d/5\nClean: $%d | Dirty: $%d | Raw: %d | Packed: %d | Dealers: %d",
                        RankName(g_Biz.rank), g_Biz.xp, g_Biz.heat,
                        g_Biz.clean_cash, g_Biz.dirty_cash, g_Biz.raw_units, g_Biz.packed_units, g_Biz.dealers);
                    Ps5Notify(msg);
                }
            }
        }

        // Autonomous Street Dealer sales every 60 seconds
        if (tick % 1200 == 0 && g_Biz.dealers > 0 && g_Biz.dealer_stock > 0) {
            int sold = (g_Biz.dealers < g_Biz.dealer_stock) ? g_Biz.dealers : g_Biz.dealer_stock;
            int tier = TierForRank(g_Biz.rank);
            int net = (sold * UnitSellPrice(tier) * 80) / 100;
            g_Biz.dealer_stock -= sold;
            g_Biz.dirty_cash += net;
            g_Biz.revenue += net;
            AddXP(sold * 12);
            SaveBusiness();

            char msg[192];
            snprintf(msg, sizeof(msg), "Street Dealers moved %d packs (+$%d Dirty Cash)!", sold, net);
            Ps5Notify(msg);
        }
    }
    return 0;
}
