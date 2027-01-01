package wakaba.hiiro.jvmtikiller.jni;

public final class NativeBridge {

    static {
        System.out.println("[JVMTIKiller] NativeBridge initialized; JVMTI agent is loaded with -agentpath");
        CommandGuard.ensureLoaded();
    }

    private NativeBridge() {
    }
}
