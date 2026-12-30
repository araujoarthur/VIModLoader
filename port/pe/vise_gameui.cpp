// Partial VISE GameUI bridge. The loader persists its virtual files alongside
// other mod data. There is no story-slot notification API on this host, so
// expose a single independent profile at generation zero.
#include "vise_core.h"
#include "vfs.h"
#include <string.h>

namespace vp {
namespace pe {
bool tick_thread();
namespace {
constexpr char kProfile[] = "scripts/.data/vise-blobs.bin";
constexpr uint32_t kNames = 16, kPayload = 4096, kName = 64;
constexpr uint64_t kGeneration = 0;
struct Page {
    char name[kName + 1];
    char data[kPayload];
    uint32_t size;
};
struct Profile {
    uint32_t format, count;
    Page pages[kNames];
};
constexpr uint32_t kFormat = 0x31425356; // VSB1, little endian
Profile g_profile;
bool g_loaded;
uint32_t length(const char* name) {
    if (!name) return 0;
    for (uint32_t i = 0; i <= kName; ++i) {
        if (!name[i]) return i;
        if (name[i] < ' ' || name[i] > '~') return 0;
    }
    return 0;
}
size_t bytes(uint32_t n) { return offsetof(Profile, pages) + n * sizeof(Page); }
bool load() {
    if (g_loaded) return true;
    VfsStat stat;
    if (vfs_stat(kProfile, &stat)) {
        if (stat.size < bytes(0) || stat.size > sizeof(Profile)) return false;
        const VfsFile* f = vfs_bring(kProfile);
        if (!f || f->size != stat.size || !f->data) return false;
        memcpy(&g_profile, f->data, f->size);
        if (g_profile.format != kFormat || g_profile.count > kNames || bytes(g_profile.count) != f->size) return false;
        for (uint32_t i = 0; i < g_profile.count; ++i) {
            const Page& p = g_profile.pages[i];
            if (!length(p.name) || p.size > kPayload) return false;
            for (uint32_t j = 0; j < i; ++j) if (!strcmp(g_profile.pages[j].name, p.name)) return false;
        }
    } else {
        g_profile.format = kFormat;
        g_profile.count = 0;
    }
    g_loaded = true;
    return true;
}
Page* find(const char* name) {
    for (uint32_t i = 0; i < g_profile.count; ++i)
        if (!strcmp(name, g_profile.pages[i].name)) return &g_profile.pages[i];
    return nullptr;
}

VISE_CALL vise_status_t get(void* ctx, const char* name, uint64_t* generation, char* dst,
                            uint32_t capacity, uint32_t* size, int32_t* present) {
    if (!ctx || !length(name) || !generation || !size || !present || (!dst && capacity)) return VISE_ERR_INVALID_ARG;
    if (!tick_thread()) return VISE_ERR_UNAVAILABLE;
    *generation = kGeneration;
    *size = 0;
    *present = -1;
    if (!load()) return VISE_OK; // An unreadable file must never appear empty.
    const Page* p = find(name);
    if (!p) {
        if (g_profile.count == kNames) return VISE_ERR_OUT_OF_MEMORY;
        *present = 0;
        return VISE_OK;
    }
    if (p->size > capacity) return VISE_ERR_OUT_OF_MEMORY;
    if (p->size) memcpy(dst, p->data, p->size);
    *size = p->size;
    *present = 1;
    return VISE_OK;
}
VISE_CALL vise_status_t set(void* ctx, const char* name, uint64_t generation, const char* data, uint32_t size) {
    const uint32_t n = length(name);
    if (!ctx || !n || size > kPayload || (size && !data)) return VISE_ERR_INVALID_ARG;
    if (!tick_thread()) return VISE_ERR_UNAVAILABLE;
    if (generation != kGeneration || !load()) return VISE_ERR_NOT_FOUND;
    Page* p = find(name);
    if (!p) {
        if (g_profile.count == kNames) return VISE_ERR_OUT_OF_MEMORY;
        p = &g_profile.pages[g_profile.count++];
        memset(p, 0, sizeof *p);
        memcpy(p->name, name, n);
    } else if (size == p->size && (!size || !memcmp(p->data, data, size))) return VISE_OK;
    if (size < p->size) memset(p->data + size, 0, p->size - size);
    if (size) memcpy(p->data, data, size);
    p->size = size;
    if (vfs_write(kProfile, &g_profile, bytes(g_profile.count))) return VISE_OK;
    g_loaded = false; // Reload the last accepted snapshot, never the rejected edit.
    return VISE_ERR_OUT_OF_MEMORY;
}

VISE_CALL vise_status_t describe(void*, const char** out) {
    if (!out) return VISE_ERR_INVALID_ARG;
    *out = "VicePort: independent VFS profile, phone tiles and open state";
    return VISE_OK;
}
VISE_CALL vise_status_t phone_open(void*, int32_t* out) {
    if (!out) return VISE_ERR_INVALID_ARG;
    const auto open = vicehook_fn<int>("phoneScreenOpen");
    if (!tick_thread() || !open) return VISE_ERR_UNAVAILABLE;
    *out = open() != 0;
    return VISE_OK;
}
VISE_CALL vise_status_t add_app(void*, const char* name, const char*, uint64_t icon, uint32_t* out) {
    if (!out || !name || !*name) return VISE_ERR_INVALID_ARG;
    *out = 0;
    const auto add = vicehook_fn<int, uint32_t, uint64_t>("phoneAppAdd");
    if (!tick_thread() || !add) return VISE_ERR_UNAVAILABLE;
    // Stable app IDs, also usable by native presenters listening for phone_select.
    uint32_t id = 2166136261u;
    for (int i = 0; name[i]; ++i) {
        if (i >= 255) return VISE_ERR_INVALID_ARG;
        id = (id ^ static_cast<uint8_t>(name[i])) * 16777619u;
    }
    if (!id || !add(id, icon ? icon : 0x7F76BAFA77B67264ull)) return VISE_ERR_UNAVAILABLE;
    *out = id;
    return VISE_OK;
}
VISE_CALL vise_status_t remove_app(void*, uint32_t id) {
    const auto remove = vicehook_fn<int, uint32_t>("phoneAppRemove");
    if (!tick_thread() || !remove) return VISE_ERR_UNAVAILABLE;
    return remove(id) ? VISE_OK : VISE_ERR_NOT_FOUND;
}
}
const vise_gameui_api_v1* vise_gameui_table() {
    static vise_gameui_api_v1 api{};
    if (!api.size) {
        api.size = offsetof(vise_gameui_api_v1, save_data_set) + sizeof api.save_data_set;
        api.version = VISE_GAMEUI_API_VERSION;
        api.available = 1;
        api.ctx = &g_profile;
        api.status = describe;
        api.save_data_get = get;
        api.save_data_set = set;
        api.phone_is_open = phone_open;
        api.phone_app_add = add_app;
        api.phone_app_remove = remove_app;
    }
    return &api;
}
int vise_gameui_copy(void* dst, uint32_t capacity) {
    if (!dst || capacity < sizeof(uint32_t)) return 0;
    const auto* api = vise_gameui_table();
    const uint32_t n = capacity < api->size ? capacity : api->size;
    memcpy(dst, api, n);
    memcpy(dst, &n, sizeof n);
    return 1;
}
}
}
