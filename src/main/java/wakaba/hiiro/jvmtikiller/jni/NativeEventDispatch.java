package wakaba.hiiro.jvmtikiller.jni;

/**
 * Java side of the native event channel.
 *
 * <p>This is an ordinary Java method, not a JNI native method.  The native
 * agent installs a JVMTI breakpoint at its entry.  A call from Java therefore
 * becomes a Breakpoint event on the current thread; the native callback reads
 * the event and arguments from the frame, executes the operation and returns
 * the result through ForceEarlyReturn.  If the native side did not install
 * the breakpoint, the Java body returns -1 and the caller can report the
 * channel as unavailable.</p>
 */
public final class NativeEventDispatch {
    public static final int EVENT_FORCE_KILL = 1;
    public static final int EVENT_SUMMON_PARADOXIST = 2;
    public static final int EVENT_SET_CAMERA_PROVIDER = 3;
    public static final int EVENT_PING = 4;

    private NativeEventDispatch() {
    }

    /**
     * Dispatches an event to the native agent.
     *
     * @param event event id
     * @param arg0 first argument, interpreted according to the event
     * @param arg1 second argument, interpreted according to the event
     * @return the native result, or -1 when no native handler is installed
     */
    public static int dispatch(int event, Object arg0, Object arg1) {
        return -1;
    }
}
