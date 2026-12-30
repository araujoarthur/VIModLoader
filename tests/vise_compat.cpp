// Host-only integration test. Links the production native registry, GameUI
// callbacks and VFS. Stubs are only for unavailable platform services.
#include "vise_core.h"
#include "vfs.h"
#include "vfs_disk.h"
#include "../host/core/money.h"
#include "../host/core/game_hash.h"
#include <cassert>
#include <cstdio>
#include <cstring>
namespace vp {
static bool onTick = true, refuse, delayed;
static int64_t wallet = 999, checking = 65001;
static uint32_t clockMs, tile, changes;
uint32_t host_ms() { return clockMs; }
bool host_start_script(void(*)(), bool) { return false; }
bool pose_possible() { return false; }
int disk_find(const char*) { return -1; }
VpDiskFile* disk_at(int) { return nullptr; }
int64_t disk_read(int, uint64_t, void*, size_t) { return -1; }
int64_t& amount(Account a) { return a == Account::Cash ? wallet : checking; }
MoneyResult money_balance(Account a, int64_t* n) { *n = amount(a); return MoneyResult::Ok; }
MoneyResult money_room(Account a, int64_t n, int64_t* fits) {
    auto space = (a == Account::Cash ? 20000 : 1000000) - amount(a);
    *fits = n < space ? n : space;
    return MoneyResult::Ok;
}
MoneyResult money_take(Account a, int64_t n) {
    assert(n > 0 && amount(a) >= n);
    if (refuse) return MoneyResult::Refused;
    if (!delayed) amount(a) -= n;
    ++changes;
    return MoneyResult::Ok;
}
MoneyResult money_give(Account a, int64_t n, int64_t* given) {
    amount(a) += n; *given = n; ++changes; return MoneyResult::Ok;
}
namespace pe {
bool tick_thread() { return onTick; }
bool thread_yield(uint32_t) { return false; }
const int kPoseOwnCount = 0;
const ViseOwn kPoseOwn[] = {{}};
static int VP_MS open() { return 1; }
static int VP_MS add(uint32_t id, uint64_t icon) { assert(icon); tile = id; return 1; }
static int VP_MS remove(uint32_t id) { assert(tile == id); tile = 0; return 1; }
void* vicehook_row(const char* name) {
    if (!strcmp(name, "phoneScreenOpen")) return reinterpret_cast<void*>(open);
    if (!strcmp(name, "phoneAppAdd")) return reinterpret_cast<void*>(add);
    if (!strcmp(name, "phoneAppRemove")) return reinterpret_cast<void*>(remove);
    return nullptr;
}
}
}
extern "C" int spawnVehicle() { return 0; }
extern "C" int spawnPed() { return 0; }
extern "C" int spawnObject() { return 0; }
using namespace vp;
using namespace vp::pe;
static int64_t invoke(const char* name, uint64_t hash, int count, int64_t a=0, int64_t b=0) {
    assert(vise_own_id({name, strlen(name)}) == hash);
    vise_native_ctx_v1 c{};
    c.size = sizeof c; c.arg_count = count; c.args[0] = a; c.args[1] = b;
    vise_status_t status;
    assert(vise_own_call(hash, &c, &status));
    assert(status == VISE_OK && c.return_count == 1);
    return int64_t(c.returns[0]);
}
int main(int argc, char** argv) {
    if (argc == 2) {
        constexpr auto path = "scripts/.data/vise-blobs.bin";
        const auto* api = vise_gameui_table();
        const bool corrupt = !strcmp(argv[1],"corrupt");
        FILE* file = fopen("profile.bin","rb");
        assert(file);
        static char bytes[70000];
        const size_t length = fread(bytes,1,sizeof bytes,file);
        fclose(file);
        assert(length > 4096 && vfs_write(path,bytes,length - (corrupt ? 1 : 0)));
        uint64_t gen;
        int32_t present;
        uint32_t size;
        char dst[4096]{};
        assert(api->save_data_get(api->ctx,"Test",&gen,dst,sizeof dst,&size,&present) == VISE_OK);
        if (corrupt) {
            assert(present == -1 && size == 0);
            assert(api->save_data_set(api->ctx,"Test",gen,"X",1) == VISE_ERR_NOT_FOUND);
            assert(vfs_find(path)->size == length-1);
            puts("PASS truncated VFS snapshot refused and preserved");
        } else {
            assert(present == 1 && size == sizeof dst && dst[0] == 42 && dst[4095] == 101);
            puts("PASS persisted VFS snapshot in a fresh process");
        }
        return 0;
    }
    auto cash = [](uint32_t bucket, int64_t n) { return invoke("VISE::_ADD_CASH", 0x5649534543415331ull,2,bucket,n); };
    auto debit = [](int64_t n) { return invoke("VISE::_BANK_DEBIT",0x56495345424b4442ull,1,n); };
    auto credit = [](int64_t n) { return invoke("VISE::_BANK_CREDIT",0x56495345424b4352ull,1,n); };
    assert(cash(kHashWallet,0) == 999 && cash(kHashBuckMe,0) == 65001 && !changes);
    assert(cash(123,1000) == -1 && cash(kHashWallet,INT64_MIN) == -1 && !changes);
    assert(debit(-1) == -1 && debit(0) == -1 && credit(INT64_MAX) == -1 && !changes);
    assert(debit(65002) == 0 && !changes);
    refuse = true;
    assert(debit(25000) == -1 && !changes);
    refuse = false; delayed = true;
    assert(debit(25000) == 25000 && debit(25000) == -1 && changes == 1);
    delayed = false; checking -= 25000;
    assert(debit(40000) == 40000 && checking == 1 && changes == 2);
    assert(invoke("VISE::_BANK_ROOM",0x56495345424b524dull,0) == 999999);
    assert(credit(25000) == 25000 && checking == 25001);
    assert(cash(kHashWallet,-999) == 0 && cash(kHashWallet,20001) == 20000);
    assert(cash(kHashWallet,1) == 20000 && wallet == 20000);
    vise_native_ctx_v1 c{};
    vise_status_t status;
    assert(vise_own_call(0x56495345424b4442ull, &c, &status) && status == VISE_ERR_INVALID_ARG);
    puts("PASS native names, SDK hashes, wallet, debit, credit, delayed settlement and refusal");

    const auto* api = vise_gameui_table();
    uint32_t size = 0;
    assert(vise_gameui_copy(&size, sizeof size) && size == sizeof size);
    assert(!vise_gameui_copy(&size,2));
    assert(api->size >= offsetof(vise_gameui_api_v1, save_data_set) + sizeof api->save_data_set);
    auto* ctx = api->ctx;
    int32_t present = 0;
    uint64_t gen = ~0ull;
    char buffer[4096]{};
    auto get = [&](const char* name) { return api->save_data_get(ctx,name,&gen,buffer,sizeof buffer,&size,&present); };
    auto set = [&](const char* name, uint32_t n) { return api->save_data_set(ctx,name,gen,buffer,n); };
    assert(get("Test") == VISE_OK && !present && gen == 0);
    buffer[0] = 42; buffer[4095] = 101;
    assert(set("Test",4096) == VISE_OK);
    memset(buffer,0,sizeof buffer);
    assert(get("Test") == VISE_OK && present && size == 4096 && buffer[0] == 42 && buffer[4095] == 101);
    assert(set("Test",4097) == VISE_ERR_INVALID_ARG && get("bad\n") == VISE_ERR_INVALID_ARG);
    assert(api->save_data_set(ctx,"Test",gen+1,"X",1) == VISE_ERR_NOT_FOUND);
    assert(api->save_data_get(ctx,"Test",&gen,buffer,4,&size,&present) == VISE_ERR_OUT_OF_MEMORY);
    for (int i=0; i<15; ++i) { char name[] = "A"; name[0] += i; assert(set(name,0) == VISE_OK); }
    assert(set("Extra",1) == VISE_ERR_OUT_OF_MEMORY && get("A") == VISE_OK && present && !size);
    const auto* snapshot = vfs_find("scripts/.data/vise-blobs.bin");
    FILE* file = fopen("profile.bin","wb");
    assert(snapshot && file && fwrite(snapshot->data,1,snapshot->size,file)==snapshot->size);
    fclose(file);
    assert(api->phone_is_open(ctx,&present) == VISE_OK && present);
    uint32_t id = 0;
    assert(api->phone_app_add(ctx,"test","Test",0,&id) == VISE_OK && id && id == tile);
    assert(api->phone_app_remove(ctx,id) == VISE_OK && !tile);
    onTick = false;
    assert(get("Test") == VISE_ERR_UNAVAILABLE && set("Test",1) == VISE_ERR_UNAVAILABLE);
    puts("PASS GameUI ABI, binary VFS pages, generation, quotas, thread guard and phone callbacks");
}
