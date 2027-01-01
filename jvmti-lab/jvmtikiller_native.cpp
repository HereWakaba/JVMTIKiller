#include <jni.h>
#include <jvmti.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <intrin.h>
#include <objbase.h>
#include <wincodec.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <d3dcompiler.h>

#include "classfile_access.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

static JavaVM* g_vm = nullptr;
static jvmtiEnv* g_env = nullptr;
static jvmtiInterface_1_* g_table = nullptr;
static volatile bool g_installed = false;
static bool g_log_class_hooks = false;
static bool g_log_all_jvmti = false;
static JNIInvokeInterface_* g_invoke_table = nullptr;
static volatile LONG g_self_heal_count = 0;
static ULONGLONG g_last_drift_log = 0;
static ULONGLONG g_self_heal_delay_ms = 5000;
static ULONGLONG g_self_heal_suspended_until = 0;
static ULONGLONG g_self_heal_window_started = 0;
static volatile LONG g_self_heal_window_count = 0;
// The primary JVMTI callback set is re-asserted by a dedicated guard thread.
// Other agents in the process are allowed to manage their own JVMTI envs, but
// they must not disable the class-file hook or replace the callbacks of this
// env.  The guard only restores our own state, so third-party transforms keep
// being discarded exactly as before.
static jvmtiEventCallbacks g_primary_callbacks{};
static volatile LONG g_primary_callbacks_ready = 0;
static volatile LONG g_cflh_guard_restores = 0;
static HANDLE g_log_file = INVALID_HANDLE_VALUE;
static wchar_t g_log_path[MAX_PATH]{};
// Logging must never make a caller wait on disk I/O or on another thread.
// A foreign module is free to suspend arbitrary threads (including a thread
// that happens to be writing the log); if producers held a process-wide lock
// while writing, every later hook call would deadlock behind that suspended
// thread.  Producers therefore only claim a bounded in-memory slot and a
// dedicated writer thread drains slots into the file.  When every slot is
// busy the line is dropped instead of blocking the caller.
static constexpr size_t kJVMTIKillerLogSlotCount = 512;
static constexpr size_t kJVMTIKillerLogLineBytes = 3320;
struct JvmtiKillerLogSlot {
    volatile LONG state;  // 0 = free, 1 = being filled, 2 = ready to drain
    DWORD length;
    char data[kJVMTIKillerLogLineBytes];
};
static JvmtiKillerLogSlot g_log_slots[kJVMTIKillerLogSlotCount]{};
static volatile LONG g_log_writer_started = 0;
static HANDLE g_log_wakeup = nullptr;
static volatile LONG g_log_dropped = 0;
static std::mutex g_state_mutex;
static std::map<jvmtiEnv*, jvmtiEventClassFileLoadHook> g_class_hooks;
static std::mutex g_class_bytes_mutex;
static std::map<std::string, std::vector<unsigned char>> g_class_bytes;
static volatile LONG g_class_bytes_cached = 0;
static std::mutex g_getenv_log_mutex;
static std::map<std::pair<uintptr_t, jint>, ULONGLONG> g_getenv_last_log;
static bool g_restore_configured = false;
static bool g_restore_enabled = false;
static bool g_restore_all = false;
static bool g_suppress_class_hooks = true;
static std::set<std::string> g_restore_classes;
static std::mutex g_restore_mutex;
static std::map<std::string, std::vector<unsigned char>> g_baseline_bytes;
static volatile LONG g_suppressed_hooks = 0;
static std::set<jmethodID> g_eventbus_listener_methods;
static std::set<jmethodID> g_register_event_methods;
static std::set<jmethodID> g_shell_tooltip_methods;
static std::set<jmethodID> g_null_translation_methods;
// Registration interception (ForgeRegistry shells + EventBus listener guard)
// is opt-in.  It is enabled only when the extra parameter intercept=1 is
// supplied; the default is intercept=0 (disabled), so ordinary mods keep
// their items, entity attributes, tooltips and event/key handlers.
static bool g_intercept_enabled = false;
static bool g_agent_intercept = false;
static thread_local bool t_register_event_internal = false;
static bool g_force_kill_native_registered = false;
static std::set<jmethodID> g_damage_methods;
// Player state reads are short-circuited with JVMTI ForceEarlyReturn at a
// breakpoint on the method entry, before any body injected by another module
// can lie about the value.  While no forced death is active the player is
// defended with a normal full-health result (getHealth=20, isDeadOrDying=
// false, isAlive=true, shouldShowDeathScreen=false); while /forceKill's
// death screen is active getHealth is forced to 0.  The health method list
// is a fixed lock-free array because the breakpoint callback must never
// block on a mutex held by a thread the opponent might have suspended.
static jmethodID g_health_zero_methods[16]{};
static volatile LONG g_health_zero_method_count = 0;
static volatile LONG g_health_zero_forced = 0;
static jmethodID g_event_dispatch_method = nullptr;
static std::set<jmethodID> g_player_dead_methods;
static std::set<jmethodID> g_player_alive_methods;
static std::set<jmethodID> g_player_show_death_screen_methods;
static std::set<jmethodID> g_player_die_methods;
static jclass g_player_type_class = nullptr;
static jclass g_defense_living_entity_class = nullptr;
static jclass g_defense_local_player_class = nullptr;
static jclass g_defense_server_player_class = nullptr;
static volatile LONG g_player_defense_count = 0;
static jmethodID g_kill_command_method = nullptr;
static jmethodID g_packet_dispatch_method = nullptr;
static jclass g_clientbound_disconnect_class = nullptr;
static jclass g_server_packet_listener_class = nullptr;
static volatile LONG g_wrong_direction_disconnects = 0;
static volatile LONG g_eventbus_register_blocked = 0;
static volatile LONG g_native_death_screen_active = 0;
static volatile ULONGLONG g_native_death_screen_until = 0;
static ULONGLONG g_native_death_animation_start = 0;
static ULONGLONG g_native_death_last_paint = 0;
static void* g_glfw_window = nullptr;

struct EntryHookState {
    const char* name;
    void* target;
    unsigned char expected[8];
};

static EntryHookState g_entry_hooks[64]{};
static size_t g_entry_hook_count = 0;

struct HiddenClassCflhPatch {
    unsigned char* target;
    unsigned char expected[6];
    const char* signature;
};

static HiddenClassCflhPatch g_hidden_class_cflh_patch{};

static std::mutex g_private_env_mutex;
static std::set<jvmtiEnv*> g_private_envs;
static std::mutex g_native_neutral_mutex;
static std::set<std::wstring> g_native_neutral_paths;
static std::map<std::wstring, ULONGLONG> g_native_neutral_seen;
static std::map<std::wstring, unsigned char*> g_native_module_stubs;
static std::map<DWORD*, DWORD> g_native_export_slots;
static bool g_native_neutral_started = false;
static unsigned char* g_native_zero_stub = nullptr;
static unsigned char* g_native_success_stub = nullptr;
static unsigned char* g_native_failure_stub = nullptr;
static std::map<ULONG_PTR*, ULONG_PTR> g_api_iat_hooks;
static std::set<HMODULE> g_profiled_modules;
static std::mutex g_profile_mutex;
static std::set<std::wstring> g_profile_seen_symbols;
static std::map<std::wstring, ULONGLONG> g_profile_last_log;
static std::set<std::wstring> g_profile_scanned_imports;
static std::set<std::wstring> g_global_candidate_paths;
static std::map<std::wstring, unsigned int> g_profile_stack_counts;
static volatile LONG g_graphics_stack_events = 0;
static volatile LONG g_stack_samples = 0;
static bool g_stack_profiler_started = false;
struct NativeBridgeEntry {
    jobject klass;
    void* invoke;
};
static std::mutex g_native_bridge_mutex;
static std::vector<NativeBridgeEntry> g_native_bridges;
static ULONGLONG g_last_global_module_scan = 0;

static FARPROC(WINAPI* original_get_proc_address)(HMODULE, LPCSTR) = nullptr;
static HANDLE(WINAPI* original_create_thread)(LPSECURITY_ATTRIBUTES, SIZE_T,
        LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD) = nullptr;
static HMODULE(WINAPI* original_load_library_w)(LPCWSTR) = nullptr;
static HMODULE(WINAPI* original_load_library_a)(LPCSTR) = nullptr;
static FARPROC(WINAPI* original_wgl_get_proc_address)(LPCSTR) = nullptr;
static BOOL(WINAPI* original_swap_buffers)(HDC) = nullptr;
static void(WINAPI* original_glfw_swap_buffers)(void*) = nullptr;
static BOOL(WINAPI* original_wgl_swap_layer_buffers)(HDC, UINT) = nullptr;
static bool g_swap_buffers_hooked = false;
static bool g_glfw_swap_buffers_hooked = false;
static bool g_wgl_swap_layer_buffers_hooked = false;
static void(APIENTRY* original_gl_clear)(unsigned int) = nullptr;
static void(APIENTRY* original_gl_clear_color)(float, float, float, float) = nullptr;
static void(APIENTRY* original_gl_bind_framebuffer)(unsigned int, unsigned int) = nullptr;
static void(APIENTRY* original_gl_viewport)(int, int, int, int) = nullptr;
static void(APIENTRY* original_gl_scissor)(int, int, int, int) = nullptr;
static void(APIENTRY* original_gl_draw_arrays)(unsigned int, int, int) = nullptr;
static void(APIENTRY* original_gl_draw_elements)(unsigned int, int, unsigned int, const void*) = nullptr;
static void(APIENTRY* original_gl_draw_arrays_instanced)(unsigned int, int, int, int) = nullptr;
static void(APIENTRY* original_gl_draw_elements_instanced)(unsigned int, int, unsigned int, const void*, int) = nullptr;
static bool g_gl_clear_hooked = false;
static bool g_gl_clear_color_hooked = false;
static bool g_gl_bind_framebuffer_hooked = false;
static bool g_gl_viewport_hooked = false;
static bool g_gl_scissor_hooked = false;
static bool g_gl_draw_arrays_hooked = false;
static bool g_gl_draw_elements_hooked = false;
static bool g_gl_draw_arrays_instanced_hooked = false;
static bool g_gl_draw_elements_instanced_hooked = false;
static std::mutex g_graphics_hook_mutex;

static decltype(JNINativeInterface_::RegisterNatives) original_register_natives = nullptr;
static bool g_jni_register_hooked = false;
static std::wstring g_java_home_wide;

static decltype(jvmtiInterface_1_::RetransformClasses) original_retransform = nullptr;
static decltype(jvmtiInterface_1_::RedefineClasses) original_redefine = nullptr;
static decltype(jvmtiInterface_1_::AddCapabilities) original_add_capabilities = nullptr;
static decltype(jvmtiInterface_1_::GetCapabilities) original_get_capabilities = nullptr;
static decltype(jvmtiInterface_1_::SetEventCallbacks) original_set_callbacks = nullptr;
static decltype(jvmtiInterface_1_::SetEventNotificationMode) original_set_event_mode = nullptr;
static decltype(jvmtiInterface_1_::GenerateEvents) original_generate_events = nullptr;
static decltype(jvmtiInterface_1_::DisposeEnvironment) original_dispose = nullptr;
static decltype(JNIInvokeInterface_::GetEnv) original_get_env = nullptr;

static void install_jni_register_hook(JNIEnv* jni);
static void start_stack_profile_monitor();
static void start_window_title_monitor();

static void logf(const char* format, ...) {
    char body[3072];
    va_list args;
    va_start(args, format);
    vsnprintf(body, sizeof(body), format, args);
    va_end(args);

    SYSTEMTIME time;
    GetLocalTime(&time);
    char line[3320];
    int length = snprintf(
        line, sizeof(line),
        "[JVMTIKiller][%04u-%02u-%02u %02u:%02u:%02u.%03u][pid=%lu][tid=%lu] %s\n",
        time.wYear, time.wMonth, time.wDay,
        time.wHour, time.wMinute, time.wSecond, time.wMilliseconds,
        GetCurrentProcessId(), GetCurrentThreadId(), body);

    if (length <= 0) {
        return;
    }
    if (length > static_cast<int>(sizeof(line))) {
        length = static_cast<int>(sizeof(line));
    }

    if (InterlockedCompareExchange(&g_log_writer_started, 1, 1) == 1) {
        const size_t hash = (static_cast<size_t>(GetCurrentThreadId()) *
                             2654435761u) % kJVMTIKillerLogSlotCount;
        for (size_t probe = 0; probe < kJVMTIKillerLogSlotCount; ++probe) {
            JvmtiKillerLogSlot& slot =
                    g_log_slots[(hash + probe) % kJVMTIKillerLogSlotCount];
            if (InterlockedCompareExchange(&slot.state, 1, 0) != 0) {
                continue;
            }
            const DWORD copy = static_cast<DWORD>(
                    std::min(static_cast<size_t>(length), kJVMTIKillerLogLineBytes));
            memcpy(slot.data, line, copy);
            slot.length = copy;
            InterlockedExchange(&slot.state, 2);
            if (g_log_wakeup != nullptr) {
                SetEvent(g_log_wakeup);
            }
            return;
        }
        InterlockedIncrement(&g_log_dropped);
        return;
    }
    // Writer thread has not been started yet (or could not be started):
    // keep the old direct path so early start-up diagnostics are not lost.
    if (g_log_file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        if (!WriteFile(g_log_file, line, static_cast<DWORD>(length), &written, nullptr)) {
            fwrite(line, 1, static_cast<size_t>(length), stderr);
            fflush(stderr);
        }
    } else {
        fwrite(line, 1, static_cast<size_t>(length), stderr);
        fflush(stderr);
    }
}

static DWORD WINAPI log_writer_thread(void*) {
    for (;;) {
        bool wrote = false;
        for (size_t index = 0; index < kJVMTIKillerLogSlotCount; ++index) {
            JvmtiKillerLogSlot& slot = g_log_slots[index];
            if (slot.state != 2) {
                continue;
            }
            DWORD written = 0;
            if (g_log_file != INVALID_HANDLE_VALUE) {
                if (!WriteFile(g_log_file, slot.data, slot.length, &written, nullptr)) {
                    fwrite(slot.data, 1, slot.length, stderr);
                    fflush(stderr);
                }
            } else {
                fwrite(slot.data, 1, slot.length, stderr);
                fflush(stderr);
            }
            InterlockedExchange(&slot.state, 0);
            wrote = true;
        }
        WaitForSingleObject(g_log_wakeup, wrote ? 1 : 50);
    }
}

static void init_log_file() {
    if (InterlockedCompareExchange(&g_log_writer_started, 1, 1) == 1) {
        return;
    }
    if (g_log_file != INVALID_HANDLE_VALUE) {
        CloseHandle(g_log_file);
        g_log_file = INVALID_HANDLE_VALUE;
    }

    HMODULE module = nullptr;
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&init_log_file), &module);
    if (module == nullptr || GetModuleFileNameW(module, g_log_path, MAX_PATH) == 0) {
        g_log_path[0] = L'\0';
        return;
    }

    wchar_t* slash = wcsrchr(g_log_path, L'\\');
    if (slash == nullptr) {
        slash = wcsrchr(g_log_path, L'/');
    }
    if (slash != nullptr) {
        slash[1] = L'\0';
    }
    wcscat_s(g_log_path, MAX_PATH, L"jvmtikiller.log");
    g_log_file = CreateFileW(
        g_log_path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_log_file != INVALID_HANDLE_VALUE) {
        logf("LOG file=%ls", g_log_path);
    }
    if (InterlockedCompareExchange(&g_log_writer_started, 1, 0) == 0) {
        g_log_wakeup = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HANDLE writer = nullptr;
        if (g_log_wakeup != nullptr) {
            writer = CreateThread(nullptr, 0, log_writer_thread, nullptr, 0, nullptr);
        }
        if (writer == nullptr) {
            InterlockedExchange(&g_log_writer_started, 0);
            if (g_log_wakeup != nullptr) {
                CloseHandle(g_log_wakeup);
                g_log_wakeup = nullptr;
            }
        } else {
            CloseHandle(writer);
        }
    }
}

static void log_caller(const char* operation, void* caller);
static void mark_module_for_neutralization(void* caller);
static FARPROC WINAPI hooked_get_proc_address(HMODULE, LPCSTR);
static HANDLE WINAPI hooked_create_thread(LPSECURITY_ATTRIBUTES, SIZE_T,
        LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
static HMODULE WINAPI hooked_load_library_w(LPCWSTR);
static HMODULE WINAPI hooked_load_library_a(LPCSTR);
static FARPROC WINAPI hooked_wgl_get_proc_address(LPCSTR);
static void* neutral_stub_for_api_symbol(const char*);
static void* native_stub_for_signature(const char*);
static void* native_stub_for_method(const char*, const char*);
static bool is_success_semantics_method(const char*);
static bool is_jdk_platform_class(const std::string&);
static bool is_platform_dependency_class(const std::string&);
static bool is_trusted_jdk_class_loader(jvmtiEnv*, JNIEnv*, jobject);
static jclass find_loaded_class_global(jvmtiEnv*, JNIEnv*,
                                       const char* signature);
static bool should_log_profile_rate(void*, const char*);
static void scan_loaded_modules_for_api_candidates();
static void scan_loaded_modules_safe();
static void install_api_profiling_hooks();
static BOOL WINAPI hooked_swap_buffers(HDC);
static void WINAPI hooked_glfw_swap_buffers(void*);
static BOOL WINAPI hooked_wgl_swap_layer_buffers(HDC, UINT);
static void install_graphics_present_hooks();
static void log_current_java_stack(const char*);
static bool maybe_install_gl_stack_hook(const char*, FARPROC);
static void install_gl_stack_hooks();
static bool classify_private_env(jvmtiEnv*, const char*);
static void JNICALL eventbus_register_breakpoint(
        jvmtiEnv*, JNIEnv*, jthread, jmethodID, jlocation);
static void JNICALL damage_chain_breakpoint(
        jvmtiEnv*, JNIEnv*, jthread, jmethodID, jlocation);
static void JNICALL kill_command_breakpoint(
        jvmtiEnv*, JNIEnv*, jthread, jmethodID, jlocation);
static jvmtiError JNICALL hooked_retransform(jvmtiEnv*, jint, const jclass*);
static jvmtiError JNICALL hooked_redefine(jvmtiEnv*, jint, const jvmtiClassDefinition*);
static jvmtiError JNICALL hooked_add_capabilities(jvmtiEnv*, const jvmtiCapabilities*);
static jvmtiError JNICALL hooked_get_capabilities(jvmtiEnv*, jvmtiCapabilities*);
static jvmtiError JNICALL hooked_set_callbacks(jvmtiEnv*, const jvmtiEventCallbacks*, jint);
static jvmtiError JNICALL hooked_set_event_mode(jvmtiEnv*, jvmtiEventMode, jvmtiEvent, jthread, ...);
static jvmtiError JNICALL hooked_generate_events(jvmtiEnv*, jvmtiEvent);
static jvmtiError JNICALL hooked_dispose(jvmtiEnv*);
static void start_self_heal_monitor();
static void start_cflh_guard_monitor();

struct JvmtiWrapInfo {
    size_t offset;
    const char* name;
    void* wrapper;
    void** original_slot;
};

#include "jvmti_wrappers.inc"

static std::string class_signature(jvmtiEnv* env, jclass klass) {
    if (klass == nullptr) {
        return "<null>";
    }

    char* signature = nullptr;
    jvmtiError error = original_GetClassSignature(env, klass, &signature, nullptr);
    if (error != JVMTI_ERROR_NONE || signature == nullptr) {
        return "<signature-unavailable>";
    }

    std::string result(signature);
    original_Deallocate(env, reinterpret_cast<unsigned char*>(signature));
    return result;
}

static std::string internal_class_name(jvmtiEnv* env, jclass klass) {
    std::string signature = class_signature(env, klass);
    if (signature.size() >= 2 && signature.front() == 'L' && signature.back() == ';') {
        return signature.substr(1, signature.size() - 2);
    }
    return signature;
}

static void JNICALL kill_command_breakpoint(
        jvmtiEnv* env, JNIEnv* jni, jthread thread, jmethodID method, jlocation) {
    if (method == nullptr || method != g_kill_command_method ||
        env == nullptr || jni == nullptr || thread == nullptr) {
        return;
    }
    jobject collection = nullptr;
    if (original_GetLocalObject(env, thread, 0, 1, &collection) != JVMTI_ERROR_NONE ||
        collection == nullptr) {
        return;
    }
    jobject iterator = nullptr;
    jobject entity = nullptr;
    jclass entity_class = nullptr;
    auto cleanup = [&]() {
        if (entity != nullptr) jni->DeleteLocalRef(entity);
        if (iterator != nullptr) jni->DeleteLocalRef(iterator);
        if (entity_class != nullptr) jni->DeleteLocalRef(entity_class);
        jni->DeleteLocalRef(collection);
    };

    jclass collection_class = jni->GetObjectClass(collection);
    if (collection_class == nullptr) {
        cleanup();
        jni->ExceptionClear();
        return;
    }
    jmethodID iterator_method = jni->GetMethodID(
        collection_class, "iterator", "()Ljava/util/Iterator;");
    jni->DeleteLocalRef(collection_class);
    if (iterator_method == nullptr) {
        cleanup();
        jni->ExceptionClear();
        return;
    }
    iterator = jni->CallObjectMethod(collection, iterator_method);
    if (jni->ExceptionCheck() || iterator == nullptr) {
        cleanup();
        jni->ExceptionClear();
        return;
    }
    jclass iterator_class = jni->GetObjectClass(iterator);
    if (iterator_class == nullptr) {
        cleanup();
        jni->ExceptionClear();
        return;
    }
    jmethodID has_next = jni->GetMethodID(iterator_class, "hasNext", "()Z");
    jmethodID next = jni->GetMethodID(iterator_class, "next", "()Ljava/lang/Object;");
    jni->DeleteLocalRef(iterator_class);
    entity_class = jni->FindClass("net/minecraft/world/entity/Entity");
    jmethodID kill = entity_class == nullptr ? nullptr : jni->GetMethodID(
        entity_class, "m_6074_", "()V");
    if (has_next == nullptr || next == nullptr || kill == nullptr) {
        cleanup();
        jni->ExceptionClear();
        return;
    }

    jint killed = 0;
    while (jni->CallBooleanMethod(iterator, has_next) == JNI_TRUE) {
        entity = jni->CallObjectMethod(iterator, next);
        if (jni->ExceptionCheck() || entity == nullptr) {
            break;
        }
        jni->CallVoidMethod(entity, kill);
        if (jni->ExceptionCheck()) {
            break;
        }
        ++killed;
        jni->DeleteLocalRef(entity);
        entity = nullptr;
    }
    if (jni->ExceptionCheck()) {
        jni->ExceptionDescribe();
        jni->ExceptionClear();
        cleanup();
        return;
    }
    jvmtiError early_return = original_ForceEarlyReturnInt(env, thread, killed);
    logf("KILL_COMMAND_FORCED targets=%d error=%d", killed, early_return);
    cleanup();
}

static void JNICALL disconnect_packet_breakpoint(
        jvmtiEnv* env, JNIEnv* jni, jthread thread, jmethodID method, jlocation) {
    if (method == nullptr || method != g_packet_dispatch_method ||
        env == nullptr || jni == nullptr || thread == nullptr ||
        g_clientbound_disconnect_class == nullptr ||
        g_server_packet_listener_class == nullptr) {
        return;
    }
    jobject packet = nullptr;
    jobject listener = nullptr;
    jvmtiError packet_error = original_GetLocalObject(env, thread, 0, 0, &packet);
    if (packet_error != JVMTI_ERROR_NONE || packet == nullptr) {
        static volatile LONG unavailable = 0;
        if (InterlockedIncrement(&unavailable) <= 4) {
            logf("PACKET_DISCONNECT_GUARD packetUnavailable error=%d", packet_error);
        }
        return;
    }
    if (jni->IsInstanceOf(packet, g_clientbound_disconnect_class) != JNI_TRUE) {
        jni->DeleteLocalRef(packet);
        return;
    }
    jvmtiError listener_error = original_GetLocalObject(env, thread, 0, 1, &listener);
    if (listener_error != JVMTI_ERROR_NONE || listener == nullptr) {
        jni->DeleteLocalRef(packet);
        static volatile LONG unavailable = 0;
        if (InterlockedIncrement(&unavailable) <= 4) {
            logf("PACKET_DISCONNECT_GUARD listenerUnavailable error=%d", listener_error);
        }
        return;
    }
    jboolean server_listener = jni->IsInstanceOf(
            listener, g_server_packet_listener_class);
    static volatile LONG hits = 0;
    LONG hit = InterlockedIncrement(&hits);
    if (hit <= 4) {
        jclass listener_class = jni->GetObjectClass(listener);
        logf("PACKET_DISCONNECT_GUARD hit=%ld listener=%s server=%d",
             hit, listener_class == nullptr ? "<null>" :
             internal_class_name(env, listener_class).c_str(), server_listener);
        if (listener_class != nullptr) jni->DeleteLocalRef(listener_class);
    }
    if (server_listener == JNI_TRUE) {
        jvmtiError error = original_ForceEarlyReturnVoid(env, thread);
        LONG count = InterlockedIncrement(&g_wrong_direction_disconnects);
        if (count <= 8 || count % 1024 == 0) {
            logf("PACKET_DISCONNECT_GUARD suppressed=1 error=%d count=%ld",
                 error, count);
        }
    }
    jni->DeleteLocalRef(listener);
    jni->DeleteLocalRef(packet);
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
    }
}

static void install_damage_method_breakpoints(
        jvmtiEnv* env, JNIEnv* jni, jclass klass) {
    jint method_count = 0;
    jmethodID* methods = nullptr;
    if (env->functions->GetClassMethods(env, klass, &method_count, &methods) !=
            JVMTI_ERROR_NONE || methods == nullptr) {
        return;
    }
    jint installed = 0;
    for (jint index = 0; index < method_count; ++index) {
        char* name = nullptr;
        char* signature = nullptr;
        char* generic = nullptr;
        if (env->functions->GetMethodName(
                env, methods[index], &name, &signature, &generic) !=
                    JVMTI_ERROR_NONE || name == nullptr ||
            (strcmp(name, "m_6469_") != 0 && strcmp(name, "m_6673_") != 0 &&
             strcmp(name, "m_21153_") != 0 && strcmp(name, "m_6074_") != 0)) {
            if (name != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(name));
            if (signature != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(signature));
            if (generic != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(generic));
            continue;
        }
        jvmtiError breakpoint_error = original_SetBreakpoint(
            env, methods[index], 0);
        if (breakpoint_error == JVMTI_ERROR_NONE) {
            g_damage_methods.insert(methods[index]);
            ++installed;
        } else {
            logf("DAMAGE_CHAIN breakpoint failed class=%s method=%s error=%d",
                 internal_class_name(env, klass).c_str(), name, breakpoint_error);
            jni->ExceptionClear();
        }
        if (name != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(name));
        if (signature != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(signature));
        if (generic != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(generic));
    }
    original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
    if (installed > 0) {
        logf("DAMAGE_CHAIN breakpoints active class=%s count=%d",
             internal_class_name(env, klass).c_str(), installed);
    }
}

static void install_disconnect_packet_guard(jvmtiEnv* env, JNIEnv* jni,
                                            jclass klass) {
    if (g_packet_dispatch_method != nullptr) {
        return;
    }
    jclass disconnect_class = jni->FindClass(
            "net/minecraft/network/protocol/game/ClientboundDisconnectPacket");
    jclass listener_class = jni->FindClass(
            "net/minecraft/server/network/ServerGamePacketListenerImpl");
    if (disconnect_class == nullptr || listener_class == nullptr) {
        if (disconnect_class != nullptr) jni->DeleteLocalRef(disconnect_class);
        if (listener_class != nullptr) jni->DeleteLocalRef(listener_class);
        jni->ExceptionClear();
        return;
    }
    g_clientbound_disconnect_class = static_cast<jclass>(
            jni->NewGlobalRef(disconnect_class));
    g_server_packet_listener_class = static_cast<jclass>(
            jni->NewGlobalRef(listener_class));
    jni->DeleteLocalRef(disconnect_class);
    jni->DeleteLocalRef(listener_class);
    if (g_clientbound_disconnect_class == nullptr ||
        g_server_packet_listener_class == nullptr) {
        jni->ExceptionClear();
        return;
    }
    jint method_count = 0;
    jmethodID* methods = nullptr;
    if (env->functions->GetClassMethods(env, klass, &method_count, &methods) !=
            JVMTI_ERROR_NONE || methods == nullptr) {
        return;
    }
    for (jint index = 0; index < method_count; ++index) {
        char* name = nullptr;
        char* signature = nullptr;
        char* generic = nullptr;
        if (env->functions->GetMethodName(
                env, methods[index], &name, &signature, &generic) !=
                    JVMTI_ERROR_NONE || name == nullptr || signature == nullptr ||
            strcmp(name, "m_129517_") != 0 ||
            strcmp(signature,
                   "(Lnet/minecraft/network/protocol/Packet;Lnet/minecraft/network/PacketListener;)V") != 0) {
            if (name != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(name));
            if (signature != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(signature));
            if (generic != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(generic));
            continue;
        }
        jvmtiError error = original_SetBreakpoint(env, methods[index], 0);
        if (error == JVMTI_ERROR_NONE) {
            g_packet_dispatch_method = methods[index];
            logf("PACKET_DISCONNECT_GUARD breakpoint active method=%p", methods[index]);
        } else {
            logf("PACKET_DISCONNECT_GUARD breakpoint failed error=%d", error);
            jni->ExceptionClear();
        }
        if (name != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(name));
        if (signature != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(signature));
        if (generic != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(generic));
        break;
    }
    original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
}

static bool health_zero_method_contains(jmethodID method) {
    if (method == nullptr) {
        return false;
    }
    LONG count = InterlockedCompareExchange(&g_health_zero_method_count, 0, 0);
    if (count > static_cast<LONG>(sizeof(g_health_zero_methods) /
                                   sizeof(g_health_zero_methods[0]))) {
        count = static_cast<LONG>(sizeof(g_health_zero_methods) /
                                  sizeof(g_health_zero_methods[0]));
    }
    for (LONG index = 0; index < count; ++index) {
        if (g_health_zero_methods[index] == method) {
            return true;
        }
    }
    return false;
}

static void begin_health_zero_override(JNIEnv* jni) {
    if (g_env == nullptr || jni == nullptr) {
        return;
    }
    static const char* const class_names[] = {
        "net/minecraft/world/entity/LivingEntity",
        "net/minecraft/world/entity/player/Player",
        "net/minecraft/client/player/AbstractClientPlayer",
        "net/minecraft/client/player/LocalPlayer",
        "net/minecraft/server/level/ServerPlayer"
    };
    for (const char* class_name : class_names) {
        jclass klass = jni->FindClass(class_name);
        if (klass == nullptr) {
            jni->ExceptionClear();
            continue;
        }
        jmethodID health = jni->GetMethodID(klass, "m_21223_", "()F");
        if (health == nullptr) {
            jni->ExceptionClear();
            jni->DeleteLocalRef(klass);
            continue;
        }
        if (!health_zero_method_contains(health)) {
            LONG count = InterlockedCompareExchange(&g_health_zero_method_count, 0, 0);
            if (count < static_cast<LONG>(sizeof(g_health_zero_methods) /
                                          sizeof(g_health_zero_methods[0]))) {
                jvmtiError error = original_SetBreakpoint(g_env, health, 0);
                if (error == JVMTI_ERROR_NONE) {
                    g_health_zero_methods[count] = health;
                    InterlockedIncrement(&g_health_zero_method_count);
                    logf("FORCE_HEALTH_ZERO breakpoint installed class=%s method=%p",
                         class_name, health);
                } else {
                    logf("FORCE_HEALTH_ZERO breakpoint failed class=%s error=%d",
                         class_name, error);
                }
            }
        }
        jni->DeleteLocalRef(klass);
    }
}

static void end_health_zero_override() {
    // Breakpoints stay installed: when the death state ends the callback
    // switches from forced-0 back to normal player defense (getHealth=20 /
    // not dying) instead of removing the breakpoints.
    logf("FORCE_HEALTH_ZERO mode=normalDefense forced=%ld",
         InterlockedCompareExchange(&g_health_zero_forced, 0, 0));
}

// Native body of the LivingEntity helper installed by the class-file rewriter.
// Every rewritten getHealth call site passes its receiver here.  Player
// receivers are dispatched non-virtually to LivingEntity.getHealth so the
// existing JVMTI breakpoint (and its ForceEarlyReturn) is reached even when a
// mod has swapped the object's class for a subclass that overrides getHealth.
// Every other LivingEntity keeps normal virtual dispatch, preserving modded
// mob behaviour.
static jmethodID g_health_helper_base_method = nullptr;

static jfloat JNICALL jvmtikiller_health_helper_native(
        JNIEnv* jni, jclass living, jobject entity) {
    if (jni == nullptr || living == nullptr || entity == nullptr) {
        return 0.0f;
    }
    jmethodID base = g_health_helper_base_method;
    if (base == nullptr) {
        base = jni->GetMethodID(living, "m_21223_", "()F");
        if (base == nullptr) {
            jni->ExceptionClear();
            base = jni->GetMethodID(living, "getHealth", "()F");
        }
        if (base == nullptr) {
            jni->ExceptionClear();
            return 0.0f;
        }
        g_health_helper_base_method = base;
    }
    if (g_player_type_class == nullptr) {
        jclass player = jni->FindClass(
                "net/minecraft/world/entity/player/Player");
        if (player == nullptr) {
            jni->ExceptionClear();
        } else {
            jclass global = static_cast<jclass>(jni->NewGlobalRef(player));
            jni->DeleteLocalRef(player);
            if (global != nullptr) {
                jclass previous = static_cast<jclass>(
                        InterlockedCompareExchangePointer(
                                reinterpret_cast<PVOID volatile*>(
                                        &g_player_type_class),
                                global, nullptr));
                if (previous != nullptr) {
                    jni->DeleteGlobalRef(global);
                }
            }
        }
    }
    if (g_player_type_class != nullptr &&
        jni->IsInstanceOf(entity, g_player_type_class) == JNI_TRUE) {
        return jni->CallNonvirtualFloatMethod(entity, living, base);
    }
    if (jni->IsInstanceOf(entity, living) == JNI_TRUE) {
        return jni->CallFloatMethod(entity, base);
    }
    // Defensive fallback for a receiver that is not a LivingEntity after all:
    // use its own getter rather than corrupting the caller's stack.
    jclass actual = jni->GetObjectClass(entity);
    if (actual == nullptr) {
        jni->ExceptionClear();
        return 0.0f;
    }
    jmethodID getter = jni->GetMethodID(actual, "m_21223_", "()F");
    if (getter == nullptr) {
        jni->ExceptionClear();
        getter = jni->GetMethodID(actual, "getHealth", "()F");
    }
    if (getter == nullptr) {
        jni->ExceptionClear();
        jni->DeleteLocalRef(actual);
        return 0.0f;
    }
    const jfloat value = jni->CallFloatMethod(entity, getter);
    jni->DeleteLocalRef(actual);
    return value;
}

static bool register_health_helper(JNIEnv* jni, jclass living) {
    if (jni == nullptr || living == nullptr) {
        return false;
    }
    jmethodID helper = jni->GetStaticMethodID(
            living, "jvmtikiller$getHealth", "(Ljava/lang/Object;)F");
    if (helper == nullptr) {
        jni->ExceptionClear();
        return false;
    }
    JNINativeMethod method{};
    method.name = const_cast<char*>("jvmtikiller$getHealth");
    method.signature = const_cast<char*>("(Ljava/lang/Object;)F");
    method.fnPtr = reinterpret_cast<void*>(&jvmtikiller_health_helper_native);
    const jint result = jni->RegisterNatives(living, &method, 1);
    if (result != JNI_OK) {
        jni->ExceptionClear();
        logf("JAVA_HEALTH_HELPER register failed jni=%d", result);
        return false;
    }
    logf("JAVA_HEALTH_HELPER registered class=net/minecraft/world/entity/LivingEntity fn=%p",
         method.fnPtr);
    return true;
}

static bool register_event_dispatch_method(jvmtiEnv* env, jclass klass) {
    if (env == nullptr || klass == nullptr) {
        return false;
    }
    if (g_event_dispatch_method != nullptr) {
        return true;
    }
    jint method_count = 0;
    jmethodID* methods = nullptr;
    if (original_GetClassMethods(env, klass, &method_count, &methods) !=
            JVMTI_ERROR_NONE || methods == nullptr) {
        return false;
    }
    jmethodID target = nullptr;
    for (jint index = 0; index < method_count; ++index) {
        char* name = nullptr;
        char* signature = nullptr;
        char* generic = nullptr;
        if (original_GetMethodName(env, methods[index], &name, &signature,
                                   &generic) == JVMTI_ERROR_NONE &&
            name != nullptr && signature != nullptr &&
            strcmp(name, "dispatch") == 0 &&
            strcmp(signature,
                   "(ILjava/lang/Object;Ljava/lang/Object;)I") == 0) {
            target = methods[index];
        }
        if (name != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(name));
        if (signature != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(signature));
        if (generic != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(generic));
        if (target != nullptr) {
            break;
        }
    }
    original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
    if (target == nullptr) {
        logf("NATIVE_EVENT method missing class=wakaba/hiiro/jvmtikiller/jni/NativeEventDispatch");
        return false;
    }
    const jvmtiError error = original_SetBreakpoint(env, target, 0);
    if (error != JVMTI_ERROR_NONE) {
        logf("NATIVE_EVENT breakpoint failed error=%d", error);
        return false;
    }
    g_event_dispatch_method = target;
    logf("NATIVE_EVENT breakpoint active method=%p", target);
    return true;
}

static bool breakpoint_player_this(jvmtiEnv* env, JNIEnv* jni, jthread thread,
                                   jobject* self_out) {
    if (self_out == nullptr) {
        return false;
    }
    *self_out = nullptr;
    if (env == nullptr || jni == nullptr || thread == nullptr) {
        return false;
    }
    jobject self = nullptr;
    if (original_GetLocalObject(env, thread, 0, 0, &self) != JVMTI_ERROR_NONE ||
        self == nullptr) {
        if (self != nullptr) {
            jni->DeleteLocalRef(self);
        }
        return false;
    }
    if (g_player_type_class == nullptr && g_env != nullptr) {
        g_player_type_class = find_loaded_class_global(
                g_env, jni, "Lnet/minecraft/world/entity/player/Player;");
    }
    const bool is_player = g_player_type_class == nullptr ||
            jni->IsInstanceOf(self, g_player_type_class) == JNI_TRUE;
    if (!is_player) {
        jni->DeleteLocalRef(self);
        return false;
    }
    *self_out = self;
    return true;
}

static bool add_player_method_breakpoint(jvmtiEnv* env, jmethodID method,
                                         std::set<jmethodID>& methods,
                                         const char* label) {
    if (env == nullptr || method == nullptr) {
        return false;
    }
    if (methods.find(method) != methods.end()) {
        return false;
    }
    jvmtiError error = original_SetBreakpoint(env, method, 0);
    if (error != JVMTI_ERROR_NONE) {
        logf("PLAYER_DEFENSE breakpoint failed label=%s error=%d", label, error);
        return false;
    }
    methods.insert(method);
    return true;
}

static bool add_player_health_breakpoint(jvmtiEnv* env, jmethodID method) {
    if (env == nullptr || method == nullptr || health_zero_method_contains(method)) {
        return false;
    }
    jvmtiError error = original_SetBreakpoint(env, method, 0);
    if (error != JVMTI_ERROR_NONE) {
        logf("PLAYER_DEFENSE breakpoint failed label=getHealth error=%d", error);
        return false;
    }
    LONG count = InterlockedCompareExchange(&g_health_zero_method_count, 0, 0);
    if (count < static_cast<LONG>(sizeof(g_health_zero_methods) /
                                  sizeof(g_health_zero_methods[0]))) {
        g_health_zero_methods[count] = method;
        InterlockedIncrement(&g_health_zero_method_count);
    }
    return true;
}

static void install_player_defense_breakpoints(jvmtiEnv* env, JNIEnv* jni,
                                               jclass klass,
                                               const std::string& class_name) {
    (void)jni;
    if (env == nullptr || klass == nullptr) {
        return;
    }
    if (class_name != "net/minecraft/world/entity/LivingEntity" &&
        class_name != "net/minecraft/world/entity/player/Player" &&
        class_name != "net/minecraft/server/level/ServerPlayer" &&
        class_name != "net/minecraft/client/player/LocalPlayer") {
        return;
    }
    jint method_count = 0;
    jmethodID* methods = nullptr;
    if (original_GetClassMethods(env, klass, &method_count, &methods) !=
            JVMTI_ERROR_NONE || methods == nullptr) {
        return;
    }
    int installed = 0;
    for (jint index = 0; index < method_count; ++index) {
        char* name = nullptr;
        char* signature = nullptr;
        char* generic = nullptr;
        const bool got_name = original_GetMethodName(
                env, methods[index], &name, &signature, &generic) ==
                JVMTI_ERROR_NONE;
        if (got_name && name != nullptr && signature != nullptr) {
            const std::string method_name(name);
            const std::string method_signature(signature);
            if (class_name == "net/minecraft/world/entity/LivingEntity") {
                if (method_signature == "()F" &&
                    (method_name == "m_21223_" || method_name == "getHealth")) {
                    if (add_player_health_breakpoint(env, methods[index])) {
                        ++installed;
                    }
                } else if (method_signature == "()Z" &&
                           (method_name == "m_21224_" ||
                            method_name == "isDeadOrDying")) {
                    if (add_player_method_breakpoint(
                            env, methods[index], g_player_dead_methods,
                            "isDeadOrDying")) {
                        ++installed;
                    }
                } else if (method_signature == "()Z" &&
                           (method_name == "m_6084_" ||
                            method_name == "isAlive")) {
                    if (add_player_method_breakpoint(
                            env, methods[index], g_player_alive_methods,
                            "isAlive")) {
                        ++installed;
                    }
                } else if (method_signature ==
                               "(Lnet/minecraft/world/damagesource/DamageSource;)V" &&
                           (method_name == "m_6667_" ||
                            method_name == "die")) {
                    if (add_player_method_breakpoint(
                            env, methods[index], g_player_die_methods,
                            "die")) {
                        ++installed;
                    }
                }
            } else if (class_name == "net/minecraft/world/entity/player/Player" ||
                       class_name == "net/minecraft/server/level/ServerPlayer") {
                if (method_signature ==
                            "(Lnet/minecraft/world/damagesource/DamageSource;)V" &&
                        (method_name == "m_6667_" ||
                         method_name == "die")) {
                    if (add_player_method_breakpoint(
                            env, methods[index], g_player_die_methods,
                            "die")) {
                        ++installed;
                    }
                }
            } else if (method_signature == "()Z" &&
                       (method_name == "m_108632_" ||
                        method_name == "shouldShowDeathScreen")) {
                if (add_player_method_breakpoint(
                        env, methods[index],
                        g_player_show_death_screen_methods,
                        "shouldShowDeathScreen")) {
                    ++installed;
                }
            }
        }
        if (name != nullptr) {
            original_Deallocate(env, reinterpret_cast<unsigned char*>(name));
        }
        if (signature != nullptr) {
            original_Deallocate(env, reinterpret_cast<unsigned char*>(signature));
        }
        if (generic != nullptr) {
            original_Deallocate(env, reinterpret_cast<unsigned char*>(generic));
        }
    }
    original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
    logf("PLAYER_DEFENSE breakpoints active class=%s count=%d",
         class_name.c_str(), installed);
}

static void rearm_player_defense_breakpoints() {
    if (g_env == nullptr) {
        return;
    }
    int rearmed = 0;
    const LONG health_count = InterlockedCompareExchange(
            &g_health_zero_method_count, 0, 0);
    for (LONG index = 0;
         index < health_count &&
         index < static_cast<LONG>(sizeof(g_health_zero_methods) /
                                   sizeof(g_health_zero_methods[0]));
         ++index) {
        jmethodID method = g_health_zero_methods[index];
        if (method != nullptr &&
            original_SetBreakpoint(g_env, method, 0) == JVMTI_ERROR_NONE) {
            ++rearmed;
        }
    }
    for (jmethodID method : g_player_dead_methods) {
        if (original_SetBreakpoint(g_env, method, 0) == JVMTI_ERROR_NONE) {
            ++rearmed;
        }
    }
    for (jmethodID method : g_player_alive_methods) {
        if (original_SetBreakpoint(g_env, method, 0) == JVMTI_ERROR_NONE) {
            ++rearmed;
        }
    }
    for (jmethodID method : g_player_show_death_screen_methods) {
        if (original_SetBreakpoint(g_env, method, 0) == JVMTI_ERROR_NONE) {
            ++rearmed;
        }
    }
    for (jmethodID method : g_player_die_methods) {
        if (original_SetBreakpoint(g_env, method, 0) == JVMTI_ERROR_NONE) {
            ++rearmed;
        }
    }
    if (g_event_dispatch_method != nullptr &&
        original_SetBreakpoint(g_env, g_event_dispatch_method, 0) ==
                JVMTI_ERROR_NONE) {
        ++rearmed;
    }
    if (rearmed > 0) {
        static volatile LONG rearm_log_count = 0;
        if (InterlockedIncrement(&rearm_log_count) <= 8) {
            logf("PLAYER_DEFENSE breakpoints rearmed count=%d", rearmed);
        }
    }
}

static void refresh_player_defense_breakpoints(JNIEnv* jni) {
    if (jni == nullptr || g_env == nullptr) {
        return;
    }
    if (g_defense_living_entity_class == nullptr) {
        g_defense_living_entity_class = find_loaded_class_global(
                g_env, jni, "Lnet/minecraft/world/entity/LivingEntity;");
    }
    if (g_defense_local_player_class == nullptr) {
        g_defense_local_player_class = find_loaded_class_global(
                g_env, jni, "Lnet/minecraft/client/player/LocalPlayer;");
    }
    if (g_defense_server_player_class == nullptr) {
        g_defense_server_player_class = find_loaded_class_global(
                g_env, jni, "Lnet/minecraft/server/level/ServerPlayer;");
    }
    int refreshed = 0;
    if (g_defense_living_entity_class != nullptr) {
        jmethodID health = jni->GetMethodID(
                g_defense_living_entity_class, "m_21223_", "()F");
        if (health == nullptr) {
            jni->ExceptionClear();
            health = jni->GetMethodID(
                    g_defense_living_entity_class, "getHealth", "()F");
        }
        if (health == nullptr) {
            jni->ExceptionClear();
        } else {
            if (!health_zero_method_contains(health)) {
                LONG count = InterlockedCompareExchange(
                        &g_health_zero_method_count, 0, 0);
                if (count < static_cast<LONG>(sizeof(g_health_zero_methods) /
                                              sizeof(g_health_zero_methods[0]))) {
                    g_health_zero_methods[count] = health;
                    InterlockedIncrement(&g_health_zero_method_count);
                }
            }
            if (original_SetBreakpoint(g_env, health, 0) == JVMTI_ERROR_NONE) {
                ++refreshed;
            }
        }
        struct MethodSpec {
            const char* name;
            std::set<jmethodID>* methods;
        };
        MethodSpec boolean_methods[] = {
            {"m_21224_", &g_player_dead_methods},
            {"m_6084_", &g_player_alive_methods}
        };
        for (const MethodSpec& spec : boolean_methods) {
            jmethodID method = jni->GetMethodID(
                    g_defense_living_entity_class, spec.name, "()Z");
            if (method == nullptr) {
                jni->ExceptionClear();
                continue;
            }
            spec.methods->insert(method);
            if (original_SetBreakpoint(g_env, method, 0) == JVMTI_ERROR_NONE) {
                ++refreshed;
            }
        }
        auto ensure_die = [&](jclass klass) {
            if (klass == nullptr) {
                return;
            }
            jmethodID die = jni->GetMethodID(
                    klass, "m_6667_",
                    "(Lnet/minecraft/world/damagesource/DamageSource;)V");
            if (die == nullptr) {
                jni->ExceptionClear();
                die = jni->GetMethodID(
                        klass, "die",
                        "(Lnet/minecraft/world/damagesource/DamageSource;)V");
            }
            if (die == nullptr) {
                jni->ExceptionClear();
                return;
            }
            g_player_die_methods.insert(die);
            if (original_SetBreakpoint(g_env, die, 0) == JVMTI_ERROR_NONE) {
                ++refreshed;
            }
        };
        ensure_die(g_defense_living_entity_class);
        ensure_die(g_player_type_class);
        ensure_die(g_defense_server_player_class);
    }
    if (g_defense_local_player_class != nullptr) {
        jmethodID method = jni->GetMethodID(
                g_defense_local_player_class, "m_108632_", "()Z");
        if (method == nullptr) {
            jni->ExceptionClear();
            method = jni->GetMethodID(
                    g_defense_local_player_class, "shouldShowDeathScreen", "()Z");
        }
        if (method == nullptr) {
            jni->ExceptionClear();
        } else {
            g_player_show_death_screen_methods.insert(method);
            if (original_SetBreakpoint(g_env, method, 0) == JVMTI_ERROR_NONE) {
                ++refreshed;
            }
        }
    }
    if (refreshed > 0) {
        static volatile LONG refresh_log = 0;
        if (InterlockedIncrement(&refresh_log) <= 8) {
            logf("PLAYER_DEFENSE breakpoints refreshed count=%d", refreshed);
        }
    }
}

static jint run_force_kill(JNIEnv* jni, jobject targets) {
    if (jni == nullptr || targets == nullptr) {
        return 0;
    }

    jobjectArray players = nullptr;
    jclass collection_class = nullptr;
    jclass server_player_class = nullptr;
    jclass living_entity_class = nullptr;
    jclass entity_class = nullptr;
    jclass damage_sources_class = nullptr;
    jmethodID to_array = nullptr;
    jmethodID generic_kill = nullptr;
    jmethodID set_health = nullptr;
    jmethodID get_damage_sources = nullptr;
    jmethodID die = nullptr;
    jint killed = 0;
    jint target_count = 0;
    bool ready = false;

    do {
        collection_class = jni->GetObjectClass(targets);
        if (collection_class == nullptr) {
            break;
        }
        to_array = jni->GetMethodID(collection_class, "toArray", "()[Ljava/lang/Object;");
        if (to_array == nullptr) {
            break;
        }
        players = static_cast<jobjectArray>(jni->CallObjectMethod(targets, to_array));
        if (players == nullptr) {
            break;
        }
        server_player_class = jni->FindClass("net/minecraft/server/level/ServerPlayer");
        living_entity_class = jni->FindClass("net/minecraft/world/entity/LivingEntity");
        entity_class = jni->FindClass("net/minecraft/world/entity/Entity");
        damage_sources_class = jni->FindClass(
            "net/minecraft/world/damagesource/DamageSources");
        if (server_player_class == nullptr || living_entity_class == nullptr ||
            entity_class == nullptr || damage_sources_class == nullptr) {
            break;
        }
        die = jni->GetMethodID(
            server_player_class, "m_6667_",
            "(Lnet/minecraft/world/damagesource/DamageSource;)V");
        set_health = jni->GetMethodID(living_entity_class, "m_21153_", "(F)V");
        get_damage_sources = jni->GetMethodID(
            entity_class, "m_269291_",
            "()Lnet/minecraft/world/damagesource/DamageSources;");
        generic_kill = jni->GetMethodID(
            damage_sources_class, "m_287172_",
            "()Lnet/minecraft/world/damagesource/DamageSource;");
        if (die == nullptr || set_health == nullptr || get_damage_sources == nullptr ||
            generic_kill == nullptr) {
            break;
        }
        target_count = jni->GetArrayLength(players);
        ready = true;
    } while (false);

    if (jni->ExceptionCheck()) {
        jni->ExceptionDescribe();
        jni->ExceptionClear();
    }
    if (ready) {
        // Arm the forced health-zero returns before the first mutation so
        // every getHealth observer (HUD, mods, title monitor) sees 0 as soon
        // as the kill starts, even if a transformer replaced the method body.
        InterlockedExchange(&g_native_death_screen_active, 1);
        begin_health_zero_override(jni);
        for (jint index = 0; index < target_count; ++index) {
            jobject player = jni->GetObjectArrayElement(players, index);
            if (player == nullptr) {
                continue;
            }
            jobject player_damage_sources = jni->CallNonvirtualObjectMethod(
                player, entity_class, get_damage_sources);
            jobject player_damage_source = nullptr;
            if (player_damage_sources != nullptr) {
                player_damage_source = jni->CallObjectMethod(
                    player_damage_sources, generic_kill);
            }
            if (jni->ExceptionCheck()) {
                jni->ExceptionDescribe();
                jni->ExceptionClear();
            }
            jni->CallNonvirtualVoidMethod(
                player, living_entity_class, set_health, static_cast<jfloat>(0.0F));
            if (jni->ExceptionCheck()) {
                jni->ExceptionDescribe();
                jni->ExceptionClear();
            }
            if (player_damage_source != nullptr) {
                jni->CallNonvirtualVoidMethod(
                    player, server_player_class, die, player_damage_source);
                if (jni->ExceptionCheck()) {
                    jni->ExceptionDescribe();
                    jni->ExceptionClear();
                } else {
                    ++killed;
                }
            }
            if (player_damage_source != nullptr) {
                jni->DeleteLocalRef(player_damage_source);
            }
            if (player_damage_sources != nullptr) {
                jni->DeleteLocalRef(player_damage_sources);
            }
            jni->DeleteLocalRef(player);
        }
    }
    logf("FORCE_KILL_NATIVE ready=%d targets=%d killed=%d",
         ready ? 1 : 0, target_count, killed);
    if (killed > 0) {
        // Keep the custom death screen until the player clicks Respawn or
        // Title Screen (with a long safety cap), so the user is never racing
        // a short auto-hide timer.
        g_native_death_screen_until = GetTickCount64() + 600000;
        g_native_death_animation_start = 0;
        InterlockedExchange(&g_native_death_screen_active, 1);
        logf("NATIVE_DEATH_SCREEN active=1 durationMs=600000");
    } else {
        InterlockedExchange(&g_native_death_screen_active, 0);
        end_health_zero_override();
    }

    if (players != nullptr) jni->DeleteLocalRef(players);
    if (collection_class != nullptr) jni->DeleteLocalRef(collection_class);
    if (server_player_class != nullptr) jni->DeleteLocalRef(server_player_class);
    if (living_entity_class != nullptr) jni->DeleteLocalRef(living_entity_class);
    if (entity_class != nullptr) jni->DeleteLocalRef(entity_class);
    if (damage_sources_class != nullptr) jni->DeleteLocalRef(damage_sources_class);
    return killed;
}

static jint JNICALL native_force_kill(
        JNIEnv* jni, jclass, jobject, jobject targets) {
    return run_force_kill(jni, targets);
}

static void JNICALL native_summon_tai_chi_paradoxist(
        JNIEnv* jni, jclass, jdouble x, jdouble y, jdouble z, jfloat yaw);
static void JNICALL native_set_paradox_camera_provider(
        JNIEnv* jni, jclass, jclass provider_class);

// Called from the JVMTI Breakpoint event installed on
// NativeEventDispatch.dispatch(int, Object, Object).  The Java method is an
// ordinary Java method; there is no native-method binding to strip.  Arguments
// are read from the frame at the breakpoint and the result is returned through
// ForceEarlyReturnInt.
static void dispatch_native_event(jvmtiEnv* env, JNIEnv* jni, jthread thread) {
    if (env == nullptr || jni == nullptr || thread == nullptr) {
        return;
    }
    jint event = -1;
    if (original_GetLocalInt(env, thread, 0, 0, &event) != JVMTI_ERROR_NONE) {
        original_ForceEarlyReturnInt(env, thread, -1);
        return;
    }
    jobject arg0 = nullptr;
    jobject arg1 = nullptr;
    if (original_GetLocalObject(env, thread, 0, 1, &arg0) != JVMTI_ERROR_NONE) {
        arg0 = nullptr;
    }
    if (original_GetLocalObject(env, thread, 0, 2, &arg1) != JVMTI_ERROR_NONE) {
        arg1 = nullptr;
    }
    jint result = -1;
    switch (event) {
        case 1:
            result = run_force_kill(jni, arg1);
            break;
        case 2:
            if (arg0 != nullptr) {
                jdouble values[4]{};
                if (jni->GetArrayLength(reinterpret_cast<jdoubleArray>(arg0)) >= 4) {
                    jni->GetDoubleArrayRegion(
                            reinterpret_cast<jdoubleArray>(arg0), 0, 4, values);
                    if (!jni->ExceptionCheck()) {
                        native_summon_tai_chi_paradoxist(
                                jni, nullptr, values[0], values[1], values[2],
                                static_cast<jfloat>(values[3]));
                        result = 1;
                    }
                }
            }
            break;
        case 3:
            if (arg0 != nullptr) {
                native_set_paradox_camera_provider(
                        jni, nullptr, reinterpret_cast<jclass>(arg0));
                result = 1;
            }
            break;
        case 4:
            result = 1;
            break;
        default:
            break;
    }
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
        result = -1;
    }
    original_ForceEarlyReturnInt(env, thread, result);
    if (arg0 != nullptr) jni->DeleteLocalRef(arg0);
    if (arg1 != nullptr) jni->DeleteLocalRef(arg1);
    static volatile LONG dispatch_count = 0;
    const LONG count = InterlockedIncrement(&dispatch_count);
    if (count <= 8 || count % 1024 == 0) {
        logf("NATIVE_EVENT dispatch event=%d result=%d count=%ld",
             event, result, count);
    }
}

static bool register_force_kill_native(JNIEnv* jni, jclass klass) {
    if (g_force_kill_native_registered) {
        return true;
    }
    if (jni == nullptr || klass == nullptr) {
        return false;
    }
    JNINativeMethod methods[] = {
        {
            "forceKill0",
            "(Lnet/minecraft/commands/CommandSourceStack;Ljava/util/Collection;)I",
            reinterpret_cast<void*>(native_force_kill)
        },
        {
            "summonTaiChiParadoxist0",
            "(DDDF)V",
            reinterpret_cast<void*>(native_summon_tai_chi_paradoxist)
        },
        {
            "setCameraProvider",
            "(Ljava/lang/Class;)V",
            reinterpret_cast<void*>(native_set_paradox_camera_provider)
        }
    };
    jint result = original_register_natives != nullptr
            ? original_register_natives(jni, klass, methods, 3)
            : jni->functions->RegisterNatives(jni, klass, methods, 3);
    if (result != JNI_OK) {
        logf("FORCE_KILL_NATIVE register failed error=%d", result);
        if (jni->ExceptionCheck()) {
            jni->ExceptionDescribe();
            jni->ExceptionClear();
        }
        return false;
    }
    g_force_kill_native_registered = true;
    logf("FORCE_KILL_NATIVE register active");
    return true;
}

static void register_force_kill_native_loaded() {
    if (g_env == nullptr || g_force_kill_native_registered) {
        return;
    }
    jint class_count = 0;
    jclass* classes = nullptr;
    if (original_GetLoadedClasses(g_env, &class_count, &classes) != JVMTI_ERROR_NONE ||
        classes == nullptr) {
        return;
    }
    JNIEnv* jni = nullptr;
    if (g_vm->GetEnv(reinterpret_cast<void**>(&jni), JNI_VERSION_1_8) != JNI_OK) {
        original_Deallocate(g_env, reinterpret_cast<unsigned char*>(classes));
        return;
    }
    for (jint index = 0; index < class_count; ++index) {
        if (internal_class_name(g_env, classes[index]) ==
                "wakaba/hiiro/jvmtikiller/jni/CommandGuard") {
            register_force_kill_native(jni, classes[index]);
            break;
        }
    }
    original_Deallocate(g_env, reinterpret_cast<unsigned char*>(classes));
}

static void JNICALL damage_chain_breakpoint(
        jvmtiEnv* env, JNIEnv* jni, jthread thread, jmethodID method, jlocation) {
    if (method == nullptr || g_damage_methods.find(method) == g_damage_methods.end() ||
        env == nullptr || jni == nullptr || thread == nullptr) {
        return;
    }
    char* method_name = nullptr;
    char* method_signature = nullptr;
    char* generic_signature = nullptr;
    if (original_GetMethodName(env, method, &method_name, &method_signature,
                               &generic_signature) != JVMTI_ERROR_NONE ||
        method_name == nullptr) {
        if (method_name != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(method_name));
        if (method_signature != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(method_signature));
        if (generic_signature != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(generic_signature));
        return;
    }
    jobject player = nullptr;
    if (original_GetLocalObject(env, thread, 0, 0, &player) != JVMTI_ERROR_NONE ||
        player == nullptr) {
        original_Deallocate(env, reinterpret_cast<unsigned char*>(method_name));
        original_Deallocate(env, reinterpret_cast<unsigned char*>(method_signature));
        if (generic_signature != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(generic_signature));
        return;
    }
    jclass player_class = jni->FindClass("net/minecraft/world/entity/player/Player");
    bool is_player = player_class != nullptr &&
            jni->IsInstanceOf(player, player_class) == JNI_TRUE;
    if (player_class != nullptr) {
        jni->DeleteLocalRef(player_class);
    }
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
    }

    static volatile LONG hit_count = 0;
    LONG hit = InterlockedIncrement(&hit_count);
    if (strcmp(method_name, "m_6673_") == 0 && is_player) {
        jvmtiError early_return = original_ForceEarlyReturnInt(env, thread, 0);
        if (hit <= 64) {
            logf("DAMAGE_INVULNERABLE_BYPASS error=%d hit=%ld",
                 early_return, hit);
        }
    } else if (strcmp(method_name, "m_6469_") == 0 && hit <= 64) {
        jfloat damage = 0.0F;
        original_GetLocalFloat(env, thread, 0, 2, &damage);
        jobject source = nullptr;
        std::string source_name = "<unknown>";
        if (original_GetLocalObject(env, thread, 0, 1, &source) == JVMTI_ERROR_NONE &&
            source != nullptr) {
            jclass source_class = jni->GetObjectClass(source);
            if (source_class != nullptr) {
                source_name = internal_class_name(env, source_class);
                jni->DeleteLocalRef(source_class);
            }
            jni->DeleteLocalRef(source);
        }
        logf("DAMAGE_HURT player=%d damage=%.3f source=%s hit=%ld",
             is_player ? 1 : 0, static_cast<double>(damage),
             source_name.c_str(), hit);
    } else if (strcmp(method_name, "m_6074_") == 0 && hit <= 64) {
        logf("DAMAGE_KILL player=%d hit=%ld", is_player ? 1 : 0, hit);
    } else if (strcmp(method_name, "m_21153_") == 0 && hit <= 64) {
        jfloat health = 0.0F;
        original_GetLocalFloat(env, thread, 0, 1, &health);
        logf("DAMAGE_SET_HEALTH player=%d value=%.3f hit=%ld",
             is_player ? 1 : 0, static_cast<double>(health), hit);
    }

    original_Deallocate(env, reinterpret_cast<unsigned char*>(method_name));
    original_Deallocate(env, reinterpret_cast<unsigned char*>(method_signature));
    if (generic_signature != nullptr) original_Deallocate(
        env, reinterpret_cast<unsigned char*>(generic_signature));
    jni->DeleteLocalRef(player);
}

static std::string java_class_name(JNIEnv*, jclass);

static bool is_safe_registration_event(const std::string& event_name) {
    return event_name == "net.minecraftforge.event.entity.EntityAttributeCreationEvent" ||
            event_name == "net.minecraftforge.registries.RegisterEvent" ||
            event_name == "net.minecraftforge.event.AddPackFindersEvent" ||
            event_name == "net.minecraftforge.fml.event.lifecycle.FMLClientSetupEvent" ||
            event_name.find("net.minecraftforge.client.event.EntityRenderersEvent") == 0;
}

static bool is_critical_registration_event(const std::string& event_name) {
    return is_safe_registration_event(event_name);
}

static std::vector<std::string> object_listener_event_names(
        JNIEnv* jni, jobject target) {
    std::vector<std::string> events;
    jclass target_class = jni->GetObjectClass(target);
    jclass class_class = jni->FindClass("java/lang/Class");
    jclass annotation_class = jni->FindClass(
        "net/minecraftforge/eventbus/api/SubscribeEvent");
    if (target_class == nullptr || class_class == nullptr || annotation_class == nullptr) {
        if (target_class != nullptr) jni->DeleteLocalRef(target_class);
        if (class_class != nullptr) jni->DeleteLocalRef(class_class);
        if (annotation_class != nullptr) jni->DeleteLocalRef(annotation_class);
        jni->ExceptionClear();
        return events;
    }
    jobject represented_class = target;
    bool target_is_class = java_class_name(jni, target_class) == "java.lang.Class";
    if (!target_is_class) {
        jmethodID get_class = jni->GetMethodID(
            target_class, "getClass", "()Ljava/lang/Class;");
        represented_class = get_class == nullptr ? nullptr :
                jni->CallObjectMethod(target, get_class);
    }
    jmethodID get_methods = jni->GetMethodID(
        class_class, "getMethods", "()[Ljava/lang/reflect/Method;");
    jobjectArray methods = get_methods == nullptr || represented_class == nullptr ?
            nullptr : static_cast<jobjectArray>(
                jni->CallObjectMethod(represented_class, get_methods));
    if (methods != nullptr) {
        jsize count = jni->GetArrayLength(methods);
        for (jsize index = 0; index < count; ++index) {
            jobject method = jni->GetObjectArrayElement(methods, index);
            if (method == nullptr) {
                continue;
            }
            jclass method_class = jni->GetObjectClass(method);
            jmethodID is_annotation = method_class == nullptr ? nullptr :
                    jni->GetMethodID(method_class, "isAnnotationPresent",
                                     "(Ljava/lang/Class;)Z");
            if (is_annotation != nullptr && jni->CallBooleanMethod(
                    method, is_annotation, annotation_class) == JNI_TRUE) {
                jmethodID get_parameters = jni->GetMethodID(
                    method_class, "getParameterTypes", "()[Ljava/lang/Class;");
                jobjectArray parameters = get_parameters == nullptr ? nullptr :
                        static_cast<jobjectArray>(jni->CallObjectMethod(
                            method, get_parameters));
                if (parameters != nullptr && jni->GetArrayLength(parameters) > 0) {
                    jclass parameter = static_cast<jclass>(
                        jni->GetObjectArrayElement(parameters, 0));
                    if (parameter != nullptr) {
                        events.push_back(java_class_name(jni, parameter));
                        jni->DeleteLocalRef(parameter);
                    }
                    jni->DeleteLocalRef(parameters);
                }
            }
            if (method_class != nullptr) jni->DeleteLocalRef(method_class);
            jni->DeleteLocalRef(method);
        }
        jni->DeleteLocalRef(methods);
    }
    if (represented_class != nullptr && !jni->IsSameObject(
            represented_class, target)) {
        jni->DeleteLocalRef(represented_class);
    }
    jni->DeleteLocalRef(target_class);
    jni->DeleteLocalRef(class_class);
    jni->DeleteLocalRef(annotation_class);
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
        events.clear();
    }
    return events;
}

static void JNICALL register_event_breakpoint(
        jvmtiEnv* env, JNIEnv* jni, jthread thread, jmethodID method, jlocation) {
    if (!g_intercept_enabled || t_register_event_internal ||
        g_register_event_methods.find(method) == g_register_event_methods.end()) {
        return;
    }
    char* method_name = nullptr;
    char* signature = nullptr;
    char* generic = nullptr;
    if (original_GetMethodName(env, method, &method_name, &signature, &generic) !=
            JVMTI_ERROR_NONE || method_name == nullptr || signature == nullptr ||
        strcmp(method_name, "register") != 0 ||
        strcmp(signature,
               "(Lnet/minecraft/resources/ResourceKey;Lnet/minecraft/resources/ResourceLocation;Ljava/util/function/Supplier;)V") != 0) {
        if (method_name != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(method_name));
        if (signature != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(signature));
        if (generic != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(generic));
        return;
    }
    if (method_name != nullptr) original_Deallocate(
        env, reinterpret_cast<unsigned char*>(method_name));
    if (signature != nullptr) original_Deallocate(
        env, reinterpret_cast<unsigned char*>(signature));
    if (generic != nullptr) original_Deallocate(
        env, reinterpret_cast<unsigned char*>(generic));

    jobject event = nullptr;
    jobject registry_key = nullptr;
    jobject name = nullptr;
    jobject supplier = nullptr;
    if (original_GetLocalObject(env, thread, 0, 0, &event) != JVMTI_ERROR_NONE ||
        original_GetLocalObject(env, thread, 0, 1, &registry_key) !=
            JVMTI_ERROR_NONE ||
        original_GetLocalObject(env, thread, 0, 2, &name) != JVMTI_ERROR_NONE ||
        original_GetLocalObject(env, thread, 0, 3, &supplier) != JVMTI_ERROR_NONE ||
        event == nullptr || registry_key == nullptr || name == nullptr ||
        supplier == nullptr) {
        if (event != nullptr) jni->DeleteLocalRef(event);
        if (registry_key != nullptr) jni->DeleteLocalRef(registry_key);
        if (name != nullptr) jni->DeleteLocalRef(name);
        if (supplier != nullptr) jni->DeleteLocalRef(supplier);
        return;
    }

    jclass helper = jni->FindClass("wakaba/hiiro/jvmtikiller/jni/RegistryTakeover");
    if (helper == nullptr) {
        jni->ExceptionClear();
        jni->DeleteLocalRef(event);
        jni->DeleteLocalRef(registry_key);
        jni->DeleteLocalRef(name);
        jni->DeleteLocalRef(supplier);
        return;
    }
    jmethodID shell_supplier = jni->GetStaticMethodID(
        helper, "shellSupplier",
        "(Lnet/minecraftforge/registries/RegisterEvent;Lnet/minecraft/resources/ResourceKey;Lnet/minecraft/resources/ResourceLocation;Ljava/util/function/Supplier;)Ljava/util/function/Supplier;");
    jobject shell = shell_supplier == nullptr ? nullptr :
            static_cast<jobject>(jni->CallStaticObjectMethod(
                helper, shell_supplier, event, registry_key, name, supplier));
    jni->DeleteLocalRef(helper);
    if (shell == nullptr || jni->IsSameObject(shell, supplier) == JNI_TRUE) {
        if (shell != nullptr) jni->DeleteLocalRef(shell);
        jni->DeleteLocalRef(event);
        jni->DeleteLocalRef(registry_key);
        jni->DeleteLocalRef(name);
        jni->DeleteLocalRef(supplier);
        return;
    }

    jclass event_class = jni->FindClass("net/minecraftforge/registries/RegisterEvent");
    if (event_class != nullptr) {
        t_register_event_internal = true;
        jni->CallNonvirtualVoidMethod(
            event, event_class, method, registry_key, name, shell);
        t_register_event_internal = false;
        if (jni->ExceptionCheck()) {
            jni->ExceptionDescribe();
            jni->ExceptionClear();
        }
        jni->DeleteLocalRef(event_class);
    }
    jvmtiError early_return = original_ForceEarlyReturnVoid(env, thread);
    static volatile LONG takeover_count = 0;
    if (InterlockedIncrement(&takeover_count) <= 128) {
        logf("REGISTRY_TAKEOVER shell error=%d count=%ld",
             early_return, takeover_count);
    }
    jni->DeleteLocalRef(shell);
    jni->DeleteLocalRef(event);
    jni->DeleteLocalRef(registry_key);
    jni->DeleteLocalRef(name);
    jni->DeleteLocalRef(supplier);
}

static void JNICALL null_translation_breakpoint(
        jvmtiEnv* env, JNIEnv* jni, jthread thread, jmethodID method, jlocation) {
    if (g_null_translation_methods.find(method) == g_null_translation_methods.end()) {
        return;
    }
    jobject text = nullptr;
    if (original_GetLocalObject(env, thread, 0, 1, &text) != JVMTI_ERROR_NONE) {
        return;
    }
    if (text == nullptr) {
        jvmtiError early_return = original_ForceEarlyReturnVoid(env, thread);
        static volatile LONG suppressed = 0;
        if (InterlockedIncrement(&suppressed) <= 32) {
            logf("NULL_TRANSLATION suppressed=1 error=%d", early_return);
        }
    } else {
        jni->DeleteLocalRef(text);
    }
}

static void JNICALL shell_tooltip_breakpoint(
        jvmtiEnv* env, JNIEnv* jni, jthread thread, jmethodID method, jlocation) {
    if (g_shell_tooltip_methods.find(method) == g_shell_tooltip_methods.end()) {
        return;
    }
    jobject stack = nullptr;
    if (original_GetLocalObject(env, thread, 0, 0, &stack) != JVMTI_ERROR_NONE ||
        stack == nullptr) {
        return;
    }
    jclass stack_class = jni->GetObjectClass(stack);
    jmethodID get_item = stack_class == nullptr ? nullptr :
            jni->GetMethodID(stack_class, "m_41720_",
                             "()Lnet/minecraft/world/item/Item;");
    if (get_item == nullptr) {
        jni->ExceptionClear();
        if (stack_class != nullptr) jni->DeleteLocalRef(stack_class);
        jni->DeleteLocalRef(stack);
        return;
    }
    jobject item = jni->CallObjectMethod(stack, get_item);
    bool shell_item = false;
    if (item != nullptr) {
        jclass item_class = jni->GetObjectClass(item);
        char* signature = nullptr;
        if (item_class != nullptr && original_GetClassSignature(
                env, item_class, &signature, nullptr) == JVMTI_ERROR_NONE &&
            signature != nullptr) {
            shell_item = strcmp(signature,
                "Lwakaba/hiiro/jvmtikiller/jni/ShellItem;") == 0;
            original_Deallocate(env, reinterpret_cast<unsigned char*>(signature));
        }
        if (item_class != nullptr) jni->DeleteLocalRef(item_class);
    }
    if (stack_class != nullptr) jni->DeleteLocalRef(stack_class);
    if (item != nullptr) jni->DeleteLocalRef(item);
    if (!shell_item) {
        jni->DeleteLocalRef(stack);
        return;
    }

    jclass list_class = jni->FindClass("java/util/ArrayList");
    jmethodID constructor = list_class == nullptr ? nullptr :
            jni->GetMethodID(list_class, "<init>", "()V");
    jobject tooltip = constructor == nullptr ? nullptr :
            jni->NewObject(list_class, constructor);
    if (list_class != nullptr) jni->DeleteLocalRef(list_class);
    if (tooltip != nullptr) {
        jvmtiError early_return = original_ForceEarlyReturnObject(
            env, thread, tooltip);
        static volatile LONG suppressed = 0;
        if (InterlockedIncrement(&suppressed) <= 32) {
            logf("SHELL_TOOLTIP suppressed=1 error=%d", early_return);
        }
        jni->DeleteLocalRef(tooltip);
    }
    jni->DeleteLocalRef(stack);
}

static void JNICALL eventbus_register_breakpoint(
        jvmtiEnv* env, JNIEnv* jni, jthread thread, jmethodID method, jlocation) {
    if (method != nullptr && method == g_event_dispatch_method) {
        dispatch_native_event(env, jni, thread);
        return;
    }
    if (health_zero_method_contains(method)) {
        jobject self = nullptr;
        if (!breakpoint_player_this(env, jni, thread, &self)) {
            return;
        }
        const bool death_active =
                InterlockedCompareExchange(&g_native_death_screen_active, 0, 0) != 0;
        const jfloat value = death_active ? 0.0F : 20.0F;
        jvmtiError error = original_ForceEarlyReturnFloat(env, thread, value);
        LONG count = InterlockedIncrement(&g_health_zero_forced);
        if (count <= 8 || count % 4096 == 0) {
            logf("PLAYER_DEFENSE getHealth value=%.1f error=%d count=%ld",
                 static_cast<double>(value), error, count);
        }
        jni->DeleteLocalRef(self);
        return;
    }
    if (method != nullptr && g_player_dead_methods.find(method) !=
            g_player_dead_methods.end()) {
        jobject self = nullptr;
        if (!breakpoint_player_this(env, jni, thread, &self)) {
            return;
        }
        jvmtiError error = original_ForceEarlyReturnInt(env, thread, 0);
        LONG count = InterlockedIncrement(&g_player_defense_count);
        if (count <= 8 || count % 4096 == 0) {
            logf("PLAYER_DEFENSE isDeadOrDying value=0 error=%d count=%ld",
                 error, count);
        }
        jni->DeleteLocalRef(self);
        return;
    }
    if (method != nullptr && g_player_alive_methods.find(method) !=
            g_player_alive_methods.end()) {
        if (InterlockedCompareExchange(&g_native_death_screen_active, 0, 0) != 0) {
            return;
        }
        jobject self = nullptr;
        if (!breakpoint_player_this(env, jni, thread, &self)) {
            return;
        }
        jvmtiError error = original_ForceEarlyReturnInt(env, thread, 1);
        LONG count = InterlockedIncrement(&g_player_defense_count);
        if (count <= 8 || count % 4096 == 0) {
            logf("PLAYER_DEFENSE isAlive value=1 error=%d count=%ld", error, count);
        }
        jni->DeleteLocalRef(self);
        return;
    }
    if (method != nullptr && g_player_die_methods.find(method) !=
            g_player_die_methods.end()) {
        if (InterlockedCompareExchange(&g_native_death_screen_active, 0, 0) != 0) {
            // /forceKill's death screen is active: let the real death run.
            return;
        }
        jobject self = nullptr;
        if (!breakpoint_player_this(env, jni, thread, &self)) {
            return;
        }
        jvmtiError error = original_ForceEarlyReturnVoid(env, thread);
        LONG count = InterlockedIncrement(&g_player_defense_count);
        if (count <= 8 || count % 4096 == 0) {
            logf("PLAYER_DEFENSE die cancelled error=%d count=%ld", error, count);
        }
        jni->DeleteLocalRef(self);
        return;
    }
    if (method != nullptr &&
        g_player_show_death_screen_methods.find(method) !=
            g_player_show_death_screen_methods.end()) {
        original_ForceEarlyReturnInt(env, thread, 0);
        return;
    }
    if (method != nullptr && g_null_translation_methods.find(method) !=
            g_null_translation_methods.end()) {
        null_translation_breakpoint(env, jni, thread, method, 0);
        return;
    }
    if (method != nullptr && g_shell_tooltip_methods.find(method) !=
            g_shell_tooltip_methods.end()) {
        shell_tooltip_breakpoint(env, jni, thread, method, 0);
        return;
    }
    if (method != nullptr && g_register_event_methods.find(method) !=
            g_register_event_methods.end()) {
        register_event_breakpoint(env, jni, thread, method, 0);
        return;
    }
    if (method != nullptr && method == g_packet_dispatch_method) {
        disconnect_packet_breakpoint(env, jni, thread, method, 0);
        return;
    }
    if (method != nullptr && method == g_kill_command_method) {
        kill_command_breakpoint(env, jni, thread, method, 0);
        return;
    }
    if (method != nullptr && g_damage_methods.find(method) != g_damage_methods.end()) {
        damage_chain_breakpoint(env, jni, thread, method, 0);
        return;
    }
    if (method == nullptr || g_eventbus_listener_methods.find(method) ==
            g_eventbus_listener_methods.end() ||
        env == nullptr || jni == nullptr || thread == nullptr) {
        return;
    }
    char* method_name = nullptr;
    char* method_signature = nullptr;
    char* generic_signature = nullptr;
    if (original_GetMethodName(env, method, &method_name, &method_signature,
                               &generic_signature) != JVMTI_ERROR_NONE ||
        method_name == nullptr || method_signature == nullptr) {
        if (method_name != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(method_name));
        if (method_signature != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(method_signature));
        if (generic_signature != nullptr) original_Deallocate(
            env, reinterpret_cast<unsigned char*>(generic_signature));
        return;
    }
    jint target_slot = 1;
    if (strcmp(method_name, "register") != 0) {
        std::string descriptor(method_signature);
        std::size_t open = descriptor.find('(');
        std::size_t close = open == std::string::npos
                ? std::string::npos : descriptor.find(')', open + 1);
        target_slot = 0;
        if (open != std::string::npos && close != std::string::npos) {
            for (std::size_t index = open + 1; index < close; ++index) {
                char type = descriptor[index];
                if (type == '[') {
                    ++target_slot;
                    while (index + 1 < close && descriptor[index + 1] == '[') {
                        ++index;
                    }
                    ++index;
                    if (index < close && descriptor[index] == 'L') {
                        std::size_t end = descriptor.find(';', index + 1);
                        if (end == std::string::npos || end >= close) {
                            target_slot = 0;
                            break;
                        }
                        index = end;
                    }
                } else if (type == 'L') {
                    std::size_t end = descriptor.find(';', index + 1);
                    if (end == std::string::npos || end >= close) {
                        target_slot = 0;
                        break;
                    }
                    index = end;
                    ++target_slot;
                } else if (type == 'J' || type == 'D') {
                    target_slot += 2;
                } else {
                    ++target_slot;
                }
            }
        }
    }
    bool listener_core = strcmp(method_name, "addListener") == 0;
    std::string event_name;
    if (listener_core) {
        jobject event_class = nullptr;
        if (original_GetLocalObject(env, thread, 0, 3, &event_class) ==
                JVMTI_ERROR_NONE && event_class != nullptr) {
            event_name = java_class_name(jni, static_cast<jclass>(event_class));
            jni->DeleteLocalRef(event_class);
        }
    }
    original_Deallocate(env, reinterpret_cast<unsigned char*>(method_name));
    original_Deallocate(env, reinterpret_cast<unsigned char*>(method_signature));
    if (generic_signature != nullptr) original_Deallocate(
        env, reinterpret_cast<unsigned char*>(generic_signature));
    if (target_slot <= 0) {
        return;
    }
    static volatile LONG hit_count = 0;
    LONG hit = InterlockedIncrement(&hit_count);
    if (hit <= 8) {
        logf("EVENTBUS_REGISTER_BREAKPOINT hit method=%p slot=%d", method, target_slot);
    }
    jobject target = nullptr;
    jvmtiError local_error = original_GetLocalObject(
        env, thread, 0, target_slot, &target);
    if (local_error != JVMTI_ERROR_NONE || target == nullptr) {
        if (hit <= 8) {
            logf("EVENTBUS_REGISTER_BREAKPOINT target unavailable error=%d target=%p",
                 local_error, target);
        }
        return;
    }
    jclass target_class = jni->GetObjectClass(target);
    if (target_class == nullptr) {
        jni->DeleteLocalRef(target);
        jni->ExceptionClear();
        return;
    }
    char* class_signature = nullptr;
    if (original_GetClassSignature(env, target_class, &class_signature, nullptr) !=
            JVMTI_ERROR_NONE || class_signature == nullptr) {
        jni->DeleteLocalRef(target_class);
        jni->DeleteLocalRef(target);
        jni->ExceptionClear();
        return;
    }
    std::string class_name(class_signature);
    original_Deallocate(env, reinterpret_cast<unsigned char*>(class_signature));
    if (class_name.size() >= 2 && class_name.front() == 'L' &&
        class_name.back() == ';') {
        class_name = class_name.substr(1, class_name.size() - 2);
    }
    std::replace(class_name.begin(), class_name.end(), '/', '.');
    if (class_name == "java.lang.Class") {
        jmethodID get_name = jni->GetMethodID(target_class, "getName", "()Ljava/lang/String;");
        jstring represented_name = get_name == nullptr ? nullptr :
                static_cast<jstring>(jni->CallObjectMethod(target, get_name));
        if (represented_name != nullptr) {
            const char* chars = jni->GetStringUTFChars(represented_name, nullptr);
            if (chars != nullptr) {
                class_name.assign(chars);
                jni->ReleaseStringUTFChars(represented_name, chars);
            }
            jni->DeleteLocalRef(represented_name);
        }
        if (jni->ExceptionCheck()) {
            jni->ExceptionClear();
        }
    }
    bool genuine_jdk = false;
    if (is_jdk_platform_class(class_name) && env != nullptr) {
        jobject loader = nullptr;
        if (original_GetClassLoader(env, target_class, &loader) ==
                JVMTI_ERROR_NONE) {
            genuine_jdk =
                    is_trusted_jdk_class_loader(env, jni, loader);
            if (loader != nullptr) {
                jni->DeleteLocalRef(loader);
            }
        }
    }
    bool allowed = genuine_jdk ||
            is_platform_dependency_class(class_name) ||
            class_name.find("wakaba.hiiro.jvmtikiller.") == 0;
    if (!allowed) {
        if (!listener_core) {
            auto events = object_listener_event_names(jni, target);
            std::string joined;
            bool has_critical = false;
            for (const std::string& object_event : events) {
                if (!joined.empty()) joined += ",";
                joined += object_event;
                if (is_critical_registration_event(object_event)) {
                    has_critical = true;
                }
            }
            allowed = has_critical;
            if (allowed) {
                static volatile LONG object_event_log_count = 0;
                if (InterlockedIncrement(&object_event_log_count) <= 64) {
                    logf("EVENTBUS_REGISTER_ALLOWED class=%s events=%s",
                         class_name.c_str(), joined.c_str());
                }
            }
        }
        if (!allowed && is_safe_registration_event(event_name)) {
            allowed = true;
            static volatile LONG event_log_count = 0;
            if (InterlockedIncrement(&event_log_count) <= 64) {
                logf("EVENTBUS_REGISTER_ALLOWED class=%s event=%s",
                     class_name.c_str(), event_name.c_str());
            }
        } else if (!allowed) {
            static volatile LONG unknown_event_log_count = 0;
            if (InterlockedIncrement(&unknown_event_log_count) <= 64) {
                logf("EVENTBUS_REGISTER_EVENT class=%s event=%s",
                     class_name.c_str(), event_name.empty() ? "<unresolved>" :
                     event_name.c_str());
            }
        }
    }
    if (!allowed) {
        jvmtiError early_return = original_ForceEarlyReturnVoid(env, thread);
        LONG count = InterlockedIncrement(&g_eventbus_register_blocked);
        if (count <= 64 || count % 1024 == 0) {
            logf("EVENTBUS_REGISTER_BLOCKED class=%s error=%d count=%ld",
                 class_name.c_str(), early_return, count);
        }
    }
    jni->DeleteLocalRef(target_class);
    jni->DeleteLocalRef(target);
}

static void JNICALL profile_class_prepare(
        jvmtiEnv* env, JNIEnv* jni, jthread, jclass klass) {
    if (env == nullptr || jni == nullptr || klass == nullptr) {
        return;
    }
    std::string class_name = internal_class_name(env, klass);
    if (class_name == "wakaba/hiiro/jvmtikiller/jni/NativeEventDispatch") {
        register_event_dispatch_method(env, klass);
    }
    if (class_name == "net/minecraft/world/entity/LivingEntity") {
        register_health_helper(jni, klass);
    }
    if (class_name == "net/minecraft/world/entity/player/Player" &&
        g_player_type_class == nullptr) {
        jclass global = static_cast<jclass>(jni->NewGlobalRef(klass));
        if (global != nullptr) {
            jclass previous = static_cast<jclass>(
                    InterlockedCompareExchangePointer(
                            reinterpret_cast<PVOID volatile*>(
                                    &g_player_type_class),
                            global, nullptr));
            if (previous != nullptr) {
                jni->DeleteGlobalRef(global);
            }
        }
    }
    if (class_name == "net/minecraft/network/Connection") {
        install_disconnect_packet_guard(env, jni, klass);
        return;
    }
    if (class_name == "net/minecraft/network/chat/contents/TranslatableContents") {
        jint method_count = 0;
        jmethodID* methods = nullptr;
        if (original_GetClassMethods(env, klass, &method_count, &methods) !=
                JVMTI_ERROR_NONE || methods == nullptr) {
            return;
        }
        jint installed = 0;
        for (jint index = 0; index < method_count; ++index) {
            char* name = nullptr;
            char* signature = nullptr;
            char* generic = nullptr;
            if (original_GetMethodName(
                    env, methods[index], &name, &signature, &generic) !=
                        JVMTI_ERROR_NONE || name == nullptr || signature == nullptr ||
                strcmp(name, "m_237515_") != 0 ||
                strcmp(signature,
                       "(Ljava/lang/String;Ljava/util/function/Consumer;)V") != 0) {
                if (name != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(name));
                if (signature != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(signature));
                if (generic != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(generic));
                continue;
            }
            jvmtiError breakpoint_error = original_SetBreakpoint(
                env, methods[index], 0);
            if (breakpoint_error == JVMTI_ERROR_NONE) {
                g_null_translation_methods.insert(methods[index]);
                ++installed;
            } else {
                logf("NULL_TRANSLATION breakpoint failed error=%d",
                     breakpoint_error);
            }
            if (name != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(name));
            if (signature != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(signature));
            if (generic != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(generic));
        }
        original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
        logf("NULL_TRANSLATION breakpoints active=%d", installed);
        return;
    }
    if (class_name == "net/minecraftforge/registries/RegisterEvent") {
        if (!g_intercept_enabled) {
            logf("REGISTRY_TAKEOVER disabled intercept=0");
            return;
        }
        jint method_count = 0;
        jmethodID* methods = nullptr;
        if (original_GetClassMethods(env, klass, &method_count, &methods) !=
                JVMTI_ERROR_NONE || methods == nullptr) {
            return;
        }
        jint installed = 0;
        for (jint index = 0; index < method_count; ++index) {
            char* name = nullptr;
            char* signature = nullptr;
            char* generic = nullptr;
            if (original_GetMethodName(
                    env, methods[index], &name, &signature, &generic) !=
                        JVMTI_ERROR_NONE || name == nullptr || signature == nullptr ||
                strcmp(name, "register") != 0 ||
                strcmp(signature,
                       "(Lnet/minecraft/resources/ResourceKey;Lnet/minecraft/resources/ResourceLocation;Ljava/util/function/Supplier;)V") != 0) {
                if (name != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(name));
                if (signature != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(signature));
                if (generic != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(generic));
                continue;
            }
            jvmtiError breakpoint_error = original_SetBreakpoint(
                env, methods[index], 0);
            if (breakpoint_error == JVMTI_ERROR_NONE) {
                g_register_event_methods.insert(methods[index]);
                ++installed;
            } else {
                logf("REGISTRY_TAKEOVER breakpoint failed error=%d",
                     breakpoint_error);
            }
            if (name != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(name));
            if (signature != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(signature));
            if (generic != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(generic));
        }
        original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
        logf("REGISTRY_TAKEOVER breakpoints active=%d enabled=%d",
             installed, g_intercept_enabled ? 1 : 0);
        return;
    }
    if (class_name == "net/minecraftforge/eventbus/EventBus") {
        if (!g_intercept_enabled) {
            logf("EVENTBUS_REGISTER_GUARD disabled intercept=0");
            return;
        }
        jint method_count = 0;
        jmethodID* methods = nullptr;
        if (env->functions->GetClassMethods(env, klass, &method_count, &methods) !=
                JVMTI_ERROR_NONE || methods == nullptr) {
            return;
        }
        jint installed = 0;
        for (jint index = 0; index < method_count; ++index) {
            char* name = nullptr;
            char* signature = nullptr;
            char* generic = nullptr;
            jint modifiers = 0;
            if (env->functions->GetMethodName(
                    env, methods[index], &name, &signature, &generic) !=
                        JVMTI_ERROR_NONE ||
                env->functions->GetMethodModifiers(
                    env, methods[index], &modifiers) != JVMTI_ERROR_NONE ||
                name == nullptr || signature == nullptr ||
                !(((modifiers & 0x0001) != 0 && strcmp(name, "register") == 0) ||
                  (strcmp(name, "addListener") == 0 &&
                   strcmp(signature,
                          "(Lnet/minecraftforge/eventbus/api/EventPriority;Ljava/util/function/Predicate;Ljava/lang/Class;Ljava/util/function/Consumer;)V") == 0))) {
                if (name != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(name));
                if (signature != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(signature));
                if (generic != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(generic));
                continue;
            }
            jvmtiError breakpoint_error = original_SetBreakpoint(
                env, methods[index], 0);
            if (breakpoint_error == JVMTI_ERROR_NONE) {
                g_eventbus_listener_methods.insert(methods[index]);
                ++installed;
            } else {
                logf("EVENTBUS_REGISTER_GUARD breakpoint failed method=%s error=%d",
                     name == nullptr ? "<null>" : name, breakpoint_error);
                jni->ExceptionClear();
            }
            if (name != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(name));
            if (signature != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(signature));
            if (generic != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(generic));
        }
        original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
        logf("EVENTBUS_REGISTER_GUARD breakpoints active=%d", installed);
        return;
    }
    if (class_name == "net/minecraft/server/commands/KillCommand") {
        jint method_count = 0;
        jmethodID* methods = nullptr;
        if (env->functions->GetClassMethods(env, klass, &method_count, &methods) !=
                JVMTI_ERROR_NONE || methods == nullptr) {
            return;
        }
        for (jint index = 0; index < method_count; ++index) {
            char* name = nullptr;
            char* signature = nullptr;
            char* generic = nullptr;
            if (env->functions->GetMethodName(
                    env, methods[index], &name, &signature, &generic) !=
                        JVMTI_ERROR_NONE || name == nullptr || signature == nullptr ||
                strcmp(name, "m_137813_") != 0 ||
                strcmp(signature,
                       "(Lnet/minecraft/commands/CommandSourceStack;Ljava/util/Collection;)I") != 0) {
                if (name != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(name));
                if (signature != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(signature));
                if (generic != nullptr) original_Deallocate(
                    env, reinterpret_cast<unsigned char*>(generic));
                continue;
            }
            g_kill_command_method = methods[index];
            jvmtiError breakpoint_error = original_SetBreakpoint(
                env, methods[index], 0);
            if (breakpoint_error == JVMTI_ERROR_NONE) {
                logf("KILL_COMMAND_GUARD breakpoint active method=%p", methods[index]);
            } else {
                g_kill_command_method = nullptr;
                logf("KILL_COMMAND_GUARD breakpoint failed error=%d",
                     breakpoint_error);
                jni->ExceptionClear();
            }
            if (name != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(name));
            if (signature != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(signature));
            if (generic != nullptr) original_Deallocate(
                env, reinterpret_cast<unsigned char*>(generic));
            break;
        }
        original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
        return;
    }
    if (class_name == "net/minecraft/world/entity/Entity" ||
        class_name == "net/minecraft/world/entity/LivingEntity" ||
        class_name == "net/minecraft/world/entity/player/Player" ||
        class_name == "net/minecraft/client/player/LocalPlayer" ||
        class_name == "net/minecraft/server/level/ServerPlayer") {
        install_damage_method_breakpoints(env, jni, klass);
        if (class_name == "net/minecraft/world/entity/LivingEntity" ||
            class_name == "net/minecraft/world/entity/player/Player" ||
            class_name == "net/minecraft/server/level/ServerPlayer" ||
            class_name == "net/minecraft/client/player/LocalPlayer") {
            install_player_defense_breakpoints(env, jni, klass, class_name);
        }
    }
    jclass superclass = jni->functions->GetSuperclass(jni, klass);
    if (superclass == nullptr) {
        return;
    }
    std::string super_name = internal_class_name(env, superclass);
    jni->DeleteLocalRef(superclass);
    if (super_name != "net/minecraft/client/player/LocalPlayer" &&
        super_name != "net/minecraft/server/level/ServerPlayer" &&
        super_name != "net/minecraft/client/multiplayer/ClientLevel") {
        return;
    }
    install_damage_method_breakpoints(env, jni, klass);
    std::replace(class_name.begin(), class_name.end(), '/', '.');
    logf("CLASS_LINEAGE class=%s super=%s", class_name.c_str(), super_name.c_str());
    jint method_count = 0;
    jmethodID* methods = nullptr;
    if (env->functions->GetClassMethods(env, klass, &method_count, &methods) !=
            JVMTI_ERROR_NONE || methods == nullptr) {
        return;
    }
    logf("CLASS_LINEAGE class=%s declaredMethods=%d", class_name.c_str(), method_count);
    jint logged = 0;
    for (jint index = 0; index < method_count && logged < 128; ++index) {
        char* name = nullptr;
        char* signature = nullptr;
        char* generic = nullptr;
        if (env->functions->GetMethodName(
                env, methods[index], &name, &signature, &generic) == JVMTI_ERROR_NONE) {
            logf("CLASS_LINEAGE class=%s method=%s signature=%s",
                 class_name.c_str(), name == nullptr ? "<null>" : name,
                 signature == nullptr ? "<null>" : signature);
            ++logged;
        }
        if (name != nullptr) original_Deallocate(env, reinterpret_cast<unsigned char*>(name));
        if (signature != nullptr) original_Deallocate(env, reinterpret_cast<unsigned char*>(signature));
        if (generic != nullptr) original_Deallocate(env, reinterpret_cast<unsigned char*>(generic));
    }
    original_Deallocate(env, reinterpret_cast<unsigned char*>(methods));
}

static void log_java_stack(jthread thread, const char* reason) {
    if (g_env == nullptr || thread == nullptr) {
        return;
    }
    jvmtiFrameInfo frames[32]{};
    jint frame_count = 0;
    jvmtiError error = g_env->functions->GetStackTrace(
        g_env, thread, 0, static_cast<jint>(sizeof(frames) / sizeof(frames[0])),
        frames, &frame_count);
    if (error != JVMTI_ERROR_NONE || frame_count <= 0) {
        logf("STACK_JAVA reason=%s unavailable error=%d frames=%d",
             reason, error, frame_count);
        return;
    }
    logf("STACK_JAVA reason=%s frames=%d", reason, frame_count);
    for (jint index = 0; index < frame_count; ++index) {
        jclass declaring = nullptr;
        if (g_env->functions->GetMethodDeclaringClass(
                g_env, frames[index].method, &declaring) != JVMTI_ERROR_NONE ||
            declaring == nullptr) {
            continue;
        }
        char* method_name = nullptr;
        char* signature = nullptr;
        char* generic = nullptr;
        if (g_env->functions->GetMethodName(
                g_env, frames[index].method, &method_name, &signature, &generic) !=
                JVMTI_ERROR_NONE) {
            continue;
        }
        logf("STACK_JAVA reason=%s frame=%d class=%s method=%s signature=%s line=%lld",
             reason, index, internal_class_name(g_env, declaring).c_str(),
             method_name == nullptr ? "<null>" : method_name,
             signature == nullptr ? "<null>" : signature,
             static_cast<long long>(frames[index].location));
        if (method_name != nullptr) {
            original_Deallocate(g_env, reinterpret_cast<unsigned char*>(method_name));
        }
        if (signature != nullptr) {
            original_Deallocate(g_env, reinterpret_cast<unsigned char*>(signature));
        }
        if (generic != nullptr) {
            original_Deallocate(g_env, reinterpret_cast<unsigned char*>(generic));
        }
    }
}

static void log_current_java_stack(const char* reason) {
    if (g_vm == nullptr || original_get_env == nullptr) {
        return;
    }
    JNIEnv* jni = nullptr;
    if (original_get_env(g_vm, reinterpret_cast<void**>(&jni), JNI_VERSION_1_8) !=
            JNI_OK || jni == nullptr) {
        return;
    }
    jthread thread = nullptr;
    if (g_env->functions->GetCurrentThread(g_env, &thread) == JVMTI_ERROR_NONE &&
        thread != nullptr) {
        log_java_stack(thread, reason);
        jni->DeleteLocalRef(thread);
    }
}

static jthread find_render_thread(JNIEnv* jni) {
    if (g_env == nullptr || jni == nullptr) {
        return nullptr;
    }
    jint thread_count = 0;
    jthread* threads = nullptr;
    if (g_env->functions->GetAllThreads(g_env, &thread_count, &threads) != JVMTI_ERROR_NONE ||
        threads == nullptr || thread_count <= 0) {
        return nullptr;
    }
    jthread render_thread = nullptr;
    for (jint index = 0; index < thread_count; ++index) {
        jvmtiThreadInfo info{};
        if (g_env->functions->GetThreadInfo(g_env, threads[index], &info) == JVMTI_ERROR_NONE &&
            info.name != nullptr) {
            if (strcmp(info.name, "Render thread") == 0) {
                render_thread = threads[index];
            }
            original_Deallocate(g_env, reinterpret_cast<unsigned char*>(info.name));
        }
    }
    for (jint index = 0; index < thread_count; ++index) {
        if (threads[index] != render_thread) {
            jni->DeleteLocalRef(threads[index]);
        }
    }
    original_Deallocate(g_env, reinterpret_cast<unsigned char*>(threads));
    return render_thread;
}

static std::wstring utf8_to_wide(const char* value) {
    int length = MultiByteToWideChar(CP_UTF8, 0, value, -1, nullptr, 0);
    if (length <= 0) {
        return std::wstring();
    }
    std::wstring result(length, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value, -1, result.data(), length);
    result.resize(length - 1);
    return result;
}

static std::string wide_to_utf8(const wchar_t* value) {
    int length = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 0) {
        return std::string();
    }
    std::string result(length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value, -1, result.data(), length, nullptr, nullptr);
    result.resize(length - 1);
    return result;
}

static std::string system_property(JNIEnv* jni, const char* name,
                                   bool log_value = true) {
    if (jni == nullptr) {
        return std::string();
    }
    jclass system_class = jni->FindClass("java/lang/System");
    if (system_class == nullptr) {
        jni->ExceptionClear();
        return std::string();
    }
    jmethodID get_property = jni->GetStaticMethodID(
        system_class, "getProperty", "(Ljava/lang/String;)Ljava/lang/String;");
    if (get_property == nullptr) {
        jni->DeleteLocalRef(system_class);
        jni->ExceptionClear();
        return std::string();
    }
    jstring key = jni->NewStringUTF(name);
    jobject value = jni->CallStaticObjectMethod(system_class, get_property, key);
    jni->DeleteLocalRef(key);
    jni->DeleteLocalRef(system_class);
    if (jni->ExceptionCheck() || value == nullptr) {
        jni->ExceptionClear();
        return std::string();
    }
    const char* chars = jni->GetStringUTFChars(static_cast<jstring>(value), nullptr);
    std::string result = chars == nullptr ? std::string() : std::string(chars);
    if (chars != nullptr) {
        jni->ReleaseStringUTFChars(static_cast<jstring>(value), chars);
    }
    jni->DeleteLocalRef(value);
    if (log_value) {
        logf("PROPERTY %s=%s", name, result.c_str());
    }
    return result;
}

static void log_jar_failure(JNIEnv* jni, const char* stage,
                            const std::string& jar_path, const std::string& entry_name) {
    if (jni->ExceptionCheck()) {
        jni->ExceptionDescribe();
    }
    jni->ExceptionClear();
    logf("RESTORE jar read failed stage=%s jar=%s entry=%s",
         stage, jar_path.c_str(), entry_name.c_str());
}

static bool read_jar_entry_java(JNIEnv* jni,
                                const std::string& jar_path,
                                const std::string& entry_name,
                                std::vector<unsigned char>& output) {
    if (jni == nullptr) {
        return false;
    }
    jclass jar_class = jni->FindClass("java/util/jar/JarFile");
    if (jar_class == nullptr) {
        log_jar_failure(jni, "FindClass", jar_path, entry_name);
        return false;
    }
    jmethodID constructor = jni->GetMethodID(jar_class, "<init>", "(Ljava/lang/String;)V");
    jmethodID get_entry = jni->GetMethodID(
        jar_class, "getJarEntry", "(Ljava/lang/String;)Ljava/util/jar/JarEntry;");
    jmethodID get_stream = jni->GetMethodID(
        jar_class, "getInputStream", "(Ljava/util/zip/ZipEntry;)Ljava/io/InputStream;");
    jmethodID close = jni->GetMethodID(jar_class, "close", "()V");
    if (constructor == nullptr || get_entry == nullptr || get_stream == nullptr || close == nullptr) {
        jni->DeleteLocalRef(jar_class);
        log_jar_failure(jni, "GetMethodID", jar_path, entry_name);
        return false;
    }

    jstring path = jni->NewStringUTF(jar_path.c_str());
    jobject jar = jni->NewObject(jar_class, constructor, path);
    jni->DeleteLocalRef(path);
    if (jni->ExceptionCheck() || jar == nullptr) {
        jni->DeleteLocalRef(jar_class);
        log_jar_failure(jni, "NewObject", jar_path, entry_name);
        return false;
    }
    jstring entry = jni->NewStringUTF(entry_name.c_str());
    jobject jar_entry = jni->CallObjectMethod(jar, get_entry, entry);
    jni->DeleteLocalRef(entry);
    if (jni->ExceptionCheck() || jar_entry == nullptr) {
        jni->CallVoidMethod(jar, close);
        jni->DeleteLocalRef(jar);
        jni->DeleteLocalRef(jar_class);
        log_jar_failure(jni, "getEntry", jar_path, entry_name);
        return false;
    }
    jobject stream = jni->CallObjectMethod(jar, get_stream, jar_entry);
    if (jni->ExceptionCheck() || stream == nullptr) {
        jni->CallVoidMethod(jar, close);
        jni->DeleteLocalRef(jar_entry);
        jni->DeleteLocalRef(jar);
        jni->DeleteLocalRef(jar_class);
        log_jar_failure(jni, "getInputStream", jar_path, entry_name);
        return false;
    }
    jclass stream_class = jni->GetObjectClass(stream);
    jmethodID read_all = jni->GetMethodID(stream_class, "readAllBytes", "()[B");
    jbyteArray array = read_all == nullptr ? nullptr : static_cast<jbyteArray>(
        jni->CallObjectMethod(stream, read_all));
    if (jni->ExceptionCheck() || array == nullptr) {
        jni->DeleteLocalRef(stream_class);
        jni->DeleteLocalRef(stream);
        jni->CallVoidMethod(jar, close);
        jni->DeleteLocalRef(jar_entry);
        jni->DeleteLocalRef(jar);
        jni->DeleteLocalRef(jar_class);
        log_jar_failure(jni, "readAllBytes", jar_path, entry_name);
        return false;
    }
    jsize length = jni->GetArrayLength(array);
    jbyte* elements = jni->GetByteArrayElements(array, nullptr);
    if (elements == nullptr) {
        jni->DeleteLocalRef(stream_class);
        jni->DeleteLocalRef(array);
        jni->DeleteLocalRef(stream);
        jni->CallVoidMethod(jar, close);
        jni->DeleteLocalRef(jar_entry);
        jni->DeleteLocalRef(jar);
        jni->DeleteLocalRef(jar_class);
        log_jar_failure(jni, "GetByteArrayElements", jar_path, entry_name);
        return false;
    }
    output.assign(elements, elements + length);
    jni->ReleaseByteArrayElements(array, elements, JNI_ABORT);
    jni->DeleteLocalRef(stream_class);
    jni->DeleteLocalRef(array);
    jni->DeleteLocalRef(stream);
    jni->CallVoidMethod(jar, close);
    jni->DeleteLocalRef(jar_entry);
    jni->DeleteLocalRef(jar);
    jni->DeleteLocalRef(jar_class);
    return true;
}

static bool read_jar_classes_java(JNIEnv* jni,
                                  const std::string& jar_path,
                                  bool override_existing,
                                  std::map<std::string, std::vector<unsigned char>>& output) {
    jclass jar_class = jni->FindClass("java/util/jar/JarFile");
    if (jar_class == nullptr) {
        jni->ExceptionClear();
        return false;
    }
    jmethodID constructor = jni->GetMethodID(jar_class, "<init>", "(Ljava/lang/String;)V");
    jmethodID get_stream = jni->GetMethodID(
        jar_class, "getInputStream", "(Ljava/util/zip/ZipEntry;)Ljava/io/InputStream;");
    jmethodID entries = jni->GetMethodID(
        jar_class, "entries", "()Ljava/util/Enumeration;");
    jmethodID close = jni->GetMethodID(jar_class, "close", "()V");
    if (constructor == nullptr || get_stream == nullptr || entries == nullptr || close == nullptr) {
        jni->DeleteLocalRef(jar_class);
        jni->ExceptionClear();
        return false;
    }

    jstring path = jni->NewStringUTF(jar_path.c_str());
    jobject jar = jni->NewObject(jar_class, constructor, path);
    jni->DeleteLocalRef(path);
    if (jni->ExceptionCheck() || jar == nullptr) {
        jni->DeleteLocalRef(jar_class);
        jni->ExceptionClear();
        return false;
    }
    jobject enumeration = jni->CallObjectMethod(jar, entries);
    if (jni->ExceptionCheck() || enumeration == nullptr) {
        jni->CallVoidMethod(jar, close);
        jni->DeleteLocalRef(jar);
        jni->DeleteLocalRef(jar_class);
        jni->ExceptionClear();
        return false;
    }

    jclass enum_class = jni->GetObjectClass(enumeration);
    jmethodID has_more = jni->GetMethodID(enum_class, "hasMoreElements", "()Z");
    jmethodID next = jni->GetMethodID(
        enum_class, "nextElement", "()Ljava/lang/Object;");
    if (has_more == nullptr || next == nullptr) {
        jni->DeleteLocalRef(enum_class);
        jni->DeleteLocalRef(enumeration);
        jni->CallVoidMethod(jar, close);
        jni->DeleteLocalRef(jar);
        jni->DeleteLocalRef(jar_class);
        jni->ExceptionClear();
        return false;
    }

    auto read_stream = [&](jobject stream, std::vector<unsigned char>& bytes) -> bool {
        jclass stream_class = jni->GetObjectClass(stream);
        jmethodID read_all = jni->GetMethodID(stream_class, "readAllBytes", "()[B");
        jmethodID close_stream = jni->GetMethodID(stream_class, "close", "()V");
        if (read_all == nullptr || close_stream == nullptr) {
            jni->DeleteLocalRef(stream_class);
            jni->ExceptionClear();
            return false;
        }
        jbyteArray array = static_cast<jbyteArray>(jni->CallObjectMethod(stream, read_all));
        if (jni->ExceptionCheck() || array == nullptr) {
            jni->DeleteLocalRef(stream_class);
            jni->ExceptionClear();
            return false;
        }
        jsize length = jni->GetArrayLength(array);
        jbyte* elements = jni->GetByteArrayElements(array, nullptr);
        if (elements == nullptr) {
            jni->DeleteLocalRef(stream_class);
            jni->DeleteLocalRef(array);
            jni->ExceptionClear();
            return false;
        }
        bytes.assign(elements, elements + length);
        jni->ReleaseByteArrayElements(array, elements, JNI_ABORT);
        jni->DeleteLocalRef(array);
        jni->CallVoidMethod(stream, close_stream);
        jni->DeleteLocalRef(stream_class);
        return true;
    };

    size_t loaded = 0;
    while (jni->CallBooleanMethod(enumeration, has_more)) {
        jobject entry_object = jni->CallObjectMethod(enumeration, next);
        if (jni->ExceptionCheck() || entry_object == nullptr) {
            jni->ExceptionClear();
            continue;
        }
        jclass entry_class = jni->GetObjectClass(entry_object);
        jmethodID get_name = jni->GetMethodID(entry_class, "getName", "()Ljava/lang/String;");
        jstring name_object = get_name == nullptr ? nullptr : static_cast<jstring>(
            jni->CallObjectMethod(entry_object, get_name));
        if (jni->ExceptionCheck() || name_object == nullptr) {
            jni->DeleteLocalRef(entry_class);
            jni->DeleteLocalRef(entry_object);
            jni->ExceptionClear();
            continue;
        }
        const char* chars = jni->GetStringUTFChars(name_object, nullptr);
        std::string entry_name = chars == nullptr ? std::string() : std::string(chars);
        if (chars != nullptr) {
            jni->ReleaseStringUTFChars(name_object, chars);
        }
        jni->DeleteLocalRef(name_object);
        jni->DeleteLocalRef(entry_class);

        if (entry_name.size() > 6 &&
            entry_name.compare(entry_name.size() - 6, 6, ".class") == 0) {
            std::string internal = entry_name.substr(0, entry_name.size() - 6);
            if (override_existing || output.find(internal) == output.end()) {
                jobject stream = jni->CallObjectMethod(jar, get_stream, entry_object);
                if (!jni->ExceptionCheck() && stream != nullptr) {
                    std::vector<unsigned char> bytes;
                    if (read_stream(stream, bytes)) {
                        output[internal] = std::move(bytes);
                        ++loaded;
                    }
                    jni->DeleteLocalRef(stream);
                } else {
                    jni->ExceptionClear();
                }
            }
        }
        jni->DeleteLocalRef(entry_object);
    }

    jni->DeleteLocalRef(enum_class);
    jni->DeleteLocalRef(enumeration);
    jni->CallVoidMethod(jar, close);
    jni->DeleteLocalRef(jar);
    jni->DeleteLocalRef(jar_class);
    logf("RESTORE jar scan complete jar=%s loaded=%zu override=%d",
         jar_path.c_str(), loaded, override_existing);
    return true;
}

static std::string launch_option(const std::string& command, const char* option) {
    size_t option_length = strlen(option);
    size_t position = 0;
    while ((position = command.find(option, position)) != std::string::npos) {
        if (position == 0 || command[position - 1] == ' ' ||
            command[position - 1] == '\t' || command[position - 1] == '\r' ||
            command[position - 1] == '\n') {
            break;
        }
        position += option_length;
    }
    if (position == std::string::npos) {
        return std::string();
    }
    position += option_length;
    if (position < command.size() && command[position] == '=') {
        ++position;
    } else {
        while (position < command.size() &&
               (command[position] == ' ' || command[position] == '\t' ||
                command[position] == '\r' || command[position] == '\n')) {
            ++position;
        }
    }
    size_t end = position;
    while (end < command.size() && command[end] != ' ' && command[end] != '\t' &&
           command[end] != '\r' && command[end] != '\n') {
        ++end;
    }
    std::string value = command.substr(position, end - position);
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        value = value.substr(1, value.size() - 2);
    }
    return value;
}

static bool parse_forge_version_folder(const std::string& name,
                                       std::string& mc_version,
                                       std::string& forge_version) {
    static const char* marker = "-Forge_";
    size_t position = name.find(marker);
    if (position == std::string::npos || position == 0 ||
        position + strlen(marker) >= name.size()) {
        return false;
    }
    mc_version = name.substr(0, position);
    forge_version = name.substr(position + strlen(marker));
    return !mc_version.empty() && !forge_version.empty();
}

static std::string normalize_jar_path(const std::string& path) {
    std::string normalized = path;
    std::replace(normalized.begin(), normalized.end(), '/', '\\');
    return normalized;
}

static std::string jar_version_from_path(const std::string& path,
                                         const std::string& directory_marker) {
    std::string normalized = normalize_jar_path(path);
    size_t marker = normalized.find(directory_marker);
    if (marker == std::string::npos) {
        return std::string();
    }
    size_t start = marker + directory_marker.size();
    size_t end = normalized.find('\\', start);
    return normalized.substr(start, end == std::string::npos
            ? std::string::npos : end - start);
}

static bool file_exists_wide(const std::wstring& path) {
    DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static bool find_baseline_jar_exact(const std::wstring& library_directory,
                                    const wchar_t* relative_directory,
                                    const std::wstring& version,
                                    const wchar_t* prefix,
                                    const wchar_t* suffix,
                                    std::wstring& output) {
    output.clear();
    std::wstring directory = library_directory + L"\\" + relative_directory +
            L"\\" + version;
    std::wstring pattern = directory + L"\\*.jar";
    WIN32_FIND_DATAW jar_data{};
    HANDLE jar = FindFirstFileW(pattern.c_str(), &jar_data);
    if (jar == INVALID_HANDLE_VALUE) {
        return false;
    }
    std::vector<std::wstring> candidates;
    size_t prefix_length = wcslen(prefix);
    size_t suffix_length = wcslen(suffix);
    do {
        size_t name_length = wcslen(jar_data.cFileName);
        if (name_length > prefix_length + suffix_length &&
            _wcsnicmp(jar_data.cFileName, prefix, prefix_length) == 0 &&
            _wcsicmp(jar_data.cFileName + name_length - suffix_length, suffix) == 0) {
            candidates.push_back(directory + L"\\" + jar_data.cFileName);
        }
    } while (FindNextFileW(jar, &jar_data));
    FindClose(jar);
    if (candidates.size() != 1) {
        logf("RESTORE exact baseline ambiguous dir=%ls candidates=%zu",
             directory.c_str(), candidates.size());
        return false;
    }
    output = candidates.front();
    return true;
}

static bool discover_baseline_jar(const std::wstring& library_directory,
                                  const wchar_t* relative_directory,
                                  const wchar_t* prefix,
                                  const wchar_t* suffix,
                                  const wchar_t* version_prefix,
                                  std::wstring& output) {
    output.clear();
    std::wstring pattern = library_directory + L"\\" + relative_directory + L"\\*";
    WIN32_FIND_DATAW directory_data{};
    HANDLE directory = FindFirstFileW(pattern.c_str(), &directory_data);
    if (directory == INVALID_HANDLE_VALUE) {
        return false;
    }
    std::vector<std::wstring> candidates;
    do {
        if ((directory_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
            wcscmp(directory_data.cFileName, L".") == 0 ||
            wcscmp(directory_data.cFileName, L"..") == 0) {
            continue;
        }
        std::wstring version = directory_data.cFileName;
        if (version_prefix != nullptr &&
            _wcsnicmp(version.c_str(), version_prefix, wcslen(version_prefix)) != 0) {
            continue;
        }
        std::wstring jar_pattern = library_directory + L"\\" + relative_directory
                + L"\\" + version + L"\\*.jar";
        WIN32_FIND_DATAW jar_data{};
        HANDLE jar = FindFirstFileW(jar_pattern.c_str(), &jar_data);
        if (jar == INVALID_HANDLE_VALUE) {
            continue;
        }
        do {
            size_t prefix_length = wcslen(prefix);
            size_t suffix_length = wcslen(suffix);
            size_t name_length = wcslen(jar_data.cFileName);
            if (name_length > prefix_length + suffix_length &&
                _wcsnicmp(jar_data.cFileName, prefix, prefix_length) == 0 &&
                _wcsicmp(jar_data.cFileName + name_length - suffix_length, suffix) == 0) {
                candidates.push_back(library_directory + L"\\" + relative_directory
                        + L"\\" + version + L"\\" + jar_data.cFileName);
            }
        } while (FindNextFileW(jar, &jar_data));
        FindClose(jar);
    } while (FindNextFileW(directory, &directory_data));
    FindClose(directory);
    if (candidates.size() != 1) {
        logf("RESTORE baseline discovery ambiguous dir=%ls candidates=%zu",
             relative_directory, candidates.size());
        return false;
    }
    output = candidates.front();
    return true;
}

static bool select_baseline_from_classpath(const std::string& classpath,
                                           const std::string& directory_marker,
                                           const char* suffix,
                                           const std::string& version_prefix,
                                           bool exact_version,
                                           std::string& output) {
    output.clear();
    std::vector<std::string> candidates;
    size_t start = 0;
    while (start <= classpath.size()) {
        size_t end = classpath.find(';', start);
        std::string path = classpath.substr(start, end == std::string::npos
                ? std::string::npos : end - start);
        size_t first = path.find_first_not_of(" \t\r\n\"");
        size_t last = path.find_last_not_of(" \t\r\n\"");
        path = first == std::string::npos ? std::string() : path.substr(first, last - first + 1);
        std::string normalized = normalize_jar_path(path);
        std::string lower = normalized;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                [](unsigned char value) { return static_cast<char>(tolower(value)); });
        std::string lower_suffix(suffix);
        std::transform(lower_suffix.begin(), lower_suffix.end(), lower_suffix.begin(),
                [](unsigned char value) { return static_cast<char>(tolower(value)); });
        if (!path.empty() && lower.find(directory_marker) != std::string::npos &&
            lower.size() >= lower_suffix.size() &&
            lower.compare(lower.size() - lower_suffix.size(), lower_suffix.size(),
                          lower_suffix) == 0) {
            std::string version = jar_version_from_path(normalized, directory_marker);
            bool matches = version_prefix.empty() ||
                    (exact_version ? version == version_prefix
                                   : version.find(version_prefix) == 0);
            if (matches && file_exists_wide(utf8_to_wide(path.c_str()))) {
                candidates.push_back(path);
            }
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    if (candidates.size() != 1) {
        logf("RESTORE classpath baseline %s marker=%s candidates=%zu",
             candidates.empty() ? "missing" : "ambiguous",
             directory_marker.c_str(), candidates.size());
        return false;
    }
    output = candidates.front();
    return true;
}

static int classfile_major_version(const std::vector<unsigned char>& bytes) {
    if (bytes.size() < 8 || bytes[0] != 0xca || bytes[1] != 0xfe ||
        bytes[2] != 0xba || bytes[3] != 0xbe) {
        return 0;
    }
    return (static_cast<int>(bytes[6]) << 8) | bytes[7];
}

static bool validate_baseline_jar(JNIEnv* jni, const std::string& jar_path,
                                  const std::string& directory_marker,
                                  const std::string& expected_mc_version,
                                  int runtime_major, std::string& reason) {
    reason.clear();
    if (jar_path.empty()) {
        reason = "empty-path";
        return false;
    }
    std::vector<unsigned char> sentinel;
    if (!read_jar_entry_java(jni, jar_path, "net/minecraft/client/Minecraft.class",
                             sentinel)) {
        reason = "missing-minecraft-sentinel";
        return false;
    }
    int baseline_major = classfile_major_version(sentinel);
    if (baseline_major == 0) {
        reason = "invalid-classfile";
        return false;
    }
    if (runtime_major > 0 && baseline_major > runtime_major) {
        reason = "class-version-too-new";
        return false;
    }
    std::string version = jar_version_from_path(jar_path, directory_marker);
    size_t separator = version.find('-');
    std::string actual_mc = version.substr(0, separator);
    if (!expected_mc_version.empty() && actual_mc != expected_mc_version) {
        reason = "minecraft-version-mismatch";
        return false;
    }
    logf("RESTORE baseline validated jar=%s version=%s classMajor=%d runtimeMajor=%d",
         jar_path.c_str(), version.c_str(), baseline_major, runtime_major);
    return true;
}

static bool restore_match(const std::string& name) {
    return g_restore_all || g_restore_classes.find(name) != g_restore_classes.end();
}

static bool has_baseline_bytes(const std::string& name) {
    std::lock_guard<std::mutex> lock(g_restore_mutex);
    return g_baseline_bytes.find(name) != g_baseline_bytes.end();
}

static bool lookup_baseline_bytes(const std::string& name, std::vector<unsigned char>& output) {
    std::lock_guard<std::mutex> lock(g_restore_mutex);
    auto found = g_baseline_bytes.find(name);
    if (found == g_baseline_bytes.end()) {
        return false;
    }
    output = found->second;
    return true;
}

static void configure_class_restore(JavaVM* vm, JNIEnv* provided_jni = nullptr) {
    if (g_restore_configured) {
        return;
    }

    JNIEnv* jni = provided_jni;
    bool attached = false;
    if (jni == nullptr) {
        jint rc = vm->GetEnv(reinterpret_cast<void**>(&jni), JNI_VERSION_1_8);
        if (rc == JNI_EDETACHED) {
            rc = vm->AttachCurrentThread(reinterpret_cast<void**>(&jni), nullptr);
            attached = rc == JNI_OK;
        }
        if (rc != JNI_OK || jni == nullptr) {
            logf("RESTORE configuration failed: JNIEnv unavailable rc=%d", rc);
            return;
        }
    }

    g_restore_configured = true;
    std::string suppress = system_property(jni, "jvmtikiller.suppressClassHooks");
    if (!suppress.empty()) {
        g_suppress_class_hooks = suppress != "false" && suppress != "off" && suppress != "0";
    }
    logf("SUPPRESS mode=%d", g_suppress_class_hooks);

    std::string classes = system_property(jni, "jvmtikiller.restoreClasses");
    size_t first = classes.find_first_not_of(" \t\r\n");
    size_t last = classes.find_last_not_of(" \t\r\n");
    classes = first == std::string::npos ? std::string() : classes.substr(first, last - first + 1);
    g_restore_all = classes.empty() || classes == "*";
    logf("RESTORE mode=%s", g_restore_all ? "all" : "list");

    std::string launch_command = system_property(jni, "sun.java.command", false);
    std::string classpath = system_property(jni, "java.class.path", false);
    std::string mc_version = launch_option(launch_command, "--fml.mcVersion");
    std::string forge_version = launch_option(launch_command, "--fml.forgeVersion");
    std::string mcp_version = launch_option(launch_command, "--fml.mcpVersion");
    std::string forge_group = launch_option(launch_command, "--fml.forgeGroup");
    if (mc_version.empty()) mc_version = system_property(jni, "fml.mcVersion");
    if (forge_version.empty()) forge_version = system_property(jni, "fml.forgeVersion");
    if (mcp_version.empty()) mcp_version = system_property(jni, "fml.mcpVersion");
    if (forge_group.empty()) forge_group = system_property(jni, "fml.forgeGroup");
    if (mc_version.empty() || forge_version.empty()) {
        std::string folder_mc;
        std::string folder_forge;
        if (parse_forge_version_folder(launch_option(launch_command, "--version"),
                                       folder_mc, folder_forge)) {
            if (mc_version.empty()) mc_version = folder_mc;
            if (forge_version.empty()) forge_version = folder_forge;
        }
    }
    if (forge_group.empty()) forge_group = "net.minecraftforge";
    std::replace(forge_group.begin(), forge_group.end(), '.', '\\');
    std::string forge_relative = forge_group + "\\forge";
    std::string forge_marker = "\\" + forge_relative + "\\";
    std::string srg_marker = "\\net\\minecraft\\client\\";
    bool forge_runtime = launch_command.find("forgeclient") != std::string::npos ||
            !mc_version.empty() || !forge_version.empty();
    logf("RESTORE launch context mc=%s forge=%s mcp=%s group=%s forgeRuntime=%d",
         mc_version.c_str(), forge_version.c_str(), mcp_version.c_str(),
         forge_group.c_str(), forge_runtime ? 1 : 0);

    std::string srg_jar = system_property(jni, "jvmtikiller.baselineSrgJar");
    std::string forge_jar = system_property(jni, "jvmtikiller.baselineForgeJar");
    if (mc_version.empty() && !srg_jar.empty()) {
        std::string version = jar_version_from_path(srg_jar, srg_marker);
        mc_version = version.substr(0, version.find('-'));
    }
    if (mc_version.empty() && !forge_jar.empty()) {
        std::string version = jar_version_from_path(forge_jar, forge_marker);
        mc_version = version.substr(0, version.find('-'));
    }

    std::string library = system_property(jni, "libraryDirectory");
    std::wstring library_wide = utf8_to_wide(library.c_str());
    std::wstring forge_relative_wide = utf8_to_wide(forge_relative.c_str());
    std::wstring discovered;
    if (forge_jar.empty() && !library_wide.empty() &&
        !mc_version.empty() && !forge_version.empty()) {
        std::wstring exact_version = utf8_to_wide(
                (mc_version + "-" + forge_version).c_str());
        if (find_baseline_jar_exact(library_wide, forge_relative_wide.c_str(),
                                    exact_version, L"forge-", L"-client.jar",
                                    discovered)) {
            forge_jar = wide_to_utf8(discovered.c_str());
        }
    }
    if (forge_jar.empty() && !classpath.empty()) {
        std::string expected = !mc_version.empty() && !forge_version.empty()
                ? mc_version + "-" + forge_version : mc_version.empty()
                ? std::string() : mc_version + "-";
        select_baseline_from_classpath(classpath, forge_marker, "-client.jar",
                                       expected, !forge_version.empty(), forge_jar);
    }
    if (forge_jar.empty() && !library_wide.empty()) {
        std::wstring version_prefix = mc_version.empty()
                ? std::wstring() : utf8_to_wide((mc_version + "-").c_str());
        if (discover_baseline_jar(library_wide, forge_relative_wide.c_str(),
                                  L"forge-", L"-client.jar",
                                  version_prefix.empty() ? nullptr : version_prefix.c_str(),
                                  discovered)) {
            forge_jar = wide_to_utf8(discovered.c_str());
        }
    }

    if (mc_version.empty() && !forge_jar.empty()) {
        std::string version = jar_version_from_path(forge_jar, forge_marker);
        mc_version = version.substr(0, version.find('-'));
    }

    if (srg_jar.empty() && !library_wide.empty() &&
        !mc_version.empty() && !mcp_version.empty()) {
        std::wstring exact_version = utf8_to_wide(
                (mc_version + "-" + mcp_version).c_str());
        if (find_baseline_jar_exact(library_wide, L"net\\minecraft\\client",
                                    exact_version, L"client-", L"-srg.jar",
                                    discovered)) {
            srg_jar = wide_to_utf8(discovered.c_str());
        }
    }
    if (srg_jar.empty() && !classpath.empty()) {
        std::string expected = !mc_version.empty() && !mcp_version.empty()
                ? mc_version + "-" + mcp_version : mc_version.empty()
                ? std::string() : mc_version + "-";
        select_baseline_from_classpath(classpath, srg_marker, "-srg.jar",
                                       expected, !mcp_version.empty(), srg_jar);
    }
    if (srg_jar.empty() && !library_wide.empty() && !mc_version.empty()) {
        std::wstring version_prefix = utf8_to_wide((mc_version + "-").c_str());
        if (discover_baseline_jar(library_wide, L"net\\minecraft\\client",
                                  L"client-", L"-srg.jar", version_prefix.c_str(),
                                  discovered)) {
            srg_jar = wide_to_utf8(discovered.c_str());
        }
    }

    std::string class_version = system_property(jni, "java.class.version");
    int runtime_major = static_cast<int>(strtol(class_version.c_str(), nullptr, 10));
    std::string rejection;
    if (!forge_jar.empty() && !validate_baseline_jar(
            jni, forge_jar, forge_marker, mc_version, runtime_major, rejection)) {
        logf("RESTORE baselineForgeJar rejected reason=%s jar=%s",
             rejection.c_str(), forge_jar.c_str());
        forge_jar.clear();
    }
    if (!srg_jar.empty() && !validate_baseline_jar(
            jni, srg_jar, srg_marker, mc_version, runtime_major, rejection)) {
        logf("RESTORE baselineSrgJar rejected reason=%s jar=%s",
             rejection.c_str(), srg_jar.c_str());
        srg_jar.clear();
    }
    logf("RESTORE baselineSrgJar=%s", srg_jar.c_str());
    logf("RESTORE baselineForgeJar=%s", forge_jar.c_str());
    if (forge_jar.empty() && srg_jar.empty() && forge_runtime) {
        logf("RESTORE CRITICAL no validated baseline for active Forge runtime");
        jni->FatalError(
                "JVMTIKiller could not resolve a validated Minecraft/Forge baseline");
        if (attached) vm->DetachCurrentThread();
        return;
    }

    if (g_restore_all) {
        std::map<std::string, std::vector<unsigned char>> baseline;
        if (!srg_jar.empty()) {
            read_jar_classes_java(jni, srg_jar, false, baseline);
        }
        if (!forge_jar.empty()) {
            read_jar_classes_java(jni, forge_jar, true, baseline);
        }
        size_t total_bytes = 0;
        {
            std::lock_guard<std::mutex> lock(g_restore_mutex);
            for (auto& item : baseline) {
                total_bytes += item.second.size();
                g_baseline_bytes[item.first] = std::move(item.second);
            }
        }
        logf("RESTORE all preloaded classes=%zu bytes=%zu",
             g_baseline_bytes.size(), total_bytes);
    } else {
        size_t start = 0;
        while (start <= classes.size()) {
            size_t end = classes.find_first_of(",;", start);
            std::string name = classes.substr(start, end == std::string::npos
                    ? std::string::npos : end - start);
            size_t first = name.find_first_not_of(" \t\r\n");
            size_t last = name.find_last_not_of(" \t\r\n");
            if (first != std::string::npos && last != std::string::npos) {
                name = name.substr(first, last - first + 1);
                g_restore_classes.insert(name);
                std::vector<unsigned char> bytes;
                std::string entry = name + ".class";
                if ((!forge_jar.empty() && read_jar_entry_java(jni, forge_jar, entry, bytes)) ||
                    (!srg_jar.empty() && read_jar_entry_java(jni, srg_jar, entry, bytes))) {
                    std::lock_guard<std::mutex> lock(g_restore_mutex);
                    g_baseline_bytes[name] = std::move(bytes);
                    logf("RESTORE preloaded name=%s bytes=%zu", name.c_str(),
                         g_baseline_bytes[name].size());
                } else {
                    logf("RESTORE baseline missing name=%s", name.c_str());
                }
            }
            if (end == std::string::npos) {
                break;
            }
            start = end + 1;
        }
    }
    if (g_baseline_bytes.empty() && forge_runtime) {
        logf("RESTORE CRITICAL baseline produced no class bytes for active Forge runtime");
        jni->FatalError(
                "JVMTIKiller resolved no baseline class bytes for the active Forge runtime");
        if (attached) vm->DetachCurrentThread();
        return;
    }
    g_restore_enabled = !g_baseline_bytes.empty();
    logf("RESTORE enabled=%d mode=%s classes=%zu preloaded=%zu",
         g_restore_enabled, g_restore_all ? "all" : "list",
         g_restore_classes.size(), g_baseline_bytes.size());
    if (attached) {
        vm->DetachCurrentThread();
    }
}

static void JNICALL restore_vm_init(jvmtiEnv*, JNIEnv* jni, jthread) {
    configure_class_restore(g_vm, jni);
    install_jni_register_hook(jni);
    start_stack_profile_monitor();
    start_window_title_monitor();
    start_self_heal_monitor();
    start_cflh_guard_monitor();
}

static bool should_log_restore_event() {
    static volatile LONG count = 0;
    LONG value = InterlockedIncrement(&count);
    return value <= 8 || value % 2048 == 0;
}

static bool should_log_emulate_event() {
    static volatile LONG count = 0;
    LONG value = InterlockedIncrement(&count);
    return value <= 8 || value % 512 == 0;
}

static void JNICALL cache_class_file_load_hook_inner(
        jvmtiEnv* env, JNIEnv* jni, jclass klass, jobject loader,
        const char* name, jobject, jint data_length, const unsigned char* data,
        jint* new_length, unsigned char** new_data) {
    if (new_length != nullptr) {
        *new_length = 0;
    }
    if (new_data != nullptr) {
        *new_data = nullptr;
    }
    if (data == nullptr || data_length <= 0) {
        return;
    }
    std::string key = name == nullptr
            ? (klass == nullptr ? std::string() : internal_class_name(env, klass))
            : std::string(name);
    if (key.empty()) {
        return;
    }
    if (g_restore_enabled && restore_match(key)) {
        std::vector<unsigned char> baseline;
        if (lookup_baseline_bytes(key, baseline)) {
            std::vector<unsigned char> incoming(data, data + data_length);
            std::vector<unsigned char> merged;
            bool access_merged = merge_class_access_flags(baseline, incoming, merged);
            const std::vector<unsigned char>& restored_bytes =
                    access_merged ? merged : baseline;
            std::vector<unsigned char> final_restored;
            const std::vector<unsigned char>* output_bytes = &restored_bytes;
            bool screen_guarded = false;
            if (key == "net/minecraft/client/gui/screens/Screen") {
                std::vector<RenderCallChange> screen_changes;
                if (neutralize_java_screen_narration_guard(
                        restored_bytes, final_restored, screen_changes)) {
                    output_bytes = &final_restored;
                    screen_guarded = true;
                    for (size_t index = 0;
                         index < screen_changes.size() && index < 8; ++index) {
                        logf("JAVA_SCREEN_GUARD name=%s method=%s api=%s",
                             key.c_str(), screen_changes[index].method.c_str(),
                             screen_changes[index].api.c_str());
                    }
                } else {
                    logf("JAVA_SCREEN_GUARD no-match name=%s bytes=%zu",
                         key.c_str(), restored_bytes.size());
                }
            }
            unsigned char* restored = nullptr;
            if (original_Allocate(env, output_bytes->size(), &restored) == JVMTI_ERROR_NONE &&
                restored != nullptr) {
                memcpy(restored, output_bytes->data(), output_bytes->size());
                *new_length = static_cast<jint>(output_bytes->size());
                *new_data = restored;
                std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
                g_class_bytes[key] = *output_bytes;
                if (should_log_restore_event()) {
                    logf("RESTORE ClassFileLoadHook name=%s incoming=%d restored=%d accessMerged=%d screenGuard=%d",
                         key.c_str(), data_length, *new_length, access_merged,
                         screen_guarded ? 1 : 0);
                }
                return;
            }
            logf("RESTORE allocation failed name=%s bytes=%zu",
                 key.c_str(), output_bytes->size());
        }
    }
    std::vector<unsigned char> incoming(data, data + data_length);
    std::string java_name = key;
    std::replace(java_name.begin(), java_name.end(), '/', '.');
    const bool genuine_jdk = is_jdk_platform_class(java_name) &&
            is_trusted_jdk_class_loader(env, jni, loader);
    auto contains_api = [&](const char* text) {
        const auto* pattern = reinterpret_cast<const unsigned char*>(text);
        return std::search(incoming.begin(), incoming.end(),
                           pattern, pattern + strlen(text)) != incoming.end();
    };
    bool render_candidate =
            contains_api("com/mojang/blaze3d/systems/RenderSystem") ||
            contains_api("org/lwjgl/opengl/GL") ||
            contains_api("org/lwjgl/glfw/GLFW");
    if (render_candidate) {
        logf("JAVA_RENDER_SCAN name=%s platform=%d bytes=%d",
             key.c_str(), genuine_jdk ||
                     is_platform_dependency_class(java_name), data_length);
    }
    bool screen_guarded = false;
    if (key == "net/minecraft/client/gui/screens/Screen") {
        std::vector<unsigned char> guarded;
        std::vector<RenderCallChange> screen_changes;
        if (neutralize_java_screen_narration_guard(
                incoming, guarded, screen_changes)) {
            incoming = std::move(guarded);
            screen_guarded = true;
            for (size_t index = 0;
                 index < screen_changes.size() && index < 8; ++index) {
                logf("JAVA_SCREEN_GUARD name=%s method=%s api=%s",
                     key.c_str(), screen_changes[index].method.c_str(),
                     screen_changes[index].api.c_str());
            }
        } else {
            logf("JAVA_SCREEN_GUARD no-match name=%s bytes=%zu",
                 key.c_str(), incoming.size());
        }
    }
    bool health_neutralised = false;
    if (!genuine_jdk &&
        !is_platform_dependency_class(java_name) &&
        java_name.find("wakaba.hiiro.jvmtikiller.") != 0) {
        std::vector<unsigned char> health_neutralized;
        std::vector<RenderCallChange> health_changes;
        if (neutralize_java_player_health_overrides(
                incoming, health_neutralized, health_changes)) {
            incoming = std::move(health_neutralized);
            health_neutralised = true;
            for (size_t index = 0; index < health_changes.size() && index < 64; ++index) {
                logf("JAVA_PLAYER_HEALTH_NEUTRAL name=%s method=%s api=%s",
                     key.c_str(), health_changes[index].method.c_str(),
                     health_changes[index].api.c_str());
            }
        }
        std::vector<unsigned char> neutralized;
        std::vector<RenderCallChange> changes;
        if (neutralize_java_render_calls(incoming, neutralized, changes)) {
            unsigned char* replacement = nullptr;
            if (original_Allocate(env, neutralized.size(), &replacement) == JVMTI_ERROR_NONE &&
                replacement != nullptr) {
                memcpy(replacement, neutralized.data(), neutralized.size());
                *new_length = static_cast<jint>(neutralized.size());
                *new_data = replacement;
                {
                    std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
                    g_class_bytes[key] = neutralized;
                }
                for (size_t index = 0; index < changes.size() && index < 64; ++index) {
                    logf("JAVA_RENDER_NEUTRAL name=%s method=%s api=%s calls=%zu",
                         key.c_str(), changes[index].method.c_str(),
                         changes[index].api.c_str(), changes.size());
                }
                return;
            }
            logf("JAVA_RENDER_NEUTRAL allocation failed name=%s bytes=%zu",
                 key.c_str(), neutralized.size());
        } else if (render_candidate) {
            logf("JAVA_RENDER_SCAN no-call-site-match name=%s", key.c_str());
        }
        std::vector<unsigned char> gui_neutralized;
        std::vector<RenderCallChange> gui_changes;
        if (neutralize_java_gui_render_methods(incoming, gui_neutralized, gui_changes)) {
            unsigned char* replacement = nullptr;
            if (original_Allocate(env, gui_neutralized.size(), &replacement) ==
                    JVMTI_ERROR_NONE && replacement != nullptr) {
                memcpy(replacement, gui_neutralized.data(), gui_neutralized.size());
                *new_length = static_cast<jint>(gui_neutralized.size());
                *new_data = replacement;
                {
                    std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
                    g_class_bytes[key] = gui_neutralized;
                }
                for (size_t index = 0; index < gui_changes.size() && index < 64; ++index) {
                    logf("JAVA_GUI_NEUTRAL name=%s method=%s api=%s",
                         key.c_str(), gui_changes[index].method.c_str(),
                         gui_changes[index].api.c_str());
                }
                return;
            }
            logf("JAVA_GUI_NEUTRAL allocation failed name=%s bytes=%zu",
                 key.c_str(), gui_neutralized.size());
        }
        std::vector<unsigned char> control_neutralized;
        std::vector<RenderCallChange> control_changes;
        if (neutralize_java_player_control_methods(
                incoming, control_neutralized, control_changes)) {
            unsigned char* replacement = nullptr;
            if (original_Allocate(env, control_neutralized.size(), &replacement) ==
                    JVMTI_ERROR_NONE && replacement != nullptr) {
                memcpy(replacement, control_neutralized.data(),
                       control_neutralized.size());
                *new_length = static_cast<jint>(control_neutralized.size());
                *new_data = replacement;
                {
                    std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
                    g_class_bytes[key] = control_neutralized;
                }
                for (size_t index = 0;
                     index < control_changes.size() && index < 64; ++index) {
                    logf("JAVA_CONTROL_NEUTRAL name=%s method=%s api=%s",
                         key.c_str(), control_changes[index].method.c_str(),
                         control_changes[index].api.c_str());
                }
                return;
            }
            logf("JAVA_CONTROL_NEUTRAL allocation failed name=%s bytes=%zu",
                 key.c_str(), control_neutralized.size());
        }
        bool damage_event_candidate =
                contains_api("Lnet/minecraftforge/event/entity/living/LivingAttackEvent;") ||
                contains_api("Lnet/minecraftforge/event/entity/living/LivingHurtEvent;") ||
                contains_api("Lnet/minecraftforge/event/entity/living/LivingDeathEvent;") ||
                contains_api("Lnet/minecraftforge/event/entity/EntityDeathEvent;");
        if (damage_event_candidate) {
            logf("JAVA_DAMAGE_EVENT_SCAN name=%s bytes=%d", key.c_str(), data_length);
        }
        std::vector<unsigned char> damage_neutralized;
        std::vector<RenderCallChange> damage_changes;
        if (neutralize_java_damage_event_handlers(
                incoming, damage_neutralized, damage_changes)) {
            unsigned char* replacement = nullptr;
            if (original_Allocate(env, damage_neutralized.size(), &replacement) ==
                    JVMTI_ERROR_NONE && replacement != nullptr) {
                memcpy(replacement, damage_neutralized.data(),
                       damage_neutralized.size());
                *new_length = static_cast<jint>(damage_neutralized.size());
                *new_data = replacement;
                {
                    std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
                    g_class_bytes[key] = damage_neutralized;
                }
                for (size_t index = 0;
                     index < damage_changes.size() && index < 64; ++index) {
                    logf("JAVA_DAMAGE_EVENT_NEUTRAL name=%s method=%s api=%s",
                         key.c_str(), damage_changes[index].method.c_str(),
                         damage_changes[index].api.c_str());
                }
                return;
            }
            logf("JAVA_DAMAGE_EVENT_NEUTRAL allocation failed name=%s bytes=%zu",
                 key.c_str(), damage_neutralized.size());
        }
    }
    if (health_neutralised || screen_guarded) {
        unsigned char* replacement = nullptr;
        if (original_Allocate(env, incoming.size(), &replacement) == JVMTI_ERROR_NONE &&
            replacement != nullptr) {
            memcpy(replacement, incoming.data(), incoming.size());
            *new_length = static_cast<jint>(incoming.size());
            *new_data = replacement;
            {
                std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
                g_class_bytes[key] = incoming;
            }
            return;
        }
        logf("JAVA_CLASSFILE_NEUTRAL allocation failed name=%s bytes=%zu",
             key.c_str(), incoming.size());
    }
    {
        std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
        g_class_bytes[key] = std::vector<unsigned char>(data, data + data_length);
    }
    LONG count = InterlockedIncrement(&g_class_bytes_cached);
    if (count % 512 == 0) {
        logf("CLASS_BYTES cached=%ld", count);
    }
}

// Apply the generic getHealth call-site rewrite after every other decision in
// a ClassFileLoadHook callback.  This runs last so restored baseline bytes are
// rewritten too, and so a third-party env's restored output cannot drop the
// helper call again.
static void apply_health_getter_rewrite(
        jvmtiEnv* env, const char* name, jint data_length,
        const unsigned char* data, jint* new_length,
        unsigned char** new_data, const char* source) {
    if (env == nullptr || new_length == nullptr || new_data == nullptr) {
        return;
    }
    const unsigned char* current =
            *new_data != nullptr ? *new_data : data;
    const jint current_length =
            *new_data != nullptr ? *new_length : data_length;
    if (current == nullptr || current_length <= 0) {
        return;
    }
    std::vector<unsigned char> input(current, current + current_length);
    std::vector<unsigned char> output;
    std::vector<RenderCallChange> changes;
    if (!rewrite_java_health_getter_calls(input, output, changes)) {
        return;
    }
    unsigned char* replacement = nullptr;
    if (original_Allocate(env, output.size(), &replacement) !=
            JVMTI_ERROR_NONE || replacement == nullptr) {
        logf("JAVA_HEALTH_REWRITE allocation failed name=%s bytes=%zu",
             name == nullptr ? "<null>" : name, output.size());
        return;
    }
    memcpy(replacement, output.data(), output.size());
    if (*new_data != nullptr && *new_data != replacement) {
        original_Deallocate(env, *new_data);
    }
    *new_data = replacement;
    *new_length = static_cast<jint>(output.size());
    if (name != nullptr && name[0] != '\0') {
        std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
        g_class_bytes[name] = output;
    }
    static volatile LONG rewrite_log_count = 0;
    const LONG count = InterlockedIncrement(&rewrite_log_count);
    if (count <= 128 || count % 256 == 0) {
        logf("JAVA_HEALTH_CALL_REWRITE name=%s source=%s calls=%zu",
             name == nullptr ? "<null>" : name, source, changes.size());
        for (size_t index = 0;
             index < changes.size() && index < 16; ++index) {
            logf("JAVA_HEALTH_CALL_REWRITE name=%s source=%s method=%s api=%s",
                 name == nullptr ? "<null>" : name, source,
                 changes[index].method.c_str(),
                 changes[index].api.c_str());
        }
    }
}

static void JNICALL cache_class_file_load_hook(
        jvmtiEnv* env, JNIEnv* jni, jclass klass, jobject loader,
        const char* name, jobject protection_domain, jint data_length,
        const unsigned char* data, jint* new_length,
        unsigned char** new_data) {
    cache_class_file_load_hook_inner(
            env, jni, klass, loader, name, protection_domain, data_length,
            data, new_length, new_data);
    apply_health_getter_rewrite(
            env, name, data_length, data, new_length, new_data, "cache");
}

static bool lookup_class_bytes(const std::string& name, std::vector<unsigned char>& output) {
    std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
    auto found = g_class_bytes.find(name);
    if (found == g_class_bytes.end()) {
        return false;
    }
    output = found->second;
    return true;
}

static bool read_class_resource(jvmtiEnv* env, jclass klass,
                                const std::string& internal_name,
                                std::vector<unsigned char>& output) {
    JNIEnv* jni = nullptr;
    if (original_get_env(g_vm, reinterpret_cast<void**>(&jni), JNI_VERSION_1_8) != JNI_OK ||
        jni == nullptr) {
        return false;
    }

    jclass class_class = jni->FindClass("java/lang/Class");
    if (class_class == nullptr) {
        jni->ExceptionClear();
        return false;
    }
    jmethodID get_resource = jni->GetMethodID(
        class_class, "getResourceAsStream",
        "(Ljava/lang/String;)Ljava/io/InputStream;");
    if (get_resource == nullptr) {
        jni->DeleteLocalRef(class_class);
        jni->ExceptionClear();
        return false;
    }

    std::string resource = "/" + internal_name + ".class";
    jstring resource_name = jni->NewStringUTF(resource.c_str());
    if (resource_name == nullptr) {
        jni->DeleteLocalRef(class_class);
        jni->ExceptionClear();
        return false;
    }
    jobject stream = jni->CallObjectMethod(klass, get_resource, resource_name);
    jni->DeleteLocalRef(resource_name);
    jni->DeleteLocalRef(class_class);
    if (jni->ExceptionCheck() || stream == nullptr) {
        jni->ExceptionClear();
        return false;
    }

    jclass stream_class = jni->GetObjectClass(stream);
    jmethodID read_all = jni->GetMethodID(
        stream_class, "readAllBytes", "()[B");
    if (read_all == nullptr) {
        jni->DeleteLocalRef(stream_class);
        jni->DeleteLocalRef(stream);
        jni->ExceptionClear();
        return false;
    }
    jbyteArray array = static_cast<jbyteArray>(
        jni->CallObjectMethod(stream, read_all));
    jni->DeleteLocalRef(stream_class);
    jni->DeleteLocalRef(stream);
    if (jni->ExceptionCheck() || array == nullptr) {
        jni->ExceptionClear();
        return false;
    }

    jsize length = jni->GetArrayLength(array);
    jbyte* elements = jni->GetByteArrayElements(array, nullptr);
    if (elements == nullptr) {
        jni->DeleteLocalRef(array);
        jni->ExceptionClear();
        return false;
    }
    output.assign(elements, elements + length);
    jni->ReleaseByteArrayElements(array, elements, JNI_ABORT);
    jni->DeleteLocalRef(array);
    return true;
}

static void emulate_class_file_hook(jvmtiEnv* env, jclass klass,
                                    const unsigned char* data, jint data_length) {
    jvmtiEventClassFileLoadHook callback = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        auto found = g_class_hooks.find(env);
        if (found != g_class_hooks.end()) {
            callback = found->second;
        }
    }
    if (callback == nullptr || klass == nullptr || data == nullptr || data_length <= 0) {
        return;
    }

    JNIEnv* jni = nullptr;
    if (original_get_env(g_vm, reinterpret_cast<void**>(&jni), JNI_VERSION_1_8) != JNI_OK ||
        jni == nullptr) {
        logf("EMULATE ClassFileLoadHook skipped: JNIEnv unavailable");
        return;
    }
    jobject loader = nullptr;
    original_GetClassLoader(env, klass, &loader);
    std::string name = internal_class_name(env, klass);
    jint new_length = 0;
    unsigned char* new_data = nullptr;
    if (should_log_emulate_event()) {
        logf("EMULATE ClassFileLoadHook name=%s bytes=%d callback=%p",
             name.c_str(), data_length, callback);
    }
    callback(env, jni, klass, loader, name.c_str(), nullptr,
             data_length, data, &new_length, &new_data);
    if (new_data != nullptr) {
        original_Deallocate(env, new_data);
    }
}

static bool is_generic_native_bridge_method(
        const std::string& class_name, const char* method_name) {
    if (method_name == nullptr) {
        return false;
    }
    std::size_t separator = class_name.find_last_of('.');
    std::string simple_name = separator == std::string::npos
            ? class_name : class_name.substr(separator + 1);
    constexpr char nested_suffix[] = "$NativeBridge";
    constexpr size_t nested_suffix_length = sizeof(nested_suffix) - 1;
    bool bridge_class = simple_name == "NativeBridge" ||
            (simple_name.size() >= nested_suffix_length &&
             simple_name.compare(simple_name.size() - nested_suffix_length,
                                 nested_suffix_length, nested_suffix) == 0);
    return bridge_class &&
            (strcmp(method_name, "ready") == 0 || strcmp(method_name, "invoke") == 0);
}

static jobject java_boolean_true(JNIEnv* env) {
    jclass boolean_type = env->FindClass("java/lang/Boolean");
    if (boolean_type == nullptr) {
        return nullptr;
    }
    jmethodID value_of = env->GetStaticMethodID(
        boolean_type, "valueOf", "(Z)Ljava/lang/Boolean;");
    jobject result = value_of == nullptr ? nullptr :
            env->CallStaticObjectMethod(boolean_type, value_of, JNI_TRUE);
    env->DeleteLocalRef(boolean_type);
    return result;
}

static jobject JNICALL hooked_native_bridge_invoke(
        JNIEnv* env, jclass klass, jstring command, jobjectArray arguments) {
    if (command != nullptr) {
        const char* text = env->GetStringUTFChars(command, nullptr);
        if (text != nullptr) {
            bool bind_render = strcmp(text, "BindRender") == 0;
            env->ReleaseStringUTFChars(command, text);
            if (bind_render) {
                logf("NATIVE_BRIDGE command=BindRender -> SILENT_SUCCESS");
                return java_boolean_true(env);
            }
        }
    }

    void* original = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_native_bridge_mutex);
        for (const NativeBridgeEntry& entry : g_native_bridges) {
            if (env->IsSameObject(entry.klass, klass)) {
                original = entry.invoke;
                break;
            }
        }
    }
    if (original == nullptr) {
        return nullptr;
    }
    using InvokeFunction = jobject(JNICALL*)(JNIEnv*, jclass, jstring, jobjectArray);
    return reinterpret_cast<InvokeFunction>(original)(env, klass, command, arguments);
}

static void JNICALL hooked_native_method_bind(
        jvmtiEnv* env, JNIEnv*, jthread, jmethodID method,
        void* address, void** new_address) {
    // Never rewrite a third-party native implementation based on its name or
    // signature.  Faking return values here (null/zero) turns ordinary mods
    // into collateral damage: a caller that dereferences the result aborts
    // the whole process before any JVMTI-level neutralisation can matter.
    // The JVMTI surface is already controlled elsewhere (GetEnv, callbacks,
    // event modes, retransform/redefine and class loading), so ordinary
    // native methods are left exactly as the owning module bound them.
    (void)env;
    (void)method;
    (void)address;
    (void)new_address;
}

static void setup_class_byte_cache() {
    jvmtiEventCallbacks callbacks{};
    callbacks.ClassFileLoadHook = cache_class_file_load_hook;
    callbacks.ClassPrepare = profile_class_prepare;
    callbacks.Breakpoint = eventbus_register_breakpoint;
    callbacks.VMInit = restore_vm_init;
    callbacks.NativeMethodBind = hooked_native_method_bind;
    jvmtiCapabilities bind_capabilities{};
    bind_capabilities.can_generate_native_method_bind_events = 1;
    jvmtiError bind_capability_error = original_add_capabilities(
        g_env, &bind_capabilities);
    jvmtiCapabilities breakpoint_capabilities{};
    breakpoint_capabilities.can_generate_breakpoint_events = 1;
    jvmtiError breakpoint_capability_error = original_add_capabilities(
        g_env, &breakpoint_capabilities);
    jvmtiCapabilities local_capabilities{};
    local_capabilities.can_access_local_variables = 1;
    jvmtiError local_capability_error = original_add_capabilities(
        g_env, &local_capabilities);
    jvmtiCapabilities early_return_capabilities{};
    early_return_capabilities.can_force_early_return = 1;
    jvmtiError early_return_capability_error = original_add_capabilities(
        g_env, &early_return_capabilities);
    g_primary_callbacks = callbacks;
    InterlockedExchange(&g_primary_callbacks_ready, 1);
    jvmtiError callback_error = original_set_callbacks(
        g_env, &callbacks, sizeof(callbacks));
    jvmtiError mode_error = original_set_event_mode(
        g_env, JVMTI_ENABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
    jvmtiError bind_mode_error = original_set_event_mode(
        g_env, JVMTI_ENABLE, JVMTI_EVENT_NATIVE_METHOD_BIND, nullptr);
    jvmtiError class_prepare_mode_error = original_set_event_mode(
        g_env, JVMTI_ENABLE, JVMTI_EVENT_CLASS_PREPARE, nullptr);
    jvmtiError breakpoint_mode_error = original_set_event_mode(
        g_env, JVMTI_ENABLE, JVMTI_EVENT_BREAKPOINT, nullptr);
    jvmtiPhase phase = JVMTI_PHASE_DEAD;
    original_GetPhase(g_env, &phase);
    jvmtiError vm_init_error = JVMTI_ERROR_NONE;
    if (phase != JVMTI_PHASE_LIVE) {
        vm_init_error = original_set_event_mode(
            g_env, JVMTI_ENABLE, JVMTI_EVENT_VM_INIT, nullptr);
    }
    logf("CLASS_BYTES cache installed callbacks=%d mode=%d classPrepare=%d breakpoint=%d vmInit=%d phase=%d "
         "nativeBindCapability=%d nativeBindMode=%d breakpointCapability=%d localCapability=%d earlyReturnCapability=%d",
         callback_error, mode_error, class_prepare_mode_error, breakpoint_mode_error,
         vm_init_error, phase, bind_capability_error, bind_mode_error,
         breakpoint_capability_error, local_capability_error,
         early_return_capability_error);
}

static void log_caller(const char* operation, void* caller) {
    HMODULE module = nullptr;
    wchar_t module_path[MAX_PATH]{};
    if (GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(caller), &module) && module != nullptr) {
        GetModuleFileNameW(module, module_path, MAX_PATH);
    }
    uintptr_t offset = module == nullptr ? 0 :
            reinterpret_cast<uintptr_t>(caller) - reinterpret_cast<uintptr_t>(module);
    logf("CALLER %s return=%p module=%ls offset=0x%llX",
         operation, caller, module_path, static_cast<unsigned long long>(offset));
}

static bool patch_entry(void* target, void* hook, const char* name, EntryHookState* state) {
    uintptr_t target_address = reinterpret_cast<uintptr_t>(target);
    intptr_t delta = reinterpret_cast<intptr_t>(hook) - static_cast<intptr_t>(target_address + 5);
    if (delta < (std::numeric_limits<int32_t>::min)() ||
        delta > (std::numeric_limits<int32_t>::max)()) {
        logf("ENTRY HOOK skipped %s: target is outside rel32 range", name);
        return false;
    }

    unsigned char jump[5] = {
        0xE9,
        static_cast<unsigned char>(delta),
        static_cast<unsigned char>(delta >> 8),
        static_cast<unsigned char>(delta >> 16),
        static_cast<unsigned char>(delta >> 24)
    };
    unsigned char before[8]{};
    memcpy(before, target, sizeof(before));
    unsigned char expected[8]{};
    memcpy(expected, before, sizeof(expected));
    memcpy(expected, jump, sizeof(jump));
    logf("ENTRY HOOK %s target=%p hook=%p before=%02X %02X %02X %02X %02X %02X %02X %02X",
         name, target, hook,
         before[0], before[1], before[2], before[3],
         before[4], before[5], before[6], before[7]);

    DWORD old_protection = 0;
    if (!VirtualProtect(target, sizeof(before), PAGE_EXECUTE_READWRITE, &old_protection)) {
        logf("ENTRY HOOK failed %s: VirtualProtect error=%lu", name, GetLastError());
        return false;
    }

    if ((target_address & 7) == 0) {
        InterlockedExchange64(
            reinterpret_cast<volatile LONG64*>(target),
            *reinterpret_cast<LONG64*>(expected));
    } else {
        memcpy(target, jump, sizeof(jump));
    }
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(before));

    DWORD ignored = 0;
    if (!VirtualProtect(target, sizeof(before), old_protection, &ignored)) {
        logf("ENTRY HOOK warning %s: restore protection error=%lu", name, GetLastError());
    }

    unsigned char after[5]{};
    memcpy(after, target, sizeof(after));
    bool success = memcmp(after, jump, sizeof(jump)) == 0;
    if (success && state != nullptr) {
        state->name = name;
        state->target = target;
        memcpy(state->expected, expected, sizeof(state->expected));
    }
    logf("ENTRY HOOK %s %s", name, success ? "SUCCESS" : "verification failed");
    return success;
}

static size_t supported_prologue_length(const unsigned char* code) {
    size_t offset = 0;
    while (offset < 5 && offset < 16) {
        unsigned char opcode = code[offset];
        size_t length = 0;
        if (opcode >= 0x50 && opcode <= 0x57) {
            length = 1;
        } else if (opcode == 0x40 && offset + 1 < 16 &&
                   code[offset + 1] >= 0x50 && code[offset + 1] <= 0x57) {
            length = 2;
        } else if (opcode == 0x41 && offset + 1 < 16 &&
                   code[offset + 1] >= 0x50 && code[offset + 1] <= 0x57) {
            length = 2;
        } else if (opcode == 0x83 && offset + 6 < 16 &&
                   code[offset + 1] == 0x3D) {
            length = 7;
        } else if (opcode == 0x48 && offset + 7 < 16 &&
                   code[offset + 1] == 0x83 && code[offset + 2] == 0x3D) {
            length = 8;
        } else if (opcode == 0x75 || opcode == 0x74) {
            length = 2;
        } else if (opcode == 0x0F && offset + 5 < 16 &&
                   (code[offset + 1] == 0x84 || code[offset + 1] == 0x85)) {
            length = 6;
        } else if (opcode == 0x65 && offset + 8 < 16 &&
                   code[offset + 1] == 0x48 && code[offset + 2] == 0x8B &&
                   code[offset + 3] == 0x04 && code[offset + 4] == 0x25) {
            length = 9;
        } else if (opcode == 0x48 && offset + 7 < 16 &&
                   code[offset + 1] == 0x8B && code[offset + 2] == 0x04 &&
                   code[offset + 3] == 0x25) {
            length = 8;
        } else if (opcode == 0x48 && offset + 4 < 16) {
            unsigned char operation = code[offset + 1];
            unsigned char modrm = code[offset + 2];
            unsigned char next = code[offset + 3];
            if (operation == 0xFF && modrm == 0x25) {
                length = 7;
            } else if ((operation == 0x89 || operation == 0x8B) && next == 0x24) {
                if ((modrm & 0xC0) == 0x40) {
                    length = 5;
                } else if ((modrm & 0xC0) == 0x80) {
                    length = 8;
                }
            } else if (operation == 0x8D && modrm == 0x64 && next == 0x24) {
                length = 5;
            } else if (operation == 0x83 &&
                       (modrm == 0xEC || modrm == 0xC4)) {
                length = 4;
            } else if (operation == 0x81 && modrm == 0xEC) {
                length = 7;
            } else if (operation == 0x85) {
                length = 3;
            } else if (operation == 0x8B && (modrm & 0xC0) == 0xC0) {
                length = 3;
            }
        } else if (opcode == 0x4C && offset + 2 < 16 &&
                   code[offset + 1] == 0x8B &&
                   (code[offset + 2] & 0xC0) == 0xC0) {
            length = 3;
        } else if (opcode == 0x4C && offset + 3 < 16 &&
                   code[offset + 1] == 0x8B && code[offset + 2] == 0x04 &&
                   code[offset + 3] == 0x24) {
            length = 4;
        } else if (opcode == 0xFF && offset + 5 < 16 &&
                   code[offset + 1] == 0x25) {
            length = 6;
        }
        if (length == 0 || offset + length > 16) {
            return 0;
        }
        offset += length;
    }
    return offset;
}

static void* patch_entry_with_trampoline(
        void* target, void* hook, const char* name, EntryHookState* state) {
    if (target == nullptr) {
        logf("ENTRY TRAMPOLINE skipped %s: target is null", name);
        return nullptr;
    }
    unsigned char before[16]{};
    memcpy(before, target, sizeof(before));
    size_t prologue_length = supported_prologue_length(before);
    if (prologue_length == 0) {
        logf("ENTRY TRAMPOLINE skipped %s: unsupported prologue "
             "%02X %02X %02X %02X %02X %02X %02X %02X",
             name, before[0], before[1], before[2], before[3],
             before[4], before[5], before[6], before[7]);
        return nullptr;
    }

    uintptr_t target_address = reinterpret_cast<uintptr_t>(target);
    void* hook_entry = hook;
    intptr_t delta = reinterpret_cast<intptr_t>(hook_entry) -
            static_cast<intptr_t>(target_address + 5);
    if (delta < (std::numeric_limits<int32_t>::min)() ||
        delta > (std::numeric_limits<int32_t>::max)()) {
        unsigned char* relay = nullptr;
        const intptr_t relay_hints[] = {
            0x01000000, -0x01000000, 0x04000000, -0x04000000,
            0x10000000, -0x10000000
        };
        for (intptr_t hint : relay_hints) {
            relay = static_cast<unsigned char*>(VirtualAlloc(
                reinterpret_cast<void*>(target_address + hint), 16,
                MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
            if (relay == nullptr) {
                continue;
            }
            intptr_t distance = reinterpret_cast<intptr_t>(relay) -
                    static_cast<intptr_t>(target_address);
            if (distance >= (std::numeric_limits<int32_t>::min)() &&
                distance <= (std::numeric_limits<int32_t>::max)()) {
                break;
            }
            VirtualFree(relay, 0, MEM_RELEASE);
            relay = nullptr;
        }
        if (relay == nullptr) {
            logf("ENTRY TRAMPOLINE skipped %s: target is outside rel32 range", name);
            return nullptr;
        }
        uintptr_t hook_address = reinterpret_cast<uintptr_t>(hook);
        relay[0] = 0x48;
        relay[1] = 0xB8;
        memcpy(relay + 2, &hook_address, sizeof(hook_address));
        relay[10] = 0xFF;
        relay[11] = 0xE0;
        FlushInstructionCache(GetCurrentProcess(), relay, 12);
        hook_entry = relay;
        delta = reinterpret_cast<intptr_t>(hook_entry) -
                static_cast<intptr_t>(target_address + 5);
        logf("ENTRY TRAMPOLINE relay %s target=%p hook=%p relay=%p",
             name, target, hook, relay);
    }

    unsigned char* trampoline = nullptr;
    const intptr_t hints[] = {
        0x01000000, -0x01000000, 0x04000000, -0x04000000,
        0x10000000, -0x10000000
    };
    for (intptr_t hint : hints) {
        void* address = reinterpret_cast<void*>(target_address + hint);
        trampoline = static_cast<unsigned char*>(VirtualAlloc(
            address, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (trampoline == nullptr) {
            continue;
        }
        intptr_t distance = reinterpret_cast<intptr_t>(trampoline) -
                static_cast<intptr_t>(target_address);
        if (distance >= (std::numeric_limits<int32_t>::min)() &&
            distance <= (std::numeric_limits<int32_t>::max)()) {
            break;
        }
        VirtualFree(trampoline, 0, MEM_RELEASE);
        trampoline = nullptr;
    }
    if (trampoline == nullptr) {
        logf("ENTRY TRAMPOLINE failed %s: nearby VirtualAlloc error=%lu",
             name, GetLastError());
        return nullptr;
    }
    memcpy(trampoline, target, prologue_length);
    for (size_t i = 0; i + 6 <= prologue_length; ++i) {
        size_t displacement_offset = 0;
        size_t instruction_length = 0;
        if (trampoline[i] == 0x48 && trampoline[i + 1] == 0xFF &&
            trampoline[i + 2] == 0x25) {
            displacement_offset = i + 3;
            instruction_length = 7;
        } else if (trampoline[i] == 0xFF && trampoline[i + 1] == 0x25) {
            displacement_offset = i + 2;
            instruction_length = 6;
        } else if (trampoline[i] == 0x48 && trampoline[i + 1] == 0x83 &&
                   trampoline[i + 2] == 0x3D) {
            displacement_offset = i + 3;
            instruction_length = 8;
        } else if (trampoline[i] == 0x83 && trampoline[i + 1] == 0x3D) {
            displacement_offset = i + 2;
            instruction_length = 7;
        }
        if (instruction_length == 0) {
            continue;
        }
        int32_t old_displacement = 0;
        memcpy(&old_displacement, trampoline + displacement_offset,
               sizeof(old_displacement));
        int64_t adjusted = static_cast<int64_t>(old_displacement) +
                (static_cast<int64_t>(target_address + i) -
                 static_cast<int64_t>(reinterpret_cast<uintptr_t>(trampoline + i)));
        if (adjusted < (std::numeric_limits<int32_t>::min)() ||
            adjusted > (std::numeric_limits<int32_t>::max)()) {
            logf("ENTRY TRAMPOLINE failed %s: RIP displacement out of range", name);
            VirtualFree(trampoline, 0, MEM_RELEASE);
            return nullptr;
        }
        int32_t new_displacement = static_cast<int32_t>(adjusted);
        memcpy(trampoline + displacement_offset, &new_displacement,
               sizeof(new_displacement));
        i += instruction_length - 1;
    }
    uintptr_t continuation = target_address + prologue_length;
    trampoline[prologue_length] = 0xFF;
    trampoline[prologue_length + 1] = 0x25;
    trampoline[prologue_length + 2] = 0x00;
    trampoline[prologue_length + 3] = 0x00;
    trampoline[prologue_length + 4] = 0x00;
    trampoline[prologue_length + 5] = 0x00;
    memcpy(trampoline + prologue_length + 6, &continuation, sizeof(continuation));
    FlushInstructionCache(GetCurrentProcess(), trampoline, prologue_length + 14);

    unsigned char expected[8]{};
    memcpy(expected, target, sizeof(expected));
    expected[0] = 0xE9;
    int32_t relative = static_cast<int32_t>(delta);
    memcpy(expected + 1, &relative, sizeof(relative));

    DWORD old_protection = 0;
    if (!VirtualProtect(target, sizeof(expected), PAGE_EXECUTE_READWRITE, &old_protection)) {
        logf("ENTRY TRAMPOLINE failed %s: VirtualProtect error=%lu", name, GetLastError());
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return nullptr;
    }
    if ((target_address & 7) == 0) {
        InterlockedExchange64(
            reinterpret_cast<volatile LONG64*>(target),
            *reinterpret_cast<LONG64*>(expected));
    } else {
        memcpy(target, expected, 5);
    }
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(expected));
    DWORD ignored = 0;
    VirtualProtect(target, sizeof(expected), old_protection, &ignored);

    state->name = name;
    state->target = target;
    memcpy(state->expected, expected, sizeof(state->expected));
    logf("ENTRY TRAMPOLINE %s SUCCESS target=%p hook=%p trampoline=%p prologue=%zu",
         name, target, hook, trampoline, prologue_length);
    return trampoline;
}

static jvmtiError JNICALL hooked_retransform(
        jvmtiEnv* env, jint class_count, const jclass* classes) {
    void* caller = _ReturnAddress();
    mark_module_for_neutralization(caller);
    classify_private_env(env, "RetransformClasses");
    log_caller("RetransformClasses", caller);
    static volatile LONG log_count = 0;
    LONG count = InterlockedIncrement(&log_count);
    bool verbose = count <= 8 || count % 512 == 0;
    if (verbose) {
        logf("CALL RetransformClasses env=%p table=%p count=%d classes=%p -> SILENT_SUCCESS",
             env, g_table, class_count, classes);
    }
    if (class_count > 0 && classes != nullptr) {
        for (jint i = 0; i < class_count; ++i) {
            std::string name = internal_class_name(env, classes[i]);
            if (verbose) {
                logf("RETRANSFORM target[%d]=%s", i, name.c_str());
            }
            std::vector<unsigned char> bytes;
            if (lookup_class_bytes(name, bytes) ||
                read_class_resource(env, classes[i], name, bytes)) {
                emulate_class_file_hook(env, classes[i], bytes.data(),
                                        static_cast<jint>(bytes.size()));
            } else if (verbose) {
                logf("EMULATE RetransformClasses cache miss name=%s", name.c_str());
            }
        }
    }
    return JVMTI_ERROR_NONE;
}

static jvmtiError JNICALL hooked_redefine(
        jvmtiEnv* env, jint class_count, const jvmtiClassDefinition* definitions) {
    void* caller = _ReturnAddress();
    mark_module_for_neutralization(caller);
    classify_private_env(env, "RedefineClasses");
    log_caller("RedefineClasses", caller);
    static volatile LONG log_count = 0;
    LONG count = InterlockedIncrement(&log_count);
    bool verbose = count <= 8 || count % 512 == 0;
    if (verbose) {
        logf("CALL RedefineClasses env=%p table=%p count=%d definitions=%p -> SILENT_SUCCESS",
             env, g_table, class_count, definitions);
    }
    if (class_count > 0 && definitions != nullptr) {
        for (jint i = 0; i < class_count; ++i) {
            std::string name = internal_class_name(env, definitions[i].klass);
            if (verbose) {
                logf("REDEFINE target[%d]=%s bytes=%d",
                     i, name.c_str(), definitions[i].class_byte_count);
            }
            emulate_class_file_hook(env, definitions[i].klass,
                                    definitions[i].class_bytes,
                                    definitions[i].class_byte_count);
        }
    }
    return JVMTI_ERROR_NONE;
}

static bool is_known_private_env(jvmtiEnv* env) {
    if (env == nullptr) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_private_env_mutex);
    return g_private_envs.find(env) != g_private_envs.end();
}

static bool classify_private_env(jvmtiEnv* env, const char* operation) {
    if (env == nullptr || g_table == nullptr) {
        return false;
    }
    bool private_table = env->functions != g_table;
    bool known = is_known_private_env(env);
    if (!private_table && !known) {
        return false;
    }

    bool inserted = false;
    if (private_table) {
        {
            std::lock_guard<std::mutex> lock(g_private_env_mutex);
            inserted = g_private_envs.insert(env).second;
        }
        if (inserted) {
            logf("PRIVATE_ENV %s env=%p table=%p -> controlledTable=%p",
                 operation, env, env->functions, g_table);
        }
        DWORD old_protection = 0;
        if (VirtualProtect(&env->functions, sizeof(env->functions),
                           PAGE_EXECUTE_READWRITE, &old_protection)) {
            env->functions = g_table;
            DWORD ignored = 0;
            VirtualProtect(&env->functions, sizeof(env->functions),
                           old_protection, &ignored);
        } else {
            logf("PRIVATE_ENV %s normalize failed env=%p error=%lu",
                 operation, env, GetLastError());
        }
    }
    return true;
}

static jvmtiError JNICALL hooked_add_capabilities(
        jvmtiEnv* env, const jvmtiCapabilities* capabilities) {
    mark_module_for_neutralization(_ReturnAddress());
    if (classify_private_env(env, "AddCapabilities")) {
        logf("PRIVATE_CAP AddCapabilities env=%p redefine=%u retransform=%u anyClass=%u "
             "-> FORWARD_COMPAT",
             env, capabilities == nullptr ? 0 : capabilities->can_redefine_classes,
             capabilities == nullptr ? 0 : capabilities->can_retransform_classes,
             capabilities == nullptr ? 0 : capabilities->can_redefine_any_class);
        jvmtiError error = original_add_capabilities(env, capabilities);
        logf("RETURN AddCapabilities env=%p private=1 error=%d", env, error);
        return error;
    }
    if (capabilities == nullptr) {
        logf("CALL AddCapabilities env=%p capabilities=null -> FORWARD", env);
    } else {
        logf("CALL AddCapabilities env=%p redefine=%u retransform=%u anyClass=%u -> FORWARD",
             env, capabilities->can_redefine_classes,
             capabilities->can_retransform_classes,
             capabilities->can_redefine_any_class);
    }
    jvmtiError error = original_add_capabilities(env, capabilities);
    logf("RETURN AddCapabilities env=%p error=%d", env, error);
    return error;
}

static jvmtiError JNICALL hooked_get_capabilities(
        jvmtiEnv* env, jvmtiCapabilities* capabilities) {
    void* caller = _ReturnAddress();
    mark_module_for_neutralization(caller);
    bool log_result = should_log_profile_rate(caller, "GetCapabilities");
    if (classify_private_env(env, "GetCapabilities")) {
        jvmtiError error = original_get_capabilities(env, capabilities);
        if (log_result) {
            logf("RETURN GetCapabilities env=%p private=1 error=%d", env, error);
        }
        return error;
    }
    jvmtiError error = original_get_capabilities(env, capabilities);
    if (log_result) {
        logf("RETURN GetCapabilities env=%p error=%d", env, error);
    }
    return error;
}

static void JNICALL discard_class_file_hook_inner(
        jvmtiEnv* env, JNIEnv* jni, jclass redefined, jobject loader,
        const char* name, jobject protection_domain, jint data_length,
        const unsigned char* data, jint* new_length, unsigned char** new_data) {
    jvmtiEventClassFileLoadHook target = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        auto found = g_class_hooks.find(env);
        if (found != g_class_hooks.end()) {
            target = found->second;
        }
    }
    if (new_length != nullptr) {
        *new_length = 0;
    }
    if (new_data != nullptr) {
        *new_data = nullptr;
    }
    bool private_env = is_known_private_env(env);

    std::string class_name = name == nullptr
            ? (redefined == nullptr ? std::string() : internal_class_name(env, redefined))
            : std::string(name);
    const unsigned char* target_input = data;
    jint target_input_length = data_length;
    if (g_restore_enabled && restore_match(class_name)) {
        std::vector<unsigned char> baseline;
        if (lookup_baseline_bytes(class_name, baseline)) {
            std::vector<unsigned char> incoming(data, data + data_length);
            std::vector<unsigned char> merged;
            bool access_merged = merge_class_access_flags(baseline, incoming, merged);
            const std::vector<unsigned char>& restored_bytes =
                    access_merged ? merged : baseline;
            std::vector<unsigned char> final_restored;
            const std::vector<unsigned char>* output_bytes = &restored_bytes;
            bool screen_guarded = false;
            if (class_name == "net/minecraft/client/gui/screens/Screen") {
                std::vector<RenderCallChange> screen_changes;
                if (neutralize_java_screen_narration_guard(
                        restored_bytes, final_restored, screen_changes)) {
                    output_bytes = &final_restored;
                    screen_guarded = true;
                    for (size_t index = 0;
                         index < screen_changes.size() && index < 8; ++index) {
                        logf("JAVA_SCREEN_GUARD source=discard name=%s method=%s api=%s",
                             class_name.c_str(), screen_changes[index].method.c_str(),
                             screen_changes[index].api.c_str());
                    }
                }
            }
            unsigned char* restored = nullptr;
            if (original_Allocate(env, output_bytes->size(), &restored) == JVMTI_ERROR_NONE &&
                restored != nullptr && new_length != nullptr && new_data != nullptr) {
                memcpy(restored, output_bytes->data(), output_bytes->size());
                *new_length = static_cast<jint>(output_bytes->size());
                *new_data = restored;
                target_input = restored;
                target_input_length = *new_length;
                std::lock_guard<std::mutex> lock(g_class_bytes_mutex);
                g_class_bytes[class_name] = *output_bytes;
                if (should_log_restore_event()) {
                    logf("RESTORE ClassFileLoadHook source=discard name=%s incoming=%d restored=%d accessMerged=%d screenGuard=%d",
                         class_name.c_str(), data_length, *new_length, access_merged,
                         screen_guarded ? 1 : 0);
                }
            }
        }
    }

    LONG count = InterlockedIncrement(&g_suppressed_hooks);
    if (count <= 64 || count % 1024 == 0) {
        logf("DISCARD ClassFileLoadHook name=%s bytes=%d callback=%p",
             class_name.empty() ? "<null>" : class_name.c_str(), data_length, target);
    }

    jint target_length = 0;
    unsigned char* target_data = nullptr;
    if (target != nullptr && !private_env) {
        target(env, jni, redefined, loader, name, protection_domain,
               target_input_length, target_input, &target_length, &target_data);
        if (target_data != nullptr) {
            original_Deallocate(env, target_data);
        }
    } else if (target != nullptr && private_env &&
               (count <= 64 || count % 1024 == 0)) {
        logf("PRIVATE_CALLBACK_SUPPRESS name=%s callback=%p",
             class_name.empty() ? "<null>" : class_name.c_str(), target);
    }
}

static void JNICALL discard_class_file_hook(
        jvmtiEnv* env, JNIEnv* jni, jclass redefined, jobject loader,
        const char* name, jobject protection_domain, jint data_length,
        const unsigned char* data, jint* new_length,
        unsigned char** new_data) {
    discard_class_file_hook_inner(
            env, jni, redefined, loader, name, protection_domain,
            data_length, data, new_length, new_data);
    apply_health_getter_rewrite(
            env, name, data_length, data, new_length, new_data, "discard");
}

static jvmtiError JNICALL hooked_set_callbacks(
        jvmtiEnv* env, const jvmtiEventCallbacks* callbacks, jint size) {
    mark_module_for_neutralization(_ReturnAddress());
    bool private_env = classify_private_env(env, "SetEventCallbacks");
    logf("CALL SetEventCallbacks env=%p private=%d size=%d classHook=%p vmInit=%p "
         "-> OBSERVE_AND_FORWARD",
         env, private_env, size,
         callbacks == nullptr ? nullptr : callbacks->ClassFileLoadHook,
         callbacks == nullptr ? nullptr : callbacks->VMInit);
    if (env == g_env && g_primary_callbacks_ready) {
        logf("ENV_GUARD blocked SetEventCallbacks on primary env=%p", env);
        return JVMTI_ERROR_NONE;
    }

    if (callbacks == nullptr || size <= 0) {
        {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            g_class_hooks.erase(env);
        }
        jvmtiError error = original_set_callbacks(env, callbacks, size);
        logf("RETURN SetEventCallbacks env=%p error=%d", env, error);
        return error;
    }

    const jint hook_offset = static_cast<jint>(offsetof(jvmtiEventCallbacks, ClassFileLoadHook));
    const jint hook_size = static_cast<jint>(sizeof(jvmtiEventClassFileLoadHook));
    if (size < hook_offset + hook_size) {
        jvmtiError error = original_set_callbacks(env, callbacks, size);
        logf("RETURN SetEventCallbacks env=%p error=%d", env, error);
        return error;
    }

    jvmtiEventCallbacks wrapped{};
    size_t copy_size = static_cast<size_t>(size);
    if (copy_size > sizeof(wrapped)) {
        copy_size = sizeof(wrapped);
    }
    memcpy(&wrapped, callbacks, copy_size);
    jvmtiEventClassFileLoadHook target = wrapped.ClassFileLoadHook;
    if (private_env) {
        jvmtiEventCallbacks private_callbacks{};
        private_callbacks.ClassFileLoadHook = wrapped.ClassFileLoadHook;
        wrapped = private_callbacks;
    }

    bool had_previous = false;
    jvmtiEventClassFileLoadHook previous = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        auto found = g_class_hooks.find(env);
        if (found != g_class_hooks.end()) {
            had_previous = true;
            previous = found->second;
        }
        if (target == nullptr) {
            g_class_hooks.erase(env);
        } else {
            g_class_hooks[env] = target;
        }
    }

    if (g_suppress_class_hooks && target != nullptr) {
        wrapped.ClassFileLoadHook = discard_class_file_hook;
        jvmtiError error = original_set_callbacks(env, &wrapped, sizeof(wrapped));
        if (error != JVMTI_ERROR_NONE) {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            if (had_previous) {
                g_class_hooks[env] = previous;
            } else {
                g_class_hooks.erase(env);
            }
        }
        logf("RETURN SetEventCallbacks env=%p error=%d suppressClassHooks=true",
             env, error);
        return error;
    }

    if (!g_log_class_hooks) {
        jvmtiError error = original_set_callbacks(env, callbacks, size);
        if (error != JVMTI_ERROR_NONE) {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            if (had_previous) {
                g_class_hooks[env] = previous;
            } else {
                g_class_hooks.erase(env);
            }
        }
        logf("RETURN SetEventCallbacks env=%p error=%d classHookLogging=false",
             env, error);
        return error;
    }

    if (target != nullptr) {
        wrapped.ClassFileLoadHook = [](jvmtiEnv* callback_env,
                                       JNIEnv* jni_env,
                                       jclass redefined,
                                       jobject loader,
                                       const char* name,
                                       jobject protection_domain,
                                       jint data_length,
                                       const unsigned char* data,
                                       jint* new_length,
                                       unsigned char** new_data) {
            jvmtiEventClassFileLoadHook callback = nullptr;
            {
                std::lock_guard<std::mutex> callback_lock(g_state_mutex);
                auto found = g_class_hooks.find(callback_env);
                if (found != g_class_hooks.end()) {
                    callback = found->second;
                }
            }
            std::string display_name = name == nullptr
                    ? class_signature(callback_env, redefined)
                    : std::string(name);
            logf("CALL ClassFileLoadHook env=%p kind=%s name=%s loader=%p bytes=%d -> FORWARD",
                 callback_env, redefined == nullptr ? "initial-load" : "retransform",
                 display_name.c_str(), loader, data_length);
            if (callback != nullptr) {
                callback(callback_env, jni_env, redefined, loader, name,
                         protection_domain, data_length, data, new_length, new_data);
            } else if (new_length != nullptr && new_data != nullptr) {
                *new_length = 0;
                *new_data = nullptr;
            }
        };
    }

    jvmtiError error = original_set_callbacks(env, &wrapped, sizeof(wrapped));
    if (error != JVMTI_ERROR_NONE) {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        if (had_previous) {
            g_class_hooks[env] = previous;
        } else {
            g_class_hooks.erase(env);
        }
    }
    logf("RETURN SetEventCallbacks env=%p error=%d", env, error);
    return error;
}

static jvmtiError JNICALL hooked_set_event_mode(
        jvmtiEnv* env, jvmtiEventMode mode, jvmtiEvent event, jthread thread, ...) {
    mark_module_for_neutralization(_ReturnAddress());
    bool private_env = classify_private_env(env, "SetEventNotificationMode");
    if (env == g_env && mode == JVMTI_DISABLE &&
        (event == JVMTI_EVENT_CLASS_FILE_LOAD_HOOK ||
         event == JVMTI_EVENT_BREAKPOINT ||
         event == JVMTI_EVENT_CLASS_PREPARE)) {
        logf("CFLH_GUARD blocked disable on primary env=%p event=%d", env, event);
        return JVMTI_ERROR_NONE;
    }
    bool allowed = event == JVMTI_EVENT_CLASS_FILE_LOAD_HOOK ||
                   event == JVMTI_EVENT_VM_INIT;
    if (mode == JVMTI_ENABLE && !allowed) {
        logf("CALL SetEventNotificationMode env=%p private=%d mode=%d event=%d thread=%p "
             "-> SILENT_SUCCESS",
             env, private_env, mode, event, thread);
        return JVMTI_ERROR_NONE;
    }
    logf("CALL SetEventNotificationMode env=%p private=%d mode=%d event=%d thread=%p "
         "-> FORWARD",
         env, private_env, mode, event, thread);
    jvmtiError error = original_set_event_mode(env, mode, event, thread);
    logf("RETURN SetEventNotificationMode env=%p error=%d", env, error);
    return error;
}

static jvmtiError JNICALL hooked_generate_events(jvmtiEnv* env, jvmtiEvent event) {
    mark_module_for_neutralization(_ReturnAddress());
    if (classify_private_env(env, "GenerateEvents")) {
        logf("PRIVATE_EVENT GenerateEvents env=%p event=%d -> SILENT_SUCCESS",
             env, event);
        return JVMTI_ERROR_NONE;
    }
    logf("CALL GenerateEvents env=%p event=%d -> FORWARD", env, event);
    jvmtiError error = original_generate_events(env, event);
    logf("RETURN GenerateEvents env=%p error=%d", env, error);
    return error;
}

static jvmtiError JNICALL hooked_dispose(jvmtiEnv* env) {
    mark_module_for_neutralization(_ReturnAddress());
    if (env == g_env && g_primary_callbacks_ready) {
        logf("ENV_GUARD blocked DisposeEnvironment on primary env=%p", env);
        return JVMTI_ERROR_NONE;
    }
    {
        std::lock_guard<std::mutex> lock(g_private_env_mutex);
        g_private_envs.erase(env);
    }
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_class_hooks.erase(env);
    }
    logf("CALL DisposeEnvironment env=%p -> FORWARD", env);
    jvmtiError error = original_dispose(env);
    logf("RETURN DisposeEnvironment env=%p error=%d", env, error);
    return error;
}

static bool should_log_get_env(void* caller, jint version, bool jvmti_version) {
    if (jvmti_version) {
        return true;
    }
    HMODULE module = nullptr;
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(caller), &module);
    uintptr_t module_base = module == nullptr ? 0 : reinterpret_cast<uintptr_t>(module);
    auto key = std::make_pair(module_base, version);
    ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_getenv_log_mutex);
    auto found = g_getenv_last_log.find(key);
    if (found != g_getenv_last_log.end() && now - found->second < 60000) {
        return false;
    }
    g_getenv_last_log[key] = now;
    return true;
}

static jint JNICALL hooked_get_env(JavaVM* vm, void** environment, jint version) {
    bool jvmti_version =
            (version & JVMTI_VERSION_MASK_INTERFACE_TYPE) == JVMTI_VERSION_INTERFACE_JVMTI;
    void* caller = _ReturnAddress();
    if (jvmti_version) {
        mark_module_for_neutralization(caller);
    }
    bool log_call = should_log_get_env(caller, version, jvmti_version);
    if (log_call) {
        log_caller("JavaVM::GetEnv", caller);
        logf("CALL JavaVM::GetEnv vm=%p version=0x%08X interface=%s",
             vm, version, jvmti_version ? "JVMTI" : "JNI");
    }
    jint error = original_get_env(vm, environment, version);
    if (log_call) {
        logf("RETURN JavaVM::GetEnv vm=%p version=0x%08X rc=%d env=%p",
             vm, version, error,
             environment == nullptr ? nullptr : *environment);
    }
    return error;
}

static bool path_starts_with_ci(const std::wstring& path, const std::wstring& prefix) {
    return path.size() >= prefix.size() &&
           _wcsnicmp(path.c_str(), prefix.c_str(), prefix.size()) == 0;
}

static bool is_jdk_module(void* caller) {
    if (g_java_home_wide.empty()) {
        return true;
    }
    HMODULE module = nullptr;
    wchar_t module_path[MAX_PATH]{};
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(caller), &module) || module == nullptr ||
        GetModuleFileNameW(module, module_path, MAX_PATH) == 0) {
        return false;
    }
    std::wstring prefix = g_java_home_wide;
    if (!prefix.empty() && prefix.back() != L'\\' && prefix.back() != L'/') {
        prefix.push_back(L'\\');
    }
    prefix += L"bin\\";
    return path_starts_with_ci(module_path, prefix);
}

static bool allocate_native_zero_stub() {
    if (g_native_zero_stub != nullptr) {
        return true;
    }
    HMODULE self = nullptr;
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&allocate_native_zero_stub), &self);
    uintptr_t base = self == nullptr ? 0 : reinterpret_cast<uintptr_t>(self);
    const intptr_t offsets[] = {
        0x01000000, -0x01000000, 0x04000000, -0x04000000,
        0x10000000, -0x10000000, 0x20000000, -0x20000000
    };
    unsigned char* stub = nullptr;
    for (intptr_t offset : offsets) {
        if (base == 0) {
            break;
        }
        void* hint = reinterpret_cast<void*>(base + offset);
        stub = static_cast<unsigned char*>(VirtualAlloc(
            hint, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (stub != nullptr) {
            intptr_t distance = reinterpret_cast<intptr_t>(stub) -
                    static_cast<intptr_t>(base);
            if (distance >= (std::numeric_limits<int32_t>::min)() &&
                distance <= (std::numeric_limits<int32_t>::max)()) {
                break;
            }
            VirtualFree(stub, 0, MEM_RELEASE);
            stub = nullptr;
        }
    }
    if (stub == nullptr) {
        logf("NATIVE_EXPORT nearby stub allocation failed error=%lu", GetLastError());
        return false;
    }
    const unsigned char code[] = {
        0x31, 0xC0,
        0x0F, 0x57, 0xC0,
        0xC3
    };
    memcpy(stub, code, sizeof(code));
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof(code));
    g_native_zero_stub = stub;
    logf("NATIVE_EXPORT zero stub=%p self=%p", stub, reinterpret_cast<void*>(base));
    return true;
}

static bool allocate_native_success_stub() {
    if (g_native_success_stub != nullptr) {
        return true;
    }
    unsigned char* stub = static_cast<unsigned char*>(VirtualAlloc(
        nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (stub == nullptr) {
        logf("API_NEUTRAL success stub allocation failed error=%lu", GetLastError());
        return false;
    }
    const unsigned char code[] = {
        0xB8, 0x01, 0x00, 0x00, 0x00,
        0xC3
    };
    memcpy(stub, code, sizeof(code));
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof(code));
    g_native_success_stub = stub;
    logf("API_NEUTRAL success stub=%p", stub);
    return true;
}

static bool allocate_native_failure_stub() {
    if (g_native_failure_stub != nullptr) {
        return true;
    }
    unsigned char* stub = static_cast<unsigned char*>(VirtualAlloc(
        nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (stub == nullptr) {
        logf("API_NEUTRAL failure stub allocation failed error=%lu", GetLastError());
        return false;
    }
    const unsigned char code[] = {
        0xB8, 0x05, 0x40, 0x00, 0x80,
        0xC3
    };
    memcpy(stub, code, sizeof(code));
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof(code));
    g_native_failure_stub = stub;
    logf("API_NEUTRAL failure stub=%p", stub);
    return true;
}

static unsigned char* allocate_module_relay(HMODULE module, const wchar_t* path) {
    auto found = g_native_module_stubs.find(path);
    if (found != g_native_module_stubs.end()) {
        return found->second;
    }
    uintptr_t base = reinterpret_cast<uintptr_t>(module);
    const intptr_t offsets[] = {
        0x00100000, -0x00100000, 0x00400000, -0x00400000,
        0x01000000, -0x01000000, 0x04000000, -0x04000000,
        0x10000000, -0x10000000
    };
    unsigned char* relay = nullptr;
    for (intptr_t offset : offsets) {
        void* hint = reinterpret_cast<void*>(base + offset);
        relay = static_cast<unsigned char*>(VirtualAlloc(
            hint, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (relay == nullptr) {
            continue;
        }
        intptr_t distance = reinterpret_cast<intptr_t>(relay) -
                static_cast<intptr_t>(base);
        if (distance >= (std::numeric_limits<int32_t>::min)() &&
            distance <= (std::numeric_limits<int32_t>::max)()) {
            break;
        }
        VirtualFree(relay, 0, MEM_RELEASE);
        relay = nullptr;
    }
    if (relay == nullptr) {
        logf("NATIVE_EXPORT relay allocation failed module=%ls error=%lu",
             path, GetLastError());
        return nullptr;
    }
    relay[0] = 0x48;
    relay[1] = 0xB8;
    uintptr_t zero_stub = reinterpret_cast<uintptr_t>(g_native_zero_stub);
    memcpy(relay + 2, &zero_stub, sizeof(zero_stub));
    relay[10] = 0xFF;
    relay[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), relay, 12);
    g_native_module_stubs[path] = relay;
    logf("NATIVE_EXPORT relay module=%ls address=%p zeroStub=%p",
         path, relay, g_native_zero_stub);
    return relay;
}

static bool is_native_lifecycle_export(const std::string& name) {
    return name == "JNI_OnLoad" || name == "JNI_OnUnload" ||
           name == "Agent_OnLoad" || name == "Agent_OnAttach" ||
           name == "Agent_OnUnload" || name == "DllMain";
}

static void neutralize_module_exports_impl(HMODULE module, const wchar_t* path) {
    if (module == nullptr || g_native_zero_stub == nullptr) {
        return;
    }
    unsigned char* export_stub = allocate_module_relay(module, path);
    if (export_stub == nullptr) {
        return;
    }
    unsigned char* base = reinterpret_cast<unsigned char*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return;
    }
    DWORD export_rva = nt->OptionalHeader.DataDirectory[
        IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    DWORD export_size = nt->OptionalHeader.DataDirectory[
        IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
    if (export_rva == 0 || export_rva >= nt->OptionalHeader.SizeOfImage) {
        return;
    }
    auto* exports = reinterpret_cast<IMAGE_EXPORT_DIRECTORY*>(base + export_rva);
    static std::set<std::wstring> inspected_modules;
    bool first_inspect = inspected_modules.insert(path).second;
    if (first_inspect) {
        logf("NATIVE_EXPORT inspect module=%ls functions=%lu names=%lu "
             "exportRva=0x%lX imageSize=0x%lX",
             path, exports->NumberOfFunctions, exports->NumberOfNames,
             export_rva, nt->OptionalHeader.SizeOfImage);
    }
    if (exports->NumberOfFunctions == 0 || exports->NumberOfFunctions > 100000) {
        return;
    }
    auto* functions = reinterpret_cast<DWORD*>(base + exports->AddressOfFunctions);
    auto* names = exports->AddressOfNames == 0 ? nullptr :
        reinterpret_cast<DWORD*>(base + exports->AddressOfNames);
    auto* ordinals = exports->AddressOfNameOrdinals == 0 ? nullptr :
        reinterpret_cast<WORD*>(base + exports->AddressOfNameOrdinals);
    std::map<WORD, std::string> ordinal_names;
    std::set<WORD> lifecycle_ordinals;
    if (names != nullptr && ordinals != nullptr) {
        for (DWORD i = 0; i < exports->NumberOfNames; ++i) {
            if (names[i] == 0 || names[i] >= nt->OptionalHeader.SizeOfImage) {
                continue;
            }
            const char* name = reinterpret_cast<const char*>(base + names[i]);
            WORD ordinal_index = ordinals[i];
            if (ordinal_index >= exports->NumberOfFunctions) {
                continue;
            }
            ordinal_names.emplace(ordinal_index, name);
            if (is_native_lifecycle_export(name)) {
                lifecycle_ordinals.insert(ordinal_index);
            }
        }
    }

    IMAGE_SECTION_HEADER* sections = IMAGE_FIRST_SECTION(nt);
    uintptr_t base_address = reinterpret_cast<uintptr_t>(base);
    DWORD redirect_rva = static_cast<DWORD>(
        reinterpret_cast<uintptr_t>(export_stub) - base_address);
    if (base_address + redirect_rva != reinterpret_cast<uintptr_t>(export_stub)) {
        static std::set<std::wstring> warned_paths;
        if (warned_paths.insert(path).second) {
            logf("NATIVE_EXPORT relay outside RVA range module=%ls", path);
        }
        return;
    }
    int patched = 0;
    int healed = 0;
    int skipped_lifecycle = 0;
    int skipped_forwarder = 0;
    int skipped_section = 0;
    int protect_failed = 0;
    DWORD protect_error = 0;
    for (DWORD i = 0; i < exports->NumberOfFunctions; ++i) {
        if (lifecycle_ordinals.find(static_cast<WORD>(i)) !=
            lifecycle_ordinals.end()) {
            ++skipped_lifecycle;
            continue;
        }
        DWORD function_rva = functions[i];
        if (function_rva == 0 || function_rva >= nt->OptionalHeader.SizeOfImage ||
            (function_rva >= export_rva && function_rva < export_rva + export_size)) {
            ++skipped_forwarder;
            continue;
        }
        bool executable = false;
        for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
            DWORD span = sections[s].Misc.VirtualSize != 0
                    ? sections[s].Misc.VirtualSize : sections[s].SizeOfRawData;
            if (function_rva >= sections[s].VirtualAddress &&
                function_rva < sections[s].VirtualAddress + span) {
                executable = (sections[s].Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0;
                break;
            }
        }
        if (!executable) {
            ++skipped_section;
            continue;
        }
        DWORD* slot = &functions[i];
        auto found = g_native_export_slots.find(slot);
        if (found != g_native_export_slots.end() && *slot == found->second) {
            continue;
        }
        DWORD old_protection = 0;
        if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE,
                            &old_protection)) {
            ++protect_failed;
            protect_error = GetLastError();
            continue;
        }
        *slot = redirect_rva;
        DWORD ignored = 0;
        VirtualProtect(slot, sizeof(*slot), old_protection, &ignored);
        bool was_healed = found != g_native_export_slots.end();
        g_native_export_slots[slot] = redirect_rva;
        if (was_healed) {
            ++healed;
        } else if (patched < 64) {
            auto name = ordinal_names.find(static_cast<WORD>(i));
            logf("NATIVE_EXPORT redirect module=%ls export=%s from=%p to=%p",
                 path, name == ordinal_names.end() ? "<ordinal>" : name->second.c_str(),
                 base + function_rva, export_stub);
        }
        ++patched;
    }
    if (patched > 0) {
        logf("NATIVE_EXPORT module=%ls redirected=%d healed=%d totalSlots=%zu",
             path, patched, healed, g_native_export_slots.size());
    }
    if (first_inspect) {
        logf("NATIVE_EXPORT scan module=%ls lifecycle=%d forwarder=%d section=%d "
             "protectFailed=%d protectError=%lu",
             path, skipped_lifecycle, skipped_forwarder, skipped_section,
             protect_failed, protect_error);
    }
}

static ULONG g_native_exception_code = 0;
static int native_exception_filter(EXCEPTION_POINTERS* information) {
    g_native_exception_code = information == nullptr ||
            information->ExceptionRecord == nullptr ? 0 :
            information->ExceptionRecord->ExceptionCode;
    return EXCEPTION_EXECUTE_HANDLER;
}

static void neutralize_module_exports_safe(HMODULE module, const wchar_t* path) {
    __try {
        neutralize_module_exports_impl(module, path);
    } __except (native_exception_filter(GetExceptionInformation())) {
        logf("NATIVE_EXPORT parse exception module=%ls code=0x%08lX",
             path, g_native_exception_code);
    }
}

static bool is_watched_api_import(const std::string& name) {
    static const char* exact[] = {
        "GetProcAddress", "LoadLibraryA", "LoadLibraryW",
        "LoadLibraryExA", "LoadLibraryExW", "wglGetProcAddress",
        "wglMakeCurrent", "wglCreateContext", "wglDeleteContext",
        "SwapBuffers", "glDrawArrays", "glDrawElements",
        "glDrawArraysInstanced", "glDrawElementsInstanced",
        "glViewport", "glClear", "glBindFramebuffer", "glBlitFramebuffer",
        "glDispatchCompute", "glDispatchComputeIndirect",
        "D3D11CreateDevice", "D3D11CreateDeviceAndSwapChain",
        "D3D12CreateDevice", "CreateDXGIFactory", "CreateDXGIFactory1",
        "CreateDXGIFactory2", "DXGICreateFactory", "DXGICreateFactory1",
        "DXGICreateFactory2",
        "CreateThread", "CreateRemoteThread", "SuspendThread",
        "ResumeThread", "TerminateThread", "QueueUserAPC",
        "SetThreadContext", "GetThreadContext", "NtCreateThreadEx",
        "NtSuspendThread", "NtResumeThread", "AddVectoredExceptionHandler",
        "RtlAddVectoredExceptionHandler", "NtUserUpdateLayeredWindow",
        "UpdateLayeredWindow", "SetLayeredWindowAttributes"
    };
    for (const char* candidate : exact) {
        if (name == candidate) {
            return true;
        }
    }
    return name.find("glDraw") == 0 || name.find("wgl") == 0;
}

static void scan_module_imports_impl(HMODULE module, const wchar_t* path) {
    {
        std::lock_guard<std::mutex> lock(g_profile_mutex);
        g_profile_scanned_imports.insert(path);
    }
    unsigned char* base = reinterpret_cast<unsigned char*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return;
    }
    DWORD import_rva = nt->OptionalHeader.DataDirectory[
        IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    DWORD import_size = nt->OptionalHeader.DataDirectory[
        IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
    if (import_rva == 0 || import_rva >= nt->OptionalHeader.SizeOfImage) {
        return;
    }
    auto* descriptor = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + import_rva);
    int logged = 0;
    int neutralized = 0;
    int healed = 0;
    for (DWORD index = 0; index < import_size / sizeof(IMAGE_IMPORT_DESCRIPTOR); ++index) {
        if (descriptor[index].Name == 0) {
            break;
        }
        if (descriptor[index].Name >= nt->OptionalHeader.SizeOfImage ||
            descriptor[index].OriginalFirstThunk == 0 ||
            descriptor[index].OriginalFirstThunk >= nt->OptionalHeader.SizeOfImage ||
            descriptor[index].FirstThunk == 0 ||
            descriptor[index].FirstThunk >= nt->OptionalHeader.SizeOfImage) {
            continue;
        }
        const char* dll_name = reinterpret_cast<const char*>(
            base + descriptor[index].Name);
        auto* thunk = reinterpret_cast<ULONG_PTR*>(
            base + descriptor[index].OriginalFirstThunk);
        auto* address_thunk = reinterpret_cast<ULONG_PTR*>(
            base + descriptor[index].FirstThunk);
        for (DWORD t = 0; t < 100000; ++t) {
            ULONG_PTR value = thunk[t];
            if (value == 0) {
                break;
            }
            if (value & IMAGE_ORDINAL_FLAG64) {
                continue;
            }
            DWORD name_rva = static_cast<DWORD>(value);
            if (name_rva + 2 >= nt->OptionalHeader.SizeOfImage) {
                continue;
            }
            const char* symbol = reinterpret_cast<const char*>(base + name_rva + 2);
            std::string symbol_name(symbol);
            void* replacement = neutral_stub_for_api_symbol(symbol);
            if (replacement != nullptr) {
                ULONG_PTR* slot = &address_thunk[t];
                if (*slot != reinterpret_cast<ULONG_PTR>(replacement)) {
                    DWORD old_protection = 0;
                    if (VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE,
                                       &old_protection)) {
                        *slot = reinterpret_cast<ULONG_PTR>(replacement);
                        DWORD ignored = 0;
                        VirtualProtect(slot, sizeof(*slot), old_protection, &ignored);
                        bool was_healed = g_api_iat_hooks.find(slot) != g_api_iat_hooks.end();
                        g_api_iat_hooks[slot] = reinterpret_cast<ULONG_PTR>(replacement);
                        if (was_healed) {
                            ++healed;
                        } else {
                            logf("API_NEUTRAL iat caller=%ls dll=%s symbol=%s -> stub=%p",
                                 path, dll_name, symbol, replacement);
                        }
                        ++neutralized;
                    }
                }
            }
            if (!is_watched_api_import(symbol_name)) {
                continue;
            }
            std::wstring key = std::wstring(path) + L"|" +
                    utf8_to_wide(dll_name) + L"|" + utf8_to_wide(symbol);
            bool should_log = false;
            {
                std::lock_guard<std::mutex> lock(g_profile_mutex);
                should_log = g_profile_seen_symbols.insert(key).second;
            }
            if (should_log) {
                logf("API_PROFILE import module=%ls dll=%s symbol=%s",
                     path, dll_name, symbol);
                ++logged;
            }
        }
    }
    if (logged > 0) {
        logf("API_PROFILE import-scan module=%ls matched=%d", path, logged);
    }
    if (neutralized > 0) {
        logf("API_NEUTRAL iat-scan module=%ls neutralized=%d healed=%d totalSlots=%zu",
             path, neutralized, healed, g_api_iat_hooks.size());
    }
}

static void scan_module_imports_safe(HMODULE module, const wchar_t* path) {
    __try {
        scan_module_imports_impl(module, path);
    } __except (native_exception_filter(GetExceptionInformation())) {
        logf("API_PROFILE import-scan exception module=%ls code=0x%08lX",
             path, g_native_exception_code);
    }
}

static DWORD WINAPI native_neutral_worker(void*) {
    logf("NATIVE_EXPORT neutralizer active interval=500ms");
    while (g_installed) {
        Sleep(250);
        ULONGLONG scan_now = GetTickCount64();
        if (g_last_global_module_scan == 0 || scan_now - g_last_global_module_scan >= 5000) {
            scan_loaded_modules_safe();
            g_last_global_module_scan = scan_now;
        }
        install_graphics_present_hooks();
        install_gl_stack_hooks();
        std::vector<std::wstring> paths;
        {
            std::lock_guard<std::mutex> lock(g_native_neutral_mutex);
            paths.assign(g_native_neutral_paths.begin(), g_native_neutral_paths.end());
        }
        ULONGLONG now = GetTickCount64();
        for (const std::wstring& path : paths) {
            ULONGLONG seen = 0;
            {
                std::lock_guard<std::mutex> lock(g_native_neutral_mutex);
                auto found = g_native_neutral_seen.find(path);
                if (found != g_native_neutral_seen.end()) {
                    seen = found->second;
                }
            }
            if (seen == 0 || now - seen < 50) {
                continue;
            }
            HMODULE module = GetModuleHandleW(path.c_str());
            if (module != nullptr) {
                neutralize_module_exports_safe(module, path.c_str());
                scan_module_imports_safe(module, path.c_str());
            }
        }
        Sleep(500);
    }
    return 0;
}

static void start_native_neutralizer() {
    std::lock_guard<std::mutex> lock(g_native_neutral_mutex);
    if (g_native_neutral_started) {
        return;
    }
    HANDLE thread = CreateThread(
        nullptr, 0, native_neutral_worker, nullptr, 0, nullptr);
    if (thread == nullptr) {
        logf("NATIVE_EXPORT neutralizer failed to start error=%lu", GetLastError());
        return;
    }
    g_native_neutral_started = true;
    CloseHandle(thread);
    logf("NATIVE_EXPORT neutralizer started");
}

static std::wstring module_path_for_address(void* address) {
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH]{};
    if (address == nullptr || !GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(address), &module) || module == nullptr ||
        GetModuleFileNameW(module, path, MAX_PATH) == 0) {
        return std::wstring();
    }
    return std::wstring(path);
}

static bool should_log_graphics_stack(void* caller, const char* api) {
    LONG event = InterlockedIncrement(&g_graphics_stack_events);
    if (event > 48) {
        return false;
    }
    std::wstring path = module_path_for_address(caller);
    std::wstring key = path + L"|" + utf8_to_wide(api);
    std::lock_guard<std::mutex> lock(g_profile_mutex);
    return g_profile_stack_counts[key]++ < 4;
}

static void log_native_stack(const char* reason, void* caller) {
    void* frames[16]{};
    USHORT count = CaptureStackBackTrace(
        1, static_cast<USHORT>(sizeof(frames) / sizeof(frames[0])), frames, nullptr);
    std::wstring caller_path = module_path_for_address(caller);
    logf("STACK_NATIVE reason=%s caller=%ls frames=%u",
         reason, caller_path.c_str(), count);
    for (USHORT index = 0; index < count; ++index) {
        HMODULE module = nullptr;
        if (!GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(frames[index]), &module) || module == nullptr) {
            logf("STACK_NATIVE reason=%s frame=%u address=%p module=<unregistered>",
                 reason, index, frames[index]);
            continue;
        }
        wchar_t path[MAX_PATH]{};
        std::uintptr_t base = reinterpret_cast<std::uintptr_t>(module);
        std::uintptr_t offset = reinterpret_cast<std::uintptr_t>(frames[index]) - base;
        GetModuleFileNameW(module, path, MAX_PATH);
        logf("STACK_NATIVE reason=%s frame=%u address=%p module=%ls offset=0x%llX",
             reason, index, frames[index], path,
             static_cast<unsigned long long>(offset));
    }
}

static void log_graphics_stack(const char* api, void* caller) {
    if (!should_log_graphics_stack(caller, api)) {
        return;
    }
    logf("STACK_GRAPHICS api=%s tid=%lu", api, GetCurrentThreadId());
    log_native_stack(api, caller);
    log_current_java_stack(api);
}

static void trace_java_draw(const char* api, void* caller) {
    if (!should_log_graphics_stack(caller, api)) {
        return;
    }
    logf("STACK_GRAPHICS api=%s tid=%lu", api, GetCurrentThreadId());
    log_current_java_stack(api);
}

static bool is_self_module(HMODULE module) {
    HMODULE self = nullptr;
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&is_self_module), &self);
    return module == self;
}

static bool is_system_module(HMODULE module) {
    wchar_t path[MAX_PATH]{};
    if (module == nullptr || GetModuleFileNameW(module, path, MAX_PATH) == 0) {
        return true;
    }
    wchar_t windows_dir[MAX_PATH]{};
    if (GetSystemWindowsDirectoryW(windows_dir, MAX_PATH) == 0) {
        return true;
    }
    std::wstring windows_root = std::wstring(windows_dir) + L"\\";
    return path_starts_with_ci(path, windows_root);
}

static bool is_platform_native_filename(const wchar_t* path) {
    if (path == nullptr) {
        return false;
    }
    const wchar_t* slash = wcsrchr(path, L'\\');
    const wchar_t* name = slash == nullptr ? path : slash + 1;
    static const wchar_t* platform_names[] = {
        L"glfw.dll", L"lwjgl.dll", L"OpenAL.dll", L"jemalloc.dll",
        L"stb.dll", L"tinyfd.dll"
    };
    for (const wchar_t* candidate : platform_names) {
        if (_wcsicmp(name, candidate) == 0) {
            return true;
        }
    }
    size_t length = wcslen(name);
    return length > 7 && _wcsnicmp(name, L"jna", 3) == 0 &&
           _wcsicmp(name + length - 4, L".dll") == 0;
}

static bool register_profile_module(HMODULE module, const wchar_t* source) {
    if (module == nullptr || is_self_module(module) || is_system_module(module) ||
        is_jdk_module(reinterpret_cast<void*>(module))) {
        return false;
    }
    wchar_t path[MAX_PATH]{};
    if (GetModuleFileNameW(module, path, MAX_PATH) == 0 ||
        is_platform_native_filename(path)) {
        return false;
    }
    bool inserted = false;
    {
        std::lock_guard<std::mutex> lock(g_native_neutral_mutex);
        inserted = g_native_neutral_paths.emplace(path).second;
        if (inserted) {
            g_native_neutral_seen[path] = GetTickCount64();
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_profile_mutex);
        g_profiled_modules.insert(module);
        if (inserted) {
            g_profile_stack_counts.clear();
            InterlockedExchange(&g_graphics_stack_events, 0);
        }
    }
    if (inserted) {
        logf("NATIVE_EXPORT marked module=%ls base=%p source=%ls",
             path, module, source == nullptr ? L"<unknown>" : source);
        logf("STACK_PROFILE budget reset module=%ls", path);
        start_native_neutralizer();
    }
    return inserted;
}

static void mark_module_for_neutralization(void* caller) {
    if (caller == nullptr || is_jdk_module(caller) || !allocate_native_zero_stub()) {
        return;
    }
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(caller), &module)) {
        return;
    }
    register_profile_module(module, L"behavior");
}

static bool module_has_platform_export_namespace(HMODULE module) {
    unsigned char* base = reinterpret_cast<unsigned char*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return false;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return false;
    }
    DWORD export_rva = nt->OptionalHeader.DataDirectory[
        IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    if (export_rva == 0 || export_rva >= nt->OptionalHeader.SizeOfImage) {
        return false;
    }
    auto* exports = reinterpret_cast<IMAGE_EXPORT_DIRECTORY*>(base + export_rva);
    if (exports->AddressOfNames == 0 || exports->NumberOfNames > 100000) {
        return false;
    }
    auto* names = reinterpret_cast<DWORD*>(base + exports->AddressOfNames);
    static const char* platform_prefixes[] = {
        "Java_org_lwjgl_", "Java_com_sun_jna_", "Java_net_minecraftforge_",
        "Java_net_minecraft_", "Java_cpw_mods_", "Java_com_mojang_",
        "Java_org_spongepowered_", "Java_org_objectweb_asm_"
    };
    for (DWORD i = 0; i < exports->NumberOfNames; ++i) {
        if (names[i] == 0 || names[i] >= nt->OptionalHeader.SizeOfImage) {
            continue;
        }
        std::string name(reinterpret_cast<const char*>(base + names[i]));
        for (const char* prefix : platform_prefixes) {
            if (name.find(prefix) == 0) {
                return true;
            }
        }
    }
    return false;
}

static bool is_dangerous_global_import(const std::string& name) {
    if (name == "SwapBuffers" || name == "wglSwapBuffers" ||
        name == "wglSwapLayerBuffers" || name == "glfwSwapBuffers" ||
        name == "D3D11CreateDevice" || name == "D3D11CreateDeviceAndSwapChain" ||
        name == "D3D12CreateDevice" || name == "D3D9CreateDevice" ||
        name == "D3D9CreateDeviceEx" || name == "Direct3DCreate9" ||
        name == "CreateDXGIFactory" || name == "CreateDXGIFactory1" ||
        name == "CreateDXGIFactory2" || name == "DXGICreateFactory" ||
        name == "DXGICreateFactory1" || name == "DXGICreateFactory2" ||
        name == "SuspendThread" || name == "ResumeThread" ||
        name == "TerminateThread" || name == "TerminateProcess" ||
        name == "SetThreadContext" || name == "GetThreadContext" ||
        name == "CreateRemoteThread" || name == "NtSuspendThread" ||
        name == "ZwSuspendThread" || name == "NtSuspendProcess" ||
        name == "NtResumeThread" || name == "ZwResumeThread" ||
        name == "NtTerminateThread" || name == "NtTerminateProcess" ||
        name == "NtGetContextThread" || name == "RaiseFailFastException") {
        return true;
    }
    return name.find("glDraw") == 0 || name.find("glBlit") == 0 ||
           name.find("glDispatchCompute") == 0;
}

static int count_dangerous_module_imports(HMODULE module) {
    unsigned char* base = reinterpret_cast<unsigned char*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return 0;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return 0;
    }
    DWORD import_rva = nt->OptionalHeader.DataDirectory[
        IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    DWORD import_size = nt->OptionalHeader.DataDirectory[
        IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
    if (import_rva == 0 || import_rva >= nt->OptionalHeader.SizeOfImage) {
        return 0;
    }
    auto* descriptor = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + import_rva);
    int matched = 0;
    for (DWORD index = 0; index < import_size / sizeof(IMAGE_IMPORT_DESCRIPTOR); ++index) {
        if (descriptor[index].Name == 0) {
            break;
        }
        if (descriptor[index].OriginalFirstThunk == 0 ||
            descriptor[index].OriginalFirstThunk >= nt->OptionalHeader.SizeOfImage) {
            continue;
        }
        auto* thunk = reinterpret_cast<ULONG_PTR*>(
            base + descriptor[index].OriginalFirstThunk);
        for (DWORD t = 0; t < 100000; ++t) {
            ULONG_PTR value = thunk[t];
            if (value == 0) {
                break;
            }
            if (value & IMAGE_ORDINAL_FLAG64) {
                continue;
            }
            DWORD name_rva = static_cast<DWORD>(value);
            if (name_rva + 2 >= nt->OptionalHeader.SizeOfImage) {
                continue;
            }
            std::string name(reinterpret_cast<const char*>(base + name_rva + 2));
            if (is_dangerous_global_import(name)) {
                ++matched;
            }
        }
    }
    return matched;
}

static void scan_loaded_modules_for_api_candidates() {
    HANDLE snapshot = CreateToolhelp32Snapshot(
        TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) {
        return;
    }
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Module32FirstW(snapshot, &entry)) {
        CloseHandle(snapshot);
        return;
    }
    do {
        HMODULE module = reinterpret_cast<HMODULE>(entry.modBaseAddr);
        if (module == nullptr || is_self_module(module) || is_system_module(module) ||
            is_jdk_module(reinterpret_cast<void*>(module)) ||
            is_platform_native_filename(entry.szExePath) ||
            module_has_platform_export_namespace(module)) {
            continue;
        }
        std::wstring path(entry.szExePath);
        {
            std::lock_guard<std::mutex> lock(g_profile_mutex);
            if (!g_global_candidate_paths.insert(path).second) {
                continue;
            }
        }
        int matched = count_dangerous_module_imports(module);
        if (matched > 0) {
            logf("API_PROFILE global-candidate module=%ls dangerousImports=%d",
                 path.c_str(), matched);
            register_profile_module(module, L"global-import");
        }
    } while (Module32NextW(snapshot, &entry));
    CloseHandle(snapshot);
}

static void scan_loaded_modules_safe() {
    __try {
        scan_loaded_modules_for_api_candidates();
    } __except (native_exception_filter(GetExceptionInformation())) {
        logf("API_PROFILE global-scan exception code=0x%08lX",
             g_native_exception_code);
    }
}

static bool is_profiled_module_caller(void* caller) {
    if (caller == nullptr) {
        return false;
    }
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(caller), &module)) {
        return false;
    }
    if (module == nullptr || is_self_module(module) || is_system_module(module) ||
        is_jdk_module(caller)) {
        return false;
    }
    wchar_t path[MAX_PATH]{};
    if (GetModuleFileNameW(module, path, MAX_PATH) != 0 &&
        is_platform_native_filename(path)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_profile_mutex);
    return g_profiled_modules.find(module) != g_profiled_modules.end();
}

static bool is_neutralized_native_address(void* address) {
    if (address == nullptr) {
        return false;
    }
    std::wstring path = module_path_for_address(address);
    if (path.empty()) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_native_neutral_mutex);
    return g_native_neutral_paths.find(path) != g_native_neutral_paths.end();
}

static bool is_profiled_caller(void* caller) {
    if (caller == nullptr) {
        return false;
    }
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(caller), &module)) {
        return true;
    }
    return is_profiled_module_caller(caller);
}

static bool should_log_profile_symbol(
        void* caller, const char* api, const char* symbol) {
    std::wstring path = module_path_for_address(caller);
    if (path.empty()) {
        return false;
    }
    std::wstring key = path + L"|" + utf8_to_wide(api) + L"|" +
            utf8_to_wide(symbol == nullptr ? "<null>" : symbol);
    std::lock_guard<std::mutex> lock(g_profile_mutex);
    return g_profile_seen_symbols.insert(key).second;
}

static bool should_log_profile_rate(void* caller, const char* api) {
    std::wstring path = module_path_for_address(caller);
    if (path.empty()) {
        return false;
    }
    std::wstring key = path + L"|" + utf8_to_wide(api);
    ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_profile_mutex);
    auto found = g_profile_last_log.find(key);
    if (found != g_profile_last_log.end() && now - found->second < 60000) {
        return false;
    }
    g_profile_last_log[key] = now;
    return true;
}

static void* neutral_stub_for_api_symbol(const char* symbol) {
    if (symbol == nullptr) {
        return nullptr;
    }
    std::string name(symbol);
    if (name == "GetProcAddress") {
        return reinterpret_cast<void*>(hooked_get_proc_address);
    }
    if (name == "CreateThread") {
        return reinterpret_cast<void*>(hooked_create_thread);
    }
    if (name == "AddVectoredExceptionHandler" ||
        name == "RtlAddVectoredExceptionHandler" ||
        name == "NtUserUpdateLayeredWindow") {
        return allocate_native_zero_stub() ? g_native_zero_stub : nullptr;
    }
    if (name == "UpdateLayeredWindow" ||
        name == "SetLayeredWindowAttributes") {
        return allocate_native_success_stub() ? g_native_success_stub : nullptr;
    }
    if (name == "LoadLibraryW") {
        return reinterpret_cast<void*>(hooked_load_library_w);
    }
    if (name == "LoadLibraryA") {
        return reinterpret_cast<void*>(hooked_load_library_a);
    }
    if (name == "wglGetProcAddress") {
        return reinterpret_cast<void*>(hooked_wgl_get_proc_address);
    }
    if (name == "D3D11CreateDevice" || name == "D3D11CreateDeviceAndSwapChain" ||
        name == "D3D12CreateDevice" || name == "D3D11On12CreateDevice" ||
        name == "D3D9CreateDevice" || name == "D3D9CreateDeviceEx" ||
        name == "CreateDXGIFactory" || name == "CreateDXGIFactory1" ||
        name == "CreateDXGIFactory2" || name == "DXGICreateFactory" ||
        name == "DXGICreateFactory1" || name == "DXGICreateFactory2") {
        return allocate_native_failure_stub() ? g_native_failure_stub : nullptr;
    }
    if (name == "SwapBuffers" || name == "wglSwapBuffers" ||
        name == "wglSwapLayerBuffers" || name == "TerminateThread" ||
        name == "TerminateProcess" || name == "SetThreadContext") {
        return allocate_native_success_stub() ? g_native_success_stub : nullptr;
    }
    if (name == "SuspendThread" || name == "ResumeThread" ||
        name == "NtSuspendThread" || name == "ZwSuspendThread" ||
        name == "NtSuspendProcess" || name == "NtResumeThread" ||
        name == "ZwResumeThread" || name == "NtResumeProcess" ||
        name == "NtTerminateThread" || name == "NtTerminateProcess" ||
        name == "RaiseFailFastException" || name == "GetThreadContext" ||
        name == "NtGetContextThread" ||
        name == "Direct3DCreate9" || name == "glfwSwapBuffers" ||
        name == "glfwSwapInterval" || name.find("glClearBuffer") == 0 ||
        name == "glClearDepth" || name == "glClearStencil" ||
        name == "glBindFramebufferEXT" || name == "glDrawBuffer" ||
        name == "glReadBuffer" || name.find("glDraw") == 0 ||
        name.find("glBlit") == 0 || name.find("glDispatchCompute") == 0) {
        return allocate_native_zero_stub() ? g_native_zero_stub : nullptr;
    }
    return nullptr;
}

static FARPROC WINAPI hooked_get_proc_address(HMODULE module, LPCSTR name) {
    void* caller = _ReturnAddress();
    const char* symbol = "<ordinal>";
    if (name != nullptr && reinterpret_cast<uintptr_t>(name) > 0xFFFF) {
        symbol = name;
    }
    if (is_profiled_caller(caller) &&
        should_log_profile_symbol(caller, "GetProcAddress", symbol)) {
        std::wstring caller_path = module_path_for_address(caller);
        wchar_t module_path[MAX_PATH]{};
        if (module != nullptr) {
            GetModuleFileNameW(module, module_path, MAX_PATH);
        }
        logf("API_PROFILE resolve caller=%ls module=%ls symbol=%s",
             caller_path.c_str(), module_path, symbol);
    }
    FARPROC result = original_get_proc_address(module, name);
    if (result != nullptr) {
        maybe_install_gl_stack_hook(symbol, result);
    }
    if (result != nullptr && is_profiled_caller(caller)) {
        void* replacement = neutral_stub_for_api_symbol(symbol);
        if (replacement != nullptr) {
            if (should_log_profile_symbol(caller, "API_NEUTRAL", symbol)) {
                wchar_t module_path[MAX_PATH]{};
                if (module != nullptr) {
                    GetModuleFileNameW(module, module_path, MAX_PATH);
                }
                logf("API_NEUTRAL dynamic caller=%ls module=%ls symbol=%s -> stub=%p",
                     module_path_for_address(caller).c_str(), module_path,
                     symbol, replacement);
            }
            return reinterpret_cast<FARPROC>(replacement);
        }
    }
    return result;
}

static HMODULE WINAPI hooked_load_library_w(LPCWSTR path) {
    void* caller = _ReturnAddress();
    HMODULE result = original_load_library_w(path);
    if (result != nullptr && is_profiled_caller(caller)) {
        std::wstring caller_path = module_path_for_address(caller);
        wchar_t child_path[MAX_PATH]{};
        GetModuleFileNameW(result, child_path, MAX_PATH);
        logf("MODULE_CHAIN parent=%ls child=%ls result=%p",
             caller_path.c_str(), child_path, result);
        register_profile_module(result, L"load-library");
    }
    return result;
}

static HMODULE WINAPI hooked_load_library_a(LPCSTR path) {
    void* caller = _ReturnAddress();
    HMODULE result = original_load_library_a(path);
    if (result != nullptr && is_profiled_caller(caller)) {
        std::wstring caller_path = module_path_for_address(caller);
        wchar_t child_path[MAX_PATH]{};
        GetModuleFileNameW(result, child_path, MAX_PATH);
        logf("MODULE_CHAIN parent=%ls child=%ls result=%p",
             caller_path.c_str(), child_path, result);
        register_profile_module(result, L"load-library");
    }
    return result;
}

static FARPROC WINAPI hooked_wgl_get_proc_address(LPCSTR name) {
    void* caller = _ReturnAddress();
    const char* symbol = "<ordinal>";
    if (name != nullptr && reinterpret_cast<uintptr_t>(name) > 0xFFFF) {
        symbol = name;
    }
    if (original_wgl_get_proc_address == nullptr) {
        HMODULE opengl32 = GetModuleHandleW(L"opengl32.dll");
        if (opengl32 != nullptr) {
            original_wgl_get_proc_address = reinterpret_cast<decltype(
                original_wgl_get_proc_address)>(
                    original_get_proc_address(opengl32, "wglGetProcAddress"));
        }
    }
    if (is_profiled_caller(caller) &&
        should_log_profile_symbol(caller, "wglGetProcAddress", symbol)) {
        std::wstring caller_path = module_path_for_address(caller);
        logf("API_PROFILE resolve caller=%ls api=wglGetProcAddress symbol=%s",
             caller_path.c_str(), symbol);
    }
    FARPROC result = original_wgl_get_proc_address == nullptr ? nullptr :
            original_wgl_get_proc_address(name);
    if (result != nullptr) {
        maybe_install_gl_stack_hook(symbol, result);
    }
    if (result != nullptr && is_profiled_caller(caller)) {
        void* replacement = neutral_stub_for_api_symbol(symbol);
        if (replacement != nullptr) {
            if (should_log_profile_symbol(caller, "API_NEUTRAL-wgl", symbol)) {
                logf("API_NEUTRAL wgl caller=%ls symbol=%s -> stub=%p",
                     module_path_for_address(caller).c_str(), symbol, replacement);
            }
            return reinterpret_cast<FARPROC>(replacement);
        }
    }
    return result;
}

static DWORD WINAPI neutralized_native_thread_stub(LPVOID) {
    return 0;
}

static HANDLE WINAPI hooked_create_thread(LPSECURITY_ATTRIBUTES attributes,
        SIZE_T stack_size, LPTHREAD_START_ROUTINE start_address, LPVOID parameter,
        DWORD flags, LPDWORD thread_id) {
    void* caller = _ReturnAddress();
    if (is_neutralized_native_address(caller) &&
        is_neutralized_native_address(reinterpret_cast<void*>(start_address))) {
        if (should_log_profile_rate(caller, "API_NEUTRAL-CreateThread")) {
            logf("API_NEUTRAL thread caller=%ls start=%p -> dummy",
                 module_path_for_address(caller).c_str(),
                 reinterpret_cast<void*>(start_address));
        }
        return original_create_thread(nullptr, 0, neutralized_native_thread_stub,
                                       nullptr, 0, thread_id);
    }
    return original_create_thread(attributes, stack_size, start_address,
                                  parameter, flags, thread_id);
}

static void install_api_profiling_hooks() {
    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    HMODULE opengl32 = GetModuleHandleW(L"opengl32.dll");
    if (kernel32 == nullptr) {
        logf("API_PROFILE install skipped: kernel32 unavailable");
        return;
    }
    original_get_proc_address = reinterpret_cast<decltype(original_get_proc_address)>(
        GetProcAddress(kernel32, "GetProcAddress"));
    original_load_library_w = reinterpret_cast<decltype(original_load_library_w)>(
        GetProcAddress(kernel32, "LoadLibraryW"));
    original_load_library_a = reinterpret_cast<decltype(original_load_library_a)>(
        GetProcAddress(kernel32, "LoadLibraryA"));
    original_create_thread = reinterpret_cast<decltype(original_create_thread)>(
        GetProcAddress(kernel32, "CreateThread"));
    if (opengl32 == nullptr && original_load_library_w != nullptr) {
        opengl32 = original_load_library_w(L"opengl32.dll");
        logf("STACK_PROFILE early opengl32 module=%p", opengl32);
    }
    if (opengl32 != nullptr) {
        original_wgl_get_proc_address = reinterpret_cast<decltype(
            original_wgl_get_proc_address)>(
                GetProcAddress(opengl32, "wglGetProcAddress"));
    }

    int installed = 0;
    if (original_get_proc_address != nullptr) {
        void* trampoline = patch_entry_with_trampoline(
            reinterpret_cast<void*>(original_get_proc_address),
            reinterpret_cast<void*>(hooked_get_proc_address), "GetProcAddress",
            &g_entry_hooks[g_entry_hook_count]);
        if (trampoline != nullptr) {
            original_get_proc_address = reinterpret_cast<decltype(
                original_get_proc_address)>(trampoline);
            ++g_entry_hook_count;
            ++installed;
        }
    }
    if (original_load_library_w != nullptr) {
        void* trampoline = patch_entry_with_trampoline(
            reinterpret_cast<void*>(original_load_library_w),
            reinterpret_cast<void*>(hooked_load_library_w), "LoadLibraryW",
            &g_entry_hooks[g_entry_hook_count]);
        if (trampoline != nullptr) {
            original_load_library_w = reinterpret_cast<decltype(
                original_load_library_w)>(trampoline);
            ++g_entry_hook_count;
            ++installed;
        }
    }
    if (original_load_library_a != nullptr) {
        void* trampoline = patch_entry_with_trampoline(
            reinterpret_cast<void*>(original_load_library_a),
            reinterpret_cast<void*>(hooked_load_library_a), "LoadLibraryA",
            &g_entry_hooks[g_entry_hook_count]);
        if (trampoline != nullptr) {
            original_load_library_a = reinterpret_cast<decltype(
                original_load_library_a)>(trampoline);
            ++g_entry_hook_count;
            ++installed;
        }
    }
    if (original_wgl_get_proc_address != nullptr) {
        void* trampoline = patch_entry_with_trampoline(
            reinterpret_cast<void*>(original_wgl_get_proc_address),
            reinterpret_cast<void*>(hooked_wgl_get_proc_address),
            "wglGetProcAddress", &g_entry_hooks[g_entry_hook_count]);
        if (trampoline != nullptr) {
            original_wgl_get_proc_address = reinterpret_cast<decltype(
                original_wgl_get_proc_address)>(trampoline);
            ++g_entry_hook_count;
            ++installed;
        }
    }
    logf("API_PROFILE hooks installed=%d", installed);
    install_graphics_present_hooks();
    install_gl_stack_hooks();
}

// Some native protectors/agents copy the JVMTI implementation code out of the
// clean jvm.dll image into private executable pages, then call the copies.
// Those copies bypass the JVMTI interface table and any inline hook on the
// JVMTI entry points, but they still build a real VM_RedefineClasses object
// whose virtual doit_prologue() is resolved through jvm.dll's own vtable.
// Guarding that vtable target lets a caller from private/untrusted code be
// cancelled before any class bytes are loaded, while _res keeps its
// constructor value JVMTI_ERROR_NONE so the caller is told the redefinition
// succeeded and does not throw.  Calls from jvm.dll's normal VMThread path
// (and from our own module) are forwarded unchanged.
typedef jboolean (JNICALL *VmRedefinePrologueFn)(void*);
typedef void (JNICALL *VmRedefineDoitFn)(void*);
static VmRedefinePrologueFn original_vm_redefine_prologue = nullptr;
static VmRedefineDoitFn original_vm_redefine_doit = nullptr;
static volatile LONG g_vm_redefine_guard_cancelled = 0;
static volatile LONG g_vm_redefine_guard_forwarded = 0;
static volatile LONG g_vm_redefine_guard_retransform = 0;
static volatile LONG g_vm_redefine_guard_suppressed = 0;
static bool g_vm_redefine_guard_installed = false;
static bool g_vm_redefine_doit_hook_active = false;
static volatile LONG g_vm_redefine_doit_suppress_all = 0;
// VM_RedefineClasses seen with an untrusted caller; doit() runs later on the
// VM thread, so hand the operation over with a fixed lock-free table rather
// than a mutex (the opponent can suspend our threads).
static PVOID g_pending_untrusted_retransforms[2048]{};

static bool remember_untrusted_retransform(void* operation) {
    for (size_t i = 0; i < sizeof(g_pending_untrusted_retransforms) /
                               sizeof(g_pending_untrusted_retransforms[0]); ++i) {
        PVOID current = InterlockedCompareExchangePointer(
                &g_pending_untrusted_retransforms[i], operation, nullptr);
        if (current == nullptr || current == operation) {
            return true;
        }
    }
    return false;
}

static bool consume_untrusted_retransform(void* operation) {
    for (size_t i = 0; i < sizeof(g_pending_untrusted_retransforms) /
                               sizeof(g_pending_untrusted_retransforms[0]); ++i) {
        if (InterlockedCompareExchangePointer(
                &g_pending_untrusted_retransforms[i], nullptr, operation) ==
            operation) {
            return true;
        }
    }
    return false;
}

static void* find_unique_executable_signature(
        HMODULE module, const unsigned char* signature, size_t signature_size,
        const char* label) {
    if (module == nullptr || signature == nullptr || signature_size == 0) {
        return nullptr;
    }
    const unsigned char* base = reinterpret_cast<const unsigned char*>(module);
    const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return nullptr;
    }
    const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
            base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return nullptr;
    }
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    void* found = nullptr;
    int matches = 0;
    for (WORD index = 0; index < nt->FileHeader.NumberOfSections;
         ++index, ++section) {
        if ((section->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) {
            continue;
        }
        const unsigned char* start = base + section->VirtualAddress;
        const SIZE_T size = section->Misc.VirtualSize;
        if (size < signature_size) {
            continue;
        }
        for (SIZE_T offset = 0; offset + signature_size <= size; ++offset) {
            if (start[offset] != signature[0]) {
                continue;
            }
            if (memcmp(start + offset, signature, signature_size) == 0) {
                ++matches;
                if (found == nullptr) {
                    found = const_cast<unsigned char*>(start + offset);
                }
            }
        }
    }
    if (matches != 1) {
        logf("VM_REDEFINE_GUARD signature=%s matches=%d", label, matches);
        return nullptr;
    }
    return found;
}

static jboolean JNICALL hooked_vm_doit_prologue(void* operation) {
    void* caller = _ReturnAddress();
    if (is_profiled_caller(caller)) {
        // VM_RedefineClasses::_class_load_kind sits at +0x28 in JDK 17:
        // 0x65 = jvmti_class_load_kind_retransform, 0x66 = redefine.
        const int kind = operation == nullptr ? 0 :
                *reinterpret_cast<const int*>(
                        reinterpret_cast<const unsigned char*>(operation) + 0x28);
        if (kind == 0x65 && g_vm_redefine_doit_hook_active &&
            remember_untrusted_retransform(operation)) {
            // Retransform callbacks (ClassFileLoadHook) run inside the
            // prologue and may be relied on by the caller to produce class
            // bytes, so let it run and suppress only the apply step in doit().
            const LONG count =
                    InterlockedIncrement(&g_vm_redefine_guard_retransform);
            if (count <= 8 || count % 128 == 0) {
                logf("VM_REDEFINE_GUARD retransform prologue allowed "
                     "caller=%p operation=%p count=%ld",
                     caller, operation, count);
            }
        } else {
            const LONG count = InterlockedIncrement(&g_vm_redefine_guard_cancelled);
            if (count <= 8 || count % 512 == 0) {
                logf("VM_REDEFINE_GUARD cancelled untrusted redefine "
                     "kind=%d caller=%p count=%ld",
                     kind, caller, count);
            }
            return JNI_FALSE;
        }
    }
    const LONG forwarded = InterlockedIncrement(&g_vm_redefine_guard_forwarded);
    if (forwarded <= 4 || forwarded % 4096 == 0) {
        logf("VM_REDEFINE_GUARD forward caller=%p count=%ld", caller, forwarded);
    }
    return original_vm_redefine_prologue == nullptr
            ? JNI_FALSE : original_vm_redefine_prologue(operation);
}

static void JNICALL hooked_vm_redefine_doit(void* operation) {
    if (InterlockedCompareExchange(&g_vm_redefine_doit_suppress_all, 0, 0) != 0) {
        const LONG count = InterlockedIncrement(&g_vm_redefine_guard_suppressed);
        if (count <= 8 || count % 128 == 0) {
            logf("VM_REDEFINE_GUARD suppressed doit (prologue guard unavailable) "
                 "operation=%p count=%ld",
                 operation, count);
        }
        return;
    }
    if (operation != nullptr && consume_untrusted_retransform(operation)) {
        const LONG count = InterlockedIncrement(&g_vm_redefine_guard_suppressed);
        if (count <= 8 || count % 128 == 0) {
            logf("VM_REDEFINE_GUARD suppressed untrusted retransform apply "
                 "operation=%p count=%ld",
                 operation, count);
        }
        return;
    }
    if (original_vm_redefine_doit != nullptr) {
        original_vm_redefine_doit(operation);
    }
}

// Locate VM_RedefineClasses::doit and doit_prologue through the module's own
// MSVC RTTI instead of matching function bodies.  JDK 17 update releases can
// change instruction bytes slightly, but the class still has the decorated
// type name, its CompleteObjectLocator and its vtable.  Resolution chain:
//   ".?AVVM_RedefineClasses@@" -> type_info (-0x10) -> COL (pTypeDescriptor)
//   -> vtable (the COL pointer sits at vtable-8) -> slot 0 doit / slot 1
//   doit_prologue (VM_Operation vtable order).
static bool find_vm_redefine_targets_from_rtti(
        HMODULE jvm, void** doit_out, void** prologue_out) {
    if (jvm == nullptr || doit_out == nullptr || prologue_out == nullptr) {
        return false;
    }
    const unsigned char* base = reinterpret_cast<const unsigned char*>(jvm);
    const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
            base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    const IMAGE_SECTION_HEADER* sections = IMAGE_FIRST_SECTION(nt);
    const uintptr_t base_address = reinterpret_cast<uintptr_t>(base);

    auto range_in_sections = [&](uintptr_t address, size_t size,
                                 bool executable) {
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            const IMAGE_SECTION_HEADER& section = sections[i];
            if (executable) {
                if ((section.Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) {
                    continue;
                }
            } else {
                if ((section.Characteristics & IMAGE_SCN_MEM_READ) == 0 ||
                    (section.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0) {
                    continue;
                }
            }
            const uintptr_t start = base_address + section.VirtualAddress;
            const uintptr_t end = start + section.Misc.VirtualSize;
            if (address >= start && address <= end && size <= end - address) {
                return true;
            }
        }
        return false;
    };

    // 1. Decorated type name; its type_info starts 0x10 bytes earlier on x64.
    static const char kTypeName[] = ".?AVVM_RedefineClasses@@";
    const size_t kTypeNameSize = sizeof(kTypeName);
    uintptr_t type_name_address = 0;
    int type_name_matches = 0;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const IMAGE_SECTION_HEADER& section = sections[i];
        if ((section.Characteristics & IMAGE_SCN_MEM_READ) == 0 ||
            (section.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0) {
            continue;
        }
        const unsigned char* start = base + section.VirtualAddress;
        const size_t size = section.Misc.VirtualSize;
        if (size < kTypeNameSize) {
            continue;
        }
        for (size_t offset = 0; offset + kTypeNameSize <= size; ++offset) {
            if (start[offset] != '.' ||
                memcmp(start + offset, kTypeName, kTypeNameSize) != 0) {
                continue;
            }
            if (type_name_address == 0) {
                type_name_address =
                        base_address + section.VirtualAddress + offset;
            }
            ++type_name_matches;
        }
    }
    if (type_name_matches == 0 || type_name_address < base_address + 0x10) {
        return false;
    }
    const uintptr_t type_info_address = type_name_address - 0x10;
    if (!range_in_sections(type_info_address, 16, false)) {
        return false;
    }
    const uintptr_t type_info_rva = type_info_address - base_address;
    if (type_info_rva > 0xFFFFFFFFull) {
        return false;
    }

    // 2. CompleteObjectLocator: signature 1, zero offsets for this single
    //    inherited vtable, pTypeDescriptor matching our type_info RVA.
    uintptr_t col_address = 0;
    int col_matches = 0;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const IMAGE_SECTION_HEADER& section = sections[i];
        if ((section.Characteristics & IMAGE_SCN_MEM_READ) == 0 ||
            (section.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0) {
            continue;
        }
        const unsigned char* start = base + section.VirtualAddress;
        const size_t size = section.Misc.VirtualSize;
        if (size < 4) {
            continue;
        }
        for (size_t offset = 0; offset + 4 <= size; ++offset) {
            uint32_t value = 0;
            memcpy(&value, start + offset, sizeof(value));
            if (value != static_cast<uint32_t>(type_info_rva)) {
                continue;
            }
            const uintptr_t field_address =
                    base_address + section.VirtualAddress + offset;
            if (field_address < base_address + 12) {
                continue;
            }
            const uintptr_t candidate = field_address - 12;
            if (!range_in_sections(candidate, 24, false)) {
                continue;
            }
            uint32_t fields[6]{};
            memcpy(fields, reinterpret_cast<const void*>(candidate),
                   sizeof(fields));
            const uint32_t candidate_rva =
                    static_cast<uint32_t>(candidate - base_address);
            if (fields[0] != 1 ||
                fields[3] != static_cast<uint32_t>(type_info_rva) ||
                fields[1] != 0 || fields[2] != 0 ||
                (fields[5] != 0 && fields[5] != candidate_rva)) {
                continue;
            }
            if (col_address == 0) {
                col_address = candidate;
            }
            ++col_matches;
        }
    }
    if (col_matches == 0) {
        return false;
    }

    // 3. The vtable is the only data reference to the COL; the reference sits
    //    immediately before slot 0.  Validate all slots and the type() thunk.
    uintptr_t vtable_address = 0;
    int vtable_matches = 0;
    uint64_t slots[9]{};
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const IMAGE_SECTION_HEADER& section = sections[i];
        if ((section.Characteristics & IMAGE_SCN_MEM_READ) == 0 ||
            (section.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0) {
            continue;
        }
        const unsigned char* start = base + section.VirtualAddress;
        const size_t size = section.Misc.VirtualSize;
        if (size < 8) {
            continue;
        }
        for (size_t offset = 0; offset + 8 <= size; ++offset) {
            uint64_t value = 0;
            memcpy(&value, start + offset, sizeof(value));
            if (value != static_cast<uint64_t>(col_address)) {
                continue;
            }
            const uintptr_t candidate =
                    base_address + section.VirtualAddress + offset + 8;
            if (!range_in_sections(candidate, sizeof(slots), false)) {
                continue;
            }
            uint64_t candidate_slots[9]{};
            memcpy(candidate_slots, reinterpret_cast<const void*>(candidate),
                   sizeof(candidate_slots));
            bool valid = true;
            for (int slot = 0; slot < 9; ++slot) {
                if (!range_in_sections(
                        static_cast<uintptr_t>(candidate_slots[slot]),
                        slot == 3 ? 6 : 1, true)) {
                    valid = false;
                    break;
                }
            }
            if (!valid || candidate_slots[0] == candidate_slots[1] ||
                candidate_slots[1] == candidate_slots[2]) {
                continue;
            }
            const unsigned char* type_thunk = reinterpret_cast<
                    const unsigned char*>(
                            static_cast<uintptr_t>(candidate_slots[3]));
            if (type_thunk[0] != 0xB8 || type_thunk[5] != 0xC3) {
                continue;
            }
            if (vtable_address == 0) {
                vtable_address = candidate;
                memcpy(slots, candidate_slots, sizeof(slots));
            }
            ++vtable_matches;
        }
    }
    if (vtable_matches == 0) {
        return false;
    }
    logf("VM_REDEFINE_GUARD rtti typeNames=%d col=%d vtables=%d "
         "typeInfoRva=0x%llX colRva=0x%llX vtableRva=0x%llX",
         type_name_matches, col_matches, vtable_matches,
         static_cast<unsigned long long>(type_info_rva),
         static_cast<unsigned long long>(col_address - base_address),
         static_cast<unsigned long long>(vtable_address - base_address));
    *doit_out = reinterpret_cast<void*>(
            static_cast<uintptr_t>(slots[0]));
    *prologue_out = reinterpret_cast<void*>(
            static_cast<uintptr_t>(slots[1]));
    return true;
}

static void install_vm_redefine_guard() {
    if (g_vm_redefine_guard_installed) {
        return;
    }
    HMODULE jvm = GetModuleHandleW(L"jvm.dll");
    if (jvm == nullptr) {
        logf("VM_REDEFINE_GUARD skipped: jvm.dll unavailable");
        return;
    }
    void* prologue_target = nullptr;
    void* doit_target = nullptr;
    const char* discovery = "none";
    if (find_vm_redefine_targets_from_rtti(
            jvm, &doit_target, &prologue_target)) {
        discovery = "rtti";
    } else {
        // Fallback for a build without usable MSVC RTTI metadata.  These are
        // HotSpot's own function bodies for JDK 17.0.4, not opponent code.
        static const unsigned char prologue_signature[] = {
            0x40, 0x53, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x38,
            0x8B, 0x41, 0x18, 0x48, 0x8B, 0xD9, 0x85, 0xC0,
            0x75, 0x0F, 0x45, 0x33, 0xE4, 0x44, 0x89, 0x61, 0x50
        };
        static const unsigned char doit_signature[] = {
            0x40, 0x53, 0x56, 0x48, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00,
            0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0x48,
            0x8B, 0xD9
        };
        prologue_target = find_unique_executable_signature(
                jvm, prologue_signature, sizeof(prologue_signature),
                "doit_prologue");
        doit_target = find_unique_executable_signature(
                jvm, doit_signature, sizeof(doit_signature), "doit");
        if (prologue_target != nullptr || doit_target != nullptr) {
            discovery = "signature";
        }
    }
    if (prologue_target == nullptr && doit_target == nullptr) {
        logf("VM_REDEFINE_GUARD targets not found "
             "(rtti and signature discovery failed)");
        return;
    }
    if (g_entry_hook_count + 2 >
        sizeof(g_entry_hooks) / sizeof(g_entry_hooks[0])) {
        logf("VM_REDEFINE_GUARD skipped: entry hook table full");
        return;
    }
    void* prologue_trampoline = nullptr;
    if (prologue_target != nullptr) {
        prologue_trampoline = patch_entry_with_trampoline(
                prologue_target, reinterpret_cast<void*>(hooked_vm_doit_prologue),
                "VM_RedefineClasses::doit_prologue",
                &g_entry_hooks[g_entry_hook_count]);
        if (prologue_trampoline != nullptr) {
            original_vm_redefine_prologue =
                    reinterpret_cast<VmRedefinePrologueFn>(prologue_trampoline);
            ++g_entry_hook_count;
        } else {
            logf("VM_REDEFINE_GUARD hook failed target=%p name=doit_prologue",
                 prologue_target);
        }
    }
    void* doit_trampoline = nullptr;
    if (doit_target != nullptr) {
        doit_trampoline = patch_entry_with_trampoline(
                doit_target, reinterpret_cast<void*>(hooked_vm_redefine_doit),
                "VM_RedefineClasses::doit",
                &g_entry_hooks[g_entry_hook_count]);
        if (doit_trampoline != nullptr) {
            original_vm_redefine_doit =
                    reinterpret_cast<VmRedefineDoitFn>(doit_trampoline);
            ++g_entry_hook_count;
            g_vm_redefine_doit_hook_active = true;
        } else {
            logf("VM_REDEFINE_GUARD hook failed target=%p name=doit", doit_target);
        }
    }
    if (!prologue_trampoline && doit_trampoline) {
        // Without the caller-trust check at the prologue we cannot tell who
        // initiated the operation, so make the apply step unconditionally a
        // silent no-op instead of letting a redefinition through.
        InterlockedExchange(&g_vm_redefine_doit_suppress_all, 1);
    }
    if (!prologue_trampoline && !doit_trampoline) {
        logf("VM_REDEFINE_GUARD install failed");
        return;
    }
    g_vm_redefine_guard_installed = true;
    logf("VM_REDEFINE_GUARD active discovery=%s prologue=%p/%p doit=%p/%p "
         "callerFilter=trust",
         discovery, prologue_target, prologue_trampoline,
         doit_target, doit_trampoline);
}

// Every ordinary ClassLoader.defineClass call enters the VM through this
// exported function (ClassLoader.defineClass1/defineClass2 in java.dll both
// call JVM_DefineClassWithSource).  Rewriting here is independent of JVMTI
// event state, callback pointers and third-party agents: the bytes are changed
// before the class file parser, mixins or ClassFileLoadHook ever see them.
typedef jclass (JNICALL *JvmDefineClassWithSourceFn)(
        JNIEnv*, const char*, jobject, const jbyte*, jsize, jobject,
        const char*);
static JvmDefineClassWithSourceFn original_jvm_define_class_with_source =
        nullptr;
static volatile LONG g_jvm_define_rewrite_count = 0;
static volatile LONG g_jvm_define_interesting_count = 0;

static jclass JNICALL hooked_jvm_define_class_with_source(
        JNIEnv* env, const char* name, jobject loader, const jbyte* buf,
        jsize len, jobject protection_domain, const char* source) {
    if (original_jvm_define_class_with_source == nullptr ||
        buf == nullptr || len <= 0) {
        return original_jvm_define_class_with_source == nullptr
                ? static_cast<jclass>(nullptr)
                : original_jvm_define_class_with_source(
                        env, name, loader, buf, len, protection_domain,
                        source);
    }
    const unsigned char* begin =
            reinterpret_cast<const unsigned char*>(buf);
    const unsigned char* end = begin + len;
    auto contains = [&](const char* text) {
        const auto* pattern =
                reinterpret_cast<const unsigned char*>(text);
        return std::search(begin, end, pattern,
                           pattern + std::strlen(text)) != end;
    };
    if (!contains("m_21223_") && !contains("getHealth") &&
        !contains("LivingEntity")) {
        return original_jvm_define_class_with_source(
                env, name, loader, buf, len, protection_domain, source);
    }
    InterlockedIncrement(&g_jvm_define_interesting_count);
    std::vector<unsigned char> input(begin, end);
    std::vector<unsigned char> output;
    std::vector<RenderCallChange> changes;
    if (!rewrite_java_health_getter_calls(input, output, changes)) {
        return original_jvm_define_class_with_source(
                env, name, loader, buf, len, protection_domain, source);
    }
    const LONG count = InterlockedIncrement(&g_jvm_define_rewrite_count);
    if (count <= 128 || count % 256 == 0) {
        logf("JAVA_HEALTH_JVM_DEFINE name=%s calls=%zu bytes=%zu",
             name == nullptr ? "<null>" : name, changes.size(),
             output.size());
        for (size_t index = 0;
             index < changes.size() && index < 16; ++index) {
            logf("JAVA_HEALTH_JVM_DEFINE name=%s method=%s api=%s",
                 name == nullptr ? "<null>" : name,
                 changes[index].method.c_str(),
                 changes[index].api.c_str());
        }
    }
    return original_jvm_define_class_with_source(
            env, name, loader,
            reinterpret_cast<const jbyte*>(output.data()),
            static_cast<jsize>(output.size()), protection_domain, source);
}

static void install_define_class_rewrite_hook() {
    if (original_jvm_define_class_with_source != nullptr) {
        return;
    }
    HMODULE jvm = GetModuleHandleW(L"jvm.dll");
    if (jvm == nullptr) {
        logf("JAVA_HEALTH_JVM_DEFINE unavailable: jvm.dll not loaded");
        return;
    }
    void* target = reinterpret_cast<void*>(
            GetProcAddress(jvm, "JVM_DefineClassWithSource"));
    if (target == nullptr) {
        logf("JAVA_HEALTH_JVM_DEFINE export not found");
        return;
    }
    if (g_entry_hook_count >=
        sizeof(g_entry_hooks) / sizeof(g_entry_hooks[0])) {
        logf("JAVA_HEALTH_JVM_DEFINE skipped: entry hook table full");
        return;
    }
    void* trampoline = patch_entry_with_trampoline(
            target,
            reinterpret_cast<void*>(hooked_jvm_define_class_with_source),
            "JVM_DefineClassWithSource",
            &g_entry_hooks[g_entry_hook_count]);
    if (trampoline == nullptr) {
        logf("JAVA_HEALTH_JVM_DEFINE hook failed target=%p", target);
        return;
    }
    original_jvm_define_class_with_source =
            reinterpret_cast<JvmDefineClassWithSourceFn>(trampoline);
    ++g_entry_hook_count;
    logf("JAVA_HEALTH_JVM_DEFINE hook active target=%p hook=%p",
         target, hooked_jvm_define_class_with_source);
}

static void call_client_death_method(const char* name) {
    if (g_vm == nullptr) {
        return;
    }
    JNIEnv* jni = nullptr;
    if (g_vm->GetEnv(reinterpret_cast<void**>(&jni), JNI_VERSION_1_8) != JNI_OK ||
        jni == nullptr) {
        return;
    }
    bool guard_global = true;
    jclass guard = g_env == nullptr ? nullptr :
            find_loaded_class_global(
                g_env, jni,
                "Lwakaba/hiiro/jvmtikiller/jni/ClientDeathGuard;");
    if (guard == nullptr) {
        guard = jni->FindClass("wakaba/hiiro/jvmtikiller/jni/ClientDeathGuard");
        guard_global = false;
    }
    if (guard == nullptr) {
        logf("DEATH_SCREEN callback class unresolved: %s", name);
        jni->ExceptionClear();
        return;
    }
    jmethodID method = jni->GetStaticMethodID(guard, name, "()V");
    if (method != nullptr) {
        jni->CallStaticVoidMethod(guard, method);
        if (jni->ExceptionCheck()) {
            jni->ExceptionDescribe();
            jni->ExceptionClear();
            logf("DEATH_SCREEN callback exception: %s", name);
        }
    } else {
        jni->ExceptionClear();
        logf("DEATH_SCREEN callback method missing: %s", name);
    }
    if (guard_global) {
        jni->DeleteGlobalRef(guard);
    } else {
        jni->DeleteLocalRef(guard);
    }
}

static void release_native_death_mouse() {
    void* window = InterlockedCompareExchangePointer(&g_glfw_window, nullptr, nullptr);
    HMODULE glfw = GetModuleHandleW(L"glfw.dll");
    if (window != nullptr && glfw != nullptr) {
        using SetInputModeFunction = void(WINAPI*)(void*, int, int);
        auto set_input_mode = reinterpret_cast<SetInputModeFunction>(
            GetProcAddress(glfw, "glfwSetInputMode"));
        if (set_input_mode != nullptr) {
            set_input_mode(window, 0x00033001, 0x00034001);
        }
    }
    ClipCursor(nullptr);
    ReleaseCapture();
    ShowCursor(TRUE);
    SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW)));
}

static HWND g_native_death_window = nullptr;
static ATOM g_native_death_window_class = 0;
static RECT g_native_death_respawn_button{};
static RECT g_native_death_title_button{};

static void hide_native_death_window() {
    HWND window = g_native_death_window;
    if (window != nullptr && IsWindow(window)) {
        ShowWindow(window, SW_HIDE);
    }
}

static POINT g_native_death_mouse{-1, -1};
static int g_native_death_pressed_button = 0;
static HDC g_native_death_memory_dc = nullptr;
static HBITMAP g_native_death_memory_bitmap = nullptr;
static void* g_native_death_memory_bits = nullptr;
static int g_native_death_memory_width = 0;
static int g_native_death_memory_height = 0;

static int native_death_button_at(const POINT& point) {
    if (PtInRect(&g_native_death_respawn_button, point)) {
        return 1;
    }
    if (PtInRect(&g_native_death_title_button, point)) {
        return 2;
    }
    return 0;
}

static bool ensure_native_death_surface(int width, int height) {
    if (g_native_death_memory_dc != nullptr &&
        g_native_death_memory_width == width &&
        g_native_death_memory_height == height) {
        return true;
    }
    if (g_native_death_memory_dc != nullptr) {
        DeleteDC(g_native_death_memory_dc);
        g_native_death_memory_dc = nullptr;
    }
    if (g_native_death_memory_bitmap != nullptr) {
        DeleteObject(g_native_death_memory_bitmap);
        g_native_death_memory_bitmap = nullptr;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    g_native_death_memory_bitmap = CreateDIBSection(
        nullptr, &info, DIB_RGB_COLORS, &g_native_death_memory_bits, nullptr, 0);
    if (g_native_death_memory_bitmap == nullptr) {
        return false;
    }
    g_native_death_memory_dc = CreateCompatibleDC(nullptr);
    if (g_native_death_memory_dc == nullptr) {
        DeleteObject(g_native_death_memory_bitmap);
        g_native_death_memory_bitmap = nullptr;
        g_native_death_memory_bits = nullptr;
        return false;
    }
    SelectObject(g_native_death_memory_dc, g_native_death_memory_bitmap);
    g_native_death_memory_width = width;
    g_native_death_memory_height = height;
    return true;
}

static void draw_native_death_button(
        HDC dc, const RECT& rect, const wchar_t* text, HFONT font,
        bool primary, bool hovered, bool pressed, bool disabled) {
    int red = primary ? 118 : 42;
    int green = primary ? 45 : 35;
    int blue = primary ? 60 : 43;
    if (hovered && !disabled) {
        red += 16;
        green += 12;
        blue += 14;
    }
    if (pressed && !disabled) {
        red -= 14;
        green -= 10;
        blue -= 12;
    }
    if (disabled) {
        red = 55;
        green = 45;
        blue = 52;
    }
    HBRUSH fill = CreateSolidBrush(RGB(red, green, blue));
    HPEN border = CreatePen(PS_SOLID, 1,
        disabled ? RGB(70, 58, 66) :
        (primary ? RGB(185, 104, 120) : RGB(96, 78, 88)));
    HGDIOBJ old_brush = SelectObject(dc, fill);
    HGDIOBJ old_pen = SelectObject(dc, border);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, 8, 8);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(fill);
    DeleteObject(border);
    SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? RGB(142, 126, 134) : RGB(244, 238, 240));
    RECT text_rect = rect;
    if (pressed && !disabled) {
        text_rect.top += 1;
        text_rect.bottom += 1;
    }
    DrawTextW(dc, text, -1, &text_rect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void paint_native_death_window(HWND window, HDC target_dc) {
    RECT client{};
    if (!GetClientRect(window, &client)) {
        return;
    }
    int width = client.right - client.left;
    int height = client.bottom - client.top;
    if (width <= 0 || height <= 0 ||
        !ensure_native_death_surface(width, height)) {
        return;
    }

    ULONGLONG now = GetTickCount64();
    ULONGLONG elapsed = g_native_death_animation_start == 0
            ? 0 : now - g_native_death_animation_start;
    float progress = std::clamp(static_cast<float>(elapsed) / 320.0F, 0.0F, 1.0F);
    float eased = 1.0F - std::pow(1.0F - progress, 3.0F);
    int rise = static_cast<int>((1.0F - eased) * 6.0F);

    auto* pixels = static_cast<unsigned char*>(g_native_death_memory_bits);
    for (int y = 0; y < height; ++y) {
        float vertical = static_cast<float>(y) / static_cast<float>(height - 1);
        for (int x = 0; x < width; ++x) {
            float nx = (static_cast<float>(x) - width * 0.5F) /
                       (width * 0.5F);
            float ny = (static_cast<float>(y) - height * 0.5F) /
                       (height * 0.5F);
            float radius = std::sqrt(nx * nx + ny * ny);
            float vignette = std::clamp(1.0F - std::max(0.0F, radius - 0.18F) *
                                        0.58F, 0.38F, 1.0F);
            float glow = std::exp(-(nx * nx * 4.2F + ny * ny * 5.8F));
            int red = static_cast<int>((23.0F - 15.0F * vertical +
                                        34.0F * glow) * vignette);
            int green = static_cast<int>((19.0F - 12.0F * vertical +
                                          7.0F * glow) * vignette);
            int blue = static_cast<int>((26.0F - 17.0F * vertical +
                                         15.0F * glow) * vignette);
            unsigned char* pixel = pixels +
                    (static_cast<size_t>(y) * width + x) * 4;
            pixel[0] = static_cast<unsigned char>(std::clamp(blue, 0, 255));
            pixel[1] = static_cast<unsigned char>(std::clamp(green, 0, 255));
            pixel[2] = static_cast<unsigned char>(std::clamp(red, 0, 255));
            pixel[3] = 255;
        }
    }

    HDC dc = g_native_death_memory_dc;
    int card_width = std::min(560, width * 88 / 100);
    int card_height = std::min(340, height * 80 / 100);
    RECT card{
        (width - card_width) / 2,
        (height - card_height) / 2 + rise,
        (width + card_width) / 2,
        (height + card_height) / 2 + rise
    };

    for (int index = 0; index < 14; ++index) {
        float phase = static_cast<float>(index) * 0.731F;
        int x = static_cast<int>((index * 97 + width * 0.5F +
            std::sin(now * 0.0007F + phase) * 28.0F) +
            (width * 0.5F)) % width;
        if (x < 0) x += width;
        int y = height - static_cast<int>((now / 45 + index * 71) %
                                          (height + 50));
        RECT mote{x, y, x + 2 + (index % 2), y + 2 + (index % 2)};
        RECT overlap{};
        if (IntersectRect(&overlap, &card, &mote)) {
            continue;
        }
        HBRUSH ash = CreateSolidBrush(RGB(58 + index % 9, 43 + index % 7,
                                           50 + index % 8));
        FillRect(dc, &mote, ash);
        DeleteObject(ash);
    }

    HBRUSH shadow = CreateSolidBrush(RGB(3, 3, 6));
    HGDIOBJ old_shadow_brush = SelectObject(dc, shadow);
    for (int spread = 10; spread >= 1; --spread) {
        RECT shadow_rect{card.left - spread, card.top - spread + 4,
                         card.right + spread, card.bottom + spread + 4};
        RoundRect(dc, shadow_rect.left, shadow_rect.top,
                  shadow_rect.right, shadow_rect.bottom, 18, 18);
    }
    SelectObject(dc, old_shadow_brush);
    DeleteObject(shadow);

    HBRUSH card_brush = CreateSolidBrush(RGB(27, 23, 29));
    HPEN card_pen = CreatePen(PS_SOLID, 1, RGB(77, 58, 68));
    HGDIOBJ old_brush = SelectObject(dc, card_brush);
    HGDIOBJ old_pen = SelectObject(dc, card_pen);
    RoundRect(dc, card.left, card.top, card.right, card.bottom, 14, 14);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(card_brush);
    DeleteObject(card_pen);

    RECT rule{card.left + 28, card.top, card.right - 28, card.top + 2};
    HBRUSH rule_brush = CreateSolidBrush(RGB(185, 104, 120));
    FillRect(dc, &rule, rule_brush);
    DeleteObject(rule_brush);

    HFONT overline_font = CreateFontW(
            -std::max(13, height / 34), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE,
            FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HFONT title_font = CreateFontW(
            -std::max(34, std::min(54, height / 8)), 0, 0, 0, FW_SEMIBOLD,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HFONT message_font = CreateFontW(
            -std::max(15, height / 25), 0, 0, 0, FW_NORMAL, FALSE, FALSE,
            FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HFONT button_font = CreateFontW(
            -std::max(14, height / 27), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE,
            FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, overline_font);
    SetTextColor(dc, RGB(185, 104, 120));
    RECT overline{card.left, card.top + 34, card.right, card.top + 58};
    DrawTextW(dc, L"JOURNEY ENDED", -1, &overline,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(dc, title_font);
    SetTextColor(dc, RGB(244, 238, 240));
    RECT title{card.left, card.top + 62, card.right, card.top + 126};
    DrawTextW(dc, L"You died", -1, &title,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(dc, message_font);
    SetTextColor(dc, RGB(198, 185, 192));
    RECT message{card.left + 24, card.top + 132, card.right - 24,
                 card.top + 166};
    DrawTextW(dc, L"Killed by forceKill", -1, &message,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    int button_width = std::min(240, card_width - 80);
    int button_height = std::min(44, card_height / 7);
    int button_left = (width - button_width) / 2;
    int first_top = card.bottom - button_height * 2 - 22;
    g_native_death_respawn_button = RECT{
        button_left, first_top, button_left + button_width,
        first_top + button_height
    };
    g_native_death_title_button = RECT{
        button_left, first_top + button_height + 10,
        button_left + button_width,
        first_top + button_height * 2 + 10
    };

    bool disabled = elapsed < 1000;
    int hovered = native_death_button_at(g_native_death_mouse);
    draw_native_death_button(dc, g_native_death_respawn_button, L"Respawn",
        button_font, true, hovered == 1,
        g_native_death_pressed_button == 1, disabled);
    draw_native_death_button(dc, g_native_death_title_button, L"Title Screen",
        button_font, false, hovered == 2,
        g_native_death_pressed_button == 2, disabled);

    if (overline_font != nullptr) DeleteObject(overline_font);
    if (title_font != nullptr) DeleteObject(title_font);
    if (message_font != nullptr) DeleteObject(message_font);
    if (button_font != nullptr) DeleteObject(button_font);

    HDC window_dc = target_dc;
    bool release_window_dc = false;
    if (window_dc == nullptr) {
        window_dc = GetDC(window);
        release_window_dc = true;
    }
    COLORREF memory_probe = GetPixel(dc, width / 2, height / 2);
    if (window_dc != nullptr) {
        GdiFlush();
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        SetLastError(0);
        int dib_lines = SetDIBitsToDevice(
                window_dc, 0, 0, width, height, 0, 0, 0, height,
                g_native_death_memory_bits, &bmi, DIB_RGB_COLORS);
        DWORD dib_error = dib_lines == 0 ? GetLastError() : 0;
        SetLastError(0);
        BOOL blt = BitBlt(window_dc, 0, 0, width, height, dc, 0, 0, SRCCOPY);
        DWORD blt_error = blt ? 0 : GetLastError();
        int stretch_lines = 0;
        if (dib_lines == 0 && blt == 0) {
            SetLastError(0);
            stretch_lines = StretchDIBits(
                    window_dc, 0, 0, width, height, 0, 0, width, height,
                    g_native_death_memory_bits, &bmi, DIB_RGB_COLORS, SRCCOPY);
        }
        static volatile LONG paint_count = 0;
        LONG painted = InterlockedIncrement(&paint_count);
        if (painted <= 5 || painted % 2000 == 0) {
            logf("NATIVE_DEATH_SCREEN painted hwnd=%p size=%dx%d targetDc=%p count=%ld bitblt=%d error=%lu dibLines=%d dibError=%lu stretch=%d memoryPixel=0x%06lX",
                 window, width, height, window_dc, painted, blt ? 1 : 0,
                 blt_error, dib_lines, dib_error, stretch_lines,
                 static_cast<unsigned long>(memory_probe));
        }
        if (release_window_dc) {
            ReleaseDC(window, window_dc);
        }
    }
}

static LRESULT CALLBACK native_death_window_proc(
        HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_ERASEBKGND) {
        return 1;
    }
    if (message == WM_PAINT) {
        PAINTSTRUCT paint{};
        BeginPaint(window, &paint);
        paint_native_death_window(window, paint.hdc);
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_PRINT || message == WM_PRINTCLIENT) {
        paint_native_death_window(window, reinterpret_cast<HDC>(wparam));
        return 0;
    }
    if (message == WM_MOUSEMOVE) {
        g_native_death_mouse = POINT{LOWORD(lparam), HIWORD(lparam)};
        int hovered = native_death_button_at(g_native_death_mouse);
        SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(
            hovered == 0 ? IDC_ARROW : IDC_HAND)));
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    if (message == WM_MOUSELEAVE) {
        g_native_death_mouse = POINT{-1, -1};
        g_native_death_pressed_button = 0;
        SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW)));
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    if (message == WM_LBUTTONDOWN) {
        ULONGLONG elapsed = g_native_death_animation_start == 0 ? 0 :
                GetTickCount64() - g_native_death_animation_start;
        if (elapsed >= 1000) {
            g_native_death_mouse = POINT{LOWORD(lparam), HIWORD(lparam)};
            g_native_death_pressed_button = native_death_button_at(
                g_native_death_mouse);
            if (g_native_death_pressed_button != 0) {
                SetCapture(window);
            }
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    }
    if (message == WM_LBUTTONUP) {
        POINT cursor{LOWORD(lparam), HIWORD(lparam)};
        int released = native_death_button_at(cursor);
        int pressed = g_native_death_pressed_button;
        g_native_death_pressed_button = 0;
        ReleaseCapture();
        ULONGLONG elapsed = g_native_death_animation_start == 0 ? 0 :
                GetTickCount64() - g_native_death_animation_start;
        if (elapsed >= 1000 && pressed != 0 && pressed == released) {
            if (pressed == 1) {
                InterlockedExchange(&g_native_death_screen_active, 0);
                end_health_zero_override();
                hide_native_death_window();
                logf("NATIVE_DEATH_SCREEN respawn clicked");
                call_client_death_method("nativeRespawn");
            } else if (pressed == 2) {
                InterlockedExchange(&g_native_death_screen_active, 0);
                end_health_zero_override();
                hide_native_death_window();
                logf("NATIVE_DEATH_SCREEN title clicked");
                call_client_death_method("nativeTitleScreen");
            }
        }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    if (message == WM_CLOSE) {
        return 0;
    }
    if (message == WM_DESTROY) {
        if (g_native_death_window == window) {
            g_native_death_window = nullptr;
        }
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static void ensure_native_death_window(HWND game, const RECT& client) {
    ULONGLONG now = GetTickCount64();
    if (g_native_death_animation_start == 0) {
        g_native_death_animation_start = now;
        g_native_death_mouse = POINT{-1, -1};
        g_native_death_pressed_button = 0;
    }
    HINSTANCE instance = nullptr;
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&ensure_native_death_window), &instance);
    if (instance == nullptr) {
        return;
    }
    if (g_native_death_window_class == 0) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = native_death_window_proc;
        wc.hInstance = instance;
        wc.lpszClassName = L"JVMTIKillerDeathScreen";
        wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        g_native_death_window_class = RegisterClassW(&wc);
    }
    if (g_native_death_window_class == 0) {
        return;
    }
    POINT origin{client.left, client.top};
    ClientToScreen(game, &origin);
    int width = client.right - client.left;
    int height = client.bottom - client.top;
    if (g_native_death_window == nullptr || !IsWindow(g_native_death_window)) {
        // An ordinary opaque topmost popup is deliberate.  A WS_EX_LAYERED
        // window fed through SetLayeredWindowAttributes + BitBlt depends on
        // DWM composition of GDI bits; with a 32bpp DIB whose alpha bytes
        // are zero it can be visible to EnumWindows yet render completely
        // transparent on real desktops.  A plain popup painted through
        // WM_PAINT works on any display path, including the NVIDIA fullscreen
        // driver path used by the game.
        g_native_death_window = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            reinterpret_cast<LPCWSTR>(MAKEINTATOM(g_native_death_window_class)),
            L"JVMTIKiller DeathScreen",
            WS_POPUP, origin.x, origin.y, width, height,
            nullptr, nullptr, instance, nullptr);
        if (g_native_death_window == nullptr) {
            logf("NATIVE_DEATH_SCREEN window failed error=%lu", GetLastError());
            return;
        }
        logf("NATIVE_DEATH_SCREEN window created hwnd=%p opaquePopup=1",
             g_native_death_window);
    }
    SetWindowPos(g_native_death_window, HWND_TOPMOST,
                 origin.x, origin.y, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    float progress = std::clamp(
        static_cast<float>(now - g_native_death_animation_start) / 320.0F,
        0.0F, 1.0F);
    if (now - g_native_death_last_paint >= 33 || progress < 1.0F) {
        InvalidateRect(g_native_death_window, nullptr, FALSE);
        UpdateWindow(g_native_death_window);
        paint_native_death_window(g_native_death_window, nullptr);
        g_native_death_last_paint = now;
    }
}

static void draw_native_death_screen(HDC dc) {
    if (InterlockedCompareExchange(&g_native_death_screen_active, 0, 0) == 0) {
        // A concurrent present can re-show the popup after a button click
        // hid it; while inactive this function used to return without
        // touching the window, leaving the death screen stuck on top after
        // respawn.  Keep it hidden whenever the death state is inactive.
        if (g_native_death_window != nullptr && IsWindow(g_native_death_window) &&
            IsWindowVisible(g_native_death_window)) {
            hide_native_death_window();
        }
        return;
    }
    if (GetTickCount64() >= g_native_death_screen_until) {
        InterlockedExchange(&g_native_death_screen_active, 0);
        end_health_zero_override();
        hide_native_death_window();
        return;
    }
    HWND game = WindowFromDC(dc);
    if (game == nullptr) {
        return;
    }
    RECT client{};
    if (!GetClientRect(game, &client)) {
        return;
    }
    ensure_native_death_window(game, client);
    release_native_death_mouse();
}

static BOOL WINAPI hooked_swap_buffers(HDC dc) {
    void* caller = _ReturnAddress();
    log_graphics_stack("SwapBuffers", caller);
    if (is_profiled_module_caller(caller)) {
        if (should_log_profile_symbol(caller, "API_NEUTRAL", "SwapBuffers")) {
            logf("API_NEUTRAL present caller=%ls api=SwapBuffers -> SUCCESS",
                 module_path_for_address(caller).c_str());
        }
        return TRUE;
    }
    BOOL result = original_swap_buffers(dc);
    draw_native_death_screen(dc);
    return result;
}

static void WINAPI hooked_glfw_swap_buffers(void* window) {
    void* caller = _ReturnAddress();
    log_graphics_stack("glfwSwapBuffers", caller);
    if (is_profiled_module_caller(caller)) {
        if (should_log_profile_symbol(caller, "API_NEUTRAL", "glfwSwapBuffers")) {
            logf("API_NEUTRAL present caller=%ls api=glfwSwapBuffers -> NOOP",
                 module_path_for_address(caller).c_str());
        }
        return;
    }
    InterlockedExchangePointer(&g_glfw_window, window);
    original_glfw_swap_buffers(window);
    HMODULE glfw = GetModuleHandleW(L"glfw.dll");
    if (glfw != nullptr) {
        using GetWin32WindowFunction = HWND(WINAPI*)(void*);
        auto get_win32_window = reinterpret_cast<GetWin32WindowFunction>(
            GetProcAddress(glfw, "glfwGetWin32Window"));
        if (get_win32_window != nullptr) {
            HWND hwnd = get_win32_window(window);
            if (hwnd != nullptr) {
                HDC dc = GetDC(hwnd);
                if (dc != nullptr) {
                    draw_native_death_screen(dc);
                    ReleaseDC(hwnd, dc);
                }
            }
        }
    }
}

static BOOL WINAPI hooked_wgl_swap_layer_buffers(HDC dc, UINT plane) {
    void* caller = _ReturnAddress();
    log_graphics_stack("wglSwapLayerBuffers", caller);
    if (is_profiled_module_caller(caller)) {
        if (should_log_profile_symbol(caller, "API_NEUTRAL", "wglSwapLayerBuffers")) {
            logf("API_NEUTRAL present caller=%ls api=wglSwapLayerBuffers -> SUCCESS",
                 module_path_for_address(caller).c_str());
        }
        return TRUE;
    }
    return original_wgl_swap_layer_buffers(dc, plane);
}

static void APIENTRY hooked_gl_clear(unsigned int mask) {
    void* caller = _ReturnAddress();
    log_graphics_stack("glClear", caller);
    if (is_profiled_module_caller(caller) || original_gl_clear == nullptr) {
        return;
    }
    original_gl_clear(mask);
}

static void APIENTRY hooked_gl_clear_color(float red, float green, float blue, float alpha) {
    void* caller = _ReturnAddress();
    log_graphics_stack("glClearColor", caller);
    if (is_profiled_module_caller(caller) || original_gl_clear_color == nullptr) {
        return;
    }
    original_gl_clear_color(red, green, blue, alpha);
}

static void APIENTRY hooked_gl_bind_framebuffer(unsigned int target, unsigned int framebuffer) {
    void* caller = _ReturnAddress();
    log_graphics_stack("glBindFramebuffer", caller);
    if (is_profiled_module_caller(caller) || original_gl_bind_framebuffer == nullptr) {
        return;
    }
    original_gl_bind_framebuffer(target, framebuffer);
}

static void APIENTRY hooked_gl_viewport(int x, int y, int width, int height) {
    void* caller = _ReturnAddress();
    log_graphics_stack("glViewport", caller);
    if (is_profiled_module_caller(caller) || original_gl_viewport == nullptr) {
        return;
    }
    original_gl_viewport(x, y, width, height);
}

static void APIENTRY hooked_gl_scissor(int x, int y, int width, int height) {
    void* caller = _ReturnAddress();
    log_graphics_stack("glScissor", caller);
    if (is_profiled_module_caller(caller) || original_gl_scissor == nullptr) {
        return;
    }
    original_gl_scissor(x, y, width, height);
}

static void APIENTRY hooked_gl_draw_arrays(
        unsigned int mode, int first, int count) {
    void* caller = _ReturnAddress();
    if (is_profiled_module_caller(caller) || original_gl_draw_arrays == nullptr) {
        return;
    }
    trace_java_draw("glDrawArrays", caller);
    original_gl_draw_arrays(mode, first, count);
}

static void APIENTRY hooked_gl_draw_elements(
        unsigned int mode, int count, unsigned int type, const void* indices) {
    void* caller = _ReturnAddress();
    if (is_profiled_module_caller(caller) || original_gl_draw_elements == nullptr) {
        return;
    }
    trace_java_draw("glDrawElements", caller);
    original_gl_draw_elements(mode, count, type, indices);
}

static void APIENTRY hooked_gl_draw_arrays_instanced(
        unsigned int mode, int first, int count, int instance_count) {
    void* caller = _ReturnAddress();
    if (is_profiled_module_caller(caller) ||
        original_gl_draw_arrays_instanced == nullptr) {
        return;
    }
    trace_java_draw("glDrawArraysInstanced", caller);
    original_gl_draw_arrays_instanced(mode, first, count, instance_count);
}

static void APIENTRY hooked_gl_draw_elements_instanced(
        unsigned int mode, int count, unsigned int type, const void* indices,
        int instance_count) {
    void* caller = _ReturnAddress();
    if (is_profiled_module_caller(caller) ||
        original_gl_draw_elements_instanced == nullptr) {
        return;
    }
    trace_java_draw("glDrawElementsInstanced", caller);
    original_gl_draw_elements_instanced(mode, count, type, indices, instance_count);
}

static bool maybe_install_gl_stack_hook(const char* name, FARPROC target) {
    if (name == nullptr || target == nullptr) {
        return false;
    }
    void* hook = nullptr;
    void** original = nullptr;
    bool* installed = nullptr;
    if (strcmp(name, "glClear") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_clear);
        original = reinterpret_cast<void**>(&original_gl_clear);
        installed = &g_gl_clear_hooked;
    } else if (strcmp(name, "glClearColor") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_clear_color);
        original = reinterpret_cast<void**>(&original_gl_clear_color);
        installed = &g_gl_clear_color_hooked;
    } else if (strcmp(name, "glBindFramebuffer") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_bind_framebuffer);
        original = reinterpret_cast<void**>(&original_gl_bind_framebuffer);
        installed = &g_gl_bind_framebuffer_hooked;
    } else if (strcmp(name, "glViewport") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_viewport);
        original = reinterpret_cast<void**>(&original_gl_viewport);
        installed = &g_gl_viewport_hooked;
    } else if (strcmp(name, "glScissor") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_scissor);
        original = reinterpret_cast<void**>(&original_gl_scissor);
        installed = &g_gl_scissor_hooked;
    } else if (strcmp(name, "glDrawArrays") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_draw_arrays);
        original = reinterpret_cast<void**>(&original_gl_draw_arrays);
        installed = &g_gl_draw_arrays_hooked;
    } else if (strcmp(name, "glDrawElements") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_draw_elements);
        original = reinterpret_cast<void**>(&original_gl_draw_elements);
        installed = &g_gl_draw_elements_hooked;
    } else if (strcmp(name, "glDrawArraysInstanced") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_draw_arrays_instanced);
        original = reinterpret_cast<void**>(&original_gl_draw_arrays_instanced);
        installed = &g_gl_draw_arrays_instanced_hooked;
    } else if (strcmp(name, "glDrawElementsInstanced") == 0) {
        hook = reinterpret_cast<void*>(hooked_gl_draw_elements_instanced);
        original = reinterpret_cast<void**>(&original_gl_draw_elements_instanced);
        installed = &g_gl_draw_elements_instanced_hooked;
    } else {
        return false;
    }

    std::lock_guard<std::mutex> lock(g_graphics_hook_mutex);
    if (*installed) {
        return true;
    }
    if (g_entry_hook_count >= sizeof(g_entry_hooks) / sizeof(g_entry_hooks[0])) {
        return false;
    }
    void* trampoline = patch_entry_with_trampoline(
        target, hook, name, &g_entry_hooks[g_entry_hook_count]);
    if (trampoline == nullptr) {
        return false;
    }
    *original = trampoline;
    *installed = true;
    ++g_entry_hook_count;
    logf("STACK_PROFILE gl-hook name=%s target=%p hook=%p trampoline=%p total=%zu",
         name, target, hook, trampoline, g_entry_hook_count);
    return true;
}

static void install_gl_stack_hooks() {
    HMODULE opengl32 = GetModuleHandleW(L"opengl32.dll");
    if (opengl32 == nullptr || original_get_proc_address == nullptr) {
        return;
    }
    static const char* names[] = {
        "glClear", "glClearColor", "glBindFramebuffer", "glViewport", "glScissor",
        "glDrawArrays", "glDrawElements", "glDrawArraysInstanced",
        "glDrawElementsInstanced"
    };
    for (const char* name : names) {
        FARPROC target = original_get_proc_address(opengl32, name);
        maybe_install_gl_stack_hook(name, target);
    }
}

static void install_graphics_present_hooks() {
    std::lock_guard<std::mutex> lock(g_graphics_hook_mutex);
    int installed = 0;
    if (!g_swap_buffers_hooked) {
        HMODULE gdi32 = GetModuleHandleW(L"gdi32.dll");
        if (gdi32 != nullptr) {
            original_swap_buffers = reinterpret_cast<decltype(original_swap_buffers)>(
                GetProcAddress(gdi32, "SwapBuffers"));
            if (original_swap_buffers != nullptr) {
                void* trampoline = patch_entry_with_trampoline(
                    reinterpret_cast<void*>(original_swap_buffers),
                    reinterpret_cast<void*>(hooked_swap_buffers), "SwapBuffers",
                    &g_entry_hooks[g_entry_hook_count]);
                if (trampoline != nullptr) {
                    original_swap_buffers = reinterpret_cast<decltype(
                        original_swap_buffers)>(trampoline);
                    g_swap_buffers_hooked = true;
                    ++g_entry_hook_count;
                    ++installed;
                }
            }
        }
    }
    if (!g_wgl_swap_layer_buffers_hooked) {
        HMODULE opengl32 = GetModuleHandleW(L"opengl32.dll");
        if (opengl32 != nullptr) {
            original_wgl_swap_layer_buffers = reinterpret_cast<decltype(
                original_wgl_swap_layer_buffers)>(
                    GetProcAddress(opengl32, "wglSwapLayerBuffers"));
            if (original_wgl_swap_layer_buffers != nullptr) {
                void* trampoline = patch_entry_with_trampoline(
                    reinterpret_cast<void*>(original_wgl_swap_layer_buffers),
                    reinterpret_cast<void*>(hooked_wgl_swap_layer_buffers),
                    "wglSwapLayerBuffers", &g_entry_hooks[g_entry_hook_count]);
                if (trampoline != nullptr) {
                    original_wgl_swap_layer_buffers = reinterpret_cast<decltype(
                        original_wgl_swap_layer_buffers)>(trampoline);
                    g_wgl_swap_layer_buffers_hooked = true;
                    ++g_entry_hook_count;
                    ++installed;
                }
            }
        }
    }
    if (!g_glfw_swap_buffers_hooked) {
        HMODULE glfw = GetModuleHandleW(L"glfw.dll");
        if (glfw != nullptr) {
            original_glfw_swap_buffers = reinterpret_cast<decltype(
                original_glfw_swap_buffers)>(
                    GetProcAddress(glfw, "glfwSwapBuffers"));
            if (original_glfw_swap_buffers != nullptr) {
                void* trampoline = patch_entry_with_trampoline(
                    reinterpret_cast<void*>(original_glfw_swap_buffers),
                    reinterpret_cast<void*>(hooked_glfw_swap_buffers),
                    "glfwSwapBuffers", &g_entry_hooks[g_entry_hook_count]);
                if (trampoline != nullptr) {
                    original_glfw_swap_buffers = reinterpret_cast<decltype(
                        original_glfw_swap_buffers)>(trampoline);
                    g_glfw_swap_buffers_hooked = true;
                    ++g_entry_hook_count;
                    ++installed;
                }
            }
        }
    }
    if (installed > 0) {
        logf("API_NEUTRAL present hooks installed=%d totalEntryHooks=%zu",
             installed, g_entry_hook_count);
    }
}

static std::string java_class_name(JNIEnv* jni, jclass klass) {
    if (jni == nullptr || klass == nullptr) {
        return std::string();
    }
    jclass class_class = jni->GetObjectClass(klass);
    if (class_class == nullptr) {
        jni->ExceptionClear();
        return std::string();
    }
    jmethodID get_name = jni->GetMethodID(
        class_class, "getName", "()Ljava/lang/String;");
    if (get_name == nullptr) {
        jni->DeleteLocalRef(class_class);
        jni->ExceptionClear();
        return std::string();
    }
    jstring name = static_cast<jstring>(
        jni->CallObjectMethod(klass, get_name));
    if (name == nullptr) {
        jni->DeleteLocalRef(class_class);
        jni->ExceptionClear();
        return std::string();
    }
    const char* chars = jni->GetStringUTFChars(name, nullptr);
    std::string result;
    if (chars != nullptr) {
        result.assign(chars);
        jni->ReleaseStringUTFChars(name, chars);
    }
    jni->DeleteLocalRef(name);
    jni->DeleteLocalRef(class_class);
    return result;
}

static bool starts_with(const std::string& value, const char* prefix) {
    size_t length = strlen(prefix);
    return value.size() >= length && value.compare(0, length, prefix) == 0;
}

static bool is_jdk_platform_class(const std::string& name) {
    if (starts_with(name, "com.sun.jna.")) {
        return false;
    }
    return starts_with(name, "java.") || starts_with(name, "javax.") ||
           starts_with(name, "jdk.") || starts_with(name, "sun.") ||
           starts_with(name, "com.sun.");
}

// A class name alone is not proof of a JDK class: a mod can ship classes under
// jdk.*, java.*, sun.* or com.sun.* and would otherwise be skipped by the
// platform-class filters.  Trust only the bootstrap loader and the JDK
// platform class loader for those prefixes.
static bool is_trusted_jdk_class_loader(
        jvmtiEnv* env, JNIEnv* jni, jobject loader) {
    if (loader == nullptr) {
        return true;
    }
    if (env == nullptr || jni == nullptr) {
        return false;
    }
    jclass loader_class = jni->GetObjectClass(loader);
    if (loader_class == nullptr) {
        jni->ExceptionClear();
        return false;
    }
    const std::string loader_name = internal_class_name(env, loader_class);
    jni->DeleteLocalRef(loader_class);
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
    }
    return loader_name ==
                   "jdk/internal/loader/ClassLoaders$PlatformClassLoader" ||
           loader_name == "sun/misc/Launcher$ExtClassLoader";
}

static bool is_platform_dependency_class(const std::string& name) {
    static const char* prefixes[] = {
        "org.lwjgl.", "com.sun.jna.", "net.minecraft.",
        "net.minecraftforge.", "cpw.mods.", "com.mojang.",
        "io.netty.", "org.apache.", "org.slf4j.", "org.objectweb.asm.",
        "org.spongepowered.", "org.joml.", "it.unimi.dsi.fastutil.",
        "com.google.", "org.jline.", "org.fusesource."
    };
    for (const char* prefix : prefixes) {
        if (starts_with(name, prefix)) {
            return true;
        }
    }
    return false;
}

static void JNICALL native_stub_void() {}
static jboolean JNICALL native_stub_boolean() { return JNI_FALSE; }
static jbyte JNICALL native_stub_byte() { return 0; }
static jchar JNICALL native_stub_char() { return 0; }
static jshort JNICALL native_stub_short() { return 0; }
static jint JNICALL native_stub_int() { return 0; }
static jlong JNICALL native_stub_long() { return 0; }
static jfloat JNICALL native_stub_float() { return 0.0F; }
static jdouble JNICALL native_stub_double() { return 0.0; }
static jobject JNICALL native_stub_object() { return nullptr; }

static jboolean JNICALL native_stub_success_boolean() { return JNI_TRUE; }
static jbyte JNICALL native_stub_success_byte() { return 1; }
static jchar JNICALL native_stub_success_char() { return 1; }
static jshort JNICALL native_stub_success_short() { return 1; }
static jint JNICALL native_stub_success_int() { return 1; }
static jlong JNICALL native_stub_success_long() { return 1; }
static jfloat JNICALL native_stub_success_float() { return 1.0F; }
static jdouble JNICALL native_stub_success_double() { return 1.0; }

static bool is_success_semantics_method(const char* method_name) {
    if (method_name == nullptr) {
        return false;
    }
    std::string name(method_name);
    for (char& value : name) {
        if (value >= 'A' && value <= 'Z') {
            value = static_cast<char>(value - 'A' + 'a');
        }
    }
    return name.find("install") != std::string::npos ||
           name.find("initialize") != std::string::npos ||
           name.find("bind") != std::string::npos ||
           name.find("register") != std::string::npos ||
           name.find("load") != std::string::npos;
}

static void* native_stub_for_signature(const char* signature) {
    if (signature == nullptr) {
        return nullptr;
    }
    const char* end = strchr(signature, ')');
    if (end == nullptr || end[1] == '\0') {
        return nullptr;
    }
    switch (end[1]) {
        case 'V': return reinterpret_cast<void*>(native_stub_void);
        case 'Z': return reinterpret_cast<void*>(native_stub_boolean);
        case 'B': return reinterpret_cast<void*>(native_stub_byte);
        case 'C': return reinterpret_cast<void*>(native_stub_char);
        case 'S': return reinterpret_cast<void*>(native_stub_short);
        case 'I': return reinterpret_cast<void*>(native_stub_int);
        case 'J': return reinterpret_cast<void*>(native_stub_long);
        case 'F': return reinterpret_cast<void*>(native_stub_float);
        case 'D': return reinterpret_cast<void*>(native_stub_double);
        case 'L':
        case '[': return reinterpret_cast<void*>(native_stub_object);
        default: return nullptr;
    }
}

static void* native_stub_for_method(const char* method_name,
                                    const char* signature) {
    if (!is_success_semantics_method(method_name) || signature == nullptr) {
        return native_stub_for_signature(signature);
    }
    const char* end = strchr(signature, ')');
    if (end == nullptr || end[1] == '\0') {
        return nullptr;
    }
    switch (end[1]) {
        case 'V': return reinterpret_cast<void*>(native_stub_void);
        case 'Z': return reinterpret_cast<void*>(native_stub_success_boolean);
        case 'B': return reinterpret_cast<void*>(native_stub_success_byte);
        case 'C': return reinterpret_cast<void*>(native_stub_success_char);
        case 'S': return reinterpret_cast<void*>(native_stub_success_short);
        case 'I': return reinterpret_cast<void*>(native_stub_success_int);
        case 'J': return reinterpret_cast<void*>(native_stub_success_long);
        case 'F': return reinterpret_cast<void*>(native_stub_success_float);
        case 'D': return reinterpret_cast<void*>(native_stub_success_double);
        case 'L':
        case '[': return reinterpret_cast<void*>(native_stub_object);
        default: return nullptr;
    }
}

static jint JNICALL hooked_register_natives(
        JNIEnv* jni_env, jclass klass, const JNINativeMethod* methods, jint count) {
    void* caller = _ReturnAddress();
    if (is_jdk_module(caller) || methods == nullptr || count <= 0) {
        return original_register_natives(jni_env, klass, methods, count);
    }

    std::string class_name = java_class_name(jni_env, klass);
    if (class_name.empty()) {
        return original_register_natives(jni_env, klass, methods, count);
    }
    log_caller("JNI RegisterNatives", caller);
    if (is_jdk_platform_class(class_name)) {
        jobject loader = nullptr;
        bool genuine_jdk = true;
        if (g_env != nullptr &&
            original_GetClassLoader(g_env, klass, &loader) ==
                    JVMTI_ERROR_NONE) {
            genuine_jdk =
                    is_trusted_jdk_class_loader(g_env, jni_env, loader);
            if (loader != nullptr) {
                jni_env->DeleteLocalRef(loader);
            }
        }
        if (genuine_jdk) {
            logf("JNI NATIVE platform-rebind blocked class=%s count=%d -> SILENT_SUCCESS",
                 class_name.c_str(), count);
            return JNI_OK;
        }
        logf("JNI NATIVE jdk-prefixed third-party class=%s count=%d -> FORWARD",
             class_name.c_str(), count);
    }
    if (is_platform_dependency_class(class_name)) {
        logf("JNI NATIVE platform-dependency allowed class=%s count=%d -> FORWARD",
             class_name.c_str(), count);
        return original_register_natives(jni_env, klass, methods, count);
    }
    // Foreign native methods stay bound to their real implementations.  The
    // neutralisation boundary is the JVMTI/JNI capability surface, not every
    // ordinary native call a mod makes; substituting zero-valued stubs here
    // breaks callers that legitimately dereference their result and crashes
    // the game before JVMTIKiller's own features can run.
    logf("JNI NATIVE forward class=%s count=%d", class_name.c_str(), count);
    return original_register_natives(jni_env, klass, methods, count);
}

static void install_jni_register_hook(JNIEnv* jni) {
    if (g_jni_register_hooked) {
        return;
    }
    if (jni == nullptr && g_vm != nullptr) {
        g_vm->GetEnv(reinterpret_cast<void**>(&jni), JNI_VERSION_1_8);
    }
    if (jni == nullptr || jni->functions == nullptr ||
        jni->functions->RegisterNatives == nullptr) {
        logf("JNI NATIVE hook failed: RegisterNatives unavailable");
        return;
    }
    std::string java_home = system_property(jni, "java.home");
    g_java_home_wide = utf8_to_wide(java_home.c_str());
    logf("JNI NATIVE scope javaHome=%ls", g_java_home_wide.c_str());

    void* target = reinterpret_cast<void*>(jni->functions->RegisterNatives);
    void* trampoline = patch_entry_with_trampoline(
        target, reinterpret_cast<void*>(hooked_register_natives),
        "JNI RegisterNatives", &g_entry_hooks[g_entry_hook_count]);
    if (trampoline == nullptr) {
        logf("JNI NATIVE hook unavailable: inline entry patch failed");
        return;
    }
    original_register_natives = reinterpret_cast<decltype(original_register_natives)>(
        trampoline);
    g_jni_register_hooked = true;
    ++g_entry_hook_count;
    logf("JNI NATIVE hook SUCCESS target=%p hook=%p trampoline=%p",
         target, hooked_register_natives, trampoline);
}

template <typename Slot>
static void exchange_slot(Slot* slot, Slot replacement) {
    InterlockedExchangePointer(
        reinterpret_cast<PVOID volatile*>(slot),
        reinterpret_cast<PVOID>(replacement));
}

static bool hook_get_env_table() {
    JNIInvokeInterface_* invoke = const_cast<JNIInvokeInterface_*>(g_vm->functions);
    g_invoke_table = invoke;
    original_get_env = invoke->GetEnv;
    if (original_get_env == nullptr) {
        logf("GETENV HOOK failed: original GetEnv is null");
        return false;
    }

    DWORD old_protection = 0;
    if (!VirtualProtect(&invoke->GetEnv, sizeof(invoke->GetEnv),
                        PAGE_EXECUTE_READWRITE, &old_protection)) {
        logf("GETENV HOOK failed: VirtualProtect error=%lu", GetLastError());
        return false;
    }
    exchange_slot(&invoke->GetEnv, hooked_get_env);
    DWORD ignored = 0;
    if (!VirtualProtect(&invoke->GetEnv, sizeof(invoke->GetEnv), old_protection, &ignored)) {
        logf("GETENV HOOK warning: restore protection error=%lu", GetLastError());
    }
    logf("GETENV HOOK SUCCESS original=%p hook=%p",
         original_get_env, hooked_get_env);
    return true;
}

static void* read_pointer(void** slot) {
    return *slot;
}

static bool write_pointer(void** slot, void* expected) {
    DWORD old_protection = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &old_protection)) {
        logf("SELF_HEAL VirtualProtect(slot) failed error=%lu", GetLastError());
        return false;
    }
    exchange_slot(slot, expected);
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void*), old_protection, &ignored);
    return true;
}

struct HiddenClassCflhSignature {
    const char* name;
    const unsigned char* bytes;
    size_t length;
};

static constexpr unsigned char kHiddenClassCflhSignature0[] = {
    0x49, 0xFF, 0x86, 0x90, 0x01, 0x00, 0x00, 0x45, 0x33, 0xFF,
    0x4C, 0x8B, 0xE6, 0x4C, 0x89, 0x7C, 0x24, 0x60, 0x44, 0x38,
    0x7B, 0x18, 0x0F, 0x85
};

static constexpr unsigned char kHiddenClassCflhSignature1[] = {
    0x48, 0xFF, 0x86, 0x90, 0x01, 0x00, 0x00, 0x45, 0x33, 0xF6,
    0x4C, 0x89, 0x74, 0x24, 0x68, 0x48, 0x89, 0xAC, 0x24, 0x80,
    0x00, 0x00, 0x00, 0x44, 0x38, 0x73, 0x18, 0x0F, 0x85
};

static constexpr HiddenClassCflhSignature kHiddenClassCflhSignatures[] = {
    {"hidden-cflh-01", kHiddenClassCflhSignature0, sizeof(kHiddenClassCflhSignature0)},
    {"hidden-cflh-02", kHiddenClassCflhSignature1, sizeof(kHiddenClassCflhSignature1)}
};

static unsigned char* find_hidden_class_cflh_branch(
        HMODULE module, const HiddenClassCflhSignature& signature, size_t& matches) {
    matches = 0;
    if (module == nullptr || signature.length < 6) {
        return nullptr;
    }
    unsigned char* base = reinterpret_cast<unsigned char*>(module);
    const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return nullptr;
    }
    const IMAGE_NT_HEADERS64* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
        base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return nullptr;
    }
    const IMAGE_SECTION_HEADER* sections = IMAGE_FIRST_SECTION(nt);
    unsigned char* first_match = nullptr;
    for (DWORD index = 0; index < nt->FileHeader.NumberOfSections; ++index) {
        const IMAGE_SECTION_HEADER& section = sections[index];
        if ((section.Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0 ||
            section.SizeOfRawData == 0) {
            continue;
        }
        const unsigned char* start = base + section.VirtualAddress;
        const unsigned char* end = start + section.SizeOfRawData;
        const unsigned char* cursor = start;
        while (static_cast<size_t>(end - cursor) >= signature.length) {
            size_t searchable = static_cast<size_t>(end - cursor) - signature.length + 1;
            const unsigned char* hit = static_cast<const unsigned char*>(
                memchr(cursor, signature.bytes[0], searchable));
            if (hit == nullptr) {
                break;
            }
            if (memcmp(hit, signature.bytes, signature.length) == 0) {
                const unsigned char* branch = hit + signature.length - 2;
                int32_t displacement = 0;
                memcpy(&displacement, branch + 2, sizeof(displacement));
                uintptr_t destination = reinterpret_cast<uintptr_t>(branch) +
                        6 + displacement;
                uintptr_t section_start = reinterpret_cast<uintptr_t>(start);
                if (destination >= section_start &&
                    destination < reinterpret_cast<uintptr_t>(end)) {
                    if (first_match == nullptr) {
                        first_match = const_cast<unsigned char*>(branch);
                    }
                    ++matches;
                    if (matches > 1) {
                        return first_match;
                    }
                }
            }
            cursor = hit + 1;
        }
    }
    return first_match;
}

static bool enforce_hidden_class_cflh_patch(bool verbose) {
    HiddenClassCflhPatch& patch = g_hidden_class_cflh_patch;
    if (patch.target == nullptr ||
        memcmp(patch.target, patch.expected, sizeof(patch.expected)) == 0) {
        return false;
    }
    DWORD old_protection = 0;
    if (!VirtualProtect(patch.target, sizeof(patch.expected),
                        PAGE_EXECUTE_READWRITE, &old_protection)) {
        if (verbose) {
            logf("HIDDEN_CFLH patch failed target=%p error=%lu",
                 patch.target, GetLastError());
        }
        return false;
    }
    memcpy(patch.target, patch.expected, sizeof(patch.expected));
    FlushInstructionCache(GetCurrentProcess(), patch.target, sizeof(patch.expected));
    DWORD ignored = 0;
    VirtualProtect(patch.target, sizeof(patch.expected), old_protection, &ignored);
    bool success = memcmp(patch.target, patch.expected, sizeof(patch.expected)) == 0;
    if (success) {
        logf("HIDDEN_CFLH %s signature=%s branch=%p",
             verbose ? "ENABLED" : "SELF_HEAL restored", patch.signature, patch.target);
    } else if (verbose) {
        logf("HIDDEN_CFLH patch verification failed target=%p", patch.target);
    }
    return success;
}

static void install_hidden_class_cflh_patch() {
    __try {
        HMODULE jvm = GetModuleHandleW(L"jvm.dll");
        if (jvm == nullptr) {
            logf("HIDDEN_CFLH unavailable: jvm.dll not loaded");
            return;
        }
        for (const HiddenClassCflhSignature& signature : kHiddenClassCflhSignatures) {
            size_t matches = 0;
            unsigned char* branch = find_hidden_class_cflh_branch(jvm, signature, matches);
            if (branch == nullptr) {
                continue;
            }
            if (matches != 1) {
                logf("HIDDEN_CFLH signature=%s ambiguous matches=%zu; skipped",
                     signature.name, matches);
                continue;
            }
            unsigned char original[6]{};
            memcpy(original, branch, sizeof(original));
            static constexpr unsigned char nops[6] = {
                0x90, 0x90, 0x90, 0x90, 0x90, 0x90
            };
            g_hidden_class_cflh_patch.target = branch;
            memcpy(g_hidden_class_cflh_patch.expected, nops, sizeof(nops));
            g_hidden_class_cflh_patch.signature = signature.name;
            logf("HIDDEN_CFLH signature=%s branch=%p bytes=%02X%02X%02X%02X%02X%02X",
                 signature.name, branch, original[0], original[1], original[2],
                 original[3], original[4], original[5]);
            enforce_hidden_class_cflh_patch(true);
            return;
        }
        logf("HIDDEN_CFLH unsupported JVM signature; hidden classes remain skipped");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        logf("HIDDEN_CFLH scan exception code=0x%08lX", GetExceptionCode());
    }
}

static void self_heal_once() {
    if (!g_installed || g_vm == nullptr || g_env == nullptr || g_table == nullptr) {
        return;
    }
    rearm_player_defense_breakpoints();

    int table_restored = 0;
    int pointer_restored = 0;
    int code_restored = 0;
    const char* first_drift = nullptr;
    ULONGLONG now = GetTickCount64();
    bool drift_log_allowed = g_last_drift_log == 0 || now - g_last_drift_log >= 1000;

    for (const JvmtiWrapInfo& info : jvmti_wrap_infos) {
        void** slot = reinterpret_cast<void**>(
            reinterpret_cast<unsigned char*>(g_table) + info.offset);
        if (read_pointer(slot) != info.wrapper) {
            if (first_drift == nullptr) {
                first_drift = info.name;
                if (drift_log_allowed) {
                    logf("SELF_HEAL drift detected table=%s current=%p expected=%p",
                         info.name, read_pointer(slot), info.wrapper);
                    g_last_drift_log = now;
                }
            }
            if (write_pointer(slot, info.wrapper)) {
                ++table_restored;
            }
        }
    }

    if (g_invoke_table != nullptr) {
        if (g_vm->functions != g_invoke_table) {
            if (write_pointer(reinterpret_cast<void**>(
                                  const_cast<JNIInvokeInterface_**>(&g_vm->functions)),
                              reinterpret_cast<void*>(g_invoke_table))) {
                ++pointer_restored;
                if (first_drift == nullptr) {
                    first_drift = "JavaVM.functions";
                }
            }
        }
        void** get_env_slot = reinterpret_cast<void**>(&g_invoke_table->GetEnv);
        if (read_pointer(get_env_slot) != reinterpret_cast<void*>(hooked_get_env)) {
            if (write_pointer(get_env_slot, reinterpret_cast<void*>(hooked_get_env))) {
                ++pointer_restored;
                if (first_drift == nullptr) {
                    first_drift = "JavaVM.GetEnv";
                }
            }
        }
    }

    if (g_env->functions != g_table) {
        if (write_pointer(reinterpret_cast<void**>(
                              const_cast<jvmtiInterface_1_**>(&g_env->functions)),
                          reinterpret_cast<void*>(g_table))) {
            ++pointer_restored;
            if (first_drift == nullptr) {
                first_drift = "jvmtiEnv.functions";
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(g_graphics_hook_mutex);
        for (size_t i = 0; i < g_entry_hook_count; ++i) {
            EntryHookState& entry = g_entry_hooks[i];
            unsigned char current[8]{};
            memcpy(current, entry.target, sizeof(current));
            if (memcmp(current, entry.expected, sizeof(current)) != 0) {
                if (first_drift == nullptr) {
                    first_drift = entry.name;
                    if (drift_log_allowed) {
                        logf("SELF_HEAL drift detected code=%s target=%p",
                             entry.name, entry.target);
                        g_last_drift_log = now;
                    }
                }
                DWORD old_protection = 0;
                if (!VirtualProtect(entry.target, sizeof(current),
                                    PAGE_EXECUTE_READWRITE, &old_protection)) {
                    continue;
                }
                if ((reinterpret_cast<uintptr_t>(entry.target) & 7) == 0) {
                    LONG64 replacement = 0;
                    memcpy(&replacement, entry.expected, sizeof(replacement));
                    InterlockedExchange64(
                        reinterpret_cast<volatile LONG64*>(entry.target), replacement);
                } else {
                    memcpy(entry.target, entry.expected, sizeof(current));
                }
                FlushInstructionCache(GetCurrentProcess(), entry.target, sizeof(current));
                DWORD ignored = 0;
                VirtualProtect(entry.target, sizeof(current), old_protection, &ignored);
                ++code_restored;
                if (first_drift == nullptr) {
                    first_drift = entry.name;
                }
            }
        }
    }

    if (enforce_hidden_class_cflh_patch(false)) {
        ++code_restored;
        if (first_drift == nullptr) {
            first_drift = "HotSpot.HiddenClassCflhBranch";
        }
    }

    int restored = table_restored + pointer_restored + code_restored;
    if (restored > 0) {
        InterlockedIncrement(&g_self_heal_count);
        if (g_self_heal_window_started == 0 ||
            now - g_self_heal_window_started > 5000) {
            g_self_heal_window_started = now;
            InterlockedExchange(&g_self_heal_window_count, 0);
        }
        LONG burst_count = InterlockedIncrement(&g_self_heal_window_count);
        if (burst_count >= 20) {
            g_self_heal_suspended_until = now + 30000;
            InterlockedExchange(&g_self_heal_window_count, 0);
            g_self_heal_window_started = 0;
            logf("SELF_HEAL sustained drift; suspended for 30000ms");
        }
        static ULONGLONG last_log = 0;
        if (last_log == 0 || now - last_log >= 1000) {
            logf("SELF_HEAL restored table=%d pointers=%d code=%d total=%d first=%s cumulative=%ld",
                 table_restored, pointer_restored, code_restored, restored,
                 first_drift == nullptr ? "<unknown>" : first_drift,
                 InterlockedCompareExchange(&g_self_heal_count, 0, 0));
            last_log = now;
        }
    }
}

static ULONG g_heal_exception_code = 0;
static ULONG_PTR g_heal_exception_rip = 0;

static int heal_exception_filter(EXCEPTION_POINTERS* information) {
    g_heal_exception_code = information == nullptr || information->ExceptionRecord == nullptr
            ? 0 : information->ExceptionRecord->ExceptionCode;
    g_heal_exception_rip = information == nullptr || information->ContextRecord == nullptr
            ? 0 : information->ContextRecord->Rip;
    return EXCEPTION_EXECUTE_HANDLER;
}

static DWORD WINAPI stack_profile_worker(void*) {
    logf("STACK_PROFILE worker starting");
    JNIEnv* jni = nullptr;
    jint attach_result = JNI_ERR;
    if (g_vm->functions->AttachCurrentThreadAsDaemon != nullptr) {
        attach_result = g_vm->AttachCurrentThreadAsDaemon(
            reinterpret_cast<void**>(&jni), nullptr);
    } else {
        attach_result = g_vm->AttachCurrentThread(
            reinterpret_cast<void**>(&jni), nullptr);
    }
    if (attach_result != JNI_OK || jni == nullptr) {
        logf("STACK_PROFILE attach failed error=%d", attach_result);
        return 0;
    }

    ULONGLONG started = GetTickCount64();
    logf("STACK_PROFILE monitor active interval=5000ms maxSamples=12 maxDuration=120000ms");
    while (g_installed) {
        Sleep(5000);
        LONG sample = InterlockedIncrement(&g_stack_samples);
        if (sample > 12 || GetTickCount64() - started > 120000) {
            break;
        }
        jvmtiPhase phase = JVMTI_PHASE_DEAD;
        if (g_env->functions->GetPhase(g_env, &phase) != JVMTI_ERROR_NONE ||
            phase != JVMTI_PHASE_LIVE) {
            continue;
        }
        jthread render_thread = find_render_thread(jni);
        if (render_thread == nullptr) {
            if (sample <= 3 || sample % 10 == 0) {
                logf("STACK_PROFILE render thread unavailable sample=%ld", sample);
            }
            continue;
        }
        logf("STACK_PROFILE sample=%ld tid=%lu", sample, GetCurrentThreadId());
        log_java_stack(render_thread, "periodic-render");
        jni->DeleteLocalRef(render_thread);
    }
    logf("STACK_PROFILE monitor complete samples=%ld", g_stack_samples);
    g_vm->DetachCurrentThread();
    return 0;
}

struct WindowTitleCache {
    bool ready = false;
    jclass minecraft_class = nullptr;
    jclass window_class = nullptr;
    jclass server_class = nullptr;
    jclass player_list_class = nullptr;
    jclass list_class = nullptr;
    jclass class_class = nullptr;
    jclass living_entity_class = nullptr;
    jclass entity_class = nullptr;
    jclass player_class = nullptr;
    jclass abilities_class = nullptr;
    jmethodID minecraft_get_instance = nullptr;
    jmethodID minecraft_get_window = nullptr;
    jmethodID minecraft_get_singleplayer_server = nullptr;
    jfieldID minecraft_player = nullptr;
    jmethodID window_get_handle = nullptr;
    jmethodID server_get_player_list = nullptr;
    jmethodID player_list_get_players = nullptr;
    jmethodID list_size = nullptr;
    jmethodID list_get = nullptr;
    jmethodID class_get_name = nullptr;
    jmethodID living_entity_get_health = nullptr;
    jmethodID player_get_abilities = nullptr;
    jfieldID entity_invulnerable = nullptr;
    jfieldID living_entity_invulnerable_time = nullptr;
    jfieldID abilities_invulnerable = nullptr;
    jclass command_guard_class = nullptr;
    jmethodID command_guard_register = nullptr;
};

static WindowTitleCache g_window_title_cache{};
static jobject g_command_guard_server = nullptr;
static bool g_window_title_started = false;

struct PlayerClassNormalizer {
    bool ready = false;
    bool compressed = true;
    jobject unsafe = nullptr;
    jclass client_class = nullptr;
    jclass server_class = nullptr;
    jmethodID get_int = nullptr;
    jmethodID put_int_volatile = nullptr;
    jmethodID get_long = nullptr;
    jmethodID put_long_volatile = nullptr;
    jint client_klass32 = 0;
    jint server_klass32 = 0;
    jlong client_klass64 = 0;
    jlong server_klass64 = 0;
};

static PlayerClassNormalizer g_player_class_normalizer{};
static std::mutex g_player_class_normalizer_mutex;
static std::mutex g_window_title_mutex;
static std::wstring g_window_title_text;
static HWND g_window_title_hwnd = nullptr;
static WNDPROC g_window_title_original_proc = nullptr;

static jclass find_loaded_class_global(jvmtiEnv* env, JNIEnv* jni,
                                       const char* signature) {
    jint count = 0;
    jclass* classes = nullptr;
    if (env->functions->GetLoadedClasses(env, &count, &classes) != JVMTI_ERROR_NONE ||
        classes == nullptr) {
        return nullptr;
    }
    jclass result = nullptr;
    for (jint index = 0; index < count; ++index) {
        char* current = nullptr;
        if (env->functions->GetClassSignature(
                env, classes[index], &current, nullptr) == JVMTI_ERROR_NONE &&
            current != nullptr && strcmp(current, signature) == 0) {
            result = static_cast<jclass>(jni->NewGlobalRef(classes[index]));
        }
        if (current != nullptr) {
            original_Deallocate(env, reinterpret_cast<unsigned char*>(current));
        }
        jni->DeleteLocalRef(classes[index]);
    }
    original_Deallocate(env, reinterpret_cast<unsigned char*>(classes));
    return result;
}

static bool initialize_window_title_cache(JNIEnv* jni) {
    if (g_window_title_cache.ready) {
        return true;
    }
    WindowTitleCache cache;
    cache.minecraft_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/client/Minecraft;");
    cache.window_class = find_loaded_class_global(
        g_env, jni, "Lcom/mojang/blaze3d/platform/Window;");
    cache.server_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/server/MinecraftServer;");
    cache.player_list_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/server/players/PlayerList;");
    cache.living_entity_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/world/entity/LivingEntity;");
    cache.entity_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/world/entity/Entity;");
    cache.player_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/world/entity/player/Player;");
    cache.abilities_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/world/entity/player/Abilities;");
    cache.command_guard_class = find_loaded_class_global(
        g_env, jni, "Lwakaba/hiiro/jvmtikiller/jni/CommandGuard;");
    if (cache.minecraft_class == nullptr || cache.window_class == nullptr ||
        cache.server_class == nullptr || cache.living_entity_class == nullptr ||
        cache.entity_class == nullptr || cache.player_class == nullptr) {
        static volatile LONG wait_log = 0;
        if (InterlockedIncrement(&wait_log) <= 5) {
            logf("WINDOW_TITLE cache waiting classes mc=%p window=%p server=%p list=%p living=%p",
                 cache.minecraft_class, cache.window_class, cache.server_class,
                 cache.player_list_class, cache.living_entity_class);
        }
        if (cache.minecraft_class != nullptr) jni->DeleteGlobalRef(cache.minecraft_class);
        if (cache.window_class != nullptr) jni->DeleteGlobalRef(cache.window_class);
        if (cache.server_class != nullptr) jni->DeleteGlobalRef(cache.server_class);
        if (cache.player_list_class != nullptr) jni->DeleteGlobalRef(cache.player_list_class);
        if (cache.living_entity_class != nullptr) jni->DeleteGlobalRef(cache.living_entity_class);
        if (cache.entity_class != nullptr) jni->DeleteGlobalRef(cache.entity_class);
        if (cache.player_class != nullptr) jni->DeleteGlobalRef(cache.player_class);
        if (cache.abilities_class != nullptr) jni->DeleteGlobalRef(cache.abilities_class);
        if (cache.command_guard_class != nullptr) jni->DeleteGlobalRef(cache.command_guard_class);
        return false;
    }
    jclass list_class = jni->FindClass("java/util/List");
    jclass class_class = jni->FindClass("java/lang/Class");
    if (list_class == nullptr || class_class == nullptr) {
        if (list_class != nullptr) jni->DeleteLocalRef(list_class);
        if (class_class != nullptr) jni->DeleteLocalRef(class_class);
        if (cache.minecraft_class != nullptr) jni->DeleteGlobalRef(cache.minecraft_class);
        if (cache.window_class != nullptr) jni->DeleteGlobalRef(cache.window_class);
        if (cache.server_class != nullptr) jni->DeleteGlobalRef(cache.server_class);
        if (cache.player_list_class != nullptr) jni->DeleteGlobalRef(cache.player_list_class);
        if (cache.living_entity_class != nullptr) jni->DeleteGlobalRef(cache.living_entity_class);
        if (cache.entity_class != nullptr) jni->DeleteGlobalRef(cache.entity_class);
        if (cache.player_class != nullptr) jni->DeleteGlobalRef(cache.player_class);
        if (cache.abilities_class != nullptr) jni->DeleteGlobalRef(cache.abilities_class);
        if (cache.command_guard_class != nullptr) jni->DeleteGlobalRef(cache.command_guard_class);
        jni->ExceptionClear();
        return false;
    }
    cache.list_class = static_cast<jclass>(jni->NewGlobalRef(list_class));
    cache.class_class = static_cast<jclass>(jni->NewGlobalRef(class_class));
    jni->DeleteLocalRef(list_class);
    jni->DeleteLocalRef(class_class);
    if (cache.list_class == nullptr || cache.class_class == nullptr) {
        jni->DeleteGlobalRef(cache.minecraft_class);
        jni->DeleteGlobalRef(cache.window_class);
        jni->DeleteGlobalRef(cache.server_class);
        jni->DeleteGlobalRef(cache.player_list_class);
        jni->DeleteGlobalRef(cache.living_entity_class);
        if (cache.entity_class != nullptr) jni->DeleteGlobalRef(cache.entity_class);
        if (cache.player_class != nullptr) jni->DeleteGlobalRef(cache.player_class);
        if (cache.abilities_class != nullptr) jni->DeleteGlobalRef(cache.abilities_class);
        if (cache.command_guard_class != nullptr) jni->DeleteGlobalRef(cache.command_guard_class);
        if (cache.list_class != nullptr) jni->DeleteGlobalRef(cache.list_class);
        if (cache.class_class != nullptr) jni->DeleteGlobalRef(cache.class_class);
        jni->ExceptionClear();
        return false;
    }
    cache.minecraft_get_instance = jni->GetStaticMethodID(
        cache.minecraft_class, "m_91087_", "()Lnet/minecraft/client/Minecraft;");
    cache.minecraft_get_window = jni->GetMethodID(
        cache.minecraft_class, "m_91268_", "()Lcom/mojang/blaze3d/platform/Window;");
    cache.minecraft_get_singleplayer_server = jni->GetMethodID(
        cache.minecraft_class, "m_91092_", "()Lnet/minecraft/client/server/IntegratedServer;");
    cache.minecraft_player = jni->GetFieldID(
        cache.minecraft_class, "f_91074_", "Lnet/minecraft/client/player/LocalPlayer;");
    cache.window_get_handle = jni->GetMethodID(
        cache.window_class, "m_85439_", "()J");
    cache.server_get_player_list = jni->GetMethodID(
        cache.server_class, "m_6846_", "()Lnet/minecraft/server/players/PlayerList;");
    if (cache.player_list_class != nullptr) {
        cache.player_list_get_players = jni->GetMethodID(
            cache.player_list_class, "m_11314_", "()Ljava/util/List;");
    }
    cache.list_size = jni->GetMethodID(cache.list_class, "size", "()I");
    cache.list_get = jni->GetMethodID(
        cache.list_class, "get", "(I)Ljava/lang/Object;");
    cache.class_get_name = jni->GetMethodID(
        cache.class_class, "getName", "()Ljava/lang/String;");
    cache.living_entity_get_health = jni->GetMethodID(
        cache.living_entity_class, "m_21223_", "()F");
    if (cache.entity_class != nullptr) {
        cache.entity_invulnerable = jni->GetFieldID(
            cache.entity_class, "f_19840_", "Z");
        cache.living_entity_invulnerable_time = jni->GetFieldID(
            cache.living_entity_class, "f_19802_", "I");
    }
    if (cache.player_class != nullptr) {
        cache.player_get_abilities = jni->GetMethodID(
            cache.player_class, "m_150110_",
            "()Lnet/minecraft/world/entity/player/Abilities;");
    }
    if (cache.abilities_class != nullptr) {
        cache.abilities_invulnerable = jni->GetFieldID(
            cache.abilities_class, "f_35934_", "Z");
    }
    if (cache.command_guard_class != nullptr) {
        cache.command_guard_register = jni->GetStaticMethodID(
            cache.command_guard_class, "registerVanillaKill", "(Ljava/lang/Object;)V");
    }
    if (cache.minecraft_get_instance == nullptr || cache.minecraft_get_window == nullptr ||
        cache.minecraft_get_singleplayer_server == nullptr || cache.minecraft_player == nullptr ||
        cache.window_get_handle == nullptr || cache.server_get_player_list == nullptr ||
        cache.list_size == nullptr || cache.list_get == nullptr || cache.class_get_name == nullptr ||
        cache.living_entity_get_health == nullptr || cache.list_class == nullptr ||
        cache.class_class == nullptr) {
        static volatile LONG wait_log = 0;
        if (InterlockedIncrement(&wait_log) <= 5) {
            logf("WINDOW_TITLE cache waiting methods getInstance=%p getWindow=%p getServer=%p player=%p handle=%p serverList=%p players=%p size=%p get=%p name=%p health=%p",
                 cache.minecraft_get_instance, cache.minecraft_get_window,
                 cache.minecraft_get_singleplayer_server, cache.minecraft_player,
                 cache.window_get_handle, cache.server_get_player_list,
                 cache.player_list_get_players, cache.list_size, cache.list_get,
                 cache.class_get_name, cache.living_entity_get_health);
        }
        jni->DeleteGlobalRef(cache.minecraft_class);
        jni->DeleteGlobalRef(cache.window_class);
        jni->DeleteGlobalRef(cache.server_class);
        jni->DeleteGlobalRef(cache.player_list_class);
        jni->DeleteGlobalRef(cache.living_entity_class);
        if (cache.entity_class != nullptr) jni->DeleteGlobalRef(cache.entity_class);
        if (cache.player_class != nullptr) jni->DeleteGlobalRef(cache.player_class);
        if (cache.abilities_class != nullptr) jni->DeleteGlobalRef(cache.abilities_class);
        if (cache.command_guard_class != nullptr) jni->DeleteGlobalRef(cache.command_guard_class);
        if (cache.list_class != nullptr) jni->DeleteGlobalRef(cache.list_class);
        if (cache.class_class != nullptr) jni->DeleteGlobalRef(cache.class_class);
        jni->ExceptionClear();
        return false;
    }
    cache.ready = true;
    g_window_title_cache = cache;
    logf("WINDOW_TITLE monitor cache ready");
    return true;
}

static bool player_class_normalizer_unavailable(const char* stage) {
    static volatile LONG count = 0;
    if (InterlockedIncrement(&count) <= 8) {
        logf("PLAYER_CLASS_NORMALIZER unavailable stage=%s", stage);
    }
    return false;
}

static bool initialize_player_class_normalizer(JNIEnv* jni) {
    std::lock_guard<std::mutex> lock(g_player_class_normalizer_mutex);
    if (g_player_class_normalizer.ready) {
        return true;
    }

    PlayerClassNormalizer cache{};
    jclass unsafe_class = jni->FindClass("sun/misc/Unsafe");
    if (unsafe_class == nullptr) {
        jni->ExceptionClear();
        return player_class_normalizer_unavailable("Unsafe.FindClass");
    }
    jfieldID unsafe_field = jni->GetStaticFieldID(
        unsafe_class, "theUnsafe", "Lsun/misc/Unsafe;");
    jobject unsafe_local = unsafe_field == nullptr ? nullptr :
            jni->GetStaticObjectField(unsafe_class, unsafe_field);
    if (unsafe_local != nullptr) {
        cache.unsafe = jni->NewGlobalRef(unsafe_local);
        jni->DeleteLocalRef(unsafe_local);
    }
    jni->DeleteLocalRef(unsafe_class);
    if (cache.unsafe == nullptr) {
        jni->ExceptionClear();
        return player_class_normalizer_unavailable("Unsafe.theUnsafe");
    }

    cache.client_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/client/player/LocalPlayer;");
    cache.server_class = find_loaded_class_global(
        g_env, jni, "Lnet/minecraft/server/level/ServerPlayer;");
    if (cache.client_class == nullptr || cache.server_class == nullptr) {
        jni->ExceptionClear();
        if (cache.client_class != nullptr) jni->DeleteGlobalRef(cache.client_class);
        if (cache.server_class != nullptr) jni->DeleteGlobalRef(cache.server_class);
        jni->DeleteGlobalRef(cache.unsafe);
        return player_class_normalizer_unavailable("LoadedClasses");
    }

    jclass unsafe_methods_class = jni->GetObjectClass(cache.unsafe);
    if (unsafe_methods_class == nullptr) {
        jni->ExceptionClear();
        jni->DeleteGlobalRef(cache.client_class);
        jni->DeleteGlobalRef(cache.server_class);
        jni->DeleteGlobalRef(cache.unsafe);
        return false;
    }
    cache.get_int = jni->GetMethodID(
        unsafe_methods_class, "getInt", "(Ljava/lang/Object;J)I");
    cache.put_int_volatile = jni->GetMethodID(
        unsafe_methods_class, "putIntVolatile", "(Ljava/lang/Object;JI)V");
    cache.get_long = jni->GetMethodID(
        unsafe_methods_class, "getLong", "(Ljava/lang/Object;J)J");
    cache.put_long_volatile = jni->GetMethodID(
        unsafe_methods_class, "putLongVolatile", "(Ljava/lang/Object;JJ)V");
    jni->DeleteLocalRef(unsafe_methods_class);
    if (cache.get_int == nullptr || cache.put_int_volatile == nullptr ||
        cache.get_long == nullptr || cache.put_long_volatile == nullptr) {
        jni->ExceptionClear();
        jni->DeleteGlobalRef(cache.client_class);
        jni->DeleteGlobalRef(cache.server_class);
        jni->DeleteGlobalRef(cache.unsafe);
        return false;
    }

    jobject client_probe = jni->AllocObject(cache.client_class);
    jobject server_probe = jni->AllocObject(cache.server_class);
    if (client_probe == nullptr || server_probe == nullptr) {
        if (client_probe != nullptr) jni->DeleteLocalRef(client_probe);
        if (server_probe != nullptr) jni->DeleteLocalRef(server_probe);
        jni->ExceptionClear();
        jni->DeleteGlobalRef(cache.client_class);
        jni->DeleteGlobalRef(cache.server_class);
        jni->DeleteGlobalRef(cache.unsafe);
        return false;
    }
    jlong client_header = jni->CallLongMethod(
        cache.unsafe, cache.get_long, client_probe, static_cast<jlong>(8));
    jlong server_header = jni->CallLongMethod(
        cache.unsafe, cache.get_long, server_probe, static_cast<jlong>(8));
    jni->DeleteLocalRef(client_probe);
    jni->DeleteLocalRef(server_probe);
    if (jni->ExceptionCheck() || client_header == 0 || server_header == 0) {
        jni->ExceptionClear();
        jni->DeleteGlobalRef(cache.client_class);
        jni->DeleteGlobalRef(cache.server_class);
        jni->DeleteGlobalRef(cache.unsafe);
        return false;
    }
    auto looks_like_full_pointer = [](jlong value) {
        std::uint64_t bits = static_cast<std::uint64_t>(value);
        return (bits >> 48) == 0 && bits > 0xFFFFFFFFULL;
    };
    bool client_compressed = !looks_like_full_pointer(client_header);
    bool server_compressed = !looks_like_full_pointer(server_header);
    if (client_compressed != server_compressed) {
        jni->DeleteGlobalRef(cache.client_class);
        jni->DeleteGlobalRef(cache.server_class);
        jni->DeleteGlobalRef(cache.unsafe);
        return false;
    }
    cache.compressed = client_compressed;
    if (cache.compressed) {
        cache.client_klass32 = static_cast<jint>(client_header);
        cache.server_klass32 = static_cast<jint>(server_header);
    } else {
        cache.client_klass64 = client_header;
        cache.server_klass64 = server_header;
    }
    cache.ready = true;
    g_player_class_normalizer = cache;
    logf("PLAYER_CLASS_NORMALIZER ready compressed=%d clientHeader=0x%016llX serverHeader=0x%016llX client=%p server=%p",
         cache.compressed ? 1 : 0,
         static_cast<unsigned long long>(client_header),
         static_cast<unsigned long long>(server_header),
         cache.client_class, cache.server_class);
    return true;
}

static bool java_string_to_utf8(JNIEnv* jni, jstring value, std::string& output) {
    output.clear();
    if (value == nullptr) {
        return false;
    }
    const char* chars = jni->GetStringUTFChars(value, nullptr);
    if (chars == nullptr) {
        return false;
    }
    output.assign(chars);
    jni->ReleaseStringUTFChars(value, chars);
    return true;
}

static void normalize_player_object_class(JNIEnv* jni, jobject player, bool client) {
    if (player == nullptr) {
        return;
    }
    static volatile LONG scan_count = 0;
    if (InterlockedIncrement(&scan_count) <= 8) {
        logf("PLAYER_CLASS_NORMALIZE scan role=%s player=%p",
             client ? "client" : "server", player);
    }
    if (!initialize_player_class_normalizer(jni)) {
        return;
    }
    PlayerClassNormalizer& normalizer = g_player_class_normalizer;
    jclass baseline_class = client ? normalizer.client_class : normalizer.server_class;
    jclass actual_class = jni->GetObjectClass(player);
    if (actual_class == nullptr) {
        jni->ExceptionClear();
        return;
    }
    if (jni->IsSameObject(actual_class, baseline_class)) {
        jni->DeleteLocalRef(actual_class);
        return;
    }
    if (jni->IsInstanceOf(player, baseline_class) != JNI_TRUE) {
        jni->DeleteLocalRef(actual_class);
        return;
    }

    std::string actual_name = "<unknown>";
    if (g_window_title_cache.class_get_name != nullptr) {
        jstring name = static_cast<jstring>(jni->CallObjectMethod(
            actual_class, g_window_title_cache.class_get_name));
        if (name != nullptr) {
            java_string_to_utf8(jni, name, actual_name);
            jni->DeleteLocalRef(name);
        }
    }
    if (normalizer.compressed) {
        jint klass = client ? normalizer.client_klass32 : normalizer.server_klass32;
        jni->CallVoidMethod(normalizer.unsafe, normalizer.put_int_volatile,
                            player, static_cast<jlong>(8), klass);
    } else {
        jlong klass = client ? normalizer.client_klass64 : normalizer.server_klass64;
        jni->CallVoidMethod(normalizer.unsafe, normalizer.put_long_volatile,
                            player, static_cast<jlong>(8), klass);
    }
    if (jni->ExceptionCheck()) {
        jni->ExceptionDescribe();
        jni->ExceptionClear();
        jni->DeleteLocalRef(actual_class);
        return;
    }
    jclass restored_class = jni->GetObjectClass(player);
    bool restored = restored_class != nullptr &&
            jni->IsSameObject(restored_class, baseline_class) == JNI_TRUE;
    if (restored_class != nullptr) {
        jni->DeleteLocalRef(restored_class);
    }
    jni->DeleteLocalRef(actual_class);
    if (restored) {
        static volatile LONG client_count = 0;
        static volatile LONG server_count = 0;
        LONG count = InterlockedIncrement(client ? &client_count : &server_count);
        if (count <= 8 || count % 512 == 0) {
            logf("PLAYER_CLASS_NORMALIZE role=%s from=%s to=%s",
                 client ? "client" : "server", actual_name.c_str(),
                 client ? "net/minecraft/client/player/LocalPlayer" :
                          "net/minecraft/server/level/ServerPlayer");
        }
    }
}

static void normalize_player_invulnerability(JNIEnv* jni, jobject player, bool client) {
    if (player == nullptr) {
        return;
    }
    bool entity_invulnerable = false;
    jint invulnerable_time = 0;
    bool abilities_invulnerable = false;
    if (g_window_title_cache.entity_invulnerable != nullptr) {
        entity_invulnerable = jni->GetBooleanField(
            player, g_window_title_cache.entity_invulnerable) == JNI_TRUE;
        if (entity_invulnerable) {
            jni->SetBooleanField(player, g_window_title_cache.entity_invulnerable,
                                 JNI_FALSE);
            static volatile LONG cleared = 0;
            if (InterlockedIncrement(&cleared) <= 8) {
                logf("PLAYER_INVULNERABLE_CLEAR role=%s", client ? "client" : "server");
            }
        }
    }
    if (g_window_title_cache.living_entity_invulnerable_time != nullptr) {
        invulnerable_time = jni->GetIntField(
            player, g_window_title_cache.living_entity_invulnerable_time);
        if (invulnerable_time > 10) {
            jni->SetIntField(player,
                             g_window_title_cache.living_entity_invulnerable_time, 0);
            invulnerable_time = 0;
            static volatile LONG cleared = 0;
            if (InterlockedIncrement(&cleared) <= 8) {
                logf("PLAYER_INVULNERABLE_TIME_CLEAR role=%s",
                     client ? "client" : "server");
            }
        }
    }
    if (g_window_title_cache.player_get_abilities != nullptr) {
        jobject abilities = jni->CallObjectMethod(
            player, g_window_title_cache.player_get_abilities);
        if (abilities != nullptr) {
            if (g_window_title_cache.abilities_invulnerable != nullptr) {
                abilities_invulnerable = jni->GetBooleanField(
                    abilities, g_window_title_cache.abilities_invulnerable) == JNI_TRUE;
            }
            jni->DeleteLocalRef(abilities);
        }
    }
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
        return;
    }
    if (entity_invulnerable || invulnerable_time > 0 || abilities_invulnerable) {
        static ULONGLONG last_client_log = 0;
        static ULONGLONG last_server_log = 0;
        ULONGLONG now = GetTickCount64();
        ULONGLONG& last = client ? last_client_log : last_server_log;
        if (last == 0 || now - last >= 30000) {
            logf("PLAYER_INVULNERABLE_STATE role=%s entity=%d time=%d abilities=%d",
                 client ? "client" : "server", entity_invulnerable ? 1 : 0,
                 invulnerable_time, abilities_invulnerable ? 1 : 0);
            last = now;
        }
    }
}

static std::string player_title_info(JNIEnv* jni, jobject player) {
    if (player == nullptr) {
        return "<uninitialized>";
    }
    jclass player_class = jni->GetObjectClass(player);
    if (player_class == nullptr) {
        return "<unavailable>";
    }
    jstring class_name = static_cast<jstring>(jni->CallObjectMethod(
        player_class, g_window_title_cache.class_get_name));
    std::string name;
    java_string_to_utf8(jni, class_name, name);
    if (name.empty()) {
        name = "<anonymous>";
    }
    // Use the base-class method id so a mod that swaps the player object's
    // class to a fake subclass cannot bypass the JVMTI health breakpoint.
    jfloat health = jni->CallNonvirtualFloatMethod(
        player, g_window_title_cache.living_entity_class,
        g_window_title_cache.living_entity_get_health);
    char suffix[96]{};
    snprintf(suffix, sizeof(suffix), " HP=%.2f", static_cast<double>(health));
    jni->DeleteLocalRef(class_name);
    jni->DeleteLocalRef(player_class);
    return name + suffix;
}

static LRESULT CALLBACK enforced_window_title_proc(HWND hwnd, UINT message,
                                                   WPARAM wparam, LPARAM lparam) {
    if (message == WM_SETTEXT) {
        std::wstring title;
        {
            std::lock_guard<std::mutex> lock(g_window_title_mutex);
            if (hwnd == g_window_title_hwnd) {
                title = g_window_title_text;
            }
        }
        if (!title.empty()) {
            lparam = reinterpret_cast<LPARAM>(title.c_str());
        }
    }
    if (g_window_title_original_proc == nullptr) {
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    return CallWindowProcW(g_window_title_original_proc, hwnd, message,
                           wparam, lparam);
}

static void install_window_title_subclass(HWND hwnd) {
    if (hwnd == nullptr || g_window_title_original_proc != nullptr ||
        !IsWindow(hwnd)) {
        return;
    }
    WNDPROC current = reinterpret_cast<WNDPROC>(
        GetWindowLongPtrW(hwnd, GWLP_WNDPROC));
    if (current == nullptr || current == enforced_window_title_proc) {
        return;
    }
    g_window_title_original_proc = current;
    LONG_PTR result = SetWindowLongPtrW(
        hwnd, GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(enforced_window_title_proc));
    if (result == 0 && GetLastError() != 0) {
        g_window_title_original_proc = nullptr;
        logf("WINDOW_TITLE subclass failed hwnd=%p error=%lu",
             hwnd, GetLastError());
        return;
    }
    logf("WINDOW_TITLE subclass active hwnd=%p previous=%p", hwnd, current);
}

struct SingleWindowGuardState {
    HWND main;
    DWORD process_id;
};

static BOOL CALLBACK hide_extra_process_windows(HWND hwnd, LPARAM parameter) {
    SingleWindowGuardState* state = reinterpret_cast<SingleWindowGuardState*>(parameter);
    if (hwnd == nullptr || hwnd == g_native_death_window ||
        hwnd == state->main || !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    DWORD process_id = 0;
    GetWindowThreadProcessId(hwnd, &process_id);
    if (process_id != state->process_id || hwnd == GetConsoleWindow()) {
        return TRUE;
    }
    wchar_t class_name[128]{};
    GetClassNameW(hwnd, class_name,
                  static_cast<int>(sizeof(class_name) / sizeof(class_name[0])));
    if (wcscmp(class_name, L"ConsoleWindowClass") == 0 ||
        wcscmp(class_name, L"IME") == 0 ||
        wcscmp(class_name, L"MSCTFIME UI") == 0 ||
        wcscmp(class_name, L"JvmtikillerParadoxOverlay") == 0) {
        return TRUE;
    }
    ShowWindow(hwnd, SW_HIDE);
    static volatile LONG hidden_count = 0;
    LONG count = InterlockedIncrement(&hidden_count);
    if (count <= 8 || count % 512 == 0) {
        wchar_t title[256]{};
        GetWindowTextW(hwnd, title,
                       static_cast<int>(sizeof(title) / sizeof(title[0])));
        logf("WINDOW_GUARD hidden hwnd=%p class=%ls title=%ls",
             hwnd, class_name, title);
    }
    return TRUE;
}

static void enforce_single_game_window(HWND main) {
    if (main == nullptr || !IsWindow(main)) {
        return;
    }
    SingleWindowGuardState state{main, GetCurrentProcessId()};
    EnumWindows(hide_extra_process_windows, reinterpret_cast<LPARAM>(&state));
    EnumChildWindows(main, hide_extra_process_windows, reinterpret_cast<LPARAM>(&state));
}

static void update_window_title_once(JNIEnv* jni) {
    refresh_player_defense_breakpoints(jni);
    if (!initialize_window_title_cache(jni)) {
        return;
    }
    jobject minecraft = jni->CallStaticObjectMethod(
        g_window_title_cache.minecraft_class,
        g_window_title_cache.minecraft_get_instance);
    if (minecraft == nullptr) {
        return;
    }
    jobject client_player = jni->GetObjectField(
        minecraft, g_window_title_cache.minecraft_player);
    static volatile LONG title_state_count = 0;
    if (InterlockedIncrement(&title_state_count) <= 8) {
        logf("WINDOW_TITLE state minecraft=%p client=%p",
             minecraft, client_player);
    }
    jobject window = jni->CallObjectMethod(
        minecraft, g_window_title_cache.minecraft_get_window);
    jlong window_handle = window == nullptr ? 0 : jni->CallLongMethod(
        window, g_window_title_cache.window_get_handle);
    jobject integrated_server = jni->CallObjectMethod(
        minecraft, g_window_title_cache.minecraft_get_singleplayer_server);
    jobject server_player = nullptr;
    if (integrated_server != nullptr) {
        jobject player_list = jni->CallObjectMethod(
            integrated_server, g_window_title_cache.server_get_player_list);
        if (player_list != nullptr) {
            jclass player_list_class = jni->GetObjectClass(player_list);
            jmethodID get_players = player_list_class == nullptr ? nullptr :
                    jni->GetMethodID(player_list_class, "m_11314_", "()Ljava/util/List;");
            if (get_players != nullptr) {
                jobject players = jni->CallObjectMethod(player_list, get_players);
                if (players != nullptr) {
                    jint player_count = jni->CallIntMethod(
                        players, g_window_title_cache.list_size);
                    if (player_count > 0) {
                        server_player = jni->CallObjectMethod(
                            players, g_window_title_cache.list_get, 0);
                    }
                    jni->DeleteLocalRef(players);
                }
            }
            if (player_list_class != nullptr) jni->DeleteLocalRef(player_list_class);
            jni->DeleteLocalRef(player_list);
        }
        if (server_player != nullptr &&
            g_window_title_cache.command_guard_register != nullptr &&
            (g_command_guard_server == nullptr ||
             jni->IsSameObject(g_command_guard_server, integrated_server) != JNI_TRUE)) {
            jobject server_global = jni->NewGlobalRef(integrated_server);
            if (server_global != nullptr) {
                if (g_command_guard_server != nullptr) {
                    jni->DeleteGlobalRef(g_command_guard_server);
                }
                g_command_guard_server = server_global;
                jni->CallStaticVoidMethod(g_window_title_cache.command_guard_class,
                                          g_window_title_cache.command_guard_register,
                                          integrated_server);
                logf("KILL_COMMAND_REREGISTER server=%p", integrated_server);
                if (jni->ExceptionCheck()) {
                    jni->ExceptionDescribe();
                    jni->ExceptionClear();
                }
            }
        }
        jni->DeleteLocalRef(integrated_server);
    }

    normalize_player_invulnerability(jni, client_player, true);
    normalize_player_invulnerability(jni, server_player, false);
    normalize_player_object_class(jni, client_player, true);
    normalize_player_object_class(jni, server_player, false);
    std::string client_info = player_title_info(jni, client_player);
    std::string server_info = player_title_info(jni, server_player);
    std::wstring title = L"JVMTIKiller | Client: " +
            utf8_to_wide(client_info.c_str()) + L" | Server: " +
            utf8_to_wide(server_info.c_str());
    HWND hwnd = nullptr;
    HMODULE glfw = GetModuleHandleW(L"glfw.dll");
    if (glfw != nullptr && window_handle != 0) {
        InterlockedExchangePointer(&g_glfw_window,
            reinterpret_cast<void*>(static_cast<std::uintptr_t>(window_handle)));
        using GetWin32WindowFunction = HWND(WINAPI*)(void*);
        auto get_win32_window = reinterpret_cast<GetWin32WindowFunction>(
            GetProcAddress(glfw, "glfwGetWin32Window"));
        if (get_win32_window != nullptr) {
            hwnd = get_win32_window(reinterpret_cast<void*>(
                static_cast<std::uintptr_t>(window_handle)));
        }
    }
    install_window_title_subclass(hwnd);
    enforce_single_game_window(hwnd);
    static ULONGLONG last_log = 0;
    ULONGLONG now = GetTickCount64();
    {
        std::lock_guard<std::mutex> lock(g_window_title_mutex);
        g_window_title_text = title;
        g_window_title_hwnd = hwnd;
    }
    if (hwnd != nullptr) {
        // Do not re-issue SetWindowText every 50 ms with an unchanged title:
        // that floods the window with WM_SETTEXT notifications and makes
        // capture/automation tools see a constantly changing window.
        static std::wstring last_applied_title;
        static HWND last_applied_hwnd = nullptr;
        if (last_applied_hwnd != hwnd || last_applied_title != title) {
            SetWindowTextW(hwnd, title.c_str());
            last_applied_hwnd = hwnd;
            last_applied_title = title;
        }
    } else {
        SetConsoleTitleW(title.c_str());
    }
    if (last_log == 0 || now - last_log >= 30000) {
        logf("WINDOW_TITLE title=%ls hwnd=%p", title.c_str(), hwnd);
        last_log = now;
    }
    if (client_player != nullptr) jni->DeleteLocalRef(client_player);
    if (server_player != nullptr) jni->DeleteLocalRef(server_player);
    if (window != nullptr) jni->DeleteLocalRef(window);
    jni->DeleteLocalRef(minecraft);
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
    }
}

static DWORD WINAPI window_title_worker(void*) {
    JNIEnv* jni = nullptr;
    jint attach_result = JNI_ERR;
    if (g_vm->functions->AttachCurrentThreadAsDaemon != nullptr) {
        attach_result = g_vm->AttachCurrentThreadAsDaemon(
            reinterpret_cast<void**>(&jni), nullptr);
    } else {
        attach_result = g_vm->AttachCurrentThread(
            reinterpret_cast<void**>(&jni), nullptr);
    }
    if (attach_result != JNI_OK || jni == nullptr) {
        logf("WINDOW_TITLE attach failed error=%d", attach_result);
        return 0;
    }
    logf("WINDOW_TITLE monitor active interval=50ms");
    while (g_installed) {
        update_window_title_once(jni);
        Sleep(50);
    }
    g_vm->DetachCurrentThread();
    return 0;
}

static void start_window_title_monitor() {
    if (g_window_title_started) {
        return;
    }
    HANDLE thread = CreateThread(nullptr, 0, window_title_worker, nullptr, 0, nullptr);
    if (thread == nullptr) {
        logf("WINDOW_TITLE monitor failed to start error=%lu", GetLastError());
        return;
    }
    g_window_title_started = true;
    CloseHandle(thread);
}

static void start_stack_profile_monitor() {
    if (g_stack_profiler_started) {
        return;
    }
    HANDLE thread = CreateThread(nullptr, 0, stack_profile_worker, nullptr, 0, nullptr);
    if (thread == nullptr) {
        logf("STACK_PROFILE monitor failed to start error=%lu", GetLastError());
        return;
    }
    g_stack_profiler_started = true;
    CloseHandle(thread);
}

// ---------------------------------------------------------------------------
// Right Ctrl -> /jvmtikiller forceKill
//
// A low-level keyboard hook posts a thread message; the hook thread then asks
// the client to send the same command a player would type.  The command runs
// on the server through the normal command dispatcher, so permissions and
// command behaviour are unchanged.  The hook never swallows the key.
// ---------------------------------------------------------------------------
static HHOOK g_force_kill_hotkey_hook = nullptr;
static DWORD g_force_kill_hotkey_thread = 0;
static bool g_force_kill_hotkey_hook_enabled = true;
static volatile LONG g_force_kill_hotkey_down = 0;
static volatile LONG g_force_kill_hotkey_started = 0;
static volatile LONG g_force_kill_hotkey_triggers = 0;
static volatile LONG g_force_kill_hotkey_failures = 0;
static std::mutex g_force_kill_hotkey_mutex;
static jclass g_force_kill_hotkey_bridge_class = nullptr;
static jmethodID g_force_kill_hotkey_trigger_method = nullptr;

static bool ensure_force_kill_hotkey_target(JNIEnv* jni) {
    std::lock_guard<std::mutex> lock(g_force_kill_hotkey_mutex);
    if (g_force_kill_hotkey_bridge_class != nullptr &&
        g_force_kill_hotkey_trigger_method != nullptr) {
        return true;
    }
    if (g_env == nullptr || jni == nullptr) {
        return false;
    }
    jclass bridge = find_loaded_class_global(
            g_env, jni,
            "Lwakaba/hiiro/jvmtikiller/client/ParadoxClientBridge;");
    if (bridge == nullptr) {
        return false;
    }
    jmethodID trigger = jni->GetStaticMethodID(
            bridge, "triggerForceKillFromNative", "()V");
    if (trigger == nullptr || jni->ExceptionCheck()) {
        if (jni->ExceptionCheck()) {
            jni->ExceptionClear();
        }
        jni->DeleteGlobalRef(bridge);
        return false;
    }
    g_force_kill_hotkey_bridge_class = bridge;
    g_force_kill_hotkey_trigger_method = trigger;
    logf("FORCE_KILL_HOTKEY bridge resolved");
    return true;
}

static void force_kill_hotkey_fire() {
    HWND foreground = GetForegroundWindow();
    DWORD foreground_process = 0;
    if (foreground != nullptr) {
        GetWindowThreadProcessId(foreground, &foreground_process);
    }
    if (foreground_process != GetCurrentProcessId()) {
        return;
    }
    if (g_vm == nullptr) {
        return;
    }
    JNIEnv* jni = nullptr;
    bool attached = false;
    jint rc = g_vm->GetEnv(reinterpret_cast<void**>(&jni), JNI_VERSION_1_8);
    if (rc == JNI_EDETACHED) {
        rc = g_vm->AttachCurrentThread(reinterpret_cast<void**>(&jni), nullptr);
        attached = rc == JNI_OK;
    }
    if (rc != JNI_OK || jni == nullptr) {
        const LONG failures = InterlockedIncrement(&g_force_kill_hotkey_failures);
        if (failures <= 8 || failures % 1024 == 0) {
            logf("FORCE_KILL_HOTKEY attach failed rc=%d failures=%ld",
                 rc, failures);
        }
        return;
    }
    bool triggered = false;
    if (ensure_force_kill_hotkey_target(jni)) {
        jni->CallStaticVoidMethod(
                g_force_kill_hotkey_bridge_class,
                g_force_kill_hotkey_trigger_method);
        if (jni->ExceptionCheck()) {
            jni->ExceptionClear();
            const LONG failures =
                    InterlockedIncrement(&g_force_kill_hotkey_failures);
            if (failures <= 8 || failures % 1024 == 0) {
                logf("FORCE_KILL_HOTKEY java call failed failures=%ld",
                     failures);
            }
        } else {
            triggered = true;
        }
    } else {
        const LONG failures =
                InterlockedIncrement(&g_force_kill_hotkey_failures);
        if (failures <= 8 || failures % 1024 == 0) {
            logf("FORCE_KILL_HOTKEY bridge not ready failures=%ld", failures);
        }
    }
    if (attached) {
        g_vm->DetachCurrentThread();
    }
    if (triggered) {
        const LONG count = InterlockedIncrement(&g_force_kill_hotkey_triggers);
        logf("FORCE_KILL_HOTKEY triggered=%ld", count);
    }
}

static LRESULT CALLBACK force_kill_keyboard_proc(
        int code, WPARAM wparam, LPARAM lparam) {
    if (code == HC_ACTION && lparam != 0) {
        const KBDLLHOOKSTRUCT* info =
                reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
        if (info != nullptr && info->vkCode == VK_RCONTROL) {
            if (wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN) {
                if (InterlockedCompareExchange(
                            &g_force_kill_hotkey_down, 1, 0) == 0) {
                    const DWORD thread = g_force_kill_hotkey_thread;
                    if (thread != 0) {
                        PostThreadMessageW(thread, WM_APP + 1, 0, 0);
                    }
                }
            } else if (wparam == WM_KEYUP || wparam == WM_SYSKEYUP) {
                InterlockedExchange(&g_force_kill_hotkey_down, 0);
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

static DWORD WINAPI force_kill_hotkey_worker(void*) {
    if (!g_force_kill_hotkey_hook_enabled) {
        logf("FORCE_KILL_HOTKEY hook disabled; polling only");
        g_force_kill_hotkey_thread = 0;
        return 0;
    }
    MSG message{};
    PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
    g_force_kill_hotkey_thread = GetCurrentThreadId();
    HMODULE module = nullptr;
    GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&force_kill_keyboard_proc), &module);
    HHOOK hook = SetWindowsHookExW(
            WH_KEYBOARD_LL, force_kill_keyboard_proc, module, 0);
    if (hook == nullptr) {
        logf("FORCE_KILL_HOTKEY hook failed error=%lu", GetLastError());
        g_force_kill_hotkey_thread = 0;
        return 0;
    }
    g_force_kill_hotkey_hook = hook;
    logf("FORCE_KILL_HOTKEY hook active key=VK_RCONTROL");
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (message.message == WM_APP + 1) {
            force_kill_hotkey_fire();
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    UnhookWindowsHookEx(hook);
    g_force_kill_hotkey_hook = nullptr;
    g_force_kill_hotkey_thread = 0;
    return 0;
}

// Independent fallback for environments that remove or replace the low-level
// keyboard hook.  Both the hook callback and this poller claim the same
// g_force_kill_hotkey_down edge, so a working hook does not double-trigger.
static DWORD WINAPI force_kill_hotkey_poll_worker(void*) {
    logf("FORCE_KILL_HOTKEY polling active key=VK_RCONTROL interval=10ms");
    while (g_installed) {
        const bool down =
                (GetAsyncKeyState(VK_RCONTROL) & 0x8000) != 0;
        if (down) {
            if (InterlockedCompareExchange(
                        &g_force_kill_hotkey_down, 1, 0) == 0) {
                force_kill_hotkey_fire();
            }
        } else {
            InterlockedExchange(&g_force_kill_hotkey_down, 0);
        }
        Sleep(10);
    }
    return 0;
}

static void start_force_kill_hotkey_monitor() {
    if (InterlockedCompareExchange(&g_force_kill_hotkey_started, 1, 0) != 0) {
        return;
    }
    HANDLE poll_thread = CreateThread(
            nullptr, 0, force_kill_hotkey_poll_worker, nullptr, 0, nullptr);
    if (poll_thread != nullptr) {
        CloseHandle(poll_thread);
    } else {
        logf("FORCE_KILL_HOTKEY polling failed to start error=%lu",
             GetLastError());
    }
    HANDLE thread = CreateThread(
            nullptr, 0, force_kill_hotkey_worker, nullptr, 0, nullptr);
    if (thread == nullptr) {
        logf("FORCE_KILL_HOTKEY failed to start error=%lu", GetLastError());
        return;
    }
    CloseHandle(thread);
}

static DWORD WINAPI self_heal_worker(void*) {
    JNIEnv* worker_jni = nullptr;
    bool worker_attached = false;
    if (g_vm != nullptr &&
        g_vm->GetEnv(reinterpret_cast<void**>(&worker_jni),
                     JNI_VERSION_1_8) == JNI_EDETACHED) {
        JavaVMAttachArgs args{};
        args.version = JNI_VERSION_1_8;
        args.name = const_cast<char*>("JVMTIKiller-SelfHeal");
        args.group = nullptr;
        if (g_vm->AttachCurrentThread(
                    reinterpret_cast<void**>(&worker_jni), &args) == JNI_OK) {
            worker_attached = true;
        }
    }
    ULONGLONG armed_at = GetTickCount64();
    logf("SELF_HEAL monitor armed delay=%llums interval=50ms",
         g_self_heal_delay_ms);
    bool first_cycle = true;
    while (g_installed) {
        ULONGLONG now = GetTickCount64();
        bool enforcing = now - armed_at >= g_self_heal_delay_ms &&
                now >= g_self_heal_suspended_until;
        if (enforcing) {
            __try {
                self_heal_once();
            } __except (heal_exception_filter(GetExceptionInformation())) {
                logf("SELF_HEAL monitor exception code=0x%08lX rip=%p",
                     g_heal_exception_code, reinterpret_cast<void*>(g_heal_exception_rip));
                break;
            }
            if (first_cycle) {
                logf("SELF_HEAL first cycle complete");
                first_cycle = false;
            }
        }
        Sleep(enforcing ? 50 : 10);
    }
    if (worker_attached) {
        g_vm->DetachCurrentThread();
    }
    return 0;
}

static void start_self_heal_monitor() {
    HANDLE thread = CreateThread(nullptr, 0, self_heal_worker, nullptr, 0, nullptr);
    if (thread == nullptr) {
        logf("SELF_HEAL monitor failed to start error=%lu", GetLastError());
        return;
    }
    CloseHandle(thread);
    logf("SELF_HEAL monitor active");
}

// A mod can replace or disable JVMTI callbacks through the JVM internals
// without going through the wrapped JVMTI table.  Restore both the callback
// pointer and the class-file-load event mode continuously for our own env.
// This does not touch any other environment's callbacks or event modes.
static DWORD WINAPI cflh_guard_worker(void*) {
    JNIEnv* guard_jni = nullptr;
    bool guard_attached = false;
    if (g_vm != nullptr &&
        g_vm->GetEnv(reinterpret_cast<void**>(&guard_jni),
                     JNI_VERSION_1_8) == JNI_EDETACHED) {
        JavaVMAttachArgs args{};
        args.version = JNI_VERSION_1_8;
        args.name = const_cast<char*>("JVMTIKiller-CFLHGuard");
        args.group = nullptr;
        if (g_vm->AttachCurrentThread(
                    reinterpret_cast<void**>(&guard_jni), &args) == JNI_OK) {
            guard_attached = true;
        }
    }
    logf("CFLH_GUARD thread armed interval=500ms");
    while (g_installed) {
        if (g_primary_callbacks_ready) {
            jvmtiError callbacks_error = original_set_callbacks(
                    g_env, &g_primary_callbacks,
                    static_cast<jint>(sizeof(g_primary_callbacks)));
            jvmtiError event_error = original_set_event_mode(
                    g_env, JVMTI_ENABLE,
                    JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
            jvmtiError breakpoint_error = original_set_event_mode(
                    g_env, JVMTI_ENABLE, JVMTI_EVENT_BREAKPOINT, nullptr);
            jvmtiError prepare_error = original_set_event_mode(
                    g_env, JVMTI_ENABLE, JVMTI_EVENT_CLASS_PREPARE, nullptr);
            const LONG count = InterlockedIncrement(&g_cflh_guard_restores);
            if (callbacks_error != JVMTI_ERROR_NONE ||
                event_error != JVMTI_ERROR_NONE ||
                breakpoint_error != JVMTI_ERROR_NONE ||
                prepare_error != JVMTI_ERROR_NONE || count <= 4 ||
                count % 1024 == 0) {
                logf("CFLH_GUARD restore count=%ld callbacks=%d cflh=%d breakpoint=%d prepare=%d",
                     count, callbacks_error, event_error,
                     breakpoint_error, prepare_error);
            }
        }
        Sleep(500);
    }
    if (guard_attached) {
        g_vm->DetachCurrentThread();
    }
    return 0;
}

static void start_cflh_guard_monitor() {
    HANDLE thread = CreateThread(
            nullptr, 0, cflh_guard_worker, nullptr, 0, nullptr);
    if (thread == nullptr) {
        logf("CFLH_GUARD failed to start error=%lu", GetLastError());
        return;
    }
    CloseHandle(thread);
    logf("CFLH_GUARD monitor active");
}

static bool parse_intercept_option(const char* options) {
    if (options == nullptr || *options == '\0') {
        return false;
    }
    std::string text(options);
    std::transform(text.begin(), text.end(), text.begin(),
        [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
    bool enabled = false;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t comma = text.find(',', start);
        std::string token = text.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start);
        while (!token.empty() &&
               std::isspace(static_cast<unsigned char>(token.front()))) {
            token.erase(token.begin());
        }
        while (!token.empty() &&
               std::isspace(static_cast<unsigned char>(token.back()))) {
            token.pop_back();
        }
        if (token == "intercept=1" || token == "intercept=true" ||
            token == "intercept=yes" || token == "intercept=on") {
            enabled = true;
        } else if (token == "intercept=0" || token == "intercept=false" ||
                   token == "intercept=no" || token == "intercept=off") {
            enabled = false;
        }
        if (comma == std::string::npos) {
            break;
        }
        start = comma + 1;
    }
    return enabled;
}

static bool parse_hotkey_hook_option(const char* options) {
    bool enabled = true;
    if (options == nullptr || *options == '\0') {
        return enabled;
    }
    std::string text(options);
    std::transform(text.begin(), text.end(), text.begin(),
        [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
    size_t start = 0;
    while (start <= text.size()) {
        const size_t comma = text.find(',', start);
        std::string token = text.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start);
        while (!token.empty() &&
               std::isspace(static_cast<unsigned char>(token.front()))) {
            token.erase(token.begin());
        }
        while (!token.empty() &&
               std::isspace(static_cast<unsigned char>(token.back()))) {
            token.pop_back();
        }
        if (token == "hook=0" || token == "hook=false" ||
            token == "hook=no" || token == "hook=off" ||
            token == "hotkeyhook=0" || token == "hotkeyhook=false" ||
            token == "hotkeyhook=no" || token == "hotkeyhook=off" ||
            token == "hotkey_hook=0" || token == "hotkey_hook=false" ||
            token == "hotkey_hook=no" || token == "hotkey_hook=off") {
            enabled = false;
        } else if (token == "hook=1" || token == "hook=true" ||
                   token == "hook=yes" || token == "hook=on" ||
                   token == "hotkeyhook=1" || token == "hotkeyhook=true" ||
                   token == "hotkeyhook=yes" || token == "hotkeyhook=on" ||
                   token == "hotkey_hook=1" || token == "hotkey_hook=true" ||
                   token == "hotkey_hook=yes" || token == "hotkey_hook=on") {
            enabled = true;
        }
        if (comma == std::string::npos) {
            break;
        }
        start = comma + 1;
    }
    return enabled;
}

static bool compute_intercept_enabled(JavaVM* vm) {
    bool enabled = g_agent_intercept;
    wchar_t value[16]{};
    const DWORD length = GetEnvironmentVariableW(
        L"JVMTIKILLER_INTERCEPT", value,
        static_cast<DWORD>(sizeof(value) / sizeof(value[0])));
    if (length > 0) {
        const wchar_t first = value[0];
        if (first == L'1' || first == L't' || first == L'T' ||
            first == L'y' || first == L'Y') {
            enabled = true;
        } else if (first == L'0' || first == L'f' || first == L'F' ||
                   first == L'n' || first == L'N') {
            enabled = false;
        }
    }
    JNIEnv* jni = nullptr;
    if (vm != nullptr &&
        vm->GetEnv(reinterpret_cast<void**>(&jni), JNI_VERSION_1_8) == JNI_OK &&
        jni != nullptr) {
        std::string property = system_property(jni, "jvmtikiller.intercept", false);
        if (!property.empty()) {
            std::transform(property.begin(), property.end(), property.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (property == "1" || property == "true" || property == "yes" ||
                property == "on") {
                enabled = true;
            } else if (property == "0" || property == "false" ||
                       property == "no" || property == "off") {
                enabled = false;
            }
        }
    }
    return enabled;
}

static jlong install_jvmti(bool log_class_hooks, bool log_all_jvmti, jlong self_heal_delay_ms) {
    std::lock_guard<std::mutex> lock(g_state_mutex);
    if (g_installed) {
        logf("INSTALL already active env=%p table=%p", g_env, g_table);
        return reinterpret_cast<jlong>(g_env);
    }
    g_log_class_hooks = log_class_hooks;
    g_log_all_jvmti = log_all_jvmti;
    g_self_heal_delay_ms = self_heal_delay_ms < 0 ? 0 : static_cast<ULONGLONG>(self_heal_delay_ms);
    if (g_vm == nullptr) {
        logf("INSTALL failed: JavaVM was not captured by Agent_OnLoad");
        return 0;
    }
    g_intercept_enabled = compute_intercept_enabled(g_vm);
    logf("INSTALL classHookLogging=%d allJvmtiLogging=%d selfHealDelayMs=%llu intercept=%d",
         g_log_class_hooks, g_log_all_jvmti, g_self_heal_delay_ms,
         g_intercept_enabled ? 1 : 0);

    jvmtiEnv* env = nullptr;
    jint rc = g_vm->GetEnv(reinterpret_cast<void**>(&env), JVMTI_VERSION_1_2);
    logf("INSTALL JavaVM::GetEnv JVMTI_VERSION_1_2 rc=%d env=%p",
         rc, env);
    if (rc != JNI_OK || env == nullptr || env->functions == nullptr) {
        logf("INSTALL failed: no usable JVMTI environment");
        return 0;
    }

    jvmtiInterface_1_* table = const_cast<jvmtiInterface_1_*>(env->functions);
    jvmtiPhase phase = JVMTI_PHASE_DEAD;
    jvmtiCapabilities current{};
    jvmtiCapabilities potential{};
    jvmtiError phase_error = table->GetPhase(env, &phase);
    jvmtiError current_error = table->GetCapabilities(env, &current);
    jvmtiError potential_error = table->GetPotentialCapabilities(env, &potential);
    logf("INSTALL env=%p functions=%p tableSize=%zu phase=%d phaseError=%d",
         env, table, sizeof(jvmtiInterface_1_), phase, phase_error);
    logf("INSTALL capabilities current[redefine=%u retransform=%u] potential[redefine=%u retransform=%u] errors=%d/%d",
         current.can_redefine_classes, current.can_retransform_classes,
         potential.can_redefine_classes, potential.can_retransform_classes,
         current_error, potential_error);
    if (phase == JVMTI_PHASE_LIVE) {
        configure_class_restore(g_vm);
        JNIEnv* jni = nullptr;
        if (g_vm->GetEnv(reinterpret_cast<void**>(&jni), JNI_VERSION_1_8) == JNI_OK) {
            install_jni_register_hook(jni);
        }
    } else {
        logf("RESTORE configuration deferred to VM_INIT");
    }

    const size_t wrap_count = sizeof(jvmti_wrap_infos) / sizeof(jvmti_wrap_infos[0]);
    for (const JvmtiWrapInfo& info : jvmti_wrap_infos) {
        void** slot = reinterpret_cast<void**>(
            reinterpret_cast<unsigned char*>(table) + info.offset);
        *info.original_slot = *slot;
        if (*info.original_slot == nullptr) {
            logf("INSTALL failed: JVMTI table entry %s is null", info.name);
            return 0;
        }
    }
    logf("INSTALL JVMTI wrappers prepared=%zu", wrap_count);
    logf("INSTALL original RetransformClasses=%p RedefineClasses=%p",
         original_retransform, original_redefine);
    logf("INSTALL hook     RetransformClasses=%p RedefineClasses=%p",
         hooked_retransform, hooked_redefine);

    DWORD old_protection = 0;
    if (!VirtualProtect(table, sizeof(jvmtiInterface_1_),
                        PAGE_EXECUTE_READWRITE, &old_protection)) {
        logf("INSTALL failed: VirtualProtect table error=%lu", GetLastError());
        return 0;
    }

    for (const JvmtiWrapInfo& info : jvmti_wrap_infos) {
        void** slot = reinterpret_cast<void**>(
            reinterpret_cast<unsigned char*>(table) + info.offset);
        exchange_slot(slot, info.wrapper);
    }

    DWORD ignored = 0;
    if (!VirtualProtect(table, sizeof(jvmtiInterface_1_), old_protection, &ignored)) {
        logf("INSTALL warning: failed to restore table protection error=%lu", GetLastError());
    }
    logf("INSTALL JVMTI table wrappers active=%zu", wrap_count);

    void* retransform_entry_hooked = patch_entry_with_trampoline(
        reinterpret_cast<void*>(original_retransform),
        reinterpret_cast<void*>(hooked_retransform), "RetransformClasses",
        &g_entry_hooks[g_entry_hook_count]);
    if (retransform_entry_hooked != nullptr) {
        original_retransform = reinterpret_cast<decltype(original_retransform)>(
            retransform_entry_hooked);
        ++g_entry_hook_count;
    }
    void* redefine_entry_hooked = patch_entry_with_trampoline(
        reinterpret_cast<void*>(original_redefine),
        reinterpret_cast<void*>(hooked_redefine), "RedefineClasses",
        &g_entry_hooks[g_entry_hook_count]);
    if (redefine_entry_hooked != nullptr) {
        original_redefine = reinterpret_cast<decltype(original_redefine)>(
            redefine_entry_hooked);
        ++g_entry_hook_count;
    }
    if (!retransform_entry_hooked || !redefine_entry_hooked) {
        logf("INSTALL warning: one or more entry hooks unavailable; table hooks remain active");
    }
    if (!hook_get_env_table()) {
        logf("INSTALL warning: JavaVM::GetEnv hook unavailable");
    }

    g_env = env;
    g_table = table;
    setup_class_byte_cache();
    void* callbacks_trampoline = patch_entry_with_trampoline(
        reinterpret_cast<void*>(original_set_callbacks),
        reinterpret_cast<void*>(hooked_set_callbacks), "SetEventCallbacks",
        &g_entry_hooks[g_entry_hook_count]);
    if (callbacks_trampoline != nullptr) {
        original_set_callbacks = reinterpret_cast<decltype(original_set_callbacks)>(
            callbacks_trampoline);
        ++g_entry_hook_count;
    }
    void* event_mode_trampoline = patch_entry_with_trampoline(
        reinterpret_cast<void*>(original_set_event_mode),
        reinterpret_cast<void*>(hooked_set_event_mode), "SetEventNotificationMode",
        &g_entry_hooks[g_entry_hook_count]);
    if (event_mode_trampoline != nullptr) {
        original_set_event_mode = reinterpret_cast<decltype(original_set_event_mode)>(
            event_mode_trampoline);
        ++g_entry_hook_count;
    }
    void* add_capabilities_trampoline = patch_entry_with_trampoline(
        reinterpret_cast<void*>(original_add_capabilities),
        reinterpret_cast<void*>(hooked_add_capabilities), "AddCapabilities",
        &g_entry_hooks[g_entry_hook_count]);
    if (add_capabilities_trampoline != nullptr) {
        original_add_capabilities = reinterpret_cast<decltype(original_add_capabilities)>(
            add_capabilities_trampoline);
        ++g_entry_hook_count;
    }
    void* get_capabilities_trampoline = patch_entry_with_trampoline(
        reinterpret_cast<void*>(original_get_capabilities),
        reinterpret_cast<void*>(hooked_get_capabilities), "GetCapabilities",
        &g_entry_hooks[g_entry_hook_count]);
    if (get_capabilities_trampoline != nullptr) {
        original_get_capabilities = reinterpret_cast<decltype(original_get_capabilities)>(
            get_capabilities_trampoline);
        ++g_entry_hook_count;
    }
    install_define_class_rewrite_hook();
    install_hidden_class_cflh_patch();
    g_installed = true;
    logf("JAVA_HEALTH_REWRITE armed helper=LivingEntity.jvmtikiller$getHealth");
    logf("INSTALL SUCCESS: JVMTI control acquired env=%p table=%p oldProtection=0x%08lX",
         env, table, old_protection);
    install_api_profiling_hooks();
    install_vm_redefine_guard();
    start_force_kill_hotkey_monitor();
    if (phase == JVMTI_PHASE_LIVE) {
        start_stack_profile_monitor();
        start_window_title_monitor();
        start_self_heal_monitor();
        start_cflh_guard_monitor();
    }
    return reinterpret_cast<jlong>(env);
}

// ---------------------------------------------------------------------------
// Shared player-model data, texture loader and CPU vertex builder used by the
// D3D11 overlay.  Nothing here touches Minecraft's OpenGL/GameRenderer pipeline.
// ---------------------------------------------------------------------------
struct ParadoxVertex {
    float x, y, z, w;
    float u, v;
    float shade;
};
static constexpr int kParadoxMaxVertices = 512;
static ParadoxVertex g_paradox_vertices[kParadoxMaxVertices]{};

struct ParadoxPart {
    float pivot_x, pivot_y, pivot_z;
    float min_x, min_y, min_z;
    float max_x, max_y, max_z;
    int tex_u, tex_v;
    int arm;
};

// Vanilla PlayerModel (non-slim) base parts: head, body, right_arm, left_arm,
// right_leg, left_leg.  Coordinates are in vanilla model pixels (Y grows down
// before LivingEntityRenderer's (-1,-1,1) flip) and UVs use the 64x64 skin
// layout.  The outer overlays (hat/jacket/sleeves/pants) are intentionally not
// drawn for this first pass.
static const ParadoxPart kParadoxParts[] = {
    {0.0f, 0.0f, 0.0f, -4.0f, -8.0f, -4.0f, 4.0f, 0.0f, 4.0f, 0, 0, 0},
    {0.0f, 0.0f, 0.0f, -4.0f, 0.0f, -2.0f, 4.0f, 12.0f, 2.0f, 16, 16, 0},
    {-5.0f, 2.0f, 0.0f, -3.0f, -2.0f, -2.0f, 1.0f, 10.0f, 2.0f, 40, 16, 1},
    {5.0f, 2.0f, 0.0f, -1.0f, -2.0f, -2.0f, 3.0f, 10.0f, 2.0f, 32, 48, -1},
    {-1.9f, 12.0f, 0.0f, -2.0f, 0.0f, -2.0f, 2.0f, 12.0f, 2.0f, 0, 16, 0},
    {1.9f, 12.0f, 0.0f, -2.0f, 0.0f, -2.0f, 2.0f, 12.0f, 2.0f, 16, 48, 0}
};

static std::atomic<int> g_paradox_active{0};
static std::atomic<double> g_paradox_x{0.0};
static std::atomic<double> g_paradox_y{0.0};
static std::atomic<double> g_paradox_z{0.0};
static std::atomic<float> g_paradox_yaw{0.0f};
static std::atomic<unsigned long long> g_paradox_summon_ms{0};

static constexpr float kParadoxPi = 3.14159265358979323846f;
static constexpr float kParadoxArmSwayRadians = 0.12f;
static constexpr float kParadoxArmSwaySpeed = 2.0f;
static constexpr float kParadoxTextureLayout = 64.0f;

static bool paradox_try_texture_path(const wchar_t* candidate,
                                     wchar_t* out, size_t out_chars) {
    if (candidate == nullptr || out == nullptr || out_chars == 0) {
        return false;
    }
    wchar_t full[2048]{};
    const DWORD length = GetFullPathNameW(candidate, 2048, full, nullptr);
    if (length == 0 || length >= 2048 ||
        GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    if (wcslen(full) + 1 > out_chars) {
        return false;
    }
    wcscpy_s(out, out_chars, full);
    return true;
}

static bool paradox_find_texture_path(wchar_t* out, size_t out_chars) {
    if (out == nullptr || out_chars == 0) {
        return false;
    }
    wchar_t env_path[1024]{};
    if (GetEnvironmentVariableW(L"JVMTIKILLER_PARADOX_TEXTURE",
                                env_path, 1024) > 0 &&
        paradox_try_texture_path(env_path, out, out_chars)) {
        return true;
    }
    HMODULE self = nullptr;
    if (GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&paradox_find_texture_path), &self) &&
        self != nullptr) {
        wchar_t dll_path[MAX_PATH]{};
        if (GetModuleFileNameW(self, dll_path, MAX_PATH) != 0) {
            wchar_t* slash = wcsrchr(dll_path, L'\\');
            if (slash != nullptr) {
                *slash = L'\0';
                static const wchar_t* relative_paths[] = {
                    L"\\..\\..\\..\\src\\main\\resources\\assets\\"
                    L"jvmtikiller\\textures\\entities\\paradox.png",
                    L"\\..\\..\\..\\resources\\assets\\"
                    L"jvmtikiller\\textures\\entities\\paradox.png",
                    L"\\..\\..\\..\\build\\resources\\main\\assets\\"
                    L"jvmtikiller\\textures\\entities\\paradox.png",
                    L"\\paradox.png"
                };
                for (const wchar_t* relative : relative_paths) {
                    wchar_t candidate[2048]{};
                    if (swprintf_s(candidate, L"%s%s", dll_path, relative) > 0 &&
                        paradox_try_texture_path(candidate, out, out_chars)) {
                        return true;
                    }
                }
            }
        }
    }
    static const wchar_t* cwd_paths[] = {
        L"src\\main\\resources\\assets\\jvmtikiller\\textures\\entities\\paradox.png",
        L"resources\\assets\\jvmtikiller\\textures\\entities\\paradox.png"
    };
    for (const wchar_t* relative : cwd_paths) {
        if (paradox_try_texture_path(relative, out, out_chars)) {
            return true;
        }
    }
    return false;
}

static bool paradox_decode_png(const wchar_t* path,
                               unsigned char** out_pixels,
                               unsigned int* out_width,
                               unsigned int* out_height) {
    if (path == nullptr || out_pixels == nullptr ||
        out_width == nullptr || out_height == nullptr) {
        return false;
    }
    *out_pixels = nullptr;
    *out_width = 0;
    *out_height = 0;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool com_initialized = (hr == S_OK || hr == S_FALSE);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        return false;
    }
    IWICImagingFactory* factory = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    unsigned char* pixels = nullptr;
    bool ok = false;
    do {
        hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                              CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&factory));
        if (FAILED(hr) || factory == nullptr) {
            break;
        }
        hr = factory->CreateDecoderFromFilename(
                path, nullptr, GENERIC_READ,
                WICDecodeMetadataCacheOnLoad, &decoder);
        if (FAILED(hr) || decoder == nullptr) {
            break;
        }
        hr = decoder->GetFrame(0, &frame);
        if (FAILED(hr) || frame == nullptr) {
            break;
        }
        UINT width = 0;
        UINT height = 0;
        hr = frame->GetSize(&width, &height);
        if (FAILED(hr) || width == 0 || height == 0 ||
            width > 8192 || height > 8192) {
            break;
        }
        hr = factory->CreateFormatConverter(&converter);
        if (FAILED(hr) || converter == nullptr) {
            break;
        }
        hr = converter->Initialize(
                frame, GUID_WICPixelFormat32bppRGBA,
                WICBitmapDitherTypeNone, nullptr, 0.0,
                WICBitmapPaletteTypeCustom);
        if (FAILED(hr)) {
            break;
        }
        const UINT stride = width * 4;
        const UINT bytes = stride * height;
        pixels = static_cast<unsigned char*>(malloc(bytes));
        if (pixels == nullptr) {
            break;
        }
        hr = converter->CopyPixels(nullptr, stride, bytes, pixels);
        if (FAILED(hr)) {
            break;
        }
        *out_pixels = pixels;
        *out_width = width;
        *out_height = height;
        pixels = nullptr;
        ok = true;
    } while (false);
    if (converter != nullptr) converter->Release();
    if (frame != nullptr) frame->Release();
    if (decoder != nullptr) decoder->Release();
    if (factory != nullptr) factory->Release();
    if (pixels != nullptr) free(pixels);
    if (com_initialized) {
        CoUninitialize();
    }
    return ok;
}

static void paradox_mat4_identity(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = 1.0f;
    m[5] = 1.0f;
    m[10] = 1.0f;
    m[15] = 1.0f;
}

static void paradox_mat4_multiply(float out[16], const float a[16],
                                  const float b[16]) {
    float result[16]{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a[k * 4 + row] * b[column * 4 + k];
            }
            result[column * 4 + row] = sum;
        }
    }
    memcpy(out, result, sizeof(result));
}

static void paradox_mat4_translation(float m[16],
                                     float x, float y, float z) {
    paradox_mat4_identity(m);
    m[12] = x;
    m[13] = y;
    m[14] = z;
}

static void paradox_mat4_rotation_y(float m[16], float radians) {
    const float c = cosf(radians);
    const float s = sinf(radians);
    paradox_mat4_identity(m);
    m[0] = c;
    m[2] = -s;
    m[8] = s;
    m[10] = c;
}

static void paradox_mat4_rotation_x(float m[16], float radians) {
    const float c = cosf(radians);
    const float s = sinf(radians);
    paradox_mat4_identity(m);
    m[5] = c;
    m[6] = s;
    m[9] = -s;
    m[10] = c;
}

static void paradox_mat4_rotation_z(float m[16], float radians) {
    const float c = cosf(radians);
    const float s = sinf(radians);
    paradox_mat4_identity(m);
    m[0] = c;
    m[1] = s;
    m[4] = -s;
    m[5] = c;
}

static void paradox_mat4_scale_xyz(float m[16],
                                   float x, float y, float z) {
    paradox_mat4_identity(m);
    m[0] = x;
    m[5] = y;
    m[10] = z;
}

static void paradox_emit_vertex(const float m[16], int* count,
                                float x, float y, float z,
                                float u, float v, float shade) {
    if (count == nullptr || *count >= kParadoxMaxVertices) {
        return;
    }
    const float clip_x = m[0] * x + m[4] * y + m[8] * z + m[12];
    const float clip_y = m[1] * x + m[5] * y + m[9] * z + m[13];
    const float clip_z = m[2] * x + m[6] * y + m[10] * z + m[14];
    const float clip_w = m[3] * x + m[7] * y + m[11] * z + m[15];
    ParadoxVertex& out = g_paradox_vertices[(*count)++];
    out.x = clip_x;
    out.y = clip_y;
    // D3D11 uses a 0..1 depth range; the shared matrices are OpenGL-style.
    out.z = (clip_z + clip_w) * 0.5f;
    out.w = clip_w;
    out.u = u / kParadoxTextureLayout;
    out.v = v / kParadoxTextureLayout;
    out.shade = shade;
}

static void paradox_emit_quad(
        const float m[16], int* count,
        const float px[8], const float py[8], const float pz[8],
        const int indices[4], const float u[4], const float v[4],
        float shade) {
    static const int triangle_order[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; ++i) {
        const int k = triangle_order[i];
        const int corner = indices[k];
        paradox_emit_vertex(m, count, px[corner], py[corner], pz[corner],
                            u[k], v[k], shade);
    }
}

// Replicates ModelPart.Cube's texture layout (texture units are skin pixels
// in the standard 64x64 player layout).  Mirroring is not needed because the
// non-slim PlayerModel gives every limb its own texture island.
static void paradox_emit_box(
        const float m[16], int* count,
        float min_x, float min_y, float min_z,
        float max_x, float max_y, float max_z,
        int tex_u, int tex_v) {
    const float width = max_x - min_x;
    const float height = max_y - min_y;
    const float depth = max_z - min_z;
    const float f4 = static_cast<float>(tex_u);
    const float f5 = f4 + depth;
    const float f6 = f5 + width;
    const float f7 = f6 + depth;
    const float f8 = f7 + width;
    const float f9 = f8 + depth;
    const float f10 = static_cast<float>(tex_v);
    const float f11 = f10 + depth;
    const float f12 = f11 + height;
    const float x0 = min_x / 16.0f;
    const float y0 = min_y / 16.0f;
    const float z0 = min_z / 16.0f;
    const float x1 = max_x / 16.0f;
    const float y1 = max_y / 16.0f;
    const float z1 = max_z / 16.0f;
    // v7, v, v1, v2, v3, v4, v5, v6 from ModelPart.Cube.
    const float px[8] = {x0, x1, x1, x0, x0, x1, x1, x0};
    const float py[8] = {y0, y0, y1, y1, y0, y0, y1, y1};
    const float pz[8] = {z0, z0, z0, z0, z1, z1, z1, z1};

    {
        const int idx[4] = {5, 4, 0, 1};
        const float u[4] = {f6, f5, f5, f6};
        const float v[4] = {f10, f10, f11, f11};
        paradox_emit_quad(m, count, px, py, pz, idx, u, v, 1.0f);
    }
    {
        const int idx[4] = {2, 3, 7, 6};
        const float u[4] = {f7, f6, f6, f7};
        const float v[4] = {f11, f11, f10, f10};
        paradox_emit_quad(m, count, px, py, pz, idx, u, v, 0.55f);
    }
    {
        const int idx[4] = {0, 4, 7, 3};
        const float u[4] = {f5, f4, f4, f5};
        const float v[4] = {f11, f11, f12, f12};
        paradox_emit_quad(m, count, px, py, pz, idx, u, v, 0.82f);
    }
    {
        const int idx[4] = {1, 0, 3, 2};
        const float u[4] = {f6, f5, f5, f6};
        const float v[4] = {f11, f11, f12, f12};
        paradox_emit_quad(m, count, px, py, pz, idx, u, v, 0.90f);
    }
    {
        const int idx[4] = {5, 1, 2, 6};
        const float u[4] = {f8, f6, f6, f8};
        const float v[4] = {f11, f11, f12, f12};
        paradox_emit_quad(m, count, px, py, pz, idx, u, v, 0.76f);
    }
    {
        const int idx[4] = {4, 5, 6, 7};
        const float u[4] = {f9, f8, f8, f9};
        const float v[4] = {f11, f11, f12, f12};
        paradox_emit_quad(m, count, px, py, pz, idx, u, v, 0.84f);
    }
}

static int paradox_build_vertices(
        const float projection[16], const float model_view[16],
        double entity_x, double entity_y, double entity_z, float yaw_degrees,
        double camera_x, double camera_y, double camera_z, double seconds) {
    int count = 0;
    float view_projection[16]{};
    paradox_mat4_multiply(view_projection, projection, model_view);

    float relative[16]{};
    paradox_mat4_translation(
            relative,
            static_cast<float>(entity_x - camera_x),
            static_cast<float>(entity_y - camera_y),
            static_cast<float>(entity_z - camera_z));
    float yaw[16]{};
    paradox_mat4_rotation_y(
            yaw,
            static_cast<float>((180.0 - static_cast<double>(yaw_degrees)) *
                               kParadoxPi / 180.0));
    float flip[16]{};
    paradox_mat4_scale_xyz(flip, -1.0f, -1.0f, 1.0f);
    float shift[16]{};
    paradox_mat4_translation(shift, 0.0f, -1.501f, 0.0f);

    float base[16]{};
    paradox_mat4_identity(base);
    paradox_mat4_multiply(base, base, relative);
    paradox_mat4_multiply(base, base, yaw);
    paradox_mat4_multiply(base, base, flip);
    paradox_mat4_multiply(base, base, shift);
    paradox_mat4_multiply(base, view_projection, base);

    // Both arms move outward together, then inward together: mirrored
    // rotations about the model-space Z axis (not front/back swing).
    // The swing is one-sided: 0 is the rest pose (arms flush with the torso)
    // and the angle only grows outward.  A symmetric sin() would rotate the
    // arms past vertical into the torso on its negative half-cycle.
    const float phase = static_cast<float>(seconds) * kParadoxArmSwaySpeed;
    const float arm_swing =
            kParadoxArmSwayRadians * (0.5f - 0.5f * cosf(phase));
    // Rotating about the shoulder pivot also pulls the arm's inner top corner
    // slightly toward the torso.  Slide the arm outward by exactly that much
    // so the boxes never intersect while abducting.
    const float arm_clearance_px =
            0.001f + 4.0f * sinf(arm_swing) + cosf(arm_swing) - 1.0f;
    for (const ParadoxPart& part : kParadoxParts) {
        float arm_offset = 0.0f;
        if (part.arm > 0) {
            arm_offset = -arm_clearance_px;
        } else if (part.arm < 0) {
            arm_offset = arm_clearance_px;
        }
        float translation[16]{};
        paradox_mat4_translation(
                translation,
                (part.pivot_x + arm_offset) / 16.0f,
                part.pivot_y / 16.0f,
                part.pivot_z / 16.0f);
        float rotation[16]{};
        if (part.arm > 0) {
            paradox_mat4_rotation_z(rotation, arm_swing);
        } else if (part.arm < 0) {
            paradox_mat4_rotation_z(rotation, -arm_swing);
        } else {
            paradox_mat4_identity(rotation);
        }
        float part_matrix[16]{};
        paradox_mat4_identity(part_matrix);
        paradox_mat4_multiply(part_matrix, part_matrix, translation);
        paradox_mat4_multiply(part_matrix, part_matrix, rotation);
        paradox_mat4_multiply(part_matrix, base, part_matrix);
        paradox_emit_box(part_matrix, &count,
                         part.min_x, part.min_y, part.min_z,
                         part.max_x, part.max_y, part.max_z,
                         part.tex_u, part.tex_v);
    }
    return count;
}

// ===========================================================================
// D3D11 topmost overlay (independent of Minecraft's OpenGL/GameRenderer path)
// ===========================================================================

static volatile LONG g_paradox_overlay_started = 0;
static volatile LONG g_paradox_camera_provider_ready = 0;
static jclass g_paradox_camera_class = nullptr;
static jmethodID g_paradox_fill_camera = nullptr;
static HWND g_paradox_overlay_hwnd = nullptr;
static HWND g_paradox_game_hwnd = nullptr;
static int g_paradox_overlay_width = 0;
static int g_paradox_overlay_height = 0;
static bool g_paradox_overlay_ready = false;
static bool g_paradox_overlay_jni_error_logged = false;
static ID3D11Device* g_paradox_d3d_device = nullptr;
static ID3D11DeviceContext* g_paradox_d3d_context = nullptr;
static IDXGISwapChain1* g_paradox_d3d_swapchain = nullptr;
static IDCompositionDevice* g_paradox_dcomp_device = nullptr;
static IDCompositionTarget* g_paradox_dcomp_target = nullptr;
static IDCompositionVisual* g_paradox_dcomp_visual = nullptr;
static ID3D11RenderTargetView* g_paradox_d3d_rtv = nullptr;
static ID3D11Texture2D* g_paradox_d3d_depth = nullptr;
static ID3D11DepthStencilView* g_paradox_d3d_dsv = nullptr;
static ID3D11VertexShader* g_paradox_d3d_vs = nullptr;
static ID3D11PixelShader* g_paradox_d3d_ps = nullptr;
static ID3D11InputLayout* g_paradox_d3d_layout = nullptr;
static ID3D11Buffer* g_paradox_d3d_vb = nullptr;
static ID3D11ShaderResourceView* g_paradox_d3d_srv = nullptr;
static ID3D11SamplerState* g_paradox_d3d_sampler = nullptr;
static ID3D11DepthStencilState* g_paradox_d3d_depth_state = nullptr;
static ID3D11RasterizerState* g_paradox_d3d_rasterizer = nullptr;

static constexpr wchar_t kParadoxOverlayClass[] = L"JvmtikillerParadoxOverlay";

static bool paradox_environment_enabled(const wchar_t* name) {
    wchar_t value[16]{};
    const DWORD length = GetEnvironmentVariableW(name, value, 16);
    return length > 0 && wcscmp(value, L"0") != 0;
}

static LRESULT CALLBACK paradox_overlay_proc(
        HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            BeginPaint(hwnd, &paint);
            EndPaint(hwnd, &paint);
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

static bool paradox_register_overlay_class() {
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = paradox_overlay_proc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = kParadoxOverlayClass;
    if (RegisterClassExW(&window_class) != 0) {
        return true;
    }
    return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

struct ParadoxGameWindowSearch {
    HWND hwnd;
    long area;
};

static BOOL CALLBACK paradox_enum_game_window(HWND hwnd, LPARAM lparam) {
    DWORD owner_pid = 0;
    GetWindowThreadProcessId(hwnd, &owner_pid);
    if (owner_pid != GetCurrentProcessId()) {
        return TRUE;
    }
    wchar_t class_name[64]{};
    if (GetClassNameW(hwnd, class_name, 64) == 0 ||
        wcscmp(class_name, L"GLFW30") != 0 ||
        !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    RECT client{};
    if (!GetClientRect(hwnd, &client)) {
        return TRUE;
    }
    const long area = (client.right - client.left) * (client.bottom - client.top);
    if (area <= 0) {
        return TRUE;
    }
    ParadoxGameWindowSearch* search =
            reinterpret_cast<ParadoxGameWindowSearch*>(lparam);
    if (area > search->area) {
        search->hwnd = hwnd;
        search->area = area;
    }
    return TRUE;
}

static HWND paradox_find_game_window() {
    ParadoxGameWindowSearch search{nullptr, 0};
    EnumWindows(paradox_enum_game_window, reinterpret_cast<LPARAM>(&search));
    return search.hwnd;
}

static bool paradox_d3d_create_size_resources(int width, int height) {
    if (g_paradox_d3d_device == nullptr || g_paradox_d3d_swapchain == nullptr ||
        width <= 0 || height <= 0) {
        return false;
    }
    ID3D11Texture2D* back_buffer = nullptr;
    HRESULT hr = g_paradox_d3d_swapchain->GetBuffer(
            0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back_buffer));
    if (FAILED(hr) || back_buffer == nullptr) {
        logf("PARADOX D3D11 GetBuffer failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    hr = g_paradox_d3d_device->CreateRenderTargetView(
            back_buffer, nullptr, &g_paradox_d3d_rtv);
    back_buffer->Release();
    if (FAILED(hr) || g_paradox_d3d_rtv == nullptr) {
        logf("PARADOX D3D11 CreateRenderTargetView failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    D3D11_TEXTURE2D_DESC depth_desc{};
    depth_desc.Width = static_cast<UINT>(width);
    depth_desc.Height = static_cast<UINT>(height);
    depth_desc.MipLevels = 1;
    depth_desc.ArraySize = 1;
    depth_desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depth_desc.SampleDesc.Count = 1;
    depth_desc.Usage = D3D11_USAGE_DEFAULT;
    depth_desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = g_paradox_d3d_device->CreateTexture2D(
            &depth_desc, nullptr, &g_paradox_d3d_depth);
    if (FAILED(hr) || g_paradox_d3d_depth == nullptr) {
        logf("PARADOX D3D11 depth texture failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    hr = g_paradox_d3d_device->CreateDepthStencilView(
            g_paradox_d3d_depth, nullptr, &g_paradox_d3d_dsv);
    if (FAILED(hr) || g_paradox_d3d_dsv == nullptr) {
        logf("PARADOX D3D11 depth view failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    g_paradox_overlay_width = width;
    g_paradox_overlay_height = height;
    return true;
}

static bool paradox_d3d_resize(int width, int height) {
    if (g_paradox_d3d_swapchain == nullptr || g_paradox_d3d_context == nullptr ||
        g_paradox_d3d_device == nullptr) {
        return false;
    }
    if (width == g_paradox_overlay_width &&
        height == g_paradox_overlay_height &&
        g_paradox_d3d_rtv != nullptr && g_paradox_d3d_dsv != nullptr) {
        return true;
    }
    g_paradox_d3d_context->OMSetRenderTargets(0, nullptr, nullptr);
    if (g_paradox_d3d_rtv != nullptr) {
        g_paradox_d3d_rtv->Release();
        g_paradox_d3d_rtv = nullptr;
    }
    if (g_paradox_d3d_dsv != nullptr) {
        g_paradox_d3d_dsv->Release();
        g_paradox_d3d_dsv = nullptr;
    }
    if (g_paradox_d3d_depth != nullptr) {
        g_paradox_d3d_depth->Release();
        g_paradox_d3d_depth = nullptr;
    }
    const HRESULT hr = g_paradox_d3d_swapchain->ResizeBuffers(
            2, static_cast<UINT>(width), static_cast<UINT>(height),
            DXGI_FORMAT_B8G8R8A8_UNORM, 0);
    if (FAILED(hr)) {
        logf("PARADOX D3D11 ResizeBuffers failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    g_paradox_overlay_width = 0;
    g_paradox_overlay_height = 0;
    return paradox_d3d_create_size_resources(width, height);
}

static bool paradox_d3d_compile_shaders() {
    static const char* vertex_source =
        "struct VSIn { float4 pos : POSITION; float2 uv : TEXCOORD0; "
        "float shade : TEXCOORD1; };\n"
        "struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; "
        "float shade : TEXCOORD1; };\n"
        "VSOut main(VSIn input) {\n"
        "    VSOut output;\n"
        "    output.pos = input.pos;\n"
        "    output.uv = input.uv;\n"
        "    output.shade = input.shade;\n"
        "    return output;\n"
        "}\n";
    static const char* pixel_source =
        "Texture2D uTexture : register(t0);\n"
        "SamplerState uSampler : register(s0);\n"
        "struct PSIn { float4 pos : SV_Position; float2 uv : TEXCOORD0; "
        "float shade : TEXCOORD1; };\n"
        "float4 main(PSIn input) : SV_Target {\n"
        "    float4 color = uTexture.Sample(uSampler, input.uv);\n"
        "    if (color.a < 0.05) discard;\n"
        "    return float4(color.rgb * input.shade, 1.0);\n"
        "}\n";
    ID3DBlob* vertex_blob = nullptr;
    ID3DBlob* pixel_blob = nullptr;
    ID3DBlob* errors = nullptr;
    HRESULT hr = D3DCompile(
            vertex_source, strlen(vertex_source), "paradox_vs", nullptr,
            nullptr, "main", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
            &vertex_blob, &errors);
    if (FAILED(hr) || vertex_blob == nullptr) {
        if (errors != nullptr) {
            logf("PARADOX D3D11 VS compile failed: %s",
                 static_cast<const char*>(errors->GetBufferPointer()));
            errors->Release();
        }
        return false;
    }
    if (errors != nullptr) {
        errors->Release();
        errors = nullptr;
    }
    hr = D3DCompile(
            pixel_source, strlen(pixel_source), "paradox_ps", nullptr,
            nullptr, "main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
            &pixel_blob, &errors);
    if (FAILED(hr) || pixel_blob == nullptr) {
        if (errors != nullptr) {
            logf("PARADOX D3D11 PS compile failed: %s",
                 static_cast<const char*>(errors->GetBufferPointer()));
            errors->Release();
        }
        vertex_blob->Release();
        return false;
    }
    if (errors != nullptr) {
        errors->Release();
        errors = nullptr;
    }
    hr = g_paradox_d3d_device->CreateVertexShader(
            vertex_blob->GetBufferPointer(), vertex_blob->GetBufferSize(),
            nullptr, &g_paradox_d3d_vs);
    if (FAILED(hr) || g_paradox_d3d_vs == nullptr) {
        logf("PARADOX D3D11 CreateVertexShader failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        vertex_blob->Release();
        pixel_blob->Release();
        return false;
    }
    D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
         static_cast<UINT>(offsetof(ParadoxVertex, x)),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
         static_cast<UINT>(offsetof(ParadoxVertex, u)),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0,
         static_cast<UINT>(offsetof(ParadoxVertex, shade)),
         D3D11_INPUT_PER_VERTEX_DATA, 0}
    };
    hr = g_paradox_d3d_device->CreateInputLayout(
            layout, static_cast<UINT>(sizeof(layout) / sizeof(layout[0])),
            vertex_blob->GetBufferPointer(), vertex_blob->GetBufferSize(),
            &g_paradox_d3d_layout);
    if (FAILED(hr) || g_paradox_d3d_layout == nullptr) {
        logf("PARADOX D3D11 CreateInputLayout failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        vertex_blob->Release();
        pixel_blob->Release();
        return false;
    }
    hr = g_paradox_d3d_device->CreatePixelShader(
            pixel_blob->GetBufferPointer(), pixel_blob->GetBufferSize(),
            nullptr, &g_paradox_d3d_ps);
    vertex_blob->Release();
    pixel_blob->Release();
    if (FAILED(hr) || g_paradox_d3d_ps == nullptr) {
        logf("PARADOX D3D11 CreatePixelShader failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    return true;
}

static bool paradox_d3d_create_texture() {
    wchar_t path[1024]{};
    unsigned char* pixels = nullptr;
    unsigned int width = 0;
    unsigned int height = 0;
    bool decoded = false;
    if (paradox_find_texture_path(path, 1024) &&
        paradox_decode_png(path, &pixels, &width, &height)) {
        decoded = true;
        logf("PARADOX D3D11 texture loaded path=%ls size=%ux%u",
             path, width, height);
    } else {
        width = 1;
        height = 1;
        pixels = static_cast<unsigned char*>(malloc(4));
        if (pixels == nullptr) {
            return false;
        }
        pixels[0] = 255;
        pixels[1] = 255;
        pixels[2] = 255;
        pixels[3] = 255;
        logf("PARADOX D3D11 texture fallback=white");
    }
    D3D11_TEXTURE2D_DESC texture_desc{};
    texture_desc.Width = width;
    texture_desc.Height = height;
    texture_desc.MipLevels = 1;
    texture_desc.ArraySize = 1;
    texture_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture_desc.SampleDesc.Count = 1;
    texture_desc.Usage = D3D11_USAGE_IMMUTABLE;
    texture_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial_data{};
    initial_data.pSysMem = pixels;
    initial_data.SysMemPitch = width * 4;
    ID3D11Texture2D* texture = nullptr;
    HRESULT hr = g_paradox_d3d_device->CreateTexture2D(
            &texture_desc, &initial_data, &texture);
    free(pixels);
    if (FAILED(hr) || texture == nullptr) {
        logf("PARADOX D3D11 CreateTexture2D failed hr=0x%08lX decoded=%d",
             static_cast<unsigned long>(hr), decoded ? 1 : 0);
        return false;
    }
    hr = g_paradox_d3d_device->CreateShaderResourceView(
            texture, nullptr, &g_paradox_d3d_srv);
    texture->Release();
    if (FAILED(hr) || g_paradox_d3d_srv == nullptr) {
        logf("PARADOX D3D11 CreateShaderResourceView failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    return true;
}

static bool paradox_d3d_initialize(HWND overlay_hwnd, int width, int height) {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    HRESULT hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            levels, static_cast<UINT>(sizeof(levels) / sizeof(levels[0])),
            D3D11_SDK_VERSION, &g_paradox_d3d_device, nullptr,
            &g_paradox_d3d_context);
    if (hr == E_INVALIDARG) {
        D3D_FEATURE_LEVEL fallback_levels[] = {
            D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0
        };
        hr = D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                fallback_levels, 3, D3D11_SDK_VERSION,
                &g_paradox_d3d_device, nullptr, &g_paradox_d3d_context);
    }
    if (FAILED(hr) || g_paradox_d3d_device == nullptr ||
        g_paradox_d3d_context == nullptr) {
        logf("PARADOX D3D11CreateDevice failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    IDXGIDevice* dxgi_device = nullptr;
    hr = g_paradox_d3d_device->QueryInterface(
            __uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgi_device));
    if (FAILED(hr) || dxgi_device == nullptr) {
        logf("PARADOX QueryInterface(IDXGIDevice) failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    IDXGIAdapter* adapter = nullptr;
    hr = dxgi_device->GetAdapter(&adapter);
    IDXGIFactory2* factory = nullptr;
    if (SUCCEEDED(hr) && adapter != nullptr) {
        hr = adapter->GetParent(
                __uuidof(IDXGIFactory2), reinterpret_cast<void**>(&factory));
    }
    if (adapter != nullptr) adapter->Release();
    if (FAILED(hr) || factory == nullptr) {
        logf("PARADOX GetParent(IDXGIFactory2) failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        dxgi_device->Release();
        return false;
    }
    DXGI_SWAP_CHAIN_DESC1 swap_desc{};
    swap_desc.Width = static_cast<UINT>(width);
    swap_desc.Height = static_cast<UINT>(height);
    swap_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    swap_desc.SampleDesc.Count = 1;
    swap_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swap_desc.BufferCount = 2;
    swap_desc.Scaling = DXGI_SCALING_STRETCH;
    swap_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swap_desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    hr = factory->CreateSwapChainForComposition(
            g_paradox_d3d_device, &swap_desc, nullptr,
            &g_paradox_d3d_swapchain);
    factory->Release();
    if (FAILED(hr) || g_paradox_d3d_swapchain == nullptr) {
        logf("PARADOX CreateSwapChainForComposition failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        dxgi_device->Release();
        return false;
    }
    hr = DCompositionCreateDevice(
            dxgi_device, __uuidof(IDCompositionDevice),
            reinterpret_cast<void**>(&g_paradox_dcomp_device));
    dxgi_device->Release();
    if (FAILED(hr) || g_paradox_dcomp_device == nullptr) {
        logf("PARADOX DCompositionCreateDevice failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    hr = g_paradox_dcomp_device->CreateTargetForHwnd(
            overlay_hwnd, TRUE, &g_paradox_dcomp_target);
    if (SUCCEEDED(hr)) {
        hr = g_paradox_dcomp_device->CreateVisual(&g_paradox_dcomp_visual);
    }
    if (SUCCEEDED(hr) && g_paradox_dcomp_visual != nullptr) {
        hr = g_paradox_dcomp_visual->SetContent(g_paradox_d3d_swapchain);
    }
    if (SUCCEEDED(hr) && g_paradox_dcomp_target != nullptr &&
        g_paradox_dcomp_visual != nullptr) {
        hr = g_paradox_dcomp_target->SetRoot(g_paradox_dcomp_visual);
    }
    if (SUCCEEDED(hr) && g_paradox_dcomp_device != nullptr) {
        hr = g_paradox_dcomp_device->Commit();
    }
    if (FAILED(hr)) {
        logf("PARADOX DirectComposition setup failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    if (!paradox_d3d_compile_shaders() || !paradox_d3d_create_texture()) {
        return false;
    }
    D3D11_BUFFER_DESC buffer_desc{};
    buffer_desc.ByteWidth = sizeof(ParadoxVertex) * kParadoxMaxVertices;
    buffer_desc.Usage = D3D11_USAGE_DYNAMIC;
    buffer_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    buffer_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = g_paradox_d3d_device->CreateBuffer(
            &buffer_desc, nullptr, &g_paradox_d3d_vb);
    if (FAILED(hr) || g_paradox_d3d_vb == nullptr) {
        logf("PARADOX D3D11 vertex buffer failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    D3D11_SAMPLER_DESC sampler_desc{};
    sampler_desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler_desc.MaxLOD = D3D11_FLOAT32_MAX;
    hr = g_paradox_d3d_device->CreateSamplerState(
            &sampler_desc, &g_paradox_d3d_sampler);
    if (FAILED(hr) || g_paradox_d3d_sampler == nullptr) {
        logf("PARADOX D3D11 sampler failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    D3D11_DEPTH_STENCIL_DESC depth_state_desc{};
    depth_state_desc.DepthEnable = TRUE;
    depth_state_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth_state_desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    depth_state_desc.StencilEnable = FALSE;
    hr = g_paradox_d3d_device->CreateDepthStencilState(
            &depth_state_desc, &g_paradox_d3d_depth_state);
    if (FAILED(hr) || g_paradox_d3d_depth_state == nullptr) {
        logf("PARADOX D3D11 depth state failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    D3D11_RASTERIZER_DESC rasterizer_desc{};
    rasterizer_desc.FillMode = D3D11_FILL_SOLID;
    rasterizer_desc.CullMode = D3D11_CULL_NONE;
    rasterizer_desc.DepthClipEnable = TRUE;
    hr = g_paradox_d3d_device->CreateRasterizerState(
            &rasterizer_desc, &g_paradox_d3d_rasterizer);
    if (FAILED(hr) || g_paradox_d3d_rasterizer == nullptr) {
        logf("PARADOX D3D11 rasterizer failed hr=0x%08lX",
             static_cast<unsigned long>(hr));
        return false;
    }
    if (!paradox_d3d_create_size_resources(width, height)) {
        return false;
    }
    return true;
}

static bool paradox_create_overlay(HWND game_hwnd) {
    RECT client{};
    if (!GetClientRect(game_hwnd, &client)) {
        return false;
    }
    POINT origin{0, 0};
    if (!ClientToScreen(game_hwnd, &origin)) {
        return false;
    }
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0 || !paradox_register_overlay_class()) {
        return false;
    }
    // True cross-process click-through needs WS_EX_LAYERED together with
    // WS_EX_TRANSPARENT.  WS_EX_TRANSPARENT alone (or WM_NCHITTEST returning
    // HTTRANSPARENT) only lets input through to windows on the same thread,
    // which the game window is not: the overlay thread would otherwise keep
    // the mouse clicks and the player could not operate the game.
    const DWORD ex_style = WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED |
            WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
            WS_EX_TOPMOST;
    g_paradox_overlay_hwnd = CreateWindowExW(
            ex_style, kParadoxOverlayClass, L"", WS_POPUP,
            origin.x, origin.y, width, height, game_hwnd, nullptr,
            GetModuleHandleW(nullptr), nullptr);
    if (g_paradox_overlay_hwnd == nullptr) {
        logf("PARADOX overlay CreateWindowExW failed error=%lu", GetLastError());
        return false;
    }
    // A layered window stays invisible until its layered attributes are set;
    // alpha 255 keeps the DirectComposition swap chain in charge of per-pixel
    // alpha and transparency.
    if (!SetLayeredWindowAttributes(
                g_paradox_overlay_hwnd, 0, 255, LWA_ALPHA)) {
        logf("PARADOX overlay SetLayeredWindowAttributes failed error=%lu",
             GetLastError());
    }
    g_paradox_game_hwnd = game_hwnd;
    if (!paradox_d3d_initialize(g_paradox_overlay_hwnd, width, height)) {
        return false;
    }
    g_paradox_overlay_ready = true;
    g_paradox_overlay_width = width;
    g_paradox_overlay_height = height;
    logf("PARADOX D3D11 overlay ready hwnd=%p gameHwnd=%p size=%dx%d",
         g_paradox_overlay_hwnd, game_hwnd, width, height);
    return true;
}

static void paradox_overlay_hide() {
    if (g_paradox_overlay_hwnd != nullptr &&
        IsWindowVisible(g_paradox_overlay_hwnd)) {
        ShowWindow(g_paradox_overlay_hwnd, SW_HIDE);
    }
}

static bool paradox_overlay_read_camera(
        JNIEnv* jni, jdoubleArray array, jdouble out[10]) {
    if (InterlockedCompareExchange(
            &g_paradox_camera_provider_ready, 0, 0) == 0 ||
        g_paradox_camera_class == nullptr || g_paradox_fill_camera == nullptr) {
        return false;
    }
    const jboolean ok = jni->CallStaticBooleanMethod(
            g_paradox_camera_class, g_paradox_fill_camera, array);
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
        if (!g_paradox_overlay_jni_error_logged) {
            logf("PARADOX camera provider threw an exception");
            g_paradox_overlay_jni_error_logged = true;
        }
        return false;
    }
    if (!ok) {
        return false;
    }
    jni->GetDoubleArrayRegion(array, 0, 10, out);
    if (jni->ExceptionCheck()) {
        jni->ExceptionClear();
        return false;
    }
    return true;
}

static void paradox_overlay_build_camera_matrices(
        const jdouble camera[7], float model_view[16], float projection[16]) {
    const float fov_radians =
            static_cast<float>(camera[5] * static_cast<double>(kParadoxPi) /
                               180.0);
    float aspect = static_cast<float>(camera[6]);
    if (aspect <= 0.0f) {
        aspect = 1.0f;
    }
    const float focal = 1.0f / tanf(fov_radians * 0.5f);
    const float near_plane = 0.05f;
    const float far_plane = 1024.0f;
    memset(projection, 0, 16 * sizeof(float));
    projection[0] = focal / aspect;
    projection[5] = focal;
    projection[10] = (far_plane + near_plane) / (near_plane - far_plane);
    projection[11] = -1.0f;
    projection[14] =
            (2.0f * far_plane * near_plane) / (near_plane - far_plane);
    float pitch[16]{};
    float yaw[16]{};
    paradox_mat4_rotation_x(
            pitch, static_cast<float>(
                           camera[3] * static_cast<double>(kParadoxPi) / 180.0));
    paradox_mat4_rotation_y(
            yaw, static_cast<float>(
                         (camera[4] + 180.0) *
                         static_cast<double>(kParadoxPi) / 180.0));
    paradox_mat4_multiply(model_view, pitch, yaw);
}

static void paradox_overlay_render_model(const jdouble camera[7]) {
    if (!g_paradox_overlay_ready) {
        return;
    }
    float model_view[16]{};
    float projection[16]{};
    paradox_overlay_build_camera_matrices(camera, model_view, projection);
    const double entity_x = g_paradox_x.load(std::memory_order_relaxed);
    const double entity_y = g_paradox_y.load(std::memory_order_relaxed);
    const double entity_z = g_paradox_z.load(std::memory_order_relaxed);
    const float entity_yaw = g_paradox_yaw.load(std::memory_order_relaxed);
    const unsigned long long start =
            g_paradox_summon_ms.load(std::memory_order_relaxed);
    const unsigned long long now =
            static_cast<unsigned long long>(GetTickCount64());
    const double seconds = now >= start ? (now - start) / 1000.0 : 0.0;
    const int vertex_count = paradox_build_vertices(
            projection, model_view,
            entity_x, entity_y, entity_z, entity_yaw,
            camera[0], camera[1], camera[2], seconds);
    if (vertex_count <= 0) {
        return;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    HRESULT hr = g_paradox_d3d_context->Map(
            g_paradox_d3d_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr) || mapped.pData == nullptr) {
        return;
    }
    memcpy(mapped.pData, g_paradox_vertices,
           static_cast<size_t>(vertex_count) * sizeof(ParadoxVertex));
    g_paradox_d3d_context->Unmap(g_paradox_d3d_vb, 0);

    const float clear_color[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    g_paradox_d3d_context->ClearRenderTargetView(
            g_paradox_d3d_rtv, clear_color);
    g_paradox_d3d_context->ClearDepthStencilView(
            g_paradox_d3d_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    ID3D11RenderTargetView* render_targets[1] = {g_paradox_d3d_rtv};
    g_paradox_d3d_context->OMSetRenderTargets(1, render_targets,
                                               g_paradox_d3d_dsv);
    g_paradox_d3d_context->OMSetDepthStencilState(
            g_paradox_d3d_depth_state, 0);
    g_paradox_d3d_context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    g_paradox_d3d_context->RSSetState(g_paradox_d3d_rasterizer);
    D3D11_VIEWPORT viewport{};
    viewport.Width = static_cast<FLOAT>(g_paradox_overlay_width);
    viewport.Height = static_cast<FLOAT>(g_paradox_overlay_height);
    viewport.MaxDepth = 1.0f;
    g_paradox_d3d_context->RSSetViewports(1, &viewport);
    g_paradox_d3d_context->IASetInputLayout(g_paradox_d3d_layout);
    g_paradox_d3d_context->IASetPrimitiveTopology(
            D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT stride = sizeof(ParadoxVertex);
    UINT offset = 0;
    ID3D11Buffer* vertex_buffers[1] = {g_paradox_d3d_vb};
    g_paradox_d3d_context->IASetVertexBuffers(
            0, 1, vertex_buffers, &stride, &offset);
    g_paradox_d3d_context->VSSetShader(g_paradox_d3d_vs, nullptr, 0);
    g_paradox_d3d_context->PSSetShader(g_paradox_d3d_ps, nullptr, 0);
    ID3D11ShaderResourceView* views[1] = {g_paradox_d3d_srv};
    g_paradox_d3d_context->PSSetShaderResources(0, 1, views);
    ID3D11SamplerState* samplers[1] = {g_paradox_d3d_sampler};
    g_paradox_d3d_context->PSSetSamplers(0, 1, samplers);
    g_paradox_d3d_context->Draw(static_cast<UINT>(vertex_count), 0);
}

static DWORD WINAPI paradox_overlay_worker(void*) {
    JNIEnv* jni = nullptr;
    if (g_vm == nullptr ||
        g_vm->AttachCurrentThreadAsDaemon(
                reinterpret_cast<void**>(&jni), nullptr) != JNI_OK ||
        jni == nullptr) {
        logf("PARADOX overlay thread could not attach to JVM");
        return 0;
    }
    const bool auto_test = paradox_environment_enabled(
            L"JVMTIKILLER_PARADOX_AUTOTEST");
    bool auto_test_done = false;
    jdoubleArray camera_array = jni->NewDoubleArray(10);
    if (camera_array == nullptr) {
        if (jni->ExceptionCheck()) jni->ExceptionClear();
        logf("PARADOX overlay thread could not allocate camera array");
        return 0;
    }
    while (true) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const bool active =
                g_paradox_active.load(std::memory_order_acquire) != 0;
        const bool need_camera = active || (auto_test && !auto_test_done);
        if (!need_camera) {
            paradox_overlay_hide();
            Sleep(16);
            continue;
        }
        jdouble camera[10]{};
        if (!paradox_overlay_read_camera(jni, camera_array, camera)) {
            paradox_overlay_hide();
            Sleep(16);
            continue;
        }
        if (auto_test && !auto_test_done &&
            (camera[0] != 0.0 || camera[1] != 0.0 || camera[2] != 0.0)) {
            const double yaw_radians =
                    camera[4] * static_cast<double>(kParadoxPi) / 180.0;
            const double dx = -sin(yaw_radians) * 3.0;
            const double dz = cos(yaw_radians) * 3.0;
            g_paradox_x.store(camera[7] + dx, std::memory_order_relaxed);
            g_paradox_y.store(camera[8], std::memory_order_relaxed);
            g_paradox_z.store(camera[9] + dz, std::memory_order_relaxed);
            g_paradox_yaw.store(
                    static_cast<float>(camera[4] + 180.0),
                    std::memory_order_relaxed);
            g_paradox_summon_ms.store(
                    static_cast<unsigned long long>(GetTickCount64()),
                    std::memory_order_relaxed);
            g_paradox_active.store(1, std::memory_order_release);
            auto_test_done = true;
            logf("PARADOX autotest summon world=(%.3f, %.3f, %.3f) yaw=%.1f",
                 camera[7] + dx, camera[8], camera[9] + dz,
                 camera[4] + 180.0);
        }
        const HWND game_hwnd = paradox_find_game_window();
        if (game_hwnd == nullptr) {
            paradox_overlay_hide();
            Sleep(16);
            continue;
        }
        if (!g_paradox_overlay_ready) {
            if (!paradox_create_overlay(game_hwnd)) {
                logf("PARADOX overlay creation failed");
                paradox_overlay_hide();
                Sleep(250);
                continue;
            }
        }
        if (!IsWindow(g_paradox_game_hwnd) || !IsWindowVisible(game_hwnd) ||
            IsIconic(game_hwnd)) {
            paradox_overlay_hide();
            Sleep(16);
            continue;
        }
        const HWND foreground = GetForegroundWindow();
        if (foreground != game_hwnd && foreground != g_paradox_overlay_hwnd) {
            paradox_overlay_hide();
            Sleep(16);
            continue;
        }
        RECT client{};
        if (!GetClientRect(game_hwnd, &client)) {
            paradox_overlay_hide();
            Sleep(16);
            continue;
        }
        POINT origin{0, 0};
        ClientToScreen(game_hwnd, &origin);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;
        if (width <= 0 || height <= 0 ||
            !paradox_d3d_resize(width, height)) {
            paradox_overlay_hide();
            Sleep(16);
            continue;
        }
        SetWindowPos(g_paradox_overlay_hwnd, HWND_TOPMOST,
                     origin.x, origin.y, width, height,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        paradox_overlay_render_model(camera);
        if (g_paradox_d3d_swapchain != nullptr) {
            g_paradox_d3d_swapchain->Present(1, 0);
        }
        Sleep(1);
    }
}

static void paradox_start_overlay_thread() {
    if (InterlockedCompareExchange(&g_paradox_overlay_started, 1, 0) == 0) {
        HANDLE thread = CreateThread(
                nullptr, 0, paradox_overlay_worker, nullptr, 0, nullptr);
        if (thread == nullptr) {
            InterlockedExchange(&g_paradox_overlay_started, 0);
            logf("PARADOX overlay CreateThread failed error=%lu", GetLastError());
        } else {
            CloseHandle(thread);
            logf("PARADOX overlay thread started");
        }
    }
}

static void JNICALL native_set_paradox_camera_provider(
        JNIEnv* jni, jclass, jclass provider_class) {
    if (jni == nullptr || provider_class == nullptr) {
        return;
    }
    jmethodID method = jni->GetStaticMethodID(
            provider_class, "fillCamera", "([D)Z");
    if (method == nullptr) {
        if (jni->ExceptionCheck()) jni->ExceptionClear();
        logf("PARADOX camera provider method missing");
        return;
    }
    jclass global = static_cast<jclass>(jni->NewGlobalRef(provider_class));
    if (global == nullptr) {
        logf("PARADOX camera provider global ref failed");
        return;
    }
    if (g_paradox_camera_class != nullptr) {
        jni->DeleteGlobalRef(g_paradox_camera_class);
    }
    g_paradox_camera_class = global;
    g_paradox_fill_camera = method;
    InterlockedExchange(&g_paradox_camera_provider_ready, 1);
    logf("PARADOX camera provider registered");
    paradox_start_overlay_thread();
}

static void JNICALL native_summon_tai_chi_paradoxist(
        JNIEnv*, jclass, jdouble x, jdouble y, jdouble z, jfloat yaw) {
    g_paradox_x.store(static_cast<double>(x), std::memory_order_relaxed);
    g_paradox_y.store(static_cast<double>(y), std::memory_order_relaxed);
    g_paradox_z.store(static_cast<double>(z), std::memory_order_relaxed);
    g_paradox_yaw.store(static_cast<float>(yaw), std::memory_order_relaxed);
    g_paradox_summon_ms.store(
            static_cast<unsigned long long>(GetTickCount64()),
            std::memory_order_relaxed);
    g_paradox_active.store(1, std::memory_order_release);
    logf("PARADOX summon world=(%.3f, %.3f, %.3f) yaw=%.1f",
         static_cast<double>(x), static_cast<double>(y),
         static_cast<double>(z), static_cast<double>(yaw));
    paradox_start_overlay_thread();
}

extern "C" JNIEXPORT jint JNICALL Agent_OnLoad(JavaVM* vm, char* options, void*) {
    init_log_file();
    g_vm = vm;
    g_agent_intercept = parse_intercept_option(options);
    g_force_kill_hotkey_hook_enabled = parse_hotkey_hook_option(options);
    wchar_t hotkey_hook_value[16]{};
    const DWORD hotkey_hook_length = GetEnvironmentVariableW(
            L"JVMTIKILLER_HOTKEY_HOOK", hotkey_hook_value,
            static_cast<DWORD>(sizeof(hotkey_hook_value) /
                               sizeof(hotkey_hook_value[0])));
    if (hotkey_hook_length > 0) {
        const wchar_t first = hotkey_hook_value[0];
        if (first == L'0' || first == L'f' || first == L'F' ||
            first == L'n' || first == L'N') {
            g_force_kill_hotkey_hook_enabled = false;
        } else if (first == L'1' || first == L't' || first == L'T' ||
                   first == L'y' || first == L'Y') {
            g_force_kill_hotkey_hook_enabled = true;
        }
    }
    logf("Agent_OnLoad JavaVM=%p options=%s intercept=%d hotkeyHook=%d", vm,
         options == nullptr ? "<none>" : options, g_agent_intercept ? 1 : 0,
         g_force_kill_hotkey_hook_enabled ? 1 : 0);
    jlong installed = install_jvmti(false, false, 5000);
    if (installed == 0) {
        logf("Agent_OnLoad failed");
        return JNI_ERR;
    }
    logf("Agent_OnLoad SUCCESS env=0x%llX", static_cast<unsigned long long>(installed));
    return JNI_OK;
}
