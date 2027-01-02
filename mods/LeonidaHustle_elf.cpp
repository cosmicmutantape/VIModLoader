#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PS5DBG_PORT 744
#define CMD_MAGIC 0xFFAABBCC
#define CMD_PROC_LIST 0xBDAA0001
#define CMD_PROC_READ 0xBDAA0002
#define CMD_PROC_MAPS 0xBDAA0004
#define SCEP_PAD_OFFSET 0x244D0ULL

#define PAD_L1 0x00000400
#define PAD_R1 0x00000800
#define PAD_UP 0x00000010
#define PAD_RIGHT 0x00000020
#define PAD_DOWN 0x00000040
#define PAD_LEFT 0x00000080

// ============================================================================
// Verified GTA VI (PPSA01547) Gang, Customer, Cop & Prop Hash Registry
// ============================================================================
// Tier 1 Street Crews
#define PED_CASHCITY_M 0x5E778C1DU
#define PED_CASHCITY_F 0x2C9929DAU
#define PED_GUARDIA_M 0xA791D798U
#define PED_GUARDIA_F 0x40369895U
#define PED_STREET_DEALER 0xADAAF88CU // 40 ready outfits

// Tier 2 Mid-Level Syndicates & Arms Brokers
#define PED_SAN4SAN_M 0x107E164BU
#define PED_SAN4SAN_F 0x0CC5BC74U
#define PED_SAN4SAN_COOK 0xEB7FB689U
#define PED_KOLTANDASSOC_M 0x3416F7E4U
#define PED_KOLTANDASSOC_GUARD 0xC265CCE6U
#define PED_FINALCHAPTER_M 0x323DC53AU
#define PED_KINGFISHERS_GUARD 0x1B96132FU

// Tier 3 Top Cartels, Mafia & Hostile Rivals
#define PED_POLILLANEGRA_M 0xABAD2052U
#define PED_POLILLANEGRA_F 0x3CB52698U
#define PED_COA_CARTEL 0x7132869AU // 20 ready outfits
#define PED_ITALIAN_MAFIA_1 0xD6784EE3U
#define PED_ITALIAN_MAFIA_2 0xE5BCED6CU
#define PED_M7_MARA_M 0x868E0684U
#define PED_M7_MARA_F 0xA1D4A9A7U

// Street Buyers & Law Enforcement
#define PED_BUYER_FIEND_F 0xE6A5102EU // 20 ready outfits
#define PED_BUYER_TWEAKER 0xD3034E43U
#define PED_BUYER_RURAL 0x224A9B68U
#define PED_BUYER_REDNECK 0xE821BBDCU
#define PED_BUYER_CASUAL 0x943AB6BAU
#define PED_BUYER_PHONY 0x31402F63U
#define PED_DIRTY_COP 0x2BF67FFCU // 20 ready outfits

// Drug, Lab Equipment & Cash Props
#define PROP_DRUG_LEAN 0xA3AC7F36U
#define PROP_DRUG_ECSTASY 0x657A11F1U
#define PROP_DRUG_ACID 0x803E8CF6U
#define PROP_DRUG_PHARMA 0xC118DEEFU
#define PROP_DRUG_METH 0xD80210E3U
#define PROP_COKE_BALE 0x286D49DBU
#define PROP_COKE_BAGGIES 0xB954B385U
#define PROP_LAB_BLENDER 0xAC39135AU
#define PROP_LAB_PESTLE 0x2095FF7EU
#define PROP_LAB_INGREDIENT 0x639DA393U
#define PROP_LAB_CUT_01 0x6EDC072DU
#define PROP_LAB_CUT_02 0xFD7BA132U
#define PROP_LAB_SCALE_01 0x3CC49597U
#define PROP_LAB_SCALE_02 0x0FB0451BU
#define PROP_CASH_ROLL 0xBEBDC3AAU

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

static int ConnectDbg(void) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return -1;
    struct timeval tv = { 1, 0 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PS5DBG_PORT);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
        close(sock);
        return -1;
    }
    return sock;
}

static size_t DbgQuery(uint32_t cmd, const void* payload, uint32_t plen, uint8_t* out, size_t max_out) {
    int sock = ConnectDbg();
    if (sock < 0) return 0;
    uint32_t hdr[3] = { CMD_MAGIC, cmd, plen };
    send(sock, hdr, sizeof(hdr), 0);
    if (plen > 0 && payload) send(sock, payload, plen, 0);
    size_t total = 0;
    while (total < max_out) {
        ssize_t n = recv(sock, out + total, max_out - total, 0);
        if (n <= 0) break;
        total += (size_t)n;
    }
    close(sock);
    return total;
}

static uint32_t FindGamePid(void) {
    static uint8_t buf[65536];
    size_t n = DbgQuery(CMD_PROC_LIST, NULL, 0, buf, sizeof(buf));
    if (n < 40) return 0;
    for (size_t i = 4; i + 36 <= n; i++) {
        if (memcmp(buf + i, "eboot.bin\0", 10) == 0) {
            uint32_t pid = 0;
            memcpy(&pid, buf + i + 32, 4);
            return pid;
        }
    }
    return 0;
}

static uint64_t FindLibScePadBase(uint32_t pid) {
    static uint8_t maps[524288];
    size_t n = DbgQuery(CMD_PROC_MAPS, &pid, 4, maps, sizeof(maps));
    if (n < 64) return 0;
    for (size_t i = 8; i + 58 <= n; i += 58) {
        if (strstr((const char*)(maps + i), "libScePad.sprx") != NULL) {
            uint64_t start = 0;
            memcpy(&start, maps + i + 32, 8);
            return start;
        }
    }
    return 0;
}

static uint32_t ReadLiveButtons(uint32_t pid, uint64_t pad_addr) {
    struct __attribute__((packed)) {
        uint32_t pid;
        uint64_t addr;
        uint32_t len;
    } req = { pid, pad_addr, 4 };
    uint8_t resp[32];
    size_t n = DbgQuery(CMD_PROC_READ, &req, sizeof(req), resp, sizeof(resp));
    if (n < 4) return 0;
    uint32_t buttons = 0;
    if (n >= 8) memcpy(&buttons, resp + 4, 4);
    else memcpy(&buttons, resp, 4);
    return buttons;
}

// ============================================================================
// Standalone Leonida Hustle State (/data/leonida_hustle/save.ini)
// 100% Isolated from Story Mode & Custom Leonida Menu Character
// ============================================================================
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
    int raw_bales; // Unprocessed raw stock & ingredients
    int lab_step; // 0: Empty, 1: Crushed/Mixed, 2: Cut/Refined -> 3: Weighed & Bagged
    int packed_baggies; // Ready to sell
    int quality; // 50..100%
    int dealers; // Hired street dealers (0xADAAF88C)
    int dealer_stock;
    int gun_parts; // Unassembled arms crates
    int gun_van_crates; // Loaded into Gun-Running Delivery Van
    int active_gang; // 0..8 supplier rotation
};

static struct BusinessState g_Biz = { 1800, 0, 0, 0, 0, 1, 15, 15, 0, 0, 0, 0, 65, 0, 0, 0, 0, 0 };
static const char* SAVE_DIR = "/data/leonida_hustle";
static const char* SAVE_FILE = "/data/leonida_hustle/save.ini";
static const char* BAK_FILE = "/data/leonida_hustle/save.bak";

struct GangContact {
    const char* name;
    const char* specialty;
    uint32_t ped_hash;
    uint32_t prop_hash;
    int min_rank;
    int cost_per_unit;
    bool is_arms;
};

static const struct GangContact GANGS[9] = {
    { "Cashcity Crew", "Lean & Acid", PED_CASHCITY_M, PROP_DRUG_LEAN, 1, 45, false },
    { "Guardia Crew", "Ecstasy & Mixers", PED_GUARDIA_M, PROP_DRUG_ECSTASY, 1, 55, false },
    { "San4San Cooks", "Pharma & Lab Kits", PED_SAN4SAN_COOK, PROP_LAB_INGREDIENT, 2, 85, false },
    { "Koltandassoc", "Street SMGs & Crates", PED_KOLTANDASSOC_M, 0, 2, 180, true },
    { "Finalchapter MC", "Crystal & Rifles", PED_FINALCHAPTER_M, PROP_DRUG_METH, 2, 110, false },
    { "Kingfishers", "Tactical Van Arms", PED_KINGFISHERS_GUARD, 0, 3, 240, true },
    { "Polillanegra", "Export Coke Bales", PED_POLILLANEGRA_M, PROP_COKE_BALE, 3, 190, false },
    { "Coa Cartel", "Pure Coke Bricks", PED_COA_CARTEL, PROP_COKE_BAGGIES, 4, 230, false },
    { "Italian Mafia", "Heavy Ordnance & Wash", PED_ITALIAN_MAFIA_1, PROP_CASH_ROLL, 4, 320, true }
};

struct CustomerArchetype {
    const char* label;
    const char* craving;
    uint32_t ped_hash;
    int base_payout;
};

static const struct CustomerArchetype BUYERS[6] = {
    { "Tweaker", "Crystal / Baggies", PED_BUYER_TWEAKER, 115 },
    { "Unstable Rural", "Pharma / Acid", PED_BUYER_RURAL, 125 },
    { "Urban Redneck", "Meth / Lean", PED_BUYER_REDNECK, 130 },
    { "Genpop Casual", "Ecstasy / Flower", PED_BUYER_CASUAL, 145 },
    { "Street Fiend (F)", "Lean / Baggies", PED_BUYER_FIEND_F, 135 },
    { "Vice City Phony", "Pure Coke Baggies", PED_BUYER_PHONY, 260 }
};

static const char* RankName(int r) {
    switch (r) {
        case 1: return "Corner Runner";
        case 2: return "Plug Associate";
        case 3: return "Neighborhood Operator";
        case 4: return "Neighborhood Kingpin";
        default: return "Cartel Boss";
    }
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
        "reputation=%d\nsupplier_trust=%d\nheat=%d\nraw_bales=%d\nlab_step=%d\n"
        "packed_baggies=%d\nquality=%d\ndealers=%d\ndealer_stock=%d\ngun_parts=%d\ngun_van_crates=%d\nactive_gang=%d\n",
        g_Biz.clean_cash, g_Biz.dirty_cash, g_Biz.revenue, g_Biz.expenses, g_Biz.xp, g_Biz.rank,
        g_Biz.reputation, g_Biz.supplier_trust, g_Biz.heat, g_Biz.raw_bales, g_Biz.lab_step,
        g_Biz.packed_baggies, g_Biz.quality, g_Biz.dealers, g_Biz.dealer_stock,
        g_Biz.gun_parts, g_Biz.gun_van_crates, g_Biz.active_gang);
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
        sscanf(line, "raw_bales=%d", &g_Biz.raw_bales);
        sscanf(line, "lab_step=%d", &g_Biz.lab_step);
        sscanf(line, "packed_baggies=%d", &g_Biz.packed_baggies);
        sscanf(line, "quality=%d", &g_Biz.quality);
        sscanf(line, "dealers=%d", &g_Biz.dealers);
        sscanf(line, "dealer_stock=%d", &g_Biz.dealer_stock);
        sscanf(line, "gun_parts=%d", &g_Biz.gun_parts);
        sscanf(line, "gun_van_crates=%d", &g_Biz.gun_van_crates);
        sscanf(line, "active_gang=%d", &g_Biz.active_gang);
    }
    fclose(f);
}

static void AddXP(int amt) {
    g_Biz.xp += amt;
    int thresholds[6] = { 0, 0, 150, 480, 1100, 2400 };
    for (int r = 5; r >= 1; r--) {
        if (g_Biz.xp >= thresholds[r]) {
            if (r > g_Biz.rank) {
                g_Biz.rank = r;
                char msg[256];
                snprintf(msg, sizeof(msg),
                    "RANK UP: %s (Rank %d)!\nNew Gang Suppliers & Van Contracts Unlocked",
                    RankName(r), r);
                Ps5Notify(msg);
            }
            break;
        }
    }
}

static void ShowTabBanner(int tab) {
    char msg[256];
    const struct GangContact* g = &GANGS[g_Biz.active_gang % 9];

    if (tab == 0) {
        int unit_price = g->cost_per_unit - (g_Biz.supplier_trust / 6);
        if (unit_price < 25) unit_price = 25;
        snprintf(msg, sizeof(msg),
            "[1/6] PLUG: %s (%s)\nL1+R1+Right: Buy 6x ($%d) | Left: Switch Gang",
            g->name, g->specialty, unit_price * 6);
    } else if (tab == 1) {
        const char* step_txt = (g_Biz.lab_step == 0) ? "Step 1: Crush & Blend (Pestle+Blender)" :
                               (g_Biz.lab_step == 1) ? "Step 2: Cut & Refine (coke_cut_01a->02a)" :
                                                       "Step 3: Weigh & Bag (Scale->Baggies)";
        snprintf(msg, sizeof(msg),
            "[2/6] COOK LAB (Raw: %d | Qual: %d%%)\n%s (L1+R1+Right)",
            g_Biz.raw_bales, g_Biz.quality, step_txt);
    } else if (tab == 2) {
        snprintf(msg, sizeof(msg),
            "[3/6] STREET BUYERS (Baggies: %d | Heat: %d/5)\nL1+R1+Right: Meet Buyer / Encounter",
            g_Biz.packed_baggies, g_Biz.heat);
    } else if (tab == 3) {
        snprintf(msg, sizeof(msg),
            "[4/6] GUN-RUNNING VAN (Parts: %d | Crates: %d)\nL1+R1+Right: Load/Run Van Drop | Left: Pack Crate",
            g_Biz.gun_parts, g_Biz.gun_van_crates);
    } else if (tab == 4) {
        snprintf(msg, sizeof(msg),
            "[5/6] STREET DEALERS (%d Active | Stock: %d)\nL1+R1+Right: Hire ($500) | Left: Give 5 Baggies",
            g_Biz.dealers, g_Biz.dealer_stock);
    } else {
        snprintf(msg, sizeof(msg),
            "[6/6] TRAP HOUSE SAFE (Dirty: $%d)\nL1+R1+Right: Launder Cash Rolls (85%% Clean)",
            g_Biz.dirty_cash);
    }
    Ps5Notify(msg);
}

static void ExecuteTabAction(int tab, bool is_left) {
    char msg[256];

    if (tab == 0) {
        if (is_left) {
            for (int tries = 0; tries < 9; tries++) {
                g_Biz.active_gang = (g_Biz.active_gang + 1) % 9;
                if (GANGS[g_Biz.active_gang].min_rank <= g_Biz.rank) break;
            }
            SaveBusiness();
            ShowTabBanner(0);
            return;
        }
        const struct GangContact* g = &GANGS[g_Biz.active_gang % 9];
        int unit_price = g->cost_per_unit - (g_Biz.supplier_trust / 6);
        if (unit_price < 25) unit_price = 25;
        int total_cost = unit_price * 6;
        if (g_Biz.clean_cash < total_cost) {
            snprintf(msg, sizeof(msg), "Need $%d Clean Cash for %s. Launder cash first!", total_cost, g->name);
            Ps5Notify(msg);
            return;
        }
        g_Biz.clean_cash -= total_cost;
        g_Biz.expenses += total_cost;
        if (g->is_arms) {
            g_Biz.gun_parts += 6;
            snprintf(msg, sizeof(msg), "%s Arms Drop: +6 Weapon Parts (-$%d Clean)\nLoad in Tab 4 Gun-Running Van!", g->name, total_cost);
        } else {
            g_Biz.raw_bales += 6;
            snprintf(msg, sizeof(msg), "%s Drop: +6 Raw Stock (%s) (-$%d Clean)", g->name, g->specialty, total_cost);
        }
        if (g_Biz.supplier_trust < 100) g_Biz.supplier_trust += 4;
        AddXP(35);
        SaveBusiness();
        Ps5Notify(msg);

    } else if (tab == 1) {
        // 3-Step Interactive Schedule I Lab Loop
        if (g_Biz.lab_step == 0) {
            if (g_Biz.raw_bales < 2) {
                Ps5Notify("Need at least 2 raw stock in Lab. Order from a Gang Plug first!");
                return;
            }
            g_Biz.raw_bales -= 2;
            g_Biz.lab_step = 1;
            SaveBusiness();
            Ps5Notify("Lab Step 1/3: Crushed & blended with Pestle + Blender (+Ingredient)!");
        } else if (g_Biz.lab_step == 1) {
            g_Biz.lab_step = 2;
            if (g_Biz.quality < 100) g_Biz.quality += 3;
            SaveBusiness();
            snprintf(msg, sizeof(msg), "Lab Step 2/3: Cut & refined batch (Quality now %d%%)!", g_Biz.quality);
            Ps5Notify(msg);
        } else {
            g_Biz.lab_step = 0;
            g_Biz.packed_baggies += 4;
            AddXP(45);
            SaveBusiness();
            snprintf(msg, sizeof(msg), "Lab Step 3/3: Weighed on Scale -> +4 Packed Baggies Ready! (Total: %d)", g_Biz.packed_baggies);
            Ps5Notify(msg);
        }

    } else if (tab == 2) {
        if (g_Biz.packed_baggies <= 0) {
            Ps5Notify("No packed baggies ready! Finish a batch in Tab 2 Cook Lab first.");
            return;
        }
        int b_idx = rand() % 6;
        if (g_Biz.rank <= 1 && b_idx == 5) b_idx = 0; // Vice City Phony unlocks at Rank 2+
        const struct CustomerArchetype* buyer = &BUYERS[b_idx];
        int units = 1 + (rand() % (g_Biz.rank + 1));
        if (units > g_Biz.packed_baggies) units = g_Biz.packed_baggies;
        int payout = units * (buyer->base_payout + g_Biz.quality);
        int roll = rand() % 100;

        if (g_Biz.heat >= 3 && roll < 22) {
            int hush = (g_Biz.dirty_cash * 25) / 100;
            g_Biz.dirty_cash -= hush;
            g_Biz.expenses += hush;
            g_Biz.heat = 0;
            SaveBusiness();
            snprintf(msg, sizeof(msg), "DIRTY COPS (0x2BF67FFC) SHAKEDOWN! Paid $%d hush cut. Heat reset to 0/5.", hush);
            Ps5Notify(msg);
        } else if (roll < 16) {
            g_Biz.packed_baggies -= 1;
            if (g_Biz.heat < 5) g_Biz.heat += 1;
            AddXP(70);
            SaveBusiness();
            Ps5Notify("M7 MARA AMBUSH SURVIVED! Fought off rival crew (+70 XP, -1 baggie).");
        } else {
            g_Biz.packed_baggies -= units;
            g_Biz.dirty_cash += payout;
            g_Biz.revenue += payout;
            if (g_Biz.reputation < 100) g_Biz.reputation += 2;
            if (g_Biz.heat < 5) g_Biz.heat += 1;
            AddXP(units * 25);
            SaveBusiness();
            snprintf(msg, sizeof(msg), "Sold %dx to %s (%s): +$%d Dirty Cash!\nHeat: %d/5 | Rep: %d%%",
                units, buyer->label, buyer->craving, payout, g_Biz.heat, g_Biz.reputation);
            Ps5Notify(msg);
        }

    } else if (tab == 3) {
        // Gun-Running Armory & Van Delivery Loop
        if (is_left) {
            if (g_Biz.gun_parts < 2) {
                Ps5Notify("Need 2 Weapon Parts (Order from Koltandassoc, Kingfishers, or Mafia).");
                return;
            }
            g_Biz.gun_parts -= 2;
            g_Biz.gun_van_crates += 1;
            AddXP(30);
            SaveBusiness();
            snprintf(msg, sizeof(msg), "Loaded 1 Armed Crate into Delivery Van! (Van Load: %d Crates)", g_Biz.gun_van_crates);
            Ps5Notify(msg);
            return;
        }
        if (g_Biz.gun_van_crates <= 0) {
            Ps5Notify("Delivery Van is empty! Press L1+R1+Left to load weapon crates first.");
            return;
        }
        int crates = g_Biz.gun_van_crates;
        int payout = crates * (520 + (g_Biz.rank * 90));
        int roll = rand() % 100;
        g_Biz.gun_van_crates = 0;

        if (roll < 20) {
            payout = (payout * 70) / 100;
            if (g_Biz.heat < 5) g_Biz.heat += 2;
            g_Biz.dirty_cash += payout;
            g_Biz.revenue += payout;
            AddXP(crates * 55);
            SaveBusiness();
            snprintf(msg, sizeof(msg), "VAN CONVOY UNDER FIRE! Escaped M7 Mara / Dirty Cops (+$%d Dirty Cash, Heat %d/5)", payout, g_Biz.heat);
            Ps5Notify(msg);
        } else {
            if (g_Biz.heat < 5) g_Biz.heat += 1;
            g_Biz.dirty_cash += payout;
            g_Biz.revenue += payout;
            AddXP(crates * 45);
            SaveBusiness();
            snprintf(msg, sizeof(msg), "Gun-Running Van Drop Complete (%d Crates): +$%d Dirty Cash!\nHeat: %d/5", crates, payout, g_Biz.heat);
            Ps5Notify(msg);
        }

    } else if (tab == 4) {
        if (is_left) {
            if (g_Biz.dealers <= 0) {
                Ps5Notify("Hire a Street Dealer first (L1+R1+Right).");
            } else if (g_Biz.packed_baggies < 5) {
                Ps5Notify("Need at least 5 packed baggies in inventory.");
            } else {
                g_Biz.packed_baggies -= 5;
                g_Biz.dealer_stock += 5;
                SaveBusiness();
                snprintf(msg, sizeof(msg), "Supplied 5 baggies to Street Dealers (Dealer Stock: %d)", g_Biz.dealer_stock);
                Ps5Notify(msg);
            }
            return;
        }
        if (g_Biz.clean_cash < 500) {
            Ps5Notify("Need $500 Clean Cash to recruit a Street Dealer.");
            return;
        }
        g_Biz.clean_cash -= 500;
        g_Biz.expenses += 500;
        g_Biz.dealers += 1;
        SaveBusiness();
        snprintf(msg, sizeof(msg), "Recruited Street Dealer #%d! Press L1+R1+Left to give 5 baggies.", g_Biz.dealers);
        Ps5Notify(msg);

    } else {
        if (g_Biz.dirty_cash <= 0) {
            Ps5Notify("No Dirty Cash to launder right now.");
            return;
        }
        int clean = (g_Biz.dirty_cash * 85) / 100;
        g_Biz.dirty_cash = 0;
        g_Biz.clean_cash += clean;
        SaveBusiness();
        snprintf(msg, sizeof(msg), "Trap House Front: Laundered +$%d Clean Cash! (Balance: $%d)", clean, g_Biz.clean_cash);
        Ps5Notify(msg);
    }
}

int main(void) {
    srand((unsigned int)time(NULL));
    LoadBusiness();

    uint32_t game_pid = 0;
    uint64_t pad_addr = 0;
    int tab = 0;
    uint32_t prev_buttons = 0;
    int tick = 0;

    Ps5Notify("Leonida Hustle V1 Loaded!\nHold L1+R1 + D-Pad (Custom Character Untouched)");

    while (true) {
        usleep(40000);
        tick++;

        if (game_pid == 0 || pad_addr == 0) {
            if (tick % 25 == 1) {
                game_pid = FindGamePid();
                if (game_pid != 0) {
                    uint64_t base = FindLibScePadBase(game_pid);
                    if (base != 0) {
                        pad_addr = base + SCEP_PAD_OFFSET;
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                            "Leonida Hustle V1 Linked (PID %u)!\n9 Gangs + Cook Lab + Gun Van Ready (L1+R1+D-Pad)",
                            game_pid);
                        Ps5Notify(msg);
                    }
                }
            }
            continue;
        }

        uint32_t b = ReadLiveButtons(game_pid, pad_addr);
        uint32_t just = b & ~prev_buttons;
        prev_buttons = b;

        bool combo = ((b & PAD_L1) && (b & PAD_R1));
        if (combo && (just & PAD_UP)) {
            tab = (tab + 1) % 6;
            ShowTabBanner(tab);
        } else if (combo && (just & PAD_RIGHT)) {
            ExecuteTabAction(tab, false);
        } else if (combo && (just & PAD_LEFT)) {
            ExecuteTabAction(tab, true);
        } else if (combo && (just & PAD_DOWN)) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                "%s (%d XP) | Heat %d/5\nClean: $%d | Dirty: $%d | Raw: %d | Bags: %d | VanCrates: %d | Dealers: %d",
                RankName(g_Biz.rank), g_Biz.xp, g_Biz.heat,
                g_Biz.clean_cash, g_Biz.dirty_cash, g_Biz.raw_bales,
                g_Biz.packed_baggies, g_Biz.gun_van_crates, g_Biz.dealers);
            Ps5Notify(msg);
        }

        // Autonomous Street Dealer sales every 60 seconds
        if (tick % 1500 == 0 && g_Biz.dealers > 0 && g_Biz.dealer_stock > 0) {
            int sold = (g_Biz.dealers < g_Biz.dealer_stock) ? g_Biz.dealers : g_Biz.dealer_stock;
            int net = sold * (110 + g_Biz.quality);
            g_Biz.dealer_stock -= sold;
            g_Biz.dirty_cash += net;
            g_Biz.revenue += net;
            AddXP(sold * 15);
            SaveBusiness();

            char msg[192];
            snprintf(msg, sizeof(msg), "Street Dealers moved %d baggies (+$%d Dirty Cash)!", sold, net);
            Ps5Notify(msg);
        }
    }
    return 0;
}
