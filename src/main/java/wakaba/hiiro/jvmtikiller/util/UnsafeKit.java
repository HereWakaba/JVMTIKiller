package wakaba.hiiro.jvmtikiller.util;

import java.lang.reflect.Field;
import sun.misc.Unsafe;

public final class UnsafeKit {

    private static final Unsafe UNSAFE;

    static {
        try {
            Field theUnsafe = Unsafe.class.getDeclaredField("theUnsafe");
            theUnsafe.setAccessible(true);
            UNSAFE = (Unsafe) theUnsafe.get(null);
        } catch (ReflectiveOperationException e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    private UnsafeKit() {
    }

    public static Unsafe unsafe() {
        return UNSAFE;
    }

    public static InstanceSlot instanceSlot(Field field) {
        return new InstanceSlot(field);
    }

    public static StaticSlot staticSlot(Field field) {
        return new StaticSlot(field);
    }

    public static final class InstanceSlot {
        private final Field field;
        private final long offset;

        private InstanceSlot(Field field) {
            this.field = field;
            this.offset = UNSAFE.objectFieldOffset(field);
        }

        public Field field() {
            return field;
        }

        public Object get(Object base) {
            return UNSAFE.getObject(base, offset);
        }

        public int getInt(Object base) {
            return UNSAFE.getInt(base, offset);
        }

        public float getFloat(Object base) {
            return UNSAFE.getFloat(base, offset);
        }

        public double getDouble(Object base) {
            return UNSAFE.getDouble(base, offset);
        }

        public long getLong(Object base) {
            return UNSAFE.getLong(base, offset);
        }

        public boolean getBoolean(Object base) {
            return UNSAFE.getBoolean(base, offset);
        }

        public void putObject(Object base, Object value) {
            UNSAFE.putObject(base, offset, value);
        }

        public void putBoolean(Object base, boolean value) {
            UNSAFE.putBoolean(base, offset, value);
        }

        public void putBooleanVolatile(Object base, boolean value) {
            UNSAFE.putBooleanVolatile(base, offset, value);
        }

        public void putInt(Object base, int value) {
            UNSAFE.putInt(base, offset, value);
        }

        public void putFloat(Object base, float value) {
            UNSAFE.putFloat(base, offset, value);
        }

        public void putFloatVolatile(Object base, float value) {
            UNSAFE.putFloatVolatile(base, offset, value);
        }

        public void putDouble(Object base, double value) {
            UNSAFE.putDouble(base, offset, value);
        }

        public void putLong(Object base, long value) {
            UNSAFE.putLong(base, offset, value);
        }
    }

    public static final class StaticSlot {
        private final Field field;
        private final Object base;
        private final long offset;

        private StaticSlot(Field field) {
            this.field = field;
            this.base = UNSAFE.staticFieldBase(field);
            this.offset = UNSAFE.staticFieldOffset(field);
        }

        public Field field() {
            return field;
        }

        public Object get() {
            return UNSAFE.getObject(base, offset);
        }

        public void putObject(Object value) {
            UNSAFE.putObjectVolatile(base, offset, value);
        }
    }
}
