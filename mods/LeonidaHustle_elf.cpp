#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

extern "C" {
    int sceKernelSendNotificationRequest(int device, void* req, size_t size, int blocking);
}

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
    OrbisNotificationRequest req{};
    req.type = 0;
    req.useIconImageUri = 0;
    std::snprintf(req.message, sizeof(req.message), "%s", text);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

// ============================================================================
// Standalone Leonida Hustle Save State (/data/leonida_hustle/save.ini)
// 100% Isolated from Jason & Lucia's GTA VI Story Mode Saves
// ============================================================================
struct BusinessState {
    int clean_cash = 1500;
    int dirty_cash = 0;
    int xp = 0;
    int rank = 1; // 1: Corner Runner -> 5: Cartel Boss
    int raw_units = 0;
    int packed_units = 0;
    int quality = 65;
    int dealers = 0;
    int heat = 0;
};

static BusinessState g_Biz;
static const char* SAVE_DIR = "/data/leonida_hustle";
static const char* SAVE_FILE = "/data/leonida_hustle/save.ini";

static void SaveBusiness() {
    mkdir(SAVE_DIR, 0777);
    FILE* f = std::fopen(SAVE_FILE, "w");
    if (!f) return;
    std::fprintf(f, "clean_cash=%d\ndirty_cash=%d\nxp=%d\nrank=%d\nraw_units=%d\npacked_units=%d\nquality=%d\ndealers=%d\nheat=%d\n",
        g_Biz.clean_cash, g_Biz.dirty_cash, g_Biz.xp, g_Biz.rank,
        g_Biz.raw_units, g_Biz.packed_units, g_Biz.quality, g_Biz.dealers, g_Biz.heat);
    std::fclose(f);
}

static void LoadBusiness() {
    FILE* f = std::fopen(SAVE_FILE, "r");
    if (!f) { SaveBusiness(); return; }
    char line[128];
    while (std::fgets(line, sizeof(line), f)) {
        std::sscanf(line, "clean_cash=%d", &g_Biz.clean_cash);
        std::sscanf(line, "dirty_cash=%d", &g_Biz.dirty_cash);
        std::sscanf(line, "xp=%d", &g_Biz.xp);
        std::sscanf(line, "rank=%d", &g_Biz.rank);
        std::sscanf(line, "raw_units=%d", &g_Biz.raw_units);
        std::sscanf(line, "packed_units=%d", &g_Biz.packed_units);
        std::sscanf(line, "quality=%d", &g_Biz.quality);
        std::sscanf(line, "dealers=%d", &g_Biz.dealers);
        std::sscanf(line, "heat=%d", &g_Biz.heat);
    }
    std::fclose(f);
}

// Check if ps5debug NG (port 2812) is reachable locally on PS5
static bool CheckPs5DebugLocal() {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(2812);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    bool ok = (connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    close(sock);
    return ok;
}

int main() {
    LoadBusiness();
    bool dbg_ok = CheckPs5DebugLocal();

    char banner[256];
    std::snprintf(banner, sizeof(banner),
        "Leonida Hustle Native PS5 ELF Online!\nClean: $%d | Dirty: $%d | Rank: %d | ps5debug: %s",
        g_Biz.clean_cash, g_Biz.dirty_cash, g_Biz.rank, dbg_ok ? "Connected" : "Waiting");
    Ps5Notify(banner);

    // Background daemon loop (stays alive alongside Leonida Menu without colliding on 0x9200000000)
    int tick = 0;
    while (true) {
        usleep(250000); // 250ms
        tick++;
        if (tick % 240 == 0 && g_Biz.dealers > 0 && g_Biz.packed_units > 0) {
            int sold = (g_Biz.dealers < g_Biz.packed_units) ? g_Biz.dealers : g_Biz.packed_units;
            int earned = sold * (95 + g_Biz.quality);
            g_Biz.packed_units -= sold;
            g_Biz.dirty_cash += earned;
            g_Biz.xp += sold * 15;
            SaveBusiness();

            char msg[192];
            std::snprintf(msg, sizeof(msg), "Leonida Hustle: Dealers moved %d packs (+$%d Dirty Cash)", sold, earned);
            Ps5Notify(msg);
        }
    }
    return 0;
}
