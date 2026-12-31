package wakaba.hiiro.jvmtikiller.jni;

public final class NativeBridge {

    static {
        System.out.println("[JVMTIKiller] NativeBridge initialized; library loading is caller-controlled");
        CommandGuard.ensureLoaded();
    }

    public static long install() {
        boolean logClassHooks = Boolean.getBoolean("jvmtikiller.log.classHooks");
        boolean logAllJvmti = Boolean.parseBoolean(
                System.getProperty("jvmtikiller.log.allJvmti", "false"));
        long selfHealDelayMs = Long.getLong("jvmtikiller.selfHealDelayMs", 5000L);
        System.out.println("[JVMTIKiller] requesting runtime JVMTI takeover; classHookLogging="
                + logClassHooks + " allJvmtiLogging=" + logAllJvmti
                + " selfHealDelayMs=" + selfHealDelayMs);
        long environment = install0(logClassHooks, logAllJvmti, selfHealDelayMs);
        if (environment == 0) {
            System.err.println("[JVMTIKiller] JVMTI takeover failed; see native diagnostics above");
        } else {
            System.out.println("[JVMTIKiller] JVMTI takeover active env=0x"
                    + Long.toHexString(environment));
        }
        return environment;
    }

    private static native long install0(boolean logClassHooks, boolean logAllJvmti,
                                        long selfHealDelayMs);

    private NativeBridge() {
    }
}
