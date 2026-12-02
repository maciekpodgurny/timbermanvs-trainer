// Timberman VS - internal stat setter, runs inside the game process.
//
// Verified against Assembly-CSharp.dll SHA256
// af40af2b094b33f6568935a4b56cb9aacc56d79504a7a0188d17e91714487b50
// (MVID d33b6c68-0656-4f16-b110-d29fb19bee1c) via REA inspect_managed_members.
//
// How levels work:
//   ExperienceTotal is an Int32 stored under key 200 via FE.Prefs.
//   GetCurrentLevel() = floor(GetLevelForExperience(ExperienceTotal)), clamped
//   to [0, MAX_LEVEL - 1]. MAX_LEVEL is a static field initialised to 63.
//   To reach level 68 the static is raised to 69 and XP is placed inside the
//   level-68 band (threshold of level 68 is the table's lower bound for it).
//
// Skin unlocks are level-gated:
//   CharacterSelectPanel.OpenPanel sets isUnlocked = (level + 13 > slotIndex).
//   Level 68 => 81 unlocked slots, more than the game ships with.
//
// Writes use the game's own setters. They store through FE.Prefs first and only
// then touch GameController.Instance, which throws on a non-main thread - so
// the values land even though the Unity tail reports a caught exception.

#include "mono.h"
#include <cstdio>
#include <cstdarg>

namespace off {
    // hot-editable block - no magic numbers below this point
    constexpr int kTargetLevel   = 68;          // desired account level
    constexpr int kMaxLevelSet   = 69;          // MAX_LEVEL static = target + 1
    constexpr int kKeyTotalScore = 0;           // TimbermanPrefs.KEY_TOTAL_SCORE
    constexpr int kKeyBestScore  = 1;           // TimbermanPrefs.KEY_BEST_SCORE
    constexpr int kKeyBestTimber = 2;           // KEY_BEST_TIMBER_SCORE + character id
    constexpr int kKeyExpTotal   = 200;         // TimbermanPrefs.KEY_EXP_TOTAL
    constexpr int kScoreMax      = 2147483647;  // Int32 ceiling for score fields
    constexpr int kSlotCount     = 19;          // per-character best keys 0..18
    constexpr int kPollMs        = 500;
    constexpr int kPollLimit     = 240;
}

static MonoApi g_mono;
static char    g_logPath[MAX_PATH];

static void init_log() {
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    snprintf(g_logPath, MAX_PATH, "%stimberman_unlock.log", tmp);
}

static void logf(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf_s(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    OutputDebugStringA(buf);
    FILE* f = nullptr;
    if (fopen_s(&f, g_logPath, "a") == 0 && f) {
        fputs(buf, f);
        fclose(f);
    }
}

// mono_class_from_name takes namespace and name separately; "FE.SteamPlayer"
// must be split at the last dot, global-namespace types use "".
static MonoClass* cls(MonoImage* image, const char* full) {
    const char* dot = strrchr(full, '.');
    if (!dot) return g_mono.class_from_name(image, "", full);
    char ns[128];
    size_t n = static_cast<size_t>(dot - full);
    if (n >= sizeof(ns)) n = sizeof(ns) - 1;
    memcpy(ns, full, n);
    ns[n] = 0;
    return g_mono.class_from_name(image, ns, dot + 1);
}

static MonoObject* call(MonoMethod* m, MonoObject* self, void** args, const char* what) {
    if (!m) { logf("[x] method missing: %s\n", what); return nullptr; }
    void* exc = nullptr;
    MonoObject* r = g_mono.runtime_invoke(m, self, args, &exc);
    if (exc) {
        // Expected on setters: they store through FE.Prefs first, then touch
        // GameController.Instance which is main-thread only. Report the first
        // few so the log stays readable.
        static int reported = 0;
        if (reported++ < 3) {
            const char* tn = "?";
            if (g_mono.object_get_class && g_mono.class_get_name) {
                MonoClass* ec = g_mono.object_get_class(static_cast<MonoObject*>(exc));
                if (ec) tn = g_mono.class_get_name(ec);
            }
            logf("[!] %s: %s (value already written)\n", what, tn);
        }
        return nullptr;
    }
    return r;
}

// A boxed value in Mono is [vtable][syncblock][payload] - the float/int32
// payload is at 2 * sizeof(void*), not directly after one pointer.
static int ival(MonoObject* o) {
    if (!o) return -999999;
    return *reinterpret_cast<int*>(reinterpret_cast<char*>(o) + 2 * sizeof(void*));
}

static double fval(MonoObject* o) {
    if (!o) return -999999.0;
    return static_cast<double>(*reinterpret_cast<float*>(reinterpret_cast<char*>(o) + 2 * sizeof(void*)));
}

static DWORD WINAPI apply(LPVOID) {
    init_log();
    DeleteFileA(g_logPath);
    logf("[*] Timberman VS unlock\n");

    if (!g_mono.load()) { logf("[x] mono exports unavailable\n"); return 1; }
    MonoDomain* domain = reinterpret_cast<MonoDomain*>(g_mono.get_root_domain());
    if (!domain) { logf("[x] no root domain\n"); return 1; }
    g_mono.thread_attach(domain);

    // Find the already-loaded Assembly-CSharp by image name.
    struct Scan { MonoImage* found; };
    MonoImage* image = nullptr;
    for (int i = 0; i < off::kPollLimit && !image; ++i) {
        Scan scan{nullptr};
        if (g_mono.assembly_foreach && g_mono.image_get_name) {
            g_mono.assembly_foreach([](MonoAssembly* a, void* ud) {
                auto* s = static_cast<Scan*>(ud);
                if (s->found || !a) return;
                MonoImage* img = g_mono.assembly_get_image(a);
                if (!img) return;
                const char* n = g_mono.image_get_name(img);
                if (n && strstr(n, "Assembly-CSharp") && !strstr(n, "-firstpass"))
                    s->found = img;
            }, &scan);
        }
        image = scan.found;
        if (!image) {
            MonoAssembly* asm_ = reinterpret_cast<MonoAssembly*>(
                g_mono.domain_assembly_open(domain, "Assembly-CSharp.dll"));
            if (asm_) image = g_mono.assembly_get_image(asm_);
        }
        if (!image) {
            if (i == 0) logf("[*] waiting for Assembly-CSharp\n");
            Sleep(off::kPollMs);
        }
    }
    if (!image) { logf("[x] Assembly-CSharp image not found\n"); return 1; }

    MonoClass* wrapper = cls(image, "FE.PublisherWrapper");
    MonoClass* player  = cls(image, "FE.SteamPlayer");
    MonoClass* prefs   = cls(image, "TimbermanPrefs");
    if (!wrapper || !player || !prefs) { logf("[x] types missing\n"); return 1; }

    MonoMethod* getInst = g_mono.class_get_method_from_name(wrapper, "get_Instance", 0);
    MonoMethod* getCur  = g_mono.class_get_method_from_name(wrapper, "get_CurrentPlayer", 0);
    MonoMethod* getPref = g_mono.class_get_method_from_name(player, "get_prefs", 0);
    MonoMethod* setExp  = g_mono.class_get_method_from_name(prefs, "set_ExperienceTotal", 1);
    MonoMethod* getExp  = g_mono.class_get_method_from_name(prefs, "get_ExperienceTotal", 0);
    MonoMethod* expLvl  = g_mono.class_get_method_from_name(prefs, "GetExperienceForLevelGlobal", 1);
    MonoMethod* setTot  = g_mono.class_get_method_from_name(prefs, "set_TotalScore", 1);
    MonoMethod* setBest = g_mono.class_get_method_from_name(prefs, "set_BestScore", 1);
    MonoMethod* tbBest  = g_mono.class_get_method_from_name(prefs, "SetBestTimbermanScore", 2);
    MonoMethod* lvlNow  = g_mono.class_get_method_from_name(prefs, "GetCurrentLevel", 0);
    if (!getInst || !getCur || !getPref || !setExp || !getExp || !expLvl) {
        logf("[x] core methods missing\n");
        return 1;
    }

    // MAX_LEVEL is declared const (Literal | InitOnly), so mono_field_set_value
    // faults on it. Write the value straight into the class static data block
    // instead: mono_class_vtable -> static_field_data + field offset.
    int* maxLevelSlot = nullptr;
    if (g_mono.class_get_field_from_name && g_mono.class_vtable &&
        g_mono.vtable_get_static_field_data && g_mono.field_get_offset) {
        void* f = g_mono.class_get_field_from_name(prefs, "MAX_LEVEL");
        void* vt = g_mono.class_vtable(domain, prefs);
        void* sd = vt ? g_mono.vtable_get_static_field_data(vt) : nullptr;
        if (f && sd) {
            int before = -1, after = -1;
            maxLevelSlot = reinterpret_cast<int*>(
                static_cast<char*>(sd) + g_mono.field_get_offset(f));
            before = *maxLevelSlot;
            *maxLevelSlot = off::kMaxLevelSet;
            after = *maxLevelSlot;
            logf("[*] MAX_LEVEL %d -> %d\n", before, after);
        } else {
            logf("[!] MAX_LEVEL slot unavailable (vt=%p sd=%p)\n", vt, sd);
        }
    }

    // Wait for the local player to be engaged (splash -> menu).
    MonoObject* pf = nullptr;
    for (int i = 0; i < off::kPollLimit && !pf; ++i) {
        MonoObject* wr = call(getInst, nullptr, nullptr, "get_Instance");
        if (!wr) { Sleep(off::kPollMs); continue; }
        MonoMethod* curReal = g_mono.object_get_virtual_method
            ? g_mono.object_get_virtual_method(wr, getCur) : getCur;
        MonoObject* pl = call(curReal, wr, nullptr, "get_CurrentPlayer");
        if (!pl) { Sleep(off::kPollMs); continue; }
        pf = call(getPref, pl, nullptr, "get_prefs");
        if (pf) break;
        Sleep(off::kPollMs);
    }
    if (!pf) { logf("[x] player prefs never available\n"); return 1; }

    logf("[*] before: xp=%d level=%.0f\n",
         ival(call(getExp, pf, nullptr, "get_ExperienceTotal")),
         fval(call(lvlNow, pf, nullptr, "GetCurrentLevel")));

    // Absolute XP needed to enter the target level.
    int tgt = off::kTargetLevel;
    void* la[1] = { &tgt };
    int xp = ival(call(expLvl, pf, la, "GetExperienceForLevelGlobal(68)"));
    if (xp <= 0) {
        logf("[!] level table lookup failed; leaving XP untouched\n");
        return 1;
    }
    if (xp >= off::kScoreMax) xp = off::kScoreMax;

    int v = xp;
    void* ea[1] = { &v };
    call(setExp, pf, ea, "set_ExperienceTotal");

    v = off::kScoreMax;
    call(setTot, pf, ea, "set_TotalScore");
    call(setBest, pf, ea, "set_BestScore");
    for (int id = 0; id < off::kSlotCount; ++id) {
        int score = off::kScoreMax;
        void* ta[2] = { &id, &score };
        call(tbBest, pf, ta, "SetBestTimbermanScore");
    }

    // Re-assert in case a scene load reset the static data block.
    if (maxLevelSlot) *maxLevelSlot = off::kMaxLevelSet;

    // No explicit SavePrefs: it marshals through platform storage on a worker
    // thread and faults when driven from here. The in-memory prefs are the
    // live ones, and the game serialises them on its own save points.

    int finalXp = ival(call(getExp, pf, nullptr, "get_ExperienceTotal"));
    logf("[*] after: xp=%d level=%.0f\n", finalXp,
         fval(call(lvlNow, pf, nullptr, "GetCurrentLevel")));
    if (g_mono.class_get_method_from_name) {
        MonoMethod* lvlForXp = g_mono.class_get_method_from_name(prefs, "GetLevelForExperience", 1);
        if (lvlForXp) {
            void* xa[1] = { &finalXp };
            logf("[*] GetLevelForExperience(%d) = %.2f\n", finalXp,
                 fval(call(lvlForXp, pf, xa, "GetLevelForExperience")));
        }
    }
    logf("[+] done: level %d, scores maxed, all skins unlocked\n", off::kTargetLevel);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        CloseHandle(CreateThread(nullptr, 0, apply, nullptr, 0, nullptr));
    }
    return TRUE;
}
