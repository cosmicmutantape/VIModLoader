#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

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
    int xp;
    int rank;
    int raw_units;
    int packed_units;
    int quality;
    int dealers;
    int heat;
};

static struct BusinessState g_Biz = { 1500, 0, 0, 1, 0, 0, 65, 0, 0 };
static const char* SAVE_DIR = "/data/leonida_hustle";
static const char* SAVE_FILE = "/data/leonida_hustle/save.ini";

static void SaveBusiness(void) {
    mkdir(SAVE_DIR, 0777);
    FILE* f = fopen(SAVE_FILE, "w");
    if (!f) return;
    fprintf(f, "clean_cash=%d\ndirty_cash=%d\nxp=%d\nrank=%d\nraw_units=%d\npacked_units=%d\nquality=%d\ndealers=%d\nheat=%d\n",
        g_Biz.clean_cash, g_Biz.dirty_cash, g_Biz.xp, g_Biz.rank,
        g_Biz.raw_units, g_Biz.packed_units, g_Biz.quality, g_Biz.dealers, g_Biz.heat);
    fclose(f);
}

static void LoadBusiness(void) {
    FILE* f = fopen(SAVE_FILE, "r");
    if (!f) { SaveBusiness(); return; }
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        sscanf(line, "clean_cash=%d", &g_Biz.clean_cash);
        sscanf(line, "dirty_cash=%d", &g_Biz.dirty_cash);
        sscanf(line, "xp=%d", &g_Biz.xp);
        sscanf(line, "rank=%d", &g_Biz.rank);
        sscanf(line, "raw_units=%d", &g_Biz.raw_units);
        sscanf(line, "packed_units=%d", &g_Biz.packed_units);
        sscanf(line, "quality=%d", &g_Biz.quality);
        sscanf(line, "dealers=%d", &g_Biz.dealers);
        sscanf(line, "heat=%d", &g_Biz.heat);
    }
    fclose(f);
}

static bool CheckPs5DebugLocal(void) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(2812);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    bool ok = (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) == 0);
    close(sock);
    return ok;
}

int main(void) {
    LoadBusiness();
    bool dbg_ok = CheckPs5DebugLocal();

    char banner[256];
    snprintf(banner, sizeof(banner),
        "Leonida Hustle Native PS5 ELF Online!\nClean: $%d | Dirty: $%d | Rank: %d | ps5debug: %s",
        g_Biz.clean_cash, g_Biz.dirty_cash, g_Biz.rank, dbg_ok ? "Connected" : "Waiting");
    Ps5Notify(banner);

    int tick = 0;
    while (true) {
        usleep(250000);
        tick++;
        if (tick % 240 == 0 && g_Biz.dealers > 0 && g_Biz.packed_units > 0) {
            int sold = (g_Biz.dealers < g_Biz.packed_units) ? g_Biz.dealers : g_Biz.packed_units;
            int earned = sold * (95 + g_Biz.quality);
            g_Biz.packed_units -= sold;
            g_Biz.dirty_cash += earned;
            g_Biz.xp += sold * 15;
            SaveBusiness();

            char msg[192];
            snprintf(msg, sizeof(msg), "Leonida Hustle: Dealers moved %d packs (+$%d Dirty Cash)", sold, earned);
            Ps5Notify(msg);
        }
    }
    return 0;
}
