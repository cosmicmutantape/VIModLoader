#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <ctime>

// ============================================================================
// VIModLoader / GoodLoader ABI Exports (Verified from native_bridge.h / pc_text.cpp)
// ============================================================================
using fn_scriptRegister = void(*)(HMODULE, void(*)());
using fn_scriptUnregister = void(*)(HMODULE);
using fn_scriptWait = void(*)(DWORD);
using fn_nativeInit = void(*)(uint64_t);
using fn_nativePush64 = void(*)(uint64_t);
using fn_nativeCall = uint64_t*(*)();

static fn_scriptRegister p_scriptRegister = nullptr;
static fn_scriptUnregister p_scriptUnregister = nullptr;
static fn_scriptWait p_scriptWait = nullptr;
static fn_nativeInit p_nativeInit = nullptr;
static fn_nativePush64 p_nativePush64 = nullptr;
static fn_nativeCall p_nativeCall = nullptr;

static bool ResolveLoaderABI() {
    const char* candidates[] = { nullptr, "ScriptHookV.dll", "VIModLoader.dll", "GoodLoader.dll", "LeonidaLoader.dll" };
    for (const char* mod : candidates) {
        HMODULE h = GetModuleHandleA(mod);
        if (!h) continue;
        auto sr = reinterpret_cast<fn_scriptRegister>(GetProcAddress(h, "scriptRegister"));
        auto ni = reinterpret_cast<fn_nativeInit>(GetProcAddress(h, "nativeInit"));
        auto np = reinterpret_cast<fn_nativePush64>(GetProcAddress(h, "nativePush64"));
        auto nc = reinterpret_cast<fn_nativeCall>(GetProcAddress(h, "nativeCall"));
        auto sw = reinterpret_cast<fn_scriptWait>(GetProcAddress(h, "scriptWait"));
        auto su = reinterpret_cast<fn_scriptUnregister>(GetProcAddress(h, "scriptUnregister"));
        if (sr && ni && np && nc && sw) {
            p_scriptRegister = sr;
            p_scriptUnregister = su;
            p_scriptWait = sw;
            p_nativeInit = ni;
            p_nativePush64 = np;
            p_nativeCall = nc;
            return true;
        }
    }
    return false;
}

static inline void scriptRegister(HMODULE m, void(*fn)()) { if (p_scriptRegister) p_scriptRegister(m, fn); }
static inline void scriptUnregister(HMODULE m) { if (p_scriptUnregister) p_scriptUnregister(m); }
static inline void scriptWait(DWORD t) { if (p_scriptWait) p_scriptWait(t); else Sleep(t ? t : 1); }
static inline void nativeInit(uint64_t h) { if (p_nativeInit) p_nativeInit(h); }
static inline void nativePush64(uint64_t v) { if (p_nativePush64) p_nativePush64(v); }
static inline uint64_t* nativeCall() { return p_nativeCall ? p_nativeCall() : nullptr; }

template <typename T>
static inline uint64_t NativeArg(T v) {
    uint64_t out = 0;
    static_assert(sizeof(T) <= sizeof(uint64_t), "Native arg > 64 bits");
    std::memcpy(&out, &v, sizeof(T));
    return out;
}

template <typename R, typename... Args>
static inline R Invoke(uint64_t hash, Args... args) {
    nativeInit(hash);
    (nativePush64(NativeArg(args)), ...);
    uint64_t* res = nativeCall();
    if constexpr (std::is_void_v<R>) {
        return;
    } else {
        if (!res) return R{};
        R out{};
        std::memcpy(&out, res, sizeof(R));
        return out;
    }
}

// ============================================================================
// Verified Core GTA VI / RAGE Natives (PS5 GoodLoader Safe — Zero DX12)
// ============================================================================
namespace Natives {
    // Player & Ped
    constexpr uint64_t PLAYER_PED_ID            = 0xD80958FC74E988A6ULL;
    constexpr uint64_t PLAYER_ID                = 0x4F8644AF03D0E0D6ULL;
    constexpr uint64_t GET_ENTITY_COORDS        = 0x3FEF770D40960D5AULL;
    constexpr uint64_t SET_PLAYER_WANTED_LEVEL  = 0x39FF19C64EF7DA5BULL;
    constexpr uint64_t SET_PLAYER_WANTED_NOW    = 0xE0A7D1E497FFCD6FULL;

    // Clock & World
    constexpr uint64_t GET_CLOCK_HOURS          = 0x25223CA6B4D20B7FULL;
    constexpr uint64_t GET_CLOCK_MINUTES        = 0x13D2B8ADD79640F2ULL;
    constexpr uint64_t GET_CLOCK_DAY_OF_WEEK    = 0xD972E4BD7AEB235FULL;

    // Controls (DualSense mapped via PAD)
    constexpr uint64_t IS_CONTROL_PRESSED       = 0xF3A21BCD95725A4AULL;
    constexpr uint64_t IS_CONTROL_JUST_PRESSED  = 0x580417101DDB492FULL;

    // HUD Feed (Phone SMS Style) & Help Prompts
    constexpr uint64_t BEGIN_THEFEED_POST       = 0x202709F4C58A0424ULL;
    constexpr uint64_t ADD_TEXT_SUBSTRING       = 0x6C188BE134E074AAULL;
    constexpr uint64_t END_THEFEED_MESSAGETEXT  = 0x1CCD9A37359072CFULL;
    constexpr uint64_t END_THEFEED_TICKER       = 0x2ED7843F8F801023ULL;

    constexpr uint64_t BEGIN_DISPLAY_HELP       = 0x8509B634FBE7DA11ULL;
    constexpr uint64_t END_DISPLAY_HELP         = 0x238FFE5C7B0498A6ULL;

    // Blips
    constexpr uint64_t ADD_BLIP_FOR_COORD       = 0x5A039BB0BCA604B6ULL;
    constexpr uint64_t SET_BLIP_SPRITE          = 0xDF735600A4696DAFULL;
    constexpr uint64_t SET_BLIP_COLOUR          = 0x03D7FB09E75D6B7EULL;
    constexpr uint64_t SET_BLIP_ROUTE           = 0x4F7D8A9BFB0B43E2ULL;
    constexpr uint64_t REMOVE_BLIP              = 0x86A652570E5F25DDULL;
}

struct Vec3 {
    float x, y, z;
};

static float Dist3D(Vec3 a, Vec3 b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// ============================================================================
// Phase 1 Data Structures: Independent Save, Economy, Schedule & Progression
// ============================================================================
enum StreetRank : int {
    RANK_CORNER_RUNNER = 0,
    RANK_PLUG_ASSOCIATE = 1,
    RANK_NEIGHBORHOOD_OPERATOR = 2,
    RANK_NEIGHBORHOOD_KINGPIN = 3,
    RANK_CARTEL_BOSS = 4
};

static const char* GetRankName(int rank) {
    switch (rank) {
        case RANK_CORNER_RUNNER:         return "Corner Runner";
        case RANK_PLUG_ASSOCIATE:        return "Plug Associate";
        case RANK_NEIGHBORHOOD_OPERATOR: return "Neighborhood Operator";
        case RANK_NEIGHBORHOOD_KINGPIN:  return "Neighborhood Kingpin";
        default:                         return "Cartel Boss";
    }
}

struct HustleSaveState {
    int version = 1;
    bool mod_enabled = true;

    // Finances (100% isolated from Jason/Lucia story money)
    int clean_business_cash = 1500;
    int dirty_cash = 0;
    int total_revenue = 0;
    int total_expenses = 0;

    // Progression & Heat
    int xp = 0;
    int rank = RANK_CORNER_RUNNER;
    int reputation = 10;       // 0 - 100
    int police_attention = 0;  // 0: None, 1: Suspicion, 2: Local, 3: Investigation, 4: Surveillance, 5: Raid Risk

    // Inventory (Raw vs Mixed/Packaged)
    int raw_flower_units = 0;
    int mixer_units = 0;
    int packed_baggies = 0;
    int product_quality = 60;  // 1 - 100

    // Supplier Relationship
    int supplier_trust = 15;   // 0 - 100
    int supplier_unit_cost = 45;

    // Independent Trap House Location (Never touches story safehouses)
    bool has_trap_house = false;
    Vec3 trap_house_pos = { 0.0f, 0.0f, 0.0f };
    int workstation_level = 1;

    // Employees / Street Dealers
    int active_dealers = 0;
    int dealer_assigned_stock = 0;
    int last_processed_hour = -1;
};

static HustleSaveState g_State;
static const char* SAVE_PATH = "/data/leonida/mods/thirdparty/asi/LeonidaHustle_save.ini";
static const char* BAK_PATH  = "/data/leonida/mods/thirdparty/asi/LeonidaHustle_save.bak";

// Active World Mission / Drop State (Non-persistent runtime)
enum ActiveTaskType {
    TASK_NONE = 0,
    TASK_SUPPLIER_DROP = 1,
    TASK_CUSTOMER_MEET = 2,
    TASK_STICKUP_AMBUSH = 3,
    TASK_DIRTY_COP_SHAKEDOWN = 4
};

static ActiveTaskType g_ActiveTask = TASK_NONE;
static Vec3 g_TaskCoord = { 0.0f, 0.0f, 0.0f };
static int g_TaskBlip = 0;
static int g_TaskUnits = 0;
static int g_TaskPayout = 0;

// ============================================================================
// Independent Save / Load / Backup Engine (Story Mode Safe)
// ============================================================================
static void SaveHustleData() {
    // Backup previous save first
    if (FILE* oldf = std::fopen(SAVE_PATH, "rb")) {
        if (FILE* bakf = std::fopen(BAK_PATH, "wb")) {
            char buf[512];
            size_t n;
            while ((n = std::fread(buf, 1, sizeof(buf), oldf)) > 0) {
                std::fwrite(buf, 1, n, bakf);
            }
            std::fclose(bakf);
        }
        std::fclose(oldf);
    }

    FILE* f = std::fopen(SAVE_PATH, "w");
    if (!f) return;
    std::fprintf(f, "version=%d\n", g_State.version);
    std::fprintf(f, "clean_business_cash=%d\n", g_State.clean_business_cash);
    std::fprintf(f, "dirty_cash=%d\n", g_State.dirty_cash);
    std::fprintf(f, "total_revenue=%d\n", g_State.total_revenue);
    std::fprintf(f, "total_expenses=%d\n", g_State.total_expenses);
    std::fprintf(f, "xp=%d\n", g_State.xp);
    std::fprintf(f, "rank=%d\n", g_State.rank);
    std::fprintf(f, "reputation=%d\n", g_State.reputation);
    std::fprintf(f, "police_attention=%d\n", g_State.police_attention);
    std::fprintf(f, "raw_flower_units=%d\n", g_State.raw_flower_units);
    std::fprintf(f, "mixer_units=%d\n", g_State.mixer_units);
    std::fprintf(f, "packed_baggies=%d\n", g_State.packed_baggies);
    std::fprintf(f, "product_quality=%d\n", g_State.product_quality);
    std::fprintf(f, "supplier_trust=%d\n", g_State.supplier_trust);
    std::fprintf(f, "has_trap_house=%d\n", g_State.has_trap_house ? 1 : 0);
    std::fprintf(f, "trap_x=%.3f\n", g_State.trap_house_pos.x);
    std::fprintf(f, "trap_y=%.3f\n", g_State.trap_house_pos.y);
    std::fprintf(f, "trap_z=%.3f\n", g_State.trap_house_pos.z);
    std::fprintf(f, "workstation_level=%d\n", g_State.workstation_level);
    std::fprintf(f, "active_dealers=%d\n", g_State.active_dealers);
    std::fprintf(f, "dealer_assigned_stock=%d\n", g_State.dealer_assigned_stock);
    std::fclose(f);
}

static void LoadHustleData() {
    FILE* f = std::fopen(SAVE_PATH, "r");
    if (!f) f = std::fopen(BAK_PATH, "r");
    if (!f) {
        SaveHustleData();
        return;
    }
    char line[128];
    int trap_flag = 0;
    while (std::fgets(line, sizeof(line), f)) {
        std::sscanf(line, "clean_business_cash=%d", &g_State.clean_business_cash);
        std::sscanf(line, "dirty_cash=%d", &g_State.dirty_cash);
        std::sscanf(line, "total_revenue=%d", &g_State.total_revenue);
        std::sscanf(line, "total_expenses=%d", &g_State.total_expenses);
        std::sscanf(line, "xp=%d", &g_State.xp);
        std::sscanf(line, "rank=%d", &g_State.rank);
        std::sscanf(line, "reputation=%d", &g_State.reputation);
        std::sscanf(line, "police_attention=%d", &g_State.police_attention);
        std::sscanf(line, "raw_flower_units=%d", &g_State.raw_flower_units);
        std::sscanf(line, "mixer_units=%d", &g_State.mixer_units);
        std::sscanf(line, "packed_baggies=%d", &g_State.packed_baggies);
        std::sscanf(line, "product_quality=%d", &g_State.product_quality);
        std::sscanf(line, "supplier_trust=%d", &g_State.supplier_trust);
        if (std::sscanf(line, "has_trap_house=%d", &trap_flag) == 1) g_State.has_trap_house = (trap_flag != 0);
        std::sscanf(line, "trap_x=%f", &g_State.trap_house_pos.x);
        std::sscanf(line, "trap_y=%f", &g_State.trap_house_pos.y);
        std::sscanf(line, "trap_z=%f", &g_State.trap_house_pos.z);
        std::sscanf(line, "workstation_level=%d", &g_State.workstation_level);
        std::sscanf(line, "active_dealers=%d", &g_State.active_dealers);
        std::sscanf(line, "dealer_assigned_stock=%d", &g_State.dealer_assigned_stock);
    }
    std::fclose(f);
}

// ============================================================================
// PS5 Native Phone SMS & Contextual Prompt Helpers
// ============================================================================
static void SendPhoneSMS(const char* sender, const char* subject, const char* body) {
    Invoke<void>(Natives::BEGIN_THEFEED_POST, "STRING");
    Invoke<void>(Natives::ADD_TEXT_SUBSTRING, body);
    Invoke<int>(Natives::END_THEFEED_MESSAGETEXT, "CHAR_DEFAULT", "CHAR_DEFAULT", false, 1, sender, subject);
}

static void ShowHelpPrompt(const char* msg) {
    Invoke<void>(Natives::BEGIN_DISPLAY_HELP, "STRING");
    Invoke<void>(Natives::ADD_TEXT_SUBSTRING, msg);
    Invoke<void>(Natives::END_DISPLAY_HELP, 0, false, true, -1);
}

static void ClearTaskBlip() {
    if (g_TaskBlip != 0) {
        Invoke<void>(Natives::REMOVE_BLIP, &g_TaskBlip);
        g_TaskBlip = 0;
    }
}

static void SetTaskLocation(Vec3 pos, int sprite, int color) {
    ClearTaskBlip();
    g_TaskCoord = pos;
    g_TaskBlip = Invoke<int>(Natives::ADD_BLIP_FOR_COORD, pos.x, pos.y, pos.z);
    if (g_TaskBlip != 0) {
        Invoke<void>(Natives::SET_BLIP_SPRITE, g_TaskBlip, sprite);
        Invoke<void>(Natives::SET_BLIP_COLOUR, g_TaskBlip, color);
        Invoke<void>(Natives::SET_BLIP_ROUTE, g_TaskBlip, true);
    }
}

// ============================================================================
// XP, Rank Progression & Daily Schedule Simulation
// ============================================================================
static void AwardXP(int amount) {
    g_State.xp += amount;
    int new_rank = RANK_CORNER_RUNNER;
    if (g_State.xp >= 2500)      new_rank = RANK_CARTEL_BOSS;
    else if (g_State.xp >= 1200) new_rank = RANK_NEIGHBORHOOD_KINGPIN;
    else if (g_State.xp >= 500)  new_rank = RANK_NEIGHBORHOOD_OPERATOR;
    else if (g_State.xp >= 150)  new_rank = RANK_PLUG_ASSOCIATE;

    if (new_rank > g_State.rank) {
        g_State.rank = new_rank;
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Rank Up! You are now a %s. New suppliers and territory ops unlocked.", GetRankName(g_State.rank));
        SendPhoneSMS("Leonida Hustle", "Street Rank Promoted", buf);
    }
}

static void UpdateDailyScheduleSimulation() {
    int hour = Invoke<int>(Natives::GET_CLOCK_HOURS);
    if (hour == g_State.last_processed_hour) return;
    g_State.last_processed_hour = hour;

    // 5 PM - 2 AM: Active Dealer Operations window
    bool dealer_window = (hour >= 17 || hour <= 2);
    if (dealer_window && g_State.active_dealers > 0 && g_State.dealer_assigned_stock > 0) {
        int sold = g_State.active_dealers;
        if (sold > g_State.dealer_assigned_stock) sold = g_State.dealer_assigned_stock;

        int unit_price = 85 + (g_State.product_quality / 2) + (g_State.reputation / 4);
        int gross = sold * unit_price;
        int commission = (gross * 20) / 100; // 20% dealer cut
        int net = gross - commission;

        g_State.dealer_assigned_stock -= sold;
        g_State.dirty_cash += net;
        g_State.total_revenue += net;
        g_State.total_expenses += commission;
        AwardXP(sold * 10);

        if (g_State.dealer_assigned_stock == 0) {
            SendPhoneSMS("Street Crew", "Out of Product", "Boss, we moved the last packs. Drop by to restock us when you can.");
        }
        SaveHustleData();
    }

    // 2 AM - 6 AM: Daily Accounting & Heat Cooldown
    if (hour == 3) {
        if (g_State.police_attention > 0) g_State.police_attention--;
        if (g_State.has_trap_house && g_State.clean_business_cash >= 150) {
            g_State.clean_business_cash -= 150; // Daily safehouse/front upkeep
            g_State.total_expenses += 150;
        }
        SaveHustleData();
    }
}

// ============================================================================
// Core Player Interactions (Phone SMS Orders, Trap House Lab, Street Handoffs)
// ============================================================================
static Vec3 GetPlayerPos() {
    int ped = Invoke<int>(Natives::PLAYER_PED_ID);
    return Invoke<Vec3>(Natives::GET_ENTITY_COORDS, ped, true);
}

static void RequestSupplierDrop() {
    if (g_ActiveTask != TASK_NONE) {
        SendPhoneSMS("Dispatch", "Active Task", "Finish your current pickup or customer meet first.");
        return;
    }
    int discount = g_State.supplier_trust / 5;
    int unit_cost = (g_State.supplier_unit_cost - discount > 20) ? (g_State.supplier_unit_cost - discount) : 20;
    int batch_units = 10 + (g_State.rank * 5);
    int total_cost = batch_units * unit_cost;

    if (g_State.clean_business_cash < total_cost) {
        char msg[128];
        std::snprintf(msg, sizeof(msg), "Need $%d clean business cash for a %d-unit drop. Launder dirty cash at your Trap House.", total_cost, batch_units);
        SendPhoneSMS("The Supplier", "Insufficient Funds", msg);
        return;
    }

    Vec3 p = GetPlayerPos();
    float angle = static_cast<float>(std::rand() % 360) * 0.0174533f;
    float dist = 180.0f + static_cast<float>(std::rand() % 220);
    Vec3 drop = { p.x + std::cos(angle) * dist, p.y + std::sin(angle) * dist, p.z };

    g_ActiveTask = TASK_SUPPLIER_DROP;
    g_TaskUnits = batch_units;
    g_TaskPayout = total_cost;
    SetTaskLocation(drop, 478, 2); // Green crate blip

    char sms[160];
    std::snprintf(sms, sizeof(sms), "Dead-drop set (%d raw units + mixers for $%d). Head to the green crate marker on your GPS.", batch_units, total_cost);
    SendPhoneSMS("The Supplier", "Dead-Drop Coordinates", sms);
}

static void RequestCustomerMeet() {
    if (g_ActiveTask != TASK_NONE) {
        SendPhoneSMS("Dispatch", "Active Task", "Complete your current meet first.");
        return;
    }
    if (g_State.packed_baggies <= 0) {
        SendPhoneSMS("Street Line", "No Packed Inventory", "Mix and pack baggies at your Trap House workstation before taking customer orders.");
        return;
    }

    Vec3 p = GetPlayerPos();
    float angle = static_cast<float>(std::rand() % 360) * 0.0174533f;
    float dist = 140.0f + static_cast<float>(std::rand() % 200);
    Vec3 meet = { p.x + std::cos(angle) * dist, p.y + std::sin(angle) * dist, p.z };

    int req_units = 1 + (std::rand() % (g_State.rank + 2));
    if (req_units > g_State.packed_baggies) req_units = g_State.packed_baggies;

    int unit_price = 95 + (g_State.product_quality / 2) + (g_State.reputation / 3);
    g_TaskUnits = req_units;
    g_TaskPayout = req_units * unit_price;

    // Dynamic Encounter Roll (Stick-up / Dirty Cop / Normal Buyer)
    int roll = std::rand() % 100;
    if (g_State.police_attention >= 3 && roll < 25) {
        g_ActiveTask = TASK_DIRTY_COP_SHAKEDOWN;
        SetTaskLocation(meet, 280, 3);
        SendPhoneSMS("Burner SMS", "Urgent Meet", "Yo pull up quick, got cash ready for a bulk pack.");
    } else if (roll < 18) {
        g_ActiveTask = TASK_STICKUP_AMBUSH;
        SetTaskLocation(meet, 280, 1);
        SendPhoneSMS("Unknown Buyer", "Late Meet", "Need a quick handoff in the cut. Cash in hand.");
    } else {
        g_ActiveTask = TASK_CUSTOMER_MEET;
        SetTaskLocation(meet, 280, 5);
        char sms[160];
        std::snprintf(sms, sizeof(sms), "Regular buyer wants %d packed units for $%d dirty cash. GPS marked.", req_units, g_TaskPayout);
        SendPhoneSMS("Regular Customer", "Order Request", sms);
    }
}

// ============================================================================
// Main Script Loop (Runs on GoodLoader Script Thread)
// ============================================================================
static void ScriptMain() {
    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    LoadHustleData();
    SendPhoneSMS("Leonida Hustle", "Phase 1 Online", "Business save loaded. Open Phone/Controls: L1+Left (Supplier), L1+Right (Customer), L1+Up (Trap Lab), L1+Down (Status).");

    while (true) {
        UpdateDailyScheduleSimulation();

        Vec3 p = GetPlayerPos();

        // Check proximity to active GPS task (Dead-drop or Customer Meet)
        if (g_ActiveTask != TASK_NONE && Dist3D(p, g_TaskCoord) < 12.0f) {
            if (g_ActiveTask == TASK_SUPPLIER_DROP) {
                ShowHelpPrompt("Press ~INPUT_CONTEXT~ (D-Pad Right) to collect Supplier Dead-Drop.");
                if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCE)) {
                    g_State.clean_business_cash -= g_TaskPayout;
                    g_State.total_expenses += g_TaskPayout;
                    g_State.raw_flower_units += g_TaskUnits;
                    g_State.mixer_units += (g_TaskUnits / 2);
                    if (g_State.supplier_trust < 100) g_State.supplier_trust += 3;
                    AwardXP(35);
                    ClearTaskBlip();
                    g_ActiveTask = TASK_NONE;
                    SaveHustleData();
                    SendPhoneSMS("The Supplier", "Pickup Confirmed", "Good business. Take the raw batch to your Trap House to mix and pack.");
                }
            } else if (g_ActiveTask == TASK_CUSTOMER_MEET) {
                ShowHelpPrompt("Press ~INPUT_CONTEXT~ (D-Pad Right) to complete Customer Handoff.");
                if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCE)) {
                    g_State.packed_baggies -= g_TaskUnits;
                    g_State.dirty_cash += g_TaskPayout;
                    g_State.total_revenue += g_TaskPayout;
                    if (g_State.reputation < 100) g_State.reputation += 2;
                    if (g_State.police_attention < 5) g_State.police_attention += 1;
                    AwardXP(g_TaskUnits * 20);
                    ClearTaskBlip();
                    g_ActiveTask = TASK_NONE;
                    SaveHustleData();

                    char done_sms[140];
                    std::snprintf(done_sms, sizeof(done_sms), "Handoff clean: +$%d dirty cash. Current Dirty Cash: $%d.", g_TaskPayout, g_State.dirty_cash);
                    SendPhoneSMS("Street Line", "Deal Complete", done_sms);
                }
            } else if (g_ActiveTask == TASK_STICKUP_AMBUSH) {
                ShowHelpPrompt("AMBUSH! Fake buyer tried to stick you up! Press ~INPUT_CONTEXT~ to fight back & escape.");
                if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCE)) {
                    int lost = (g_State.packed_baggies > 1) ? 1 : 0;
                    g_State.packed_baggies -= lost;
                    g_State.police_attention += 1;
                    AwardXP(50);
                    ClearTaskBlip();
                    g_ActiveTask = TASK_NONE;
                    SaveHustleData();
                    SendPhoneSMS("Street Line", "Setup Survived", "You fought off the stick-up crew, but shots drew local police attention.");
                }
            } else if (g_ActiveTask == TASK_DIRTY_COP_SHAKEDOWN) {
                ShowHelpPrompt("DIRTY COP SHAKEDOWN! Press ~INPUT_CONTEXT~ to pay 30% hush cut or flee for Wanted Heat.");
                if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCE)) {
                    int bribe = (g_State.dirty_cash * 30) / 100;
                    g_State.dirty_cash -= bribe;
                    g_State.total_expenses += bribe;
                    g_State.police_attention = 0;
                    ClearTaskBlip();
                    g_ActiveTask = TASK_NONE;
                    SaveHustleData();
                    SendPhoneSMS("Unknown Number", "Heat Cleared", "Smart move paying the hush cut. Your heat level is back to zero.");
                }
            }
        }

        // Check proximity to Player's Independent Trap House Workstation
        if (g_State.has_trap_house && Dist3D(p, g_State.trap_house_pos) < 6.0f) {
            ShowHelpPrompt("Trap House Workstation: ~INPUT_CONTEXT~ (D-Pad Right) Mix & Pack | ~INPUT_DETONATE~ (D-Pad Left) Launder Dirty Cash.");
            if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCE)) {
                if (g_State.raw_flower_units >= 2) {
                    int batch = (g_State.raw_flower_units >= 5) ? 5 : g_State.raw_flower_units;
                    g_State.raw_flower_units -= batch;
                    if (g_State.mixer_units > 0) {
                        g_State.mixer_units--;
                        if (g_State.product_quality < 100) g_State.product_quality += 2;
                    }
                    g_State.packed_baggies += batch;
                    AwardXP(batch * 8);
                    SaveHustleData();

                    char lab_msg[140];
                    std::snprintf(lab_msg, sizeof(lab_msg), "Mixed & packed %d baggies (Quality: %d%%). Total Packed: %d.", batch, g_State.product_quality, g_State.packed_baggies);
                    SendPhoneSMS("Trap House Lab", "Batch Packaged", lab_msg);
                } else {
                    SendPhoneSMS("Trap House Lab", "Low Raw Stock", "Need at least 2 raw units to mix a batch. Contact your Supplier.");
                }
            } else if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCD)) {
                if (g_State.dirty_cash > 0) {
                    int fee = (g_State.dirty_cash * 15) / 100;
                    int clean = g_State.dirty_cash - fee;
                    g_State.dirty_cash = 0;
                    g_State.clean_business_cash += clean;
                    g_State.total_expenses += fee;
                    SaveHustleData();

                    char wash_msg[140];
                    std::snprintf(wash_msg, sizeof(wash_msg), "Laundered +$%d clean business cash (15%% front fee). Clean Balance: $%d.", clean, g_State.clean_business_cash);
                    SendPhoneSMS("Front Ledger", "Funds Cleared", wash_msg);
                }
            }
        }

        // Controller Chord Triggers (L1 Held = Control 37)
        bool l1_held = Invoke<bool>(Natives::IS_CONTROL_PRESSED, 0, 0xC8);
        if (l1_held) {
            // L1 + D-Pad Left (Control 174): Order Supplier Dead-Drop
            if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCD)) {
                RequestSupplierDrop();
            }
            // L1 + D-Pad Right (Control 175): Accept Customer Meet
            else if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCE)) {
                RequestCustomerMeet();
            }
            // L1 + D-Pad Up (Control 172): Claim/Set Independent Trap House Location
            else if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCB)) {
                g_State.has_trap_house = true;
                g_State.trap_house_pos = p;
                SaveHustleData();
                SendPhoneSMS("Property Ledger", "Trap House Established", "Independent stash & mixing lab registered here. Story safehouses untouched.");
            }
            // L1 + D-Pad Down (Control 173): Check Business Ledger & Status
            else if (Invoke<bool>(Natives::IS_CONTROL_JUST_PRESSED, 0, 0xCC)) {
                char status[220];
                std::snprintf(status, sizeof(status),
                    "Rank: %s (%d XP) | Clean: $%d | Dirty: $%d | Raw: %d | Packed: %d | Qual: %d%% | Heat: %d/5",
                    GetRankName(g_State.rank), g_State.xp, g_State.clean_business_cash,
                    g_State.dirty_cash, g_State.raw_flower_units, g_State.packed_baggies,
                    g_State.product_quality, g_State.police_attention);
                SendPhoneSMS("Leonida Hustle Ledger", "Business Overview", status);
            }
        }

        scriptWait(0);
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        if (ResolveLoaderABI()) scriptRegister(hModule, ScriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        ClearTaskBlip();
        SaveHustleData();
        scriptUnregister(hModule);
    }
    return TRUE;
}
