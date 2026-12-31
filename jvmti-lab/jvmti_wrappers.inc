// Generated from jvmti.h by generate_jvmti_wrappers.py
static decltype(jvmtiInterface_1_::GetAllModules) original_GetAllModules = nullptr;
static jvmtiError JNICALL wrap_GetAllModules(jvmtiEnv* env, jint* module_count_ptr, jobject** modules_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetAllModules", _ReturnAddress());
        logf("CALL GetAllModules env=%p", env);
    }
    jvmtiError result = original_GetAllModules(env, module_count_ptr, modules_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetAllModules env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetAllThreads) original_GetAllThreads = nullptr;
static jvmtiError JNICALL wrap_GetAllThreads(jvmtiEnv* env, jint* threads_count_ptr, jthread** threads_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetAllThreads", _ReturnAddress());
        logf("CALL GetAllThreads env=%p", env);
    }
    jvmtiError result = original_GetAllThreads(env, threads_count_ptr, threads_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetAllThreads env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SuspendThread) original_SuspendThread = nullptr;
static jvmtiError JNICALL wrap_SuspendThread(jvmtiEnv* env, jthread thread) {
    if (g_log_all_jvmti) {
        log_caller("SuspendThread", _ReturnAddress());
        logf("CALL SuspendThread env=%p", env);
    }
    jvmtiError result = original_SuspendThread(env, thread);
    if (g_log_all_jvmti) {
        logf("RETURN SuspendThread env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ResumeThread) original_ResumeThread = nullptr;
static jvmtiError JNICALL wrap_ResumeThread(jvmtiEnv* env, jthread thread) {
    if (g_log_all_jvmti) {
        log_caller("ResumeThread", _ReturnAddress());
        logf("CALL ResumeThread env=%p", env);
    }
    jvmtiError result = original_ResumeThread(env, thread);
    if (g_log_all_jvmti) {
        logf("RETURN ResumeThread env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::StopThread) original_StopThread = nullptr;
static jvmtiError JNICALL wrap_StopThread(jvmtiEnv* env, jthread thread, jobject exception) {
    if (g_log_all_jvmti) {
        log_caller("StopThread", _ReturnAddress());
        logf("CALL StopThread env=%p", env);
    }
    jvmtiError result = original_StopThread(env, thread, exception);
    if (g_log_all_jvmti) {
        logf("RETURN StopThread env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::InterruptThread) original_InterruptThread = nullptr;
static jvmtiError JNICALL wrap_InterruptThread(jvmtiEnv* env, jthread thread) {
    if (g_log_all_jvmti) {
        log_caller("InterruptThread", _ReturnAddress());
        logf("CALL InterruptThread env=%p", env);
    }
    jvmtiError result = original_InterruptThread(env, thread);
    if (g_log_all_jvmti) {
        logf("RETURN InterruptThread env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetThreadInfo) original_GetThreadInfo = nullptr;
static jvmtiError JNICALL wrap_GetThreadInfo(jvmtiEnv* env, jthread thread, jvmtiThreadInfo* info_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetThreadInfo", _ReturnAddress());
        logf("CALL GetThreadInfo env=%p", env);
    }
    jvmtiError result = original_GetThreadInfo(env, thread, info_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetThreadInfo env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetOwnedMonitorInfo) original_GetOwnedMonitorInfo = nullptr;
static jvmtiError JNICALL wrap_GetOwnedMonitorInfo(jvmtiEnv* env, jthread thread, jint* owned_monitor_count_ptr, jobject** owned_monitors_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetOwnedMonitorInfo", _ReturnAddress());
        logf("CALL GetOwnedMonitorInfo env=%p", env);
    }
    jvmtiError result = original_GetOwnedMonitorInfo(env, thread, owned_monitor_count_ptr, owned_monitors_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetOwnedMonitorInfo env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetCurrentContendedMonitor) original_GetCurrentContendedMonitor = nullptr;
static jvmtiError JNICALL wrap_GetCurrentContendedMonitor(jvmtiEnv* env, jthread thread, jobject* monitor_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetCurrentContendedMonitor", _ReturnAddress());
        logf("CALL GetCurrentContendedMonitor env=%p", env);
    }
    jvmtiError result = original_GetCurrentContendedMonitor(env, thread, monitor_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetCurrentContendedMonitor env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::RunAgentThread) original_RunAgentThread = nullptr;
static jvmtiError JNICALL wrap_RunAgentThread(jvmtiEnv* env, jthread thread, jvmtiStartFunction proc, const void* arg, jint priority) {
    if (g_log_all_jvmti) {
        log_caller("RunAgentThread", _ReturnAddress());
        logf("CALL RunAgentThread env=%p", env);
    }
    jvmtiError result = original_RunAgentThread(env, thread, proc, arg, priority);
    if (g_log_all_jvmti) {
        logf("RETURN RunAgentThread env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetTopThreadGroups) original_GetTopThreadGroups = nullptr;
static jvmtiError JNICALL wrap_GetTopThreadGroups(jvmtiEnv* env, jint* group_count_ptr, jthreadGroup** groups_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetTopThreadGroups", _ReturnAddress());
        logf("CALL GetTopThreadGroups env=%p", env);
    }
    jvmtiError result = original_GetTopThreadGroups(env, group_count_ptr, groups_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetTopThreadGroups env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetThreadGroupInfo) original_GetThreadGroupInfo = nullptr;
static jvmtiError JNICALL wrap_GetThreadGroupInfo(jvmtiEnv* env, jthreadGroup group, jvmtiThreadGroupInfo* info_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetThreadGroupInfo", _ReturnAddress());
        logf("CALL GetThreadGroupInfo env=%p", env);
    }
    jvmtiError result = original_GetThreadGroupInfo(env, group, info_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetThreadGroupInfo env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetThreadGroupChildren) original_GetThreadGroupChildren = nullptr;
static jvmtiError JNICALL wrap_GetThreadGroupChildren(jvmtiEnv* env, jthreadGroup group, jint* thread_count_ptr, jthread** threads_ptr, jint* group_count_ptr, jthreadGroup** groups_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetThreadGroupChildren", _ReturnAddress());
        logf("CALL GetThreadGroupChildren env=%p", env);
    }
    jvmtiError result = original_GetThreadGroupChildren(env, group, thread_count_ptr, threads_ptr, group_count_ptr, groups_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetThreadGroupChildren env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetFrameCount) original_GetFrameCount = nullptr;
static jvmtiError JNICALL wrap_GetFrameCount(jvmtiEnv* env, jthread thread, jint* count_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetFrameCount", _ReturnAddress());
        logf("CALL GetFrameCount env=%p", env);
    }
    jvmtiError result = original_GetFrameCount(env, thread, count_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetFrameCount env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetThreadState) original_GetThreadState = nullptr;
static jvmtiError JNICALL wrap_GetThreadState(jvmtiEnv* env, jthread thread, jint* thread_state_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetThreadState", _ReturnAddress());
        logf("CALL GetThreadState env=%p", env);
    }
    jvmtiError result = original_GetThreadState(env, thread, thread_state_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetThreadState env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetCurrentThread) original_GetCurrentThread = nullptr;
static jvmtiError JNICALL wrap_GetCurrentThread(jvmtiEnv* env, jthread* thread_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetCurrentThread", _ReturnAddress());
        logf("CALL GetCurrentThread env=%p", env);
    }
    jvmtiError result = original_GetCurrentThread(env, thread_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetCurrentThread env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetFrameLocation) original_GetFrameLocation = nullptr;
static jvmtiError JNICALL wrap_GetFrameLocation(jvmtiEnv* env, jthread thread, jint depth, jmethodID* method_ptr, jlocation* location_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetFrameLocation", _ReturnAddress());
        logf("CALL GetFrameLocation env=%p", env);
    }
    jvmtiError result = original_GetFrameLocation(env, thread, depth, method_ptr, location_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetFrameLocation env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::NotifyFramePop) original_NotifyFramePop = nullptr;
static jvmtiError JNICALL wrap_NotifyFramePop(jvmtiEnv* env, jthread thread, jint depth) {
    if (g_log_all_jvmti) {
        log_caller("NotifyFramePop", _ReturnAddress());
        logf("CALL NotifyFramePop env=%p", env);
    }
    jvmtiError result = original_NotifyFramePop(env, thread, depth);
    if (g_log_all_jvmti) {
        logf("RETURN NotifyFramePop env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLocalObject) original_GetLocalObject = nullptr;
static jvmtiError JNICALL wrap_GetLocalObject(jvmtiEnv* env, jthread thread, jint depth, jint slot, jobject* value_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLocalObject", _ReturnAddress());
        logf("CALL GetLocalObject env=%p", env);
    }
    jvmtiError result = original_GetLocalObject(env, thread, depth, slot, value_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLocalObject env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLocalInt) original_GetLocalInt = nullptr;
static jvmtiError JNICALL wrap_GetLocalInt(jvmtiEnv* env, jthread thread, jint depth, jint slot, jint* value_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLocalInt", _ReturnAddress());
        logf("CALL GetLocalInt env=%p", env);
    }
    jvmtiError result = original_GetLocalInt(env, thread, depth, slot, value_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLocalInt env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLocalLong) original_GetLocalLong = nullptr;
static jvmtiError JNICALL wrap_GetLocalLong(jvmtiEnv* env, jthread thread, jint depth, jint slot, jlong* value_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLocalLong", _ReturnAddress());
        logf("CALL GetLocalLong env=%p", env);
    }
    jvmtiError result = original_GetLocalLong(env, thread, depth, slot, value_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLocalLong env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLocalFloat) original_GetLocalFloat = nullptr;
static jvmtiError JNICALL wrap_GetLocalFloat(jvmtiEnv* env, jthread thread, jint depth, jint slot, jfloat* value_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLocalFloat", _ReturnAddress());
        logf("CALL GetLocalFloat env=%p", env);
    }
    jvmtiError result = original_GetLocalFloat(env, thread, depth, slot, value_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLocalFloat env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLocalDouble) original_GetLocalDouble = nullptr;
static jvmtiError JNICALL wrap_GetLocalDouble(jvmtiEnv* env, jthread thread, jint depth, jint slot, jdouble* value_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLocalDouble", _ReturnAddress());
        logf("CALL GetLocalDouble env=%p", env);
    }
    jvmtiError result = original_GetLocalDouble(env, thread, depth, slot, value_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLocalDouble env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetLocalObject) original_SetLocalObject = nullptr;
static jvmtiError JNICALL wrap_SetLocalObject(jvmtiEnv* env, jthread thread, jint depth, jint slot, jobject value) {
    if (g_log_all_jvmti) {
        log_caller("SetLocalObject", _ReturnAddress());
        logf("CALL SetLocalObject env=%p", env);
    }
    jvmtiError result = original_SetLocalObject(env, thread, depth, slot, value);
    if (g_log_all_jvmti) {
        logf("RETURN SetLocalObject env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetLocalInt) original_SetLocalInt = nullptr;
static jvmtiError JNICALL wrap_SetLocalInt(jvmtiEnv* env, jthread thread, jint depth, jint slot, jint value) {
    if (g_log_all_jvmti) {
        log_caller("SetLocalInt", _ReturnAddress());
        logf("CALL SetLocalInt env=%p", env);
    }
    jvmtiError result = original_SetLocalInt(env, thread, depth, slot, value);
    if (g_log_all_jvmti) {
        logf("RETURN SetLocalInt env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetLocalLong) original_SetLocalLong = nullptr;
static jvmtiError JNICALL wrap_SetLocalLong(jvmtiEnv* env, jthread thread, jint depth, jint slot, jlong value) {
    if (g_log_all_jvmti) {
        log_caller("SetLocalLong", _ReturnAddress());
        logf("CALL SetLocalLong env=%p", env);
    }
    jvmtiError result = original_SetLocalLong(env, thread, depth, slot, value);
    if (g_log_all_jvmti) {
        logf("RETURN SetLocalLong env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetLocalFloat) original_SetLocalFloat = nullptr;
static jvmtiError JNICALL wrap_SetLocalFloat(jvmtiEnv* env, jthread thread, jint depth, jint slot, jfloat value) {
    if (g_log_all_jvmti) {
        log_caller("SetLocalFloat", _ReturnAddress());
        logf("CALL SetLocalFloat env=%p", env);
    }
    jvmtiError result = original_SetLocalFloat(env, thread, depth, slot, value);
    if (g_log_all_jvmti) {
        logf("RETURN SetLocalFloat env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetLocalDouble) original_SetLocalDouble = nullptr;
static jvmtiError JNICALL wrap_SetLocalDouble(jvmtiEnv* env, jthread thread, jint depth, jint slot, jdouble value) {
    if (g_log_all_jvmti) {
        log_caller("SetLocalDouble", _ReturnAddress());
        logf("CALL SetLocalDouble env=%p", env);
    }
    jvmtiError result = original_SetLocalDouble(env, thread, depth, slot, value);
    if (g_log_all_jvmti) {
        logf("RETURN SetLocalDouble env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::CreateRawMonitor) original_CreateRawMonitor = nullptr;
static jvmtiError JNICALL wrap_CreateRawMonitor(jvmtiEnv* env, const char* name, jrawMonitorID* monitor_ptr) {
    if (g_log_all_jvmti) {
        log_caller("CreateRawMonitor", _ReturnAddress());
        logf("CALL CreateRawMonitor env=%p", env);
    }
    jvmtiError result = original_CreateRawMonitor(env, name, monitor_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN CreateRawMonitor env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::DestroyRawMonitor) original_DestroyRawMonitor = nullptr;
static jvmtiError JNICALL wrap_DestroyRawMonitor(jvmtiEnv* env, jrawMonitorID monitor) {
    if (g_log_all_jvmti) {
        log_caller("DestroyRawMonitor", _ReturnAddress());
        logf("CALL DestroyRawMonitor env=%p", env);
    }
    jvmtiError result = original_DestroyRawMonitor(env, monitor);
    if (g_log_all_jvmti) {
        logf("RETURN DestroyRawMonitor env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::RawMonitorEnter) original_RawMonitorEnter = nullptr;
static jvmtiError JNICALL wrap_RawMonitorEnter(jvmtiEnv* env, jrawMonitorID monitor) {
    if (g_log_all_jvmti) {
        log_caller("RawMonitorEnter", _ReturnAddress());
        logf("CALL RawMonitorEnter env=%p", env);
    }
    jvmtiError result = original_RawMonitorEnter(env, monitor);
    if (g_log_all_jvmti) {
        logf("RETURN RawMonitorEnter env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::RawMonitorExit) original_RawMonitorExit = nullptr;
static jvmtiError JNICALL wrap_RawMonitorExit(jvmtiEnv* env, jrawMonitorID monitor) {
    if (g_log_all_jvmti) {
        log_caller("RawMonitorExit", _ReturnAddress());
        logf("CALL RawMonitorExit env=%p", env);
    }
    jvmtiError result = original_RawMonitorExit(env, monitor);
    if (g_log_all_jvmti) {
        logf("RETURN RawMonitorExit env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::RawMonitorWait) original_RawMonitorWait = nullptr;
static jvmtiError JNICALL wrap_RawMonitorWait(jvmtiEnv* env, jrawMonitorID monitor, jlong millis) {
    if (g_log_all_jvmti) {
        log_caller("RawMonitorWait", _ReturnAddress());
        logf("CALL RawMonitorWait env=%p", env);
    }
    jvmtiError result = original_RawMonitorWait(env, monitor, millis);
    if (g_log_all_jvmti) {
        logf("RETURN RawMonitorWait env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::RawMonitorNotify) original_RawMonitorNotify = nullptr;
static jvmtiError JNICALL wrap_RawMonitorNotify(jvmtiEnv* env, jrawMonitorID monitor) {
    if (g_log_all_jvmti) {
        log_caller("RawMonitorNotify", _ReturnAddress());
        logf("CALL RawMonitorNotify env=%p", env);
    }
    jvmtiError result = original_RawMonitorNotify(env, monitor);
    if (g_log_all_jvmti) {
        logf("RETURN RawMonitorNotify env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::RawMonitorNotifyAll) original_RawMonitorNotifyAll = nullptr;
static jvmtiError JNICALL wrap_RawMonitorNotifyAll(jvmtiEnv* env, jrawMonitorID monitor) {
    if (g_log_all_jvmti) {
        log_caller("RawMonitorNotifyAll", _ReturnAddress());
        logf("CALL RawMonitorNotifyAll env=%p", env);
    }
    jvmtiError result = original_RawMonitorNotifyAll(env, monitor);
    if (g_log_all_jvmti) {
        logf("RETURN RawMonitorNotifyAll env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetBreakpoint) original_SetBreakpoint = nullptr;
static jvmtiError JNICALL wrap_SetBreakpoint(jvmtiEnv* env, jmethodID method, jlocation location) {
    if (g_log_all_jvmti) {
        log_caller("SetBreakpoint", _ReturnAddress());
        logf("CALL SetBreakpoint env=%p", env);
    }
    jvmtiError result = original_SetBreakpoint(env, method, location);
    if (g_log_all_jvmti) {
        logf("RETURN SetBreakpoint env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ClearBreakpoint) original_ClearBreakpoint = nullptr;
static jvmtiError JNICALL wrap_ClearBreakpoint(jvmtiEnv* env, jmethodID method, jlocation location) {
    if (g_log_all_jvmti) {
        log_caller("ClearBreakpoint", _ReturnAddress());
        logf("CALL ClearBreakpoint env=%p", env);
    }
    jvmtiError result = original_ClearBreakpoint(env, method, location);
    if (g_log_all_jvmti) {
        logf("RETURN ClearBreakpoint env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetNamedModule) original_GetNamedModule = nullptr;
static jvmtiError JNICALL wrap_GetNamedModule(jvmtiEnv* env, jobject class_loader, const char* package_name, jobject* module_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetNamedModule", _ReturnAddress());
        logf("CALL GetNamedModule env=%p", env);
    }
    jvmtiError result = original_GetNamedModule(env, class_loader, package_name, module_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetNamedModule env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetFieldAccessWatch) original_SetFieldAccessWatch = nullptr;
static jvmtiError JNICALL wrap_SetFieldAccessWatch(jvmtiEnv* env, jclass klass, jfieldID field) {
    if (g_log_all_jvmti) {
        log_caller("SetFieldAccessWatch", _ReturnAddress());
        logf("CALL SetFieldAccessWatch env=%p", env);
    }
    jvmtiError result = original_SetFieldAccessWatch(env, klass, field);
    if (g_log_all_jvmti) {
        logf("RETURN SetFieldAccessWatch env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ClearFieldAccessWatch) original_ClearFieldAccessWatch = nullptr;
static jvmtiError JNICALL wrap_ClearFieldAccessWatch(jvmtiEnv* env, jclass klass, jfieldID field) {
    if (g_log_all_jvmti) {
        log_caller("ClearFieldAccessWatch", _ReturnAddress());
        logf("CALL ClearFieldAccessWatch env=%p", env);
    }
    jvmtiError result = original_ClearFieldAccessWatch(env, klass, field);
    if (g_log_all_jvmti) {
        logf("RETURN ClearFieldAccessWatch env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetFieldModificationWatch) original_SetFieldModificationWatch = nullptr;
static jvmtiError JNICALL wrap_SetFieldModificationWatch(jvmtiEnv* env, jclass klass, jfieldID field) {
    if (g_log_all_jvmti) {
        log_caller("SetFieldModificationWatch", _ReturnAddress());
        logf("CALL SetFieldModificationWatch env=%p", env);
    }
    jvmtiError result = original_SetFieldModificationWatch(env, klass, field);
    if (g_log_all_jvmti) {
        logf("RETURN SetFieldModificationWatch env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ClearFieldModificationWatch) original_ClearFieldModificationWatch = nullptr;
static jvmtiError JNICALL wrap_ClearFieldModificationWatch(jvmtiEnv* env, jclass klass, jfieldID field) {
    if (g_log_all_jvmti) {
        log_caller("ClearFieldModificationWatch", _ReturnAddress());
        logf("CALL ClearFieldModificationWatch env=%p", env);
    }
    jvmtiError result = original_ClearFieldModificationWatch(env, klass, field);
    if (g_log_all_jvmti) {
        logf("RETURN ClearFieldModificationWatch env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IsModifiableClass) original_IsModifiableClass = nullptr;
static jvmtiError JNICALL wrap_IsModifiableClass(jvmtiEnv* env, jclass klass, jboolean* is_modifiable_class_ptr) {
    if (g_log_all_jvmti) {
        log_caller("IsModifiableClass", _ReturnAddress());
        logf("CALL IsModifiableClass env=%p", env);
    }
    jvmtiError result = original_IsModifiableClass(env, klass, is_modifiable_class_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN IsModifiableClass env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::Allocate) original_Allocate = nullptr;
static jvmtiError JNICALL wrap_Allocate(jvmtiEnv* env, jlong size, unsigned char** mem_ptr) {
    if (g_log_all_jvmti) {
        log_caller("Allocate", _ReturnAddress());
        logf("CALL Allocate env=%p", env);
    }
    jvmtiError result = original_Allocate(env, size, mem_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN Allocate env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::Deallocate) original_Deallocate = nullptr;
static jvmtiError JNICALL wrap_Deallocate(jvmtiEnv* env, unsigned char* mem) {
    if (g_log_all_jvmti) {
        log_caller("Deallocate", _ReturnAddress());
        logf("CALL Deallocate env=%p", env);
    }
    jvmtiError result = original_Deallocate(env, mem);
    if (g_log_all_jvmti) {
        logf("RETURN Deallocate env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetClassSignature) original_GetClassSignature = nullptr;
static jvmtiError JNICALL wrap_GetClassSignature(jvmtiEnv* env, jclass klass, char** signature_ptr, char** generic_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetClassSignature", _ReturnAddress());
        logf("CALL GetClassSignature env=%p", env);
    }
    jvmtiError result = original_GetClassSignature(env, klass, signature_ptr, generic_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetClassSignature env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetClassStatus) original_GetClassStatus = nullptr;
static jvmtiError JNICALL wrap_GetClassStatus(jvmtiEnv* env, jclass klass, jint* status_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetClassStatus", _ReturnAddress());
        logf("CALL GetClassStatus env=%p", env);
    }
    jvmtiError result = original_GetClassStatus(env, klass, status_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetClassStatus env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetSourceFileName) original_GetSourceFileName = nullptr;
static jvmtiError JNICALL wrap_GetSourceFileName(jvmtiEnv* env, jclass klass, char** source_name_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetSourceFileName", _ReturnAddress());
        logf("CALL GetSourceFileName env=%p", env);
    }
    jvmtiError result = original_GetSourceFileName(env, klass, source_name_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetSourceFileName env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetClassModifiers) original_GetClassModifiers = nullptr;
static jvmtiError JNICALL wrap_GetClassModifiers(jvmtiEnv* env, jclass klass, jint* modifiers_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetClassModifiers", _ReturnAddress());
        logf("CALL GetClassModifiers env=%p", env);
    }
    jvmtiError result = original_GetClassModifiers(env, klass, modifiers_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetClassModifiers env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetClassMethods) original_GetClassMethods = nullptr;
static jvmtiError JNICALL wrap_GetClassMethods(jvmtiEnv* env, jclass klass, jint* method_count_ptr, jmethodID** methods_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetClassMethods", _ReturnAddress());
        logf("CALL GetClassMethods env=%p", env);
    }
    jvmtiError result = original_GetClassMethods(env, klass, method_count_ptr, methods_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetClassMethods env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetClassFields) original_GetClassFields = nullptr;
static jvmtiError JNICALL wrap_GetClassFields(jvmtiEnv* env, jclass klass, jint* field_count_ptr, jfieldID** fields_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetClassFields", _ReturnAddress());
        logf("CALL GetClassFields env=%p", env);
    }
    jvmtiError result = original_GetClassFields(env, klass, field_count_ptr, fields_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetClassFields env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetImplementedInterfaces) original_GetImplementedInterfaces = nullptr;
static jvmtiError JNICALL wrap_GetImplementedInterfaces(jvmtiEnv* env, jclass klass, jint* interface_count_ptr, jclass** interfaces_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetImplementedInterfaces", _ReturnAddress());
        logf("CALL GetImplementedInterfaces env=%p", env);
    }
    jvmtiError result = original_GetImplementedInterfaces(env, klass, interface_count_ptr, interfaces_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetImplementedInterfaces env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IsInterface) original_IsInterface = nullptr;
static jvmtiError JNICALL wrap_IsInterface(jvmtiEnv* env, jclass klass, jboolean* is_interface_ptr) {
    if (g_log_all_jvmti) {
        log_caller("IsInterface", _ReturnAddress());
        logf("CALL IsInterface env=%p", env);
    }
    jvmtiError result = original_IsInterface(env, klass, is_interface_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN IsInterface env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IsArrayClass) original_IsArrayClass = nullptr;
static jvmtiError JNICALL wrap_IsArrayClass(jvmtiEnv* env, jclass klass, jboolean* is_array_class_ptr) {
    if (g_log_all_jvmti) {
        log_caller("IsArrayClass", _ReturnAddress());
        logf("CALL IsArrayClass env=%p", env);
    }
    jvmtiError result = original_IsArrayClass(env, klass, is_array_class_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN IsArrayClass env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetClassLoader) original_GetClassLoader = nullptr;
static jvmtiError JNICALL wrap_GetClassLoader(jvmtiEnv* env, jclass klass, jobject* classloader_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetClassLoader", _ReturnAddress());
        logf("CALL GetClassLoader env=%p", env);
    }
    jvmtiError result = original_GetClassLoader(env, klass, classloader_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetClassLoader env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetObjectHashCode) original_GetObjectHashCode = nullptr;
static jvmtiError JNICALL wrap_GetObjectHashCode(jvmtiEnv* env, jobject object, jint* hash_code_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetObjectHashCode", _ReturnAddress());
        logf("CALL GetObjectHashCode env=%p", env);
    }
    jvmtiError result = original_GetObjectHashCode(env, object, hash_code_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetObjectHashCode env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetObjectMonitorUsage) original_GetObjectMonitorUsage = nullptr;
static jvmtiError JNICALL wrap_GetObjectMonitorUsage(jvmtiEnv* env, jobject object, jvmtiMonitorUsage* info_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetObjectMonitorUsage", _ReturnAddress());
        logf("CALL GetObjectMonitorUsage env=%p", env);
    }
    jvmtiError result = original_GetObjectMonitorUsage(env, object, info_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetObjectMonitorUsage env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetFieldName) original_GetFieldName = nullptr;
static jvmtiError JNICALL wrap_GetFieldName(jvmtiEnv* env, jclass klass, jfieldID field, char** name_ptr, char** signature_ptr, char** generic_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetFieldName", _ReturnAddress());
        logf("CALL GetFieldName env=%p", env);
    }
    jvmtiError result = original_GetFieldName(env, klass, field, name_ptr, signature_ptr, generic_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetFieldName env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetFieldDeclaringClass) original_GetFieldDeclaringClass = nullptr;
static jvmtiError JNICALL wrap_GetFieldDeclaringClass(jvmtiEnv* env, jclass klass, jfieldID field, jclass* declaring_class_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetFieldDeclaringClass", _ReturnAddress());
        logf("CALL GetFieldDeclaringClass env=%p", env);
    }
    jvmtiError result = original_GetFieldDeclaringClass(env, klass, field, declaring_class_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetFieldDeclaringClass env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetFieldModifiers) original_GetFieldModifiers = nullptr;
static jvmtiError JNICALL wrap_GetFieldModifiers(jvmtiEnv* env, jclass klass, jfieldID field, jint* modifiers_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetFieldModifiers", _ReturnAddress());
        logf("CALL GetFieldModifiers env=%p", env);
    }
    jvmtiError result = original_GetFieldModifiers(env, klass, field, modifiers_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetFieldModifiers env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IsFieldSynthetic) original_IsFieldSynthetic = nullptr;
static jvmtiError JNICALL wrap_IsFieldSynthetic(jvmtiEnv* env, jclass klass, jfieldID field, jboolean* is_synthetic_ptr) {
    if (g_log_all_jvmti) {
        log_caller("IsFieldSynthetic", _ReturnAddress());
        logf("CALL IsFieldSynthetic env=%p", env);
    }
    jvmtiError result = original_IsFieldSynthetic(env, klass, field, is_synthetic_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN IsFieldSynthetic env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetMethodName) original_GetMethodName = nullptr;
static jvmtiError JNICALL wrap_GetMethodName(jvmtiEnv* env, jmethodID method, char** name_ptr, char** signature_ptr, char** generic_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetMethodName", _ReturnAddress());
        logf("CALL GetMethodName env=%p", env);
    }
    jvmtiError result = original_GetMethodName(env, method, name_ptr, signature_ptr, generic_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetMethodName env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetMethodDeclaringClass) original_GetMethodDeclaringClass = nullptr;
static jvmtiError JNICALL wrap_GetMethodDeclaringClass(jvmtiEnv* env, jmethodID method, jclass* declaring_class_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetMethodDeclaringClass", _ReturnAddress());
        logf("CALL GetMethodDeclaringClass env=%p", env);
    }
    jvmtiError result = original_GetMethodDeclaringClass(env, method, declaring_class_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetMethodDeclaringClass env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetMethodModifiers) original_GetMethodModifiers = nullptr;
static jvmtiError JNICALL wrap_GetMethodModifiers(jvmtiEnv* env, jmethodID method, jint* modifiers_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetMethodModifiers", _ReturnAddress());
        logf("CALL GetMethodModifiers env=%p", env);
    }
    jvmtiError result = original_GetMethodModifiers(env, method, modifiers_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetMethodModifiers env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetMaxLocals) original_GetMaxLocals = nullptr;
static jvmtiError JNICALL wrap_GetMaxLocals(jvmtiEnv* env, jmethodID method, jint* max_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetMaxLocals", _ReturnAddress());
        logf("CALL GetMaxLocals env=%p", env);
    }
    jvmtiError result = original_GetMaxLocals(env, method, max_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetMaxLocals env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetArgumentsSize) original_GetArgumentsSize = nullptr;
static jvmtiError JNICALL wrap_GetArgumentsSize(jvmtiEnv* env, jmethodID method, jint* size_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetArgumentsSize", _ReturnAddress());
        logf("CALL GetArgumentsSize env=%p", env);
    }
    jvmtiError result = original_GetArgumentsSize(env, method, size_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetArgumentsSize env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLineNumberTable) original_GetLineNumberTable = nullptr;
static jvmtiError JNICALL wrap_GetLineNumberTable(jvmtiEnv* env, jmethodID method, jint* entry_count_ptr, jvmtiLineNumberEntry** table_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLineNumberTable", _ReturnAddress());
        logf("CALL GetLineNumberTable env=%p", env);
    }
    jvmtiError result = original_GetLineNumberTable(env, method, entry_count_ptr, table_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLineNumberTable env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetMethodLocation) original_GetMethodLocation = nullptr;
static jvmtiError JNICALL wrap_GetMethodLocation(jvmtiEnv* env, jmethodID method, jlocation* start_location_ptr, jlocation* end_location_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetMethodLocation", _ReturnAddress());
        logf("CALL GetMethodLocation env=%p", env);
    }
    jvmtiError result = original_GetMethodLocation(env, method, start_location_ptr, end_location_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetMethodLocation env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLocalVariableTable) original_GetLocalVariableTable = nullptr;
static jvmtiError JNICALL wrap_GetLocalVariableTable(jvmtiEnv* env, jmethodID method, jint* entry_count_ptr, jvmtiLocalVariableEntry** table_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLocalVariableTable", _ReturnAddress());
        logf("CALL GetLocalVariableTable env=%p", env);
    }
    jvmtiError result = original_GetLocalVariableTable(env, method, entry_count_ptr, table_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLocalVariableTable env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetNativeMethodPrefix) original_SetNativeMethodPrefix = nullptr;
static jvmtiError JNICALL wrap_SetNativeMethodPrefix(jvmtiEnv* env, const char* prefix) {
    if (g_log_all_jvmti) {
        log_caller("SetNativeMethodPrefix", _ReturnAddress());
        logf("CALL SetNativeMethodPrefix env=%p", env);
    }
    jvmtiError result = original_SetNativeMethodPrefix(env, prefix);
    if (g_log_all_jvmti) {
        logf("RETURN SetNativeMethodPrefix env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetNativeMethodPrefixes) original_SetNativeMethodPrefixes = nullptr;
static jvmtiError JNICALL wrap_SetNativeMethodPrefixes(jvmtiEnv* env, jint prefix_count, char** prefixes) {
    if (g_log_all_jvmti) {
        log_caller("SetNativeMethodPrefixes", _ReturnAddress());
        logf("CALL SetNativeMethodPrefixes env=%p", env);
    }
    jvmtiError result = original_SetNativeMethodPrefixes(env, prefix_count, prefixes);
    if (g_log_all_jvmti) {
        logf("RETURN SetNativeMethodPrefixes env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetBytecodes) original_GetBytecodes = nullptr;
static jvmtiError JNICALL wrap_GetBytecodes(jvmtiEnv* env, jmethodID method, jint* bytecode_count_ptr, unsigned char** bytecodes_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetBytecodes", _ReturnAddress());
        logf("CALL GetBytecodes env=%p", env);
    }
    jvmtiError result = original_GetBytecodes(env, method, bytecode_count_ptr, bytecodes_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetBytecodes env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IsMethodNative) original_IsMethodNative = nullptr;
static jvmtiError JNICALL wrap_IsMethodNative(jvmtiEnv* env, jmethodID method, jboolean* is_native_ptr) {
    if (g_log_all_jvmti) {
        log_caller("IsMethodNative", _ReturnAddress());
        logf("CALL IsMethodNative env=%p", env);
    }
    jvmtiError result = original_IsMethodNative(env, method, is_native_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN IsMethodNative env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IsMethodSynthetic) original_IsMethodSynthetic = nullptr;
static jvmtiError JNICALL wrap_IsMethodSynthetic(jvmtiEnv* env, jmethodID method, jboolean* is_synthetic_ptr) {
    if (g_log_all_jvmti) {
        log_caller("IsMethodSynthetic", _ReturnAddress());
        logf("CALL IsMethodSynthetic env=%p", env);
    }
    jvmtiError result = original_IsMethodSynthetic(env, method, is_synthetic_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN IsMethodSynthetic env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLoadedClasses) original_GetLoadedClasses = nullptr;
static jvmtiError JNICALL wrap_GetLoadedClasses(jvmtiEnv* env, jint* class_count_ptr, jclass** classes_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLoadedClasses", _ReturnAddress());
        logf("CALL GetLoadedClasses env=%p", env);
    }
    jvmtiError result = original_GetLoadedClasses(env, class_count_ptr, classes_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLoadedClasses env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetClassLoaderClasses) original_GetClassLoaderClasses = nullptr;
static jvmtiError JNICALL wrap_GetClassLoaderClasses(jvmtiEnv* env, jobject initiating_loader, jint* class_count_ptr, jclass** classes_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetClassLoaderClasses", _ReturnAddress());
        logf("CALL GetClassLoaderClasses env=%p", env);
    }
    jvmtiError result = original_GetClassLoaderClasses(env, initiating_loader, class_count_ptr, classes_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetClassLoaderClasses env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::PopFrame) original_PopFrame = nullptr;
static jvmtiError JNICALL wrap_PopFrame(jvmtiEnv* env, jthread thread) {
    if (g_log_all_jvmti) {
        log_caller("PopFrame", _ReturnAddress());
        logf("CALL PopFrame env=%p", env);
    }
    jvmtiError result = original_PopFrame(env, thread);
    if (g_log_all_jvmti) {
        logf("RETURN PopFrame env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ForceEarlyReturnObject) original_ForceEarlyReturnObject = nullptr;
static jvmtiError JNICALL wrap_ForceEarlyReturnObject(jvmtiEnv* env, jthread thread, jobject value) {
    if (g_log_all_jvmti) {
        log_caller("ForceEarlyReturnObject", _ReturnAddress());
        logf("CALL ForceEarlyReturnObject env=%p", env);
    }
    jvmtiError result = original_ForceEarlyReturnObject(env, thread, value);
    if (g_log_all_jvmti) {
        logf("RETURN ForceEarlyReturnObject env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ForceEarlyReturnInt) original_ForceEarlyReturnInt = nullptr;
static jvmtiError JNICALL wrap_ForceEarlyReturnInt(jvmtiEnv* env, jthread thread, jint value) {
    if (g_log_all_jvmti) {
        log_caller("ForceEarlyReturnInt", _ReturnAddress());
        logf("CALL ForceEarlyReturnInt env=%p", env);
    }
    jvmtiError result = original_ForceEarlyReturnInt(env, thread, value);
    if (g_log_all_jvmti) {
        logf("RETURN ForceEarlyReturnInt env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ForceEarlyReturnLong) original_ForceEarlyReturnLong = nullptr;
static jvmtiError JNICALL wrap_ForceEarlyReturnLong(jvmtiEnv* env, jthread thread, jlong value) {
    if (g_log_all_jvmti) {
        log_caller("ForceEarlyReturnLong", _ReturnAddress());
        logf("CALL ForceEarlyReturnLong env=%p", env);
    }
    jvmtiError result = original_ForceEarlyReturnLong(env, thread, value);
    if (g_log_all_jvmti) {
        logf("RETURN ForceEarlyReturnLong env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ForceEarlyReturnFloat) original_ForceEarlyReturnFloat = nullptr;
static jvmtiError JNICALL wrap_ForceEarlyReturnFloat(jvmtiEnv* env, jthread thread, jfloat value) {
    if (g_log_all_jvmti) {
        log_caller("ForceEarlyReturnFloat", _ReturnAddress());
        logf("CALL ForceEarlyReturnFloat env=%p", env);
    }
    jvmtiError result = original_ForceEarlyReturnFloat(env, thread, value);
    if (g_log_all_jvmti) {
        logf("RETURN ForceEarlyReturnFloat env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ForceEarlyReturnDouble) original_ForceEarlyReturnDouble = nullptr;
static jvmtiError JNICALL wrap_ForceEarlyReturnDouble(jvmtiEnv* env, jthread thread, jdouble value) {
    if (g_log_all_jvmti) {
        log_caller("ForceEarlyReturnDouble", _ReturnAddress());
        logf("CALL ForceEarlyReturnDouble env=%p", env);
    }
    jvmtiError result = original_ForceEarlyReturnDouble(env, thread, value);
    if (g_log_all_jvmti) {
        logf("RETURN ForceEarlyReturnDouble env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ForceEarlyReturnVoid) original_ForceEarlyReturnVoid = nullptr;
static jvmtiError JNICALL wrap_ForceEarlyReturnVoid(jvmtiEnv* env, jthread thread) {
    if (g_log_all_jvmti) {
        log_caller("ForceEarlyReturnVoid", _ReturnAddress());
        logf("CALL ForceEarlyReturnVoid env=%p", env);
    }
    jvmtiError result = original_ForceEarlyReturnVoid(env, thread);
    if (g_log_all_jvmti) {
        logf("RETURN ForceEarlyReturnVoid env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetVersionNumber) original_GetVersionNumber = nullptr;
static jvmtiError JNICALL wrap_GetVersionNumber(jvmtiEnv* env, jint* version_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetVersionNumber", _ReturnAddress());
        logf("CALL GetVersionNumber env=%p", env);
    }
    jvmtiError result = original_GetVersionNumber(env, version_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetVersionNumber env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetSourceDebugExtension) original_GetSourceDebugExtension = nullptr;
static jvmtiError JNICALL wrap_GetSourceDebugExtension(jvmtiEnv* env, jclass klass, char** source_debug_extension_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetSourceDebugExtension", _ReturnAddress());
        logf("CALL GetSourceDebugExtension env=%p", env);
    }
    jvmtiError result = original_GetSourceDebugExtension(env, klass, source_debug_extension_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetSourceDebugExtension env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IsMethodObsolete) original_IsMethodObsolete = nullptr;
static jvmtiError JNICALL wrap_IsMethodObsolete(jvmtiEnv* env, jmethodID method, jboolean* is_obsolete_ptr) {
    if (g_log_all_jvmti) {
        log_caller("IsMethodObsolete", _ReturnAddress());
        logf("CALL IsMethodObsolete env=%p", env);
    }
    jvmtiError result = original_IsMethodObsolete(env, method, is_obsolete_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN IsMethodObsolete env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SuspendThreadList) original_SuspendThreadList = nullptr;
static jvmtiError JNICALL wrap_SuspendThreadList(jvmtiEnv* env, jint request_count, const jthread* request_list, jvmtiError* results) {
    if (g_log_all_jvmti) {
        log_caller("SuspendThreadList", _ReturnAddress());
        logf("CALL SuspendThreadList env=%p", env);
    }
    jvmtiError result = original_SuspendThreadList(env, request_count, request_list, results);
    if (g_log_all_jvmti) {
        logf("RETURN SuspendThreadList env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ResumeThreadList) original_ResumeThreadList = nullptr;
static jvmtiError JNICALL wrap_ResumeThreadList(jvmtiEnv* env, jint request_count, const jthread* request_list, jvmtiError* results) {
    if (g_log_all_jvmti) {
        log_caller("ResumeThreadList", _ReturnAddress());
        logf("CALL ResumeThreadList env=%p", env);
    }
    jvmtiError result = original_ResumeThreadList(env, request_count, request_list, results);
    if (g_log_all_jvmti) {
        logf("RETURN ResumeThreadList env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::AddModuleReads) original_AddModuleReads = nullptr;
static jvmtiError JNICALL wrap_AddModuleReads(jvmtiEnv* env, jobject module, jobject to_module) {
    if (g_log_all_jvmti) {
        log_caller("AddModuleReads", _ReturnAddress());
        logf("CALL AddModuleReads env=%p", env);
    }
    jvmtiError result = original_AddModuleReads(env, module, to_module);
    if (g_log_all_jvmti) {
        logf("RETURN AddModuleReads env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::AddModuleExports) original_AddModuleExports = nullptr;
static jvmtiError JNICALL wrap_AddModuleExports(jvmtiEnv* env, jobject module, const char* pkg_name, jobject to_module) {
    if (g_log_all_jvmti) {
        log_caller("AddModuleExports", _ReturnAddress());
        logf("CALL AddModuleExports env=%p", env);
    }
    jvmtiError result = original_AddModuleExports(env, module, pkg_name, to_module);
    if (g_log_all_jvmti) {
        logf("RETURN AddModuleExports env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::AddModuleOpens) original_AddModuleOpens = nullptr;
static jvmtiError JNICALL wrap_AddModuleOpens(jvmtiEnv* env, jobject module, const char* pkg_name, jobject to_module) {
    if (g_log_all_jvmti) {
        log_caller("AddModuleOpens", _ReturnAddress());
        logf("CALL AddModuleOpens env=%p", env);
    }
    jvmtiError result = original_AddModuleOpens(env, module, pkg_name, to_module);
    if (g_log_all_jvmti) {
        logf("RETURN AddModuleOpens env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::AddModuleUses) original_AddModuleUses = nullptr;
static jvmtiError JNICALL wrap_AddModuleUses(jvmtiEnv* env, jobject module, jclass service) {
    if (g_log_all_jvmti) {
        log_caller("AddModuleUses", _ReturnAddress());
        logf("CALL AddModuleUses env=%p", env);
    }
    jvmtiError result = original_AddModuleUses(env, module, service);
    if (g_log_all_jvmti) {
        logf("RETURN AddModuleUses env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::AddModuleProvides) original_AddModuleProvides = nullptr;
static jvmtiError JNICALL wrap_AddModuleProvides(jvmtiEnv* env, jobject module, jclass service, jclass impl_class) {
    if (g_log_all_jvmti) {
        log_caller("AddModuleProvides", _ReturnAddress());
        logf("CALL AddModuleProvides env=%p", env);
    }
    jvmtiError result = original_AddModuleProvides(env, module, service, impl_class);
    if (g_log_all_jvmti) {
        logf("RETURN AddModuleProvides env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IsModifiableModule) original_IsModifiableModule = nullptr;
static jvmtiError JNICALL wrap_IsModifiableModule(jvmtiEnv* env, jobject module, jboolean* is_modifiable_module_ptr) {
    if (g_log_all_jvmti) {
        log_caller("IsModifiableModule", _ReturnAddress());
        logf("CALL IsModifiableModule env=%p", env);
    }
    jvmtiError result = original_IsModifiableModule(env, module, is_modifiable_module_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN IsModifiableModule env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetAllStackTraces) original_GetAllStackTraces = nullptr;
static jvmtiError JNICALL wrap_GetAllStackTraces(jvmtiEnv* env, jint max_frame_count, jvmtiStackInfo** stack_info_ptr, jint* thread_count_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetAllStackTraces", _ReturnAddress());
        logf("CALL GetAllStackTraces env=%p", env);
    }
    jvmtiError result = original_GetAllStackTraces(env, max_frame_count, stack_info_ptr, thread_count_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetAllStackTraces env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetThreadListStackTraces) original_GetThreadListStackTraces = nullptr;
static jvmtiError JNICALL wrap_GetThreadListStackTraces(jvmtiEnv* env, jint thread_count, const jthread* thread_list, jint max_frame_count, jvmtiStackInfo** stack_info_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetThreadListStackTraces", _ReturnAddress());
        logf("CALL GetThreadListStackTraces env=%p", env);
    }
    jvmtiError result = original_GetThreadListStackTraces(env, thread_count, thread_list, max_frame_count, stack_info_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetThreadListStackTraces env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetThreadLocalStorage) original_GetThreadLocalStorage = nullptr;
static jvmtiError JNICALL wrap_GetThreadLocalStorage(jvmtiEnv* env, jthread thread, void** data_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetThreadLocalStorage", _ReturnAddress());
        logf("CALL GetThreadLocalStorage env=%p", env);
    }
    jvmtiError result = original_GetThreadLocalStorage(env, thread, data_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetThreadLocalStorage env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetThreadLocalStorage) original_SetThreadLocalStorage = nullptr;
static jvmtiError JNICALL wrap_SetThreadLocalStorage(jvmtiEnv* env, jthread thread, const void* data) {
    if (g_log_all_jvmti) {
        log_caller("SetThreadLocalStorage", _ReturnAddress());
        logf("CALL SetThreadLocalStorage env=%p", env);
    }
    jvmtiError result = original_SetThreadLocalStorage(env, thread, data);
    if (g_log_all_jvmti) {
        logf("RETURN SetThreadLocalStorage env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetStackTrace) original_GetStackTrace = nullptr;
static jvmtiError JNICALL wrap_GetStackTrace(jvmtiEnv* env, jthread thread, jint start_depth, jint max_frame_count, jvmtiFrameInfo* frame_buffer, jint* count_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetStackTrace", _ReturnAddress());
        logf("CALL GetStackTrace env=%p", env);
    }
    jvmtiError result = original_GetStackTrace(env, thread, start_depth, max_frame_count, frame_buffer, count_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetStackTrace env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetTag) original_GetTag = nullptr;
static jvmtiError JNICALL wrap_GetTag(jvmtiEnv* env, jobject object, jlong* tag_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetTag", _ReturnAddress());
        logf("CALL GetTag env=%p", env);
    }
    jvmtiError result = original_GetTag(env, object, tag_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetTag env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetTag) original_SetTag = nullptr;
static jvmtiError JNICALL wrap_SetTag(jvmtiEnv* env, jobject object, jlong tag) {
    if (g_log_all_jvmti) {
        log_caller("SetTag", _ReturnAddress());
        logf("CALL SetTag env=%p", env);
    }
    jvmtiError result = original_SetTag(env, object, tag);
    if (g_log_all_jvmti) {
        logf("RETURN SetTag env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::ForceGarbageCollection) original_ForceGarbageCollection = nullptr;
static jvmtiError JNICALL wrap_ForceGarbageCollection(jvmtiEnv* env) {
    if (g_log_all_jvmti) {
        log_caller("ForceGarbageCollection", _ReturnAddress());
        logf("CALL ForceGarbageCollection env=%p", env);
    }
    jvmtiError result = original_ForceGarbageCollection(env);
    if (g_log_all_jvmti) {
        logf("RETURN ForceGarbageCollection env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IterateOverObjectsReachableFromObject) original_IterateOverObjectsReachableFromObject = nullptr;
static jvmtiError JNICALL wrap_IterateOverObjectsReachableFromObject(jvmtiEnv* env, jobject object, jvmtiObjectReferenceCallback object_reference_callback, const void* user_data) {
    if (g_log_all_jvmti) {
        log_caller("IterateOverObjectsReachableFromObject", _ReturnAddress());
        logf("CALL IterateOverObjectsReachableFromObject env=%p", env);
    }
    jvmtiError result = original_IterateOverObjectsReachableFromObject(env, object, object_reference_callback, user_data);
    if (g_log_all_jvmti) {
        logf("RETURN IterateOverObjectsReachableFromObject env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IterateOverReachableObjects) original_IterateOverReachableObjects = nullptr;
static jvmtiError JNICALL wrap_IterateOverReachableObjects(jvmtiEnv* env, jvmtiHeapRootCallback heap_root_callback, jvmtiStackReferenceCallback stack_ref_callback, jvmtiObjectReferenceCallback object_ref_callback, const void* user_data) {
    if (g_log_all_jvmti) {
        log_caller("IterateOverReachableObjects", _ReturnAddress());
        logf("CALL IterateOverReachableObjects env=%p", env);
    }
    jvmtiError result = original_IterateOverReachableObjects(env, heap_root_callback, stack_ref_callback, object_ref_callback, user_data);
    if (g_log_all_jvmti) {
        logf("RETURN IterateOverReachableObjects env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IterateOverHeap) original_IterateOverHeap = nullptr;
static jvmtiError JNICALL wrap_IterateOverHeap(jvmtiEnv* env, jvmtiHeapObjectFilter object_filter, jvmtiHeapObjectCallback heap_object_callback, const void* user_data) {
    if (g_log_all_jvmti) {
        log_caller("IterateOverHeap", _ReturnAddress());
        logf("CALL IterateOverHeap env=%p", env);
    }
    jvmtiError result = original_IterateOverHeap(env, object_filter, heap_object_callback, user_data);
    if (g_log_all_jvmti) {
        logf("RETURN IterateOverHeap env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IterateOverInstancesOfClass) original_IterateOverInstancesOfClass = nullptr;
static jvmtiError JNICALL wrap_IterateOverInstancesOfClass(jvmtiEnv* env, jclass klass, jvmtiHeapObjectFilter object_filter, jvmtiHeapObjectCallback heap_object_callback, const void* user_data) {
    if (g_log_all_jvmti) {
        log_caller("IterateOverInstancesOfClass", _ReturnAddress());
        logf("CALL IterateOverInstancesOfClass env=%p", env);
    }
    jvmtiError result = original_IterateOverInstancesOfClass(env, klass, object_filter, heap_object_callback, user_data);
    if (g_log_all_jvmti) {
        logf("RETURN IterateOverInstancesOfClass env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetObjectsWithTags) original_GetObjectsWithTags = nullptr;
static jvmtiError JNICALL wrap_GetObjectsWithTags(jvmtiEnv* env, jint tag_count, const jlong* tags, jint* count_ptr, jobject** object_result_ptr, jlong** tag_result_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetObjectsWithTags", _ReturnAddress());
        logf("CALL GetObjectsWithTags env=%p", env);
    }
    jvmtiError result = original_GetObjectsWithTags(env, tag_count, tags, count_ptr, object_result_ptr, tag_result_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetObjectsWithTags env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::FollowReferences) original_FollowReferences = nullptr;
static jvmtiError JNICALL wrap_FollowReferences(jvmtiEnv* env, jint heap_filter, jclass klass, jobject initial_object, const jvmtiHeapCallbacks* callbacks, const void* user_data) {
    if (g_log_all_jvmti) {
        log_caller("FollowReferences", _ReturnAddress());
        logf("CALL FollowReferences env=%p", env);
    }
    jvmtiError result = original_FollowReferences(env, heap_filter, klass, initial_object, callbacks, user_data);
    if (g_log_all_jvmti) {
        logf("RETURN FollowReferences env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::IterateThroughHeap) original_IterateThroughHeap = nullptr;
static jvmtiError JNICALL wrap_IterateThroughHeap(jvmtiEnv* env, jint heap_filter, jclass klass, const jvmtiHeapCallbacks* callbacks, const void* user_data) {
    if (g_log_all_jvmti) {
        log_caller("IterateThroughHeap", _ReturnAddress());
        logf("CALL IterateThroughHeap env=%p", env);
    }
    jvmtiError result = original_IterateThroughHeap(env, heap_filter, klass, callbacks, user_data);
    if (g_log_all_jvmti) {
        logf("RETURN IterateThroughHeap env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetJNIFunctionTable) original_SetJNIFunctionTable = nullptr;
static jvmtiError JNICALL wrap_SetJNIFunctionTable(jvmtiEnv* env, const jniNativeInterface* function_table) {
    if (g_log_all_jvmti) {
        log_caller("SetJNIFunctionTable", _ReturnAddress());
        logf("CALL SetJNIFunctionTable env=%p", env);
    }
    jvmtiError result = original_SetJNIFunctionTable(env, function_table);
    if (g_log_all_jvmti) {
        logf("RETURN SetJNIFunctionTable env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetJNIFunctionTable) original_GetJNIFunctionTable = nullptr;
static jvmtiError JNICALL wrap_GetJNIFunctionTable(jvmtiEnv* env, jniNativeInterface** function_table) {
    if (g_log_all_jvmti) {
        log_caller("GetJNIFunctionTable", _ReturnAddress());
        logf("CALL GetJNIFunctionTable env=%p", env);
    }
    jvmtiError result = original_GetJNIFunctionTable(env, function_table);
    if (g_log_all_jvmti) {
        logf("RETURN GetJNIFunctionTable env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetExtensionFunctions) original_GetExtensionFunctions = nullptr;
static jvmtiError JNICALL wrap_GetExtensionFunctions(jvmtiEnv* env, jint* extension_count_ptr, jvmtiExtensionFunctionInfo** extensions) {
    if (g_log_all_jvmti) {
        log_caller("GetExtensionFunctions", _ReturnAddress());
        logf("CALL GetExtensionFunctions env=%p", env);
    }
    jvmtiError result = original_GetExtensionFunctions(env, extension_count_ptr, extensions);
    if (g_log_all_jvmti) {
        logf("RETURN GetExtensionFunctions env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetExtensionEvents) original_GetExtensionEvents = nullptr;
static jvmtiError JNICALL wrap_GetExtensionEvents(jvmtiEnv* env, jint* extension_count_ptr, jvmtiExtensionEventInfo** extensions) {
    if (g_log_all_jvmti) {
        log_caller("GetExtensionEvents", _ReturnAddress());
        logf("CALL GetExtensionEvents env=%p", env);
    }
    jvmtiError result = original_GetExtensionEvents(env, extension_count_ptr, extensions);
    if (g_log_all_jvmti) {
        logf("RETURN GetExtensionEvents env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetExtensionEventCallback) original_SetExtensionEventCallback = nullptr;
static jvmtiError JNICALL wrap_SetExtensionEventCallback(jvmtiEnv* env, jint extension_event_index, jvmtiExtensionEvent callback) {
    if (g_log_all_jvmti) {
        log_caller("SetExtensionEventCallback", _ReturnAddress());
        logf("CALL SetExtensionEventCallback env=%p", env);
    }
    jvmtiError result = original_SetExtensionEventCallback(env, extension_event_index, callback);
    if (g_log_all_jvmti) {
        logf("RETURN SetExtensionEventCallback env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetErrorName) original_GetErrorName = nullptr;
static jvmtiError JNICALL wrap_GetErrorName(jvmtiEnv* env, jvmtiError error, char** name_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetErrorName", _ReturnAddress());
        logf("CALL GetErrorName env=%p", env);
    }
    jvmtiError result = original_GetErrorName(env, error, name_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetErrorName env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetJLocationFormat) original_GetJLocationFormat = nullptr;
static jvmtiError JNICALL wrap_GetJLocationFormat(jvmtiEnv* env, jvmtiJlocationFormat* format_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetJLocationFormat", _ReturnAddress());
        logf("CALL GetJLocationFormat env=%p", env);
    }
    jvmtiError result = original_GetJLocationFormat(env, format_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetJLocationFormat env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetSystemProperties) original_GetSystemProperties = nullptr;
static jvmtiError JNICALL wrap_GetSystemProperties(jvmtiEnv* env, jint* count_ptr, char*** property_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetSystemProperties", _ReturnAddress());
        logf("CALL GetSystemProperties env=%p", env);
    }
    jvmtiError result = original_GetSystemProperties(env, count_ptr, property_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetSystemProperties env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetSystemProperty) original_GetSystemProperty = nullptr;
static jvmtiError JNICALL wrap_GetSystemProperty(jvmtiEnv* env, const char* property, char** value_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetSystemProperty", _ReturnAddress());
        logf("CALL GetSystemProperty env=%p", env);
    }
    jvmtiError result = original_GetSystemProperty(env, property, value_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetSystemProperty env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetSystemProperty) original_SetSystemProperty = nullptr;
static jvmtiError JNICALL wrap_SetSystemProperty(jvmtiEnv* env, const char* property, const char* value_ptr) {
    if (g_log_all_jvmti) {
        log_caller("SetSystemProperty", _ReturnAddress());
        logf("CALL SetSystemProperty env=%p", env);
    }
    jvmtiError result = original_SetSystemProperty(env, property, value_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN SetSystemProperty env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetPhase) original_GetPhase = nullptr;
static jvmtiError JNICALL wrap_GetPhase(jvmtiEnv* env, jvmtiPhase* phase_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetPhase", _ReturnAddress());
        logf("CALL GetPhase env=%p", env);
    }
    jvmtiError result = original_GetPhase(env, phase_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetPhase env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetCurrentThreadCpuTimerInfo) original_GetCurrentThreadCpuTimerInfo = nullptr;
static jvmtiError JNICALL wrap_GetCurrentThreadCpuTimerInfo(jvmtiEnv* env, jvmtiTimerInfo* info_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetCurrentThreadCpuTimerInfo", _ReturnAddress());
        logf("CALL GetCurrentThreadCpuTimerInfo env=%p", env);
    }
    jvmtiError result = original_GetCurrentThreadCpuTimerInfo(env, info_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetCurrentThreadCpuTimerInfo env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetCurrentThreadCpuTime) original_GetCurrentThreadCpuTime = nullptr;
static jvmtiError JNICALL wrap_GetCurrentThreadCpuTime(jvmtiEnv* env, jlong* nanos_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetCurrentThreadCpuTime", _ReturnAddress());
        logf("CALL GetCurrentThreadCpuTime env=%p", env);
    }
    jvmtiError result = original_GetCurrentThreadCpuTime(env, nanos_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetCurrentThreadCpuTime env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetThreadCpuTimerInfo) original_GetThreadCpuTimerInfo = nullptr;
static jvmtiError JNICALL wrap_GetThreadCpuTimerInfo(jvmtiEnv* env, jvmtiTimerInfo* info_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetThreadCpuTimerInfo", _ReturnAddress());
        logf("CALL GetThreadCpuTimerInfo env=%p", env);
    }
    jvmtiError result = original_GetThreadCpuTimerInfo(env, info_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetThreadCpuTimerInfo env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetThreadCpuTime) original_GetThreadCpuTime = nullptr;
static jvmtiError JNICALL wrap_GetThreadCpuTime(jvmtiEnv* env, jthread thread, jlong* nanos_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetThreadCpuTime", _ReturnAddress());
        logf("CALL GetThreadCpuTime env=%p", env);
    }
    jvmtiError result = original_GetThreadCpuTime(env, thread, nanos_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetThreadCpuTime env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetTimerInfo) original_GetTimerInfo = nullptr;
static jvmtiError JNICALL wrap_GetTimerInfo(jvmtiEnv* env, jvmtiTimerInfo* info_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetTimerInfo", _ReturnAddress());
        logf("CALL GetTimerInfo env=%p", env);
    }
    jvmtiError result = original_GetTimerInfo(env, info_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetTimerInfo env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetTime) original_GetTime = nullptr;
static jvmtiError JNICALL wrap_GetTime(jvmtiEnv* env, jlong* nanos_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetTime", _ReturnAddress());
        logf("CALL GetTime env=%p", env);
    }
    jvmtiError result = original_GetTime(env, nanos_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetTime env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetPotentialCapabilities) original_GetPotentialCapabilities = nullptr;
static jvmtiError JNICALL wrap_GetPotentialCapabilities(jvmtiEnv* env, jvmtiCapabilities* capabilities_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetPotentialCapabilities", _ReturnAddress());
        logf("CALL GetPotentialCapabilities env=%p", env);
    }
    jvmtiError result = original_GetPotentialCapabilities(env, capabilities_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetPotentialCapabilities env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::RelinquishCapabilities) original_RelinquishCapabilities = nullptr;
static jvmtiError JNICALL wrap_RelinquishCapabilities(jvmtiEnv* env, const jvmtiCapabilities* capabilities_ptr) {
    if (g_log_all_jvmti) {
        log_caller("RelinquishCapabilities", _ReturnAddress());
        logf("CALL RelinquishCapabilities env=%p", env);
    }
    jvmtiError result = original_RelinquishCapabilities(env, capabilities_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN RelinquishCapabilities env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetAvailableProcessors) original_GetAvailableProcessors = nullptr;
static jvmtiError JNICALL wrap_GetAvailableProcessors(jvmtiEnv* env, jint* processor_count_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetAvailableProcessors", _ReturnAddress());
        logf("CALL GetAvailableProcessors env=%p", env);
    }
    jvmtiError result = original_GetAvailableProcessors(env, processor_count_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetAvailableProcessors env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetClassVersionNumbers) original_GetClassVersionNumbers = nullptr;
static jvmtiError JNICALL wrap_GetClassVersionNumbers(jvmtiEnv* env, jclass klass, jint* minor_version_ptr, jint* major_version_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetClassVersionNumbers", _ReturnAddress());
        logf("CALL GetClassVersionNumbers env=%p", env);
    }
    jvmtiError result = original_GetClassVersionNumbers(env, klass, minor_version_ptr, major_version_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetClassVersionNumbers env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetConstantPool) original_GetConstantPool = nullptr;
static jvmtiError JNICALL wrap_GetConstantPool(jvmtiEnv* env, jclass klass, jint* constant_pool_count_ptr, jint* constant_pool_byte_count_ptr, unsigned char** constant_pool_bytes_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetConstantPool", _ReturnAddress());
        logf("CALL GetConstantPool env=%p", env);
    }
    jvmtiError result = original_GetConstantPool(env, klass, constant_pool_count_ptr, constant_pool_byte_count_ptr, constant_pool_bytes_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetConstantPool env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetEnvironmentLocalStorage) original_GetEnvironmentLocalStorage = nullptr;
static jvmtiError JNICALL wrap_GetEnvironmentLocalStorage(jvmtiEnv* env, void** data_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetEnvironmentLocalStorage", _ReturnAddress());
        logf("CALL GetEnvironmentLocalStorage env=%p", env);
    }
    jvmtiError result = original_GetEnvironmentLocalStorage(env, data_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetEnvironmentLocalStorage env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetEnvironmentLocalStorage) original_SetEnvironmentLocalStorage = nullptr;
static jvmtiError JNICALL wrap_SetEnvironmentLocalStorage(jvmtiEnv* env, const void* data) {
    if (g_log_all_jvmti) {
        log_caller("SetEnvironmentLocalStorage", _ReturnAddress());
        logf("CALL SetEnvironmentLocalStorage env=%p", env);
    }
    jvmtiError result = original_SetEnvironmentLocalStorage(env, data);
    if (g_log_all_jvmti) {
        logf("RETURN SetEnvironmentLocalStorage env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::AddToBootstrapClassLoaderSearch) original_AddToBootstrapClassLoaderSearch = nullptr;
static jvmtiError JNICALL wrap_AddToBootstrapClassLoaderSearch(jvmtiEnv* env, const char* segment) {
    if (g_log_all_jvmti) {
        log_caller("AddToBootstrapClassLoaderSearch", _ReturnAddress());
        logf("CALL AddToBootstrapClassLoaderSearch env=%p", env);
    }
    jvmtiError result = original_AddToBootstrapClassLoaderSearch(env, segment);
    if (g_log_all_jvmti) {
        logf("RETURN AddToBootstrapClassLoaderSearch env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetVerboseFlag) original_SetVerboseFlag = nullptr;
static jvmtiError JNICALL wrap_SetVerboseFlag(jvmtiEnv* env, jvmtiVerboseFlag flag, jboolean value) {
    if (g_log_all_jvmti) {
        log_caller("SetVerboseFlag", _ReturnAddress());
        logf("CALL SetVerboseFlag env=%p", env);
    }
    jvmtiError result = original_SetVerboseFlag(env, flag, value);
    if (g_log_all_jvmti) {
        logf("RETURN SetVerboseFlag env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::AddToSystemClassLoaderSearch) original_AddToSystemClassLoaderSearch = nullptr;
static jvmtiError JNICALL wrap_AddToSystemClassLoaderSearch(jvmtiEnv* env, const char* segment) {
    if (g_log_all_jvmti) {
        log_caller("AddToSystemClassLoaderSearch", _ReturnAddress());
        logf("CALL AddToSystemClassLoaderSearch env=%p", env);
    }
    jvmtiError result = original_AddToSystemClassLoaderSearch(env, segment);
    if (g_log_all_jvmti) {
        logf("RETURN AddToSystemClassLoaderSearch env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetOwnedMonitorStackDepthInfo) original_GetOwnedMonitorStackDepthInfo = nullptr;
static jvmtiError JNICALL wrap_GetOwnedMonitorStackDepthInfo(jvmtiEnv* env, jthread thread, jint* monitor_info_count_ptr, jvmtiMonitorStackDepthInfo** monitor_info_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetOwnedMonitorStackDepthInfo", _ReturnAddress());
        logf("CALL GetOwnedMonitorStackDepthInfo env=%p", env);
    }
    jvmtiError result = original_GetOwnedMonitorStackDepthInfo(env, thread, monitor_info_count_ptr, monitor_info_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetOwnedMonitorStackDepthInfo env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetObjectSize) original_GetObjectSize = nullptr;
static jvmtiError JNICALL wrap_GetObjectSize(jvmtiEnv* env, jobject object, jlong* size_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetObjectSize", _ReturnAddress());
        logf("CALL GetObjectSize env=%p", env);
    }
    jvmtiError result = original_GetObjectSize(env, object, size_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetObjectSize env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::GetLocalInstance) original_GetLocalInstance = nullptr;
static jvmtiError JNICALL wrap_GetLocalInstance(jvmtiEnv* env, jthread thread, jint depth, jobject* value_ptr) {
    if (g_log_all_jvmti) {
        log_caller("GetLocalInstance", _ReturnAddress());
        logf("CALL GetLocalInstance env=%p", env);
    }
    jvmtiError result = original_GetLocalInstance(env, thread, depth, value_ptr);
    if (g_log_all_jvmti) {
        logf("RETURN GetLocalInstance env=%p error=%d", env, result);
    }
    return result;
}

static decltype(jvmtiInterface_1_::SetHeapSamplingInterval) original_SetHeapSamplingInterval = nullptr;
static jvmtiError JNICALL wrap_SetHeapSamplingInterval(jvmtiEnv* env, jint sampling_interval) {
    if (g_log_all_jvmti) {
        log_caller("SetHeapSamplingInterval", _ReturnAddress());
        logf("CALL SetHeapSamplingInterval env=%p", env);
    }
    jvmtiError result = original_SetHeapSamplingInterval(env, sampling_interval);
    if (g_log_all_jvmti) {
        logf("RETURN SetHeapSamplingInterval env=%p error=%d", env, result);
    }
    return result;
}

static const JvmtiWrapInfo jvmti_wrap_infos[] = {
    { offsetof(jvmtiInterface_1_, SetEventNotificationMode), "SetEventNotificationMode", reinterpret_cast<void*>(hooked_set_event_mode), reinterpret_cast<void**>(&original_set_event_mode) },
    { offsetof(jvmtiInterface_1_, GetAllModules), "GetAllModules", reinterpret_cast<void*>(wrap_GetAllModules), reinterpret_cast<void**>(&original_GetAllModules) },
    { offsetof(jvmtiInterface_1_, GetAllThreads), "GetAllThreads", reinterpret_cast<void*>(wrap_GetAllThreads), reinterpret_cast<void**>(&original_GetAllThreads) },
    { offsetof(jvmtiInterface_1_, SuspendThread), "SuspendThread", reinterpret_cast<void*>(wrap_SuspendThread), reinterpret_cast<void**>(&original_SuspendThread) },
    { offsetof(jvmtiInterface_1_, ResumeThread), "ResumeThread", reinterpret_cast<void*>(wrap_ResumeThread), reinterpret_cast<void**>(&original_ResumeThread) },
    { offsetof(jvmtiInterface_1_, StopThread), "StopThread", reinterpret_cast<void*>(wrap_StopThread), reinterpret_cast<void**>(&original_StopThread) },
    { offsetof(jvmtiInterface_1_, InterruptThread), "InterruptThread", reinterpret_cast<void*>(wrap_InterruptThread), reinterpret_cast<void**>(&original_InterruptThread) },
    { offsetof(jvmtiInterface_1_, GetThreadInfo), "GetThreadInfo", reinterpret_cast<void*>(wrap_GetThreadInfo), reinterpret_cast<void**>(&original_GetThreadInfo) },
    { offsetof(jvmtiInterface_1_, GetOwnedMonitorInfo), "GetOwnedMonitorInfo", reinterpret_cast<void*>(wrap_GetOwnedMonitorInfo), reinterpret_cast<void**>(&original_GetOwnedMonitorInfo) },
    { offsetof(jvmtiInterface_1_, GetCurrentContendedMonitor), "GetCurrentContendedMonitor", reinterpret_cast<void*>(wrap_GetCurrentContendedMonitor), reinterpret_cast<void**>(&original_GetCurrentContendedMonitor) },
    { offsetof(jvmtiInterface_1_, RunAgentThread), "RunAgentThread", reinterpret_cast<void*>(wrap_RunAgentThread), reinterpret_cast<void**>(&original_RunAgentThread) },
    { offsetof(jvmtiInterface_1_, GetTopThreadGroups), "GetTopThreadGroups", reinterpret_cast<void*>(wrap_GetTopThreadGroups), reinterpret_cast<void**>(&original_GetTopThreadGroups) },
    { offsetof(jvmtiInterface_1_, GetThreadGroupInfo), "GetThreadGroupInfo", reinterpret_cast<void*>(wrap_GetThreadGroupInfo), reinterpret_cast<void**>(&original_GetThreadGroupInfo) },
    { offsetof(jvmtiInterface_1_, GetThreadGroupChildren), "GetThreadGroupChildren", reinterpret_cast<void*>(wrap_GetThreadGroupChildren), reinterpret_cast<void**>(&original_GetThreadGroupChildren) },
    { offsetof(jvmtiInterface_1_, GetFrameCount), "GetFrameCount", reinterpret_cast<void*>(wrap_GetFrameCount), reinterpret_cast<void**>(&original_GetFrameCount) },
    { offsetof(jvmtiInterface_1_, GetThreadState), "GetThreadState", reinterpret_cast<void*>(wrap_GetThreadState), reinterpret_cast<void**>(&original_GetThreadState) },
    { offsetof(jvmtiInterface_1_, GetCurrentThread), "GetCurrentThread", reinterpret_cast<void*>(wrap_GetCurrentThread), reinterpret_cast<void**>(&original_GetCurrentThread) },
    { offsetof(jvmtiInterface_1_, GetFrameLocation), "GetFrameLocation", reinterpret_cast<void*>(wrap_GetFrameLocation), reinterpret_cast<void**>(&original_GetFrameLocation) },
    { offsetof(jvmtiInterface_1_, NotifyFramePop), "NotifyFramePop", reinterpret_cast<void*>(wrap_NotifyFramePop), reinterpret_cast<void**>(&original_NotifyFramePop) },
    { offsetof(jvmtiInterface_1_, GetLocalObject), "GetLocalObject", reinterpret_cast<void*>(wrap_GetLocalObject), reinterpret_cast<void**>(&original_GetLocalObject) },
    { offsetof(jvmtiInterface_1_, GetLocalInt), "GetLocalInt", reinterpret_cast<void*>(wrap_GetLocalInt), reinterpret_cast<void**>(&original_GetLocalInt) },
    { offsetof(jvmtiInterface_1_, GetLocalLong), "GetLocalLong", reinterpret_cast<void*>(wrap_GetLocalLong), reinterpret_cast<void**>(&original_GetLocalLong) },
    { offsetof(jvmtiInterface_1_, GetLocalFloat), "GetLocalFloat", reinterpret_cast<void*>(wrap_GetLocalFloat), reinterpret_cast<void**>(&original_GetLocalFloat) },
    { offsetof(jvmtiInterface_1_, GetLocalDouble), "GetLocalDouble", reinterpret_cast<void*>(wrap_GetLocalDouble), reinterpret_cast<void**>(&original_GetLocalDouble) },
    { offsetof(jvmtiInterface_1_, SetLocalObject), "SetLocalObject", reinterpret_cast<void*>(wrap_SetLocalObject), reinterpret_cast<void**>(&original_SetLocalObject) },
    { offsetof(jvmtiInterface_1_, SetLocalInt), "SetLocalInt", reinterpret_cast<void*>(wrap_SetLocalInt), reinterpret_cast<void**>(&original_SetLocalInt) },
    { offsetof(jvmtiInterface_1_, SetLocalLong), "SetLocalLong", reinterpret_cast<void*>(wrap_SetLocalLong), reinterpret_cast<void**>(&original_SetLocalLong) },
    { offsetof(jvmtiInterface_1_, SetLocalFloat), "SetLocalFloat", reinterpret_cast<void*>(wrap_SetLocalFloat), reinterpret_cast<void**>(&original_SetLocalFloat) },
    { offsetof(jvmtiInterface_1_, SetLocalDouble), "SetLocalDouble", reinterpret_cast<void*>(wrap_SetLocalDouble), reinterpret_cast<void**>(&original_SetLocalDouble) },
    { offsetof(jvmtiInterface_1_, CreateRawMonitor), "CreateRawMonitor", reinterpret_cast<void*>(wrap_CreateRawMonitor), reinterpret_cast<void**>(&original_CreateRawMonitor) },
    { offsetof(jvmtiInterface_1_, DestroyRawMonitor), "DestroyRawMonitor", reinterpret_cast<void*>(wrap_DestroyRawMonitor), reinterpret_cast<void**>(&original_DestroyRawMonitor) },
    { offsetof(jvmtiInterface_1_, RawMonitorEnter), "RawMonitorEnter", reinterpret_cast<void*>(wrap_RawMonitorEnter), reinterpret_cast<void**>(&original_RawMonitorEnter) },
    { offsetof(jvmtiInterface_1_, RawMonitorExit), "RawMonitorExit", reinterpret_cast<void*>(wrap_RawMonitorExit), reinterpret_cast<void**>(&original_RawMonitorExit) },
    { offsetof(jvmtiInterface_1_, RawMonitorWait), "RawMonitorWait", reinterpret_cast<void*>(wrap_RawMonitorWait), reinterpret_cast<void**>(&original_RawMonitorWait) },
    { offsetof(jvmtiInterface_1_, RawMonitorNotify), "RawMonitorNotify", reinterpret_cast<void*>(wrap_RawMonitorNotify), reinterpret_cast<void**>(&original_RawMonitorNotify) },
    { offsetof(jvmtiInterface_1_, RawMonitorNotifyAll), "RawMonitorNotifyAll", reinterpret_cast<void*>(wrap_RawMonitorNotifyAll), reinterpret_cast<void**>(&original_RawMonitorNotifyAll) },
    { offsetof(jvmtiInterface_1_, SetBreakpoint), "SetBreakpoint", reinterpret_cast<void*>(wrap_SetBreakpoint), reinterpret_cast<void**>(&original_SetBreakpoint) },
    { offsetof(jvmtiInterface_1_, ClearBreakpoint), "ClearBreakpoint", reinterpret_cast<void*>(wrap_ClearBreakpoint), reinterpret_cast<void**>(&original_ClearBreakpoint) },
    { offsetof(jvmtiInterface_1_, GetNamedModule), "GetNamedModule", reinterpret_cast<void*>(wrap_GetNamedModule), reinterpret_cast<void**>(&original_GetNamedModule) },
    { offsetof(jvmtiInterface_1_, SetFieldAccessWatch), "SetFieldAccessWatch", reinterpret_cast<void*>(wrap_SetFieldAccessWatch), reinterpret_cast<void**>(&original_SetFieldAccessWatch) },
    { offsetof(jvmtiInterface_1_, ClearFieldAccessWatch), "ClearFieldAccessWatch", reinterpret_cast<void*>(wrap_ClearFieldAccessWatch), reinterpret_cast<void**>(&original_ClearFieldAccessWatch) },
    { offsetof(jvmtiInterface_1_, SetFieldModificationWatch), "SetFieldModificationWatch", reinterpret_cast<void*>(wrap_SetFieldModificationWatch), reinterpret_cast<void**>(&original_SetFieldModificationWatch) },
    { offsetof(jvmtiInterface_1_, ClearFieldModificationWatch), "ClearFieldModificationWatch", reinterpret_cast<void*>(wrap_ClearFieldModificationWatch), reinterpret_cast<void**>(&original_ClearFieldModificationWatch) },
    { offsetof(jvmtiInterface_1_, IsModifiableClass), "IsModifiableClass", reinterpret_cast<void*>(wrap_IsModifiableClass), reinterpret_cast<void**>(&original_IsModifiableClass) },
    { offsetof(jvmtiInterface_1_, Allocate), "Allocate", reinterpret_cast<void*>(wrap_Allocate), reinterpret_cast<void**>(&original_Allocate) },
    { offsetof(jvmtiInterface_1_, Deallocate), "Deallocate", reinterpret_cast<void*>(wrap_Deallocate), reinterpret_cast<void**>(&original_Deallocate) },
    { offsetof(jvmtiInterface_1_, GetClassSignature), "GetClassSignature", reinterpret_cast<void*>(wrap_GetClassSignature), reinterpret_cast<void**>(&original_GetClassSignature) },
    { offsetof(jvmtiInterface_1_, GetClassStatus), "GetClassStatus", reinterpret_cast<void*>(wrap_GetClassStatus), reinterpret_cast<void**>(&original_GetClassStatus) },
    { offsetof(jvmtiInterface_1_, GetSourceFileName), "GetSourceFileName", reinterpret_cast<void*>(wrap_GetSourceFileName), reinterpret_cast<void**>(&original_GetSourceFileName) },
    { offsetof(jvmtiInterface_1_, GetClassModifiers), "GetClassModifiers", reinterpret_cast<void*>(wrap_GetClassModifiers), reinterpret_cast<void**>(&original_GetClassModifiers) },
    { offsetof(jvmtiInterface_1_, GetClassMethods), "GetClassMethods", reinterpret_cast<void*>(wrap_GetClassMethods), reinterpret_cast<void**>(&original_GetClassMethods) },
    { offsetof(jvmtiInterface_1_, GetClassFields), "GetClassFields", reinterpret_cast<void*>(wrap_GetClassFields), reinterpret_cast<void**>(&original_GetClassFields) },
    { offsetof(jvmtiInterface_1_, GetImplementedInterfaces), "GetImplementedInterfaces", reinterpret_cast<void*>(wrap_GetImplementedInterfaces), reinterpret_cast<void**>(&original_GetImplementedInterfaces) },
    { offsetof(jvmtiInterface_1_, IsInterface), "IsInterface", reinterpret_cast<void*>(wrap_IsInterface), reinterpret_cast<void**>(&original_IsInterface) },
    { offsetof(jvmtiInterface_1_, IsArrayClass), "IsArrayClass", reinterpret_cast<void*>(wrap_IsArrayClass), reinterpret_cast<void**>(&original_IsArrayClass) },
    { offsetof(jvmtiInterface_1_, GetClassLoader), "GetClassLoader", reinterpret_cast<void*>(wrap_GetClassLoader), reinterpret_cast<void**>(&original_GetClassLoader) },
    { offsetof(jvmtiInterface_1_, GetObjectHashCode), "GetObjectHashCode", reinterpret_cast<void*>(wrap_GetObjectHashCode), reinterpret_cast<void**>(&original_GetObjectHashCode) },
    { offsetof(jvmtiInterface_1_, GetObjectMonitorUsage), "GetObjectMonitorUsage", reinterpret_cast<void*>(wrap_GetObjectMonitorUsage), reinterpret_cast<void**>(&original_GetObjectMonitorUsage) },
    { offsetof(jvmtiInterface_1_, GetFieldName), "GetFieldName", reinterpret_cast<void*>(wrap_GetFieldName), reinterpret_cast<void**>(&original_GetFieldName) },
    { offsetof(jvmtiInterface_1_, GetFieldDeclaringClass), "GetFieldDeclaringClass", reinterpret_cast<void*>(wrap_GetFieldDeclaringClass), reinterpret_cast<void**>(&original_GetFieldDeclaringClass) },
    { offsetof(jvmtiInterface_1_, GetFieldModifiers), "GetFieldModifiers", reinterpret_cast<void*>(wrap_GetFieldModifiers), reinterpret_cast<void**>(&original_GetFieldModifiers) },
    { offsetof(jvmtiInterface_1_, IsFieldSynthetic), "IsFieldSynthetic", reinterpret_cast<void*>(wrap_IsFieldSynthetic), reinterpret_cast<void**>(&original_IsFieldSynthetic) },
    { offsetof(jvmtiInterface_1_, GetMethodName), "GetMethodName", reinterpret_cast<void*>(wrap_GetMethodName), reinterpret_cast<void**>(&original_GetMethodName) },
    { offsetof(jvmtiInterface_1_, GetMethodDeclaringClass), "GetMethodDeclaringClass", reinterpret_cast<void*>(wrap_GetMethodDeclaringClass), reinterpret_cast<void**>(&original_GetMethodDeclaringClass) },
    { offsetof(jvmtiInterface_1_, GetMethodModifiers), "GetMethodModifiers", reinterpret_cast<void*>(wrap_GetMethodModifiers), reinterpret_cast<void**>(&original_GetMethodModifiers) },
    { offsetof(jvmtiInterface_1_, GetMaxLocals), "GetMaxLocals", reinterpret_cast<void*>(wrap_GetMaxLocals), reinterpret_cast<void**>(&original_GetMaxLocals) },
    { offsetof(jvmtiInterface_1_, GetArgumentsSize), "GetArgumentsSize", reinterpret_cast<void*>(wrap_GetArgumentsSize), reinterpret_cast<void**>(&original_GetArgumentsSize) },
    { offsetof(jvmtiInterface_1_, GetLineNumberTable), "GetLineNumberTable", reinterpret_cast<void*>(wrap_GetLineNumberTable), reinterpret_cast<void**>(&original_GetLineNumberTable) },
    { offsetof(jvmtiInterface_1_, GetMethodLocation), "GetMethodLocation", reinterpret_cast<void*>(wrap_GetMethodLocation), reinterpret_cast<void**>(&original_GetMethodLocation) },
    { offsetof(jvmtiInterface_1_, GetLocalVariableTable), "GetLocalVariableTable", reinterpret_cast<void*>(wrap_GetLocalVariableTable), reinterpret_cast<void**>(&original_GetLocalVariableTable) },
    { offsetof(jvmtiInterface_1_, SetNativeMethodPrefix), "SetNativeMethodPrefix", reinterpret_cast<void*>(wrap_SetNativeMethodPrefix), reinterpret_cast<void**>(&original_SetNativeMethodPrefix) },
    { offsetof(jvmtiInterface_1_, SetNativeMethodPrefixes), "SetNativeMethodPrefixes", reinterpret_cast<void*>(wrap_SetNativeMethodPrefixes), reinterpret_cast<void**>(&original_SetNativeMethodPrefixes) },
    { offsetof(jvmtiInterface_1_, GetBytecodes), "GetBytecodes", reinterpret_cast<void*>(wrap_GetBytecodes), reinterpret_cast<void**>(&original_GetBytecodes) },
    { offsetof(jvmtiInterface_1_, IsMethodNative), "IsMethodNative", reinterpret_cast<void*>(wrap_IsMethodNative), reinterpret_cast<void**>(&original_IsMethodNative) },
    { offsetof(jvmtiInterface_1_, IsMethodSynthetic), "IsMethodSynthetic", reinterpret_cast<void*>(wrap_IsMethodSynthetic), reinterpret_cast<void**>(&original_IsMethodSynthetic) },
    { offsetof(jvmtiInterface_1_, GetLoadedClasses), "GetLoadedClasses", reinterpret_cast<void*>(wrap_GetLoadedClasses), reinterpret_cast<void**>(&original_GetLoadedClasses) },
    { offsetof(jvmtiInterface_1_, GetClassLoaderClasses), "GetClassLoaderClasses", reinterpret_cast<void*>(wrap_GetClassLoaderClasses), reinterpret_cast<void**>(&original_GetClassLoaderClasses) },
    { offsetof(jvmtiInterface_1_, PopFrame), "PopFrame", reinterpret_cast<void*>(wrap_PopFrame), reinterpret_cast<void**>(&original_PopFrame) },
    { offsetof(jvmtiInterface_1_, ForceEarlyReturnObject), "ForceEarlyReturnObject", reinterpret_cast<void*>(wrap_ForceEarlyReturnObject), reinterpret_cast<void**>(&original_ForceEarlyReturnObject) },
    { offsetof(jvmtiInterface_1_, ForceEarlyReturnInt), "ForceEarlyReturnInt", reinterpret_cast<void*>(wrap_ForceEarlyReturnInt), reinterpret_cast<void**>(&original_ForceEarlyReturnInt) },
    { offsetof(jvmtiInterface_1_, ForceEarlyReturnLong), "ForceEarlyReturnLong", reinterpret_cast<void*>(wrap_ForceEarlyReturnLong), reinterpret_cast<void**>(&original_ForceEarlyReturnLong) },
    { offsetof(jvmtiInterface_1_, ForceEarlyReturnFloat), "ForceEarlyReturnFloat", reinterpret_cast<void*>(wrap_ForceEarlyReturnFloat), reinterpret_cast<void**>(&original_ForceEarlyReturnFloat) },
    { offsetof(jvmtiInterface_1_, ForceEarlyReturnDouble), "ForceEarlyReturnDouble", reinterpret_cast<void*>(wrap_ForceEarlyReturnDouble), reinterpret_cast<void**>(&original_ForceEarlyReturnDouble) },
    { offsetof(jvmtiInterface_1_, ForceEarlyReturnVoid), "ForceEarlyReturnVoid", reinterpret_cast<void*>(wrap_ForceEarlyReturnVoid), reinterpret_cast<void**>(&original_ForceEarlyReturnVoid) },
    { offsetof(jvmtiInterface_1_, RedefineClasses), "RedefineClasses", reinterpret_cast<void*>(hooked_redefine), reinterpret_cast<void**>(&original_redefine) },
    { offsetof(jvmtiInterface_1_, GetVersionNumber), "GetVersionNumber", reinterpret_cast<void*>(wrap_GetVersionNumber), reinterpret_cast<void**>(&original_GetVersionNumber) },
    { offsetof(jvmtiInterface_1_, GetCapabilities), "GetCapabilities", reinterpret_cast<void*>(hooked_get_capabilities), reinterpret_cast<void**>(&original_get_capabilities) },
    { offsetof(jvmtiInterface_1_, GetSourceDebugExtension), "GetSourceDebugExtension", reinterpret_cast<void*>(wrap_GetSourceDebugExtension), reinterpret_cast<void**>(&original_GetSourceDebugExtension) },
    { offsetof(jvmtiInterface_1_, IsMethodObsolete), "IsMethodObsolete", reinterpret_cast<void*>(wrap_IsMethodObsolete), reinterpret_cast<void**>(&original_IsMethodObsolete) },
    { offsetof(jvmtiInterface_1_, SuspendThreadList), "SuspendThreadList", reinterpret_cast<void*>(wrap_SuspendThreadList), reinterpret_cast<void**>(&original_SuspendThreadList) },
    { offsetof(jvmtiInterface_1_, ResumeThreadList), "ResumeThreadList", reinterpret_cast<void*>(wrap_ResumeThreadList), reinterpret_cast<void**>(&original_ResumeThreadList) },
    { offsetof(jvmtiInterface_1_, AddModuleReads), "AddModuleReads", reinterpret_cast<void*>(wrap_AddModuleReads), reinterpret_cast<void**>(&original_AddModuleReads) },
    { offsetof(jvmtiInterface_1_, AddModuleExports), "AddModuleExports", reinterpret_cast<void*>(wrap_AddModuleExports), reinterpret_cast<void**>(&original_AddModuleExports) },
    { offsetof(jvmtiInterface_1_, AddModuleOpens), "AddModuleOpens", reinterpret_cast<void*>(wrap_AddModuleOpens), reinterpret_cast<void**>(&original_AddModuleOpens) },
    { offsetof(jvmtiInterface_1_, AddModuleUses), "AddModuleUses", reinterpret_cast<void*>(wrap_AddModuleUses), reinterpret_cast<void**>(&original_AddModuleUses) },
    { offsetof(jvmtiInterface_1_, AddModuleProvides), "AddModuleProvides", reinterpret_cast<void*>(wrap_AddModuleProvides), reinterpret_cast<void**>(&original_AddModuleProvides) },
    { offsetof(jvmtiInterface_1_, IsModifiableModule), "IsModifiableModule", reinterpret_cast<void*>(wrap_IsModifiableModule), reinterpret_cast<void**>(&original_IsModifiableModule) },
    { offsetof(jvmtiInterface_1_, GetAllStackTraces), "GetAllStackTraces", reinterpret_cast<void*>(wrap_GetAllStackTraces), reinterpret_cast<void**>(&original_GetAllStackTraces) },
    { offsetof(jvmtiInterface_1_, GetThreadListStackTraces), "GetThreadListStackTraces", reinterpret_cast<void*>(wrap_GetThreadListStackTraces), reinterpret_cast<void**>(&original_GetThreadListStackTraces) },
    { offsetof(jvmtiInterface_1_, GetThreadLocalStorage), "GetThreadLocalStorage", reinterpret_cast<void*>(wrap_GetThreadLocalStorage), reinterpret_cast<void**>(&original_GetThreadLocalStorage) },
    { offsetof(jvmtiInterface_1_, SetThreadLocalStorage), "SetThreadLocalStorage", reinterpret_cast<void*>(wrap_SetThreadLocalStorage), reinterpret_cast<void**>(&original_SetThreadLocalStorage) },
    { offsetof(jvmtiInterface_1_, GetStackTrace), "GetStackTrace", reinterpret_cast<void*>(wrap_GetStackTrace), reinterpret_cast<void**>(&original_GetStackTrace) },
    { offsetof(jvmtiInterface_1_, GetTag), "GetTag", reinterpret_cast<void*>(wrap_GetTag), reinterpret_cast<void**>(&original_GetTag) },
    { offsetof(jvmtiInterface_1_, SetTag), "SetTag", reinterpret_cast<void*>(wrap_SetTag), reinterpret_cast<void**>(&original_SetTag) },
    { offsetof(jvmtiInterface_1_, ForceGarbageCollection), "ForceGarbageCollection", reinterpret_cast<void*>(wrap_ForceGarbageCollection), reinterpret_cast<void**>(&original_ForceGarbageCollection) },
    { offsetof(jvmtiInterface_1_, IterateOverObjectsReachableFromObject), "IterateOverObjectsReachableFromObject", reinterpret_cast<void*>(wrap_IterateOverObjectsReachableFromObject), reinterpret_cast<void**>(&original_IterateOverObjectsReachableFromObject) },
    { offsetof(jvmtiInterface_1_, IterateOverReachableObjects), "IterateOverReachableObjects", reinterpret_cast<void*>(wrap_IterateOverReachableObjects), reinterpret_cast<void**>(&original_IterateOverReachableObjects) },
    { offsetof(jvmtiInterface_1_, IterateOverHeap), "IterateOverHeap", reinterpret_cast<void*>(wrap_IterateOverHeap), reinterpret_cast<void**>(&original_IterateOverHeap) },
    { offsetof(jvmtiInterface_1_, IterateOverInstancesOfClass), "IterateOverInstancesOfClass", reinterpret_cast<void*>(wrap_IterateOverInstancesOfClass), reinterpret_cast<void**>(&original_IterateOverInstancesOfClass) },
    { offsetof(jvmtiInterface_1_, GetObjectsWithTags), "GetObjectsWithTags", reinterpret_cast<void*>(wrap_GetObjectsWithTags), reinterpret_cast<void**>(&original_GetObjectsWithTags) },
    { offsetof(jvmtiInterface_1_, FollowReferences), "FollowReferences", reinterpret_cast<void*>(wrap_FollowReferences), reinterpret_cast<void**>(&original_FollowReferences) },
    { offsetof(jvmtiInterface_1_, IterateThroughHeap), "IterateThroughHeap", reinterpret_cast<void*>(wrap_IterateThroughHeap), reinterpret_cast<void**>(&original_IterateThroughHeap) },
    { offsetof(jvmtiInterface_1_, SetJNIFunctionTable), "SetJNIFunctionTable", reinterpret_cast<void*>(wrap_SetJNIFunctionTable), reinterpret_cast<void**>(&original_SetJNIFunctionTable) },
    { offsetof(jvmtiInterface_1_, GetJNIFunctionTable), "GetJNIFunctionTable", reinterpret_cast<void*>(wrap_GetJNIFunctionTable), reinterpret_cast<void**>(&original_GetJNIFunctionTable) },
    { offsetof(jvmtiInterface_1_, SetEventCallbacks), "SetEventCallbacks", reinterpret_cast<void*>(hooked_set_callbacks), reinterpret_cast<void**>(&original_set_callbacks) },
    { offsetof(jvmtiInterface_1_, GenerateEvents), "GenerateEvents", reinterpret_cast<void*>(hooked_generate_events), reinterpret_cast<void**>(&original_generate_events) },
    { offsetof(jvmtiInterface_1_, GetExtensionFunctions), "GetExtensionFunctions", reinterpret_cast<void*>(wrap_GetExtensionFunctions), reinterpret_cast<void**>(&original_GetExtensionFunctions) },
    { offsetof(jvmtiInterface_1_, GetExtensionEvents), "GetExtensionEvents", reinterpret_cast<void*>(wrap_GetExtensionEvents), reinterpret_cast<void**>(&original_GetExtensionEvents) },
    { offsetof(jvmtiInterface_1_, SetExtensionEventCallback), "SetExtensionEventCallback", reinterpret_cast<void*>(wrap_SetExtensionEventCallback), reinterpret_cast<void**>(&original_SetExtensionEventCallback) },
    { offsetof(jvmtiInterface_1_, DisposeEnvironment), "DisposeEnvironment", reinterpret_cast<void*>(hooked_dispose), reinterpret_cast<void**>(&original_dispose) },
    { offsetof(jvmtiInterface_1_, GetErrorName), "GetErrorName", reinterpret_cast<void*>(wrap_GetErrorName), reinterpret_cast<void**>(&original_GetErrorName) },
    { offsetof(jvmtiInterface_1_, GetJLocationFormat), "GetJLocationFormat", reinterpret_cast<void*>(wrap_GetJLocationFormat), reinterpret_cast<void**>(&original_GetJLocationFormat) },
    { offsetof(jvmtiInterface_1_, GetSystemProperties), "GetSystemProperties", reinterpret_cast<void*>(wrap_GetSystemProperties), reinterpret_cast<void**>(&original_GetSystemProperties) },
    { offsetof(jvmtiInterface_1_, GetSystemProperty), "GetSystemProperty", reinterpret_cast<void*>(wrap_GetSystemProperty), reinterpret_cast<void**>(&original_GetSystemProperty) },
    { offsetof(jvmtiInterface_1_, SetSystemProperty), "SetSystemProperty", reinterpret_cast<void*>(wrap_SetSystemProperty), reinterpret_cast<void**>(&original_SetSystemProperty) },
    { offsetof(jvmtiInterface_1_, GetPhase), "GetPhase", reinterpret_cast<void*>(wrap_GetPhase), reinterpret_cast<void**>(&original_GetPhase) },
    { offsetof(jvmtiInterface_1_, GetCurrentThreadCpuTimerInfo), "GetCurrentThreadCpuTimerInfo", reinterpret_cast<void*>(wrap_GetCurrentThreadCpuTimerInfo), reinterpret_cast<void**>(&original_GetCurrentThreadCpuTimerInfo) },
    { offsetof(jvmtiInterface_1_, GetCurrentThreadCpuTime), "GetCurrentThreadCpuTime", reinterpret_cast<void*>(wrap_GetCurrentThreadCpuTime), reinterpret_cast<void**>(&original_GetCurrentThreadCpuTime) },
    { offsetof(jvmtiInterface_1_, GetThreadCpuTimerInfo), "GetThreadCpuTimerInfo", reinterpret_cast<void*>(wrap_GetThreadCpuTimerInfo), reinterpret_cast<void**>(&original_GetThreadCpuTimerInfo) },
    { offsetof(jvmtiInterface_1_, GetThreadCpuTime), "GetThreadCpuTime", reinterpret_cast<void*>(wrap_GetThreadCpuTime), reinterpret_cast<void**>(&original_GetThreadCpuTime) },
    { offsetof(jvmtiInterface_1_, GetTimerInfo), "GetTimerInfo", reinterpret_cast<void*>(wrap_GetTimerInfo), reinterpret_cast<void**>(&original_GetTimerInfo) },
    { offsetof(jvmtiInterface_1_, GetTime), "GetTime", reinterpret_cast<void*>(wrap_GetTime), reinterpret_cast<void**>(&original_GetTime) },
    { offsetof(jvmtiInterface_1_, GetPotentialCapabilities), "GetPotentialCapabilities", reinterpret_cast<void*>(wrap_GetPotentialCapabilities), reinterpret_cast<void**>(&original_GetPotentialCapabilities) },
    { offsetof(jvmtiInterface_1_, AddCapabilities), "AddCapabilities", reinterpret_cast<void*>(hooked_add_capabilities), reinterpret_cast<void**>(&original_add_capabilities) },
    { offsetof(jvmtiInterface_1_, RelinquishCapabilities), "RelinquishCapabilities", reinterpret_cast<void*>(wrap_RelinquishCapabilities), reinterpret_cast<void**>(&original_RelinquishCapabilities) },
    { offsetof(jvmtiInterface_1_, GetAvailableProcessors), "GetAvailableProcessors", reinterpret_cast<void*>(wrap_GetAvailableProcessors), reinterpret_cast<void**>(&original_GetAvailableProcessors) },
    { offsetof(jvmtiInterface_1_, GetClassVersionNumbers), "GetClassVersionNumbers", reinterpret_cast<void*>(wrap_GetClassVersionNumbers), reinterpret_cast<void**>(&original_GetClassVersionNumbers) },
    { offsetof(jvmtiInterface_1_, GetConstantPool), "GetConstantPool", reinterpret_cast<void*>(wrap_GetConstantPool), reinterpret_cast<void**>(&original_GetConstantPool) },
    { offsetof(jvmtiInterface_1_, GetEnvironmentLocalStorage), "GetEnvironmentLocalStorage", reinterpret_cast<void*>(wrap_GetEnvironmentLocalStorage), reinterpret_cast<void**>(&original_GetEnvironmentLocalStorage) },
    { offsetof(jvmtiInterface_1_, SetEnvironmentLocalStorage), "SetEnvironmentLocalStorage", reinterpret_cast<void*>(wrap_SetEnvironmentLocalStorage), reinterpret_cast<void**>(&original_SetEnvironmentLocalStorage) },
    { offsetof(jvmtiInterface_1_, AddToBootstrapClassLoaderSearch), "AddToBootstrapClassLoaderSearch", reinterpret_cast<void*>(wrap_AddToBootstrapClassLoaderSearch), reinterpret_cast<void**>(&original_AddToBootstrapClassLoaderSearch) },
    { offsetof(jvmtiInterface_1_, SetVerboseFlag), "SetVerboseFlag", reinterpret_cast<void*>(wrap_SetVerboseFlag), reinterpret_cast<void**>(&original_SetVerboseFlag) },
    { offsetof(jvmtiInterface_1_, AddToSystemClassLoaderSearch), "AddToSystemClassLoaderSearch", reinterpret_cast<void*>(wrap_AddToSystemClassLoaderSearch), reinterpret_cast<void**>(&original_AddToSystemClassLoaderSearch) },
    { offsetof(jvmtiInterface_1_, RetransformClasses), "RetransformClasses", reinterpret_cast<void*>(hooked_retransform), reinterpret_cast<void**>(&original_retransform) },
    { offsetof(jvmtiInterface_1_, GetOwnedMonitorStackDepthInfo), "GetOwnedMonitorStackDepthInfo", reinterpret_cast<void*>(wrap_GetOwnedMonitorStackDepthInfo), reinterpret_cast<void**>(&original_GetOwnedMonitorStackDepthInfo) },
    { offsetof(jvmtiInterface_1_, GetObjectSize), "GetObjectSize", reinterpret_cast<void*>(wrap_GetObjectSize), reinterpret_cast<void**>(&original_GetObjectSize) },
    { offsetof(jvmtiInterface_1_, GetLocalInstance), "GetLocalInstance", reinterpret_cast<void*>(wrap_GetLocalInstance), reinterpret_cast<void**>(&original_GetLocalInstance) },
    { offsetof(jvmtiInterface_1_, SetHeapSamplingInterval), "SetHeapSamplingInterval", reinterpret_cast<void*>(wrap_SetHeapSamplingInterval), reinterpret_cast<void**>(&original_SetHeapSamplingInterval) },
};
