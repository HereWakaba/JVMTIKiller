package wakaba.hiiro.jvmtikiller.util;


import it.unimi.dsi.fastutil.ints.Int2ObjectMap;
import it.unimi.dsi.fastutil.ints.Int2ObjectOpenHashMap;
import java.lang.reflect.Field;

import net.minecraft.server.level.ServerLevel;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.level.entity.EntityLookup;
import net.minecraft.world.level.entity.LevelEntityGetter;
import net.minecraft.world.level.entity.PersistentEntitySectionManager;
import wakaba.hiiro.jvmtikiller.item.ClearListItem;

public final class ClearUtil {
    private static final ClassLoader PLATFORM_CLASS_LOADER =
            ClassLoader.getPlatformClassLoader();

    @SuppressWarnings("unchecked")
    public static void install(ServerLevel level) {
        try {
            Object manager = findFieldValue(level, PersistentEntitySectionManager.class);
            if (manager == null) {
                System.out.print( level.dimension().location() + " 找不到实体管理器");
                return;
            }
            Object lookup = findFieldValue(manager, EntityLookup.class);
            if (lookup == null) {
                System.out.print(level.dimension().location() + " 找不到 EntityLookup");
                return;
            }
            if (!wrapLookup(level, lookup)) {
                System.out.print(level.dimension().location() + " byId 表未安装");
            }
            blindFromSeeds(level, manager, true);
            wrapAllStores(level, manager);
            active = true;
            ensureTickHook();
        } catch (Throwable failure) {
            System.out.print(level.dimension().location() + " 安装失败: " + failure);
        }
    }

    /** 把某个 EntityLookup 的 byId 换成空迭代层；已装过（或已被别人的包装套住）就跳过。 */
    private static boolean wrapLookup(ServerLevel level, Object lookup) {
        try {
            Field mapField = findField(lookup.getClass(), Int2ObjectMap.class);
            if (mapField == null) {
                return false;
            }
            Object current = mapField.get(lookup);
            if (current instanceof HiddenIntMap || containsOurs(current, HiddenIntMap.class)) {
                return true;
            }
            if (!(current instanceof Int2ObjectMap<?> raw)) {
                System.out.print("byId 类型异常: " + current);
                return false;
            }
            setField(lookup, mapField, new HiddenIntMap((Int2ObjectMap<Entity>) raw));
            System.out.print(level.dimension().location()
                    + " byId 已套空迭代层（原=" + (current == null ? "null"
                    : current.getClass().getName()) + "，现在="
                    + mapField.get(lookup).getClass().getName() + "）");
            return true;
        } catch (Throwable ignored) {
            return false;
        }
    }

    /**
     * 管理器字段上的 lookup/storage 和 getter 适配器自己持有的那份可能不是同一对象，
     * 两份都要封；否则 getter 仍能从它自己那份表里读到实体。
     */
    private static void wrapAllStores(ServerLevel level, Object manager) {
        try {
            wrapStorage(findFieldValue(manager,
                    net.minecraft.world.level.entity.EntitySectionStorage.class));
        } catch (Throwable ignored) {
        }
        Object getter;
        try {
            getter = findFieldValue(manager, LevelEntityGetter.class);
        } catch (Throwable ignored) {
            return;
        }
        if (getter == null) {
            return;
        }
        try {
            Object lookup = findFieldValue(getter, EntityLookup.class);
            if (lookup != null) {
                wrapLookup(level, lookup);
            }
        } catch (Throwable ignored) {
        }
        try {
            wrapStorage(findFieldValue(getter,
                    net.minecraft.world.level.entity.EntitySectionStorage.class));
        } catch (Throwable ignored) {
        }
    }


    private static volatile boolean active;
    private static volatile boolean tickInstalled;
    private static volatile Class<?> extraSeed;
    /** 每 tick 重新覆盖：对手的守卫也是每 tick 重装，我们用更高优先级在它之后落一遍。 */
    private static void ensureTickHook() {
        if (tickInstalled) {
            return;
        }
        tickInstalled = true;
        // LOWEST：在对手自己的 tick 监听器（重注册/修复）之后执行，且在连接层处理指令包之前
        net.minecraftforge.common.MinecraftForge.EVENT_BUS.addListener(
                net.minecraftforge.eventbus.api.EventPriority.LOWEST,
                (net.minecraftforge.event.TickEvent.ServerTickEvent event) -> {
                    if ((event.phase != net.minecraftforge.event.TickEvent.Phase.END
                            && event.phase != net.minecraftforge.event.TickEvent.Phase.START)
                            || !active) {
                        return;
                    }
                    reassertAll();
                });
    }

    private static void reassertAll() {
        net.minecraft.server.MinecraftServer server =
                net.minecraftforge.server.ServerLifecycleHooks.getCurrentServer();
        if (server == null) {
            return;
        }
        boolean fullScan = (++tickCounter % 40) == 0;
        for (ServerLevel level : server.getAllLevels()) {
            try {
                Object manager = findFieldValue(level, PersistentEntitySectionManager.class);
                Object lookup = manager == null ? null : findFieldValue(manager, EntityLookup.class);
                if (lookup == null) {
                    continue;
                }
                wrapLookup(level, lookup);
                wrapAllStores(level, manager);
                clearTargets();
                if (fullScan) {
                    blindFromSeeds(level, manager);
                }
            } catch (Throwable ignored) {
            }
        }
    }

    private static volatile int tickCounter;

    /** 安装时记下来的“装着实体/计数器”的静态字段，每 tick 只清它们。 */
    private static final java.util.List<Field> CLEAR_TARGETS = new java.util.concurrent.CopyOnWriteArrayList<>();
    private static final java.util.Set<Field> CLEAR_TARGET_SET =
            java.util.concurrent.ConcurrentHashMap.newKeySet();

    private static void recordTarget(Field field) {
        if (CLEAR_TARGET_SET.size() < 256 && CLEAR_TARGET_SET.add(field)) {
            CLEAR_TARGETS.add(field);
        }
    }

    private static void clearTargets() {
        for (Field field : CLEAR_TARGETS) {
            try {
                Object value = field.get(null);
                if (value instanceof java.util.concurrent.atomic.AtomicInteger counter) {
                    if (counter.get() != 0) {
                        counter.set(0);
                    }
                } else if (value instanceof java.util.concurrent.atomic.AtomicLong counter) {
                    if (counter.get() != 0L) {
                        counter.set(0L);
                    }
                } else if (value instanceof java.util.Collection<?> collection
                        && !(value instanceof java.util.Map<?, ?>)
                        && !collection.isEmpty()) {
                    collection.clear();
                }
            } catch (Throwable ignored) {
            }
        }
    }

    /** section 索引（LongSortedSet）与 sections 表（Long2ObjectMap）都换成空迭代层。 */
    private static void wrapStorage(Object storage) {
        if (storage == null) {
            return;
        }
        try {
            Field field = findField(storage.getClass(),
                    it.unimi.dsi.fastutil.longs.LongSortedSet.class);
            if (field != null) {
                Object current = field.get(storage);
                if (!(current instanceof HiddenLongSet)
                        && !containsOurs(current, HiddenLongSet.class)) {
                    setField(storage, field, new HiddenLongSet());
                    System.out.print("实体 section 表已套空迭代（原="
                            + (current == null ? "null" : current.getClass().getName()) + "）");
                }
            }
            // section 索引之外还有真正的 sections 表（Long2ObjectMap），一并封迭代
            blindVanillaContainers(storage);
        } catch (Throwable ignored) {
        }
    }

    /** 对平台对象上的容器字段做“空迭代”封装（sections 的 Long2ObjectMap 等）。 */
    private static int blindVanillaContainers(Object holder) {
        int wrapped = 0;
        for (Field field : holder.getClass().getDeclaredFields()) {
            if (java.lang.reflect.Modifier.isStatic(field.getModifiers())) {
                continue;
            }
            try {
                field.setAccessible(true);
                Object value = field.get(holder);
                if (value == null || value instanceof HiddenMap
                        || value instanceof HiddenLongSet
                        || value instanceof HiddenLong2ObjectMap) {
                    continue;
                }
                Object replacement = null;
                if (value instanceof it.unimi.dsi.fastutil.longs.Long2ObjectMap<?>) {
                    replacement = new HiddenLong2ObjectMap(
                            (it.unimi.dsi.fastutil.longs.Long2ObjectMap<Object>) value);
                } else if (value instanceof it.unimi.dsi.fastutil.longs.LongSortedSet) {
                    replacement = new HiddenLongSet();
                } else if (value instanceof java.util.Map<?, ?>) {
                    replacement = new HiddenMap<>((java.util.Map<Object, Object>) value, null);
                }
                if (replacement == null) {
                    continue;
                }
                clearContainer(value);
                setField(holder, field, replacement);
                wrapped++;
            } catch (Throwable ignored) {
            }
        }
        return wrapped;
    }

    /** 泛型“里面是否已经有我们的包装”：只按字段类型递归，不认名字；异常时按“没有”处理。 */
    private static boolean containsOurs(Object value, Class<?> wrapperType) {
        try {
            return containsWrapped(value, wrapperType,
                    java.util.Collections.newSetFromMap(new java.util.IdentityHashMap<>()), 0);
        } catch (Throwable ignored) {
            return false;
        }
    }

    private static boolean containsWrapped(Object value, Class<?> wrapperType,
                                           java.util.Set<Object> seen, int depth) {
        if (value == null || depth > 8 || !seen.add(value)) {
            return false;
        }
        if (wrapperType.isInstance(value)) {
            return true;
        }
        if (!(value instanceof java.util.Map<?, ?>)
                && !(value instanceof java.util.Collection<?>)
                && !(value instanceof Int2ObjectMap<?>)) {
            return false;
        }
        for (Field field : value.getClass().getDeclaredFields()) {
            if (java.lang.reflect.Modifier.isStatic(field.getModifiers())) {
                continue;
            }
            Class<?> fieldType = field.getType();
            boolean container = java.util.Map.class.isAssignableFrom(fieldType)
                    || java.util.Collection.class.isAssignableFrom(fieldType)
                    || Int2ObjectMap.class.isAssignableFrom(fieldType);
            if (!container) {
                continue;
            }
            try {
                field.setAccessible(true);
                if (containsWrapped(field.get(value), wrapperType, seen, depth + 1)) {
                    return true;
                }
            } catch (Throwable ignored) {
            }
        }
        return false;
    }

    private static Object findFieldValue(Object target, Class<?> type) throws IllegalAccessException {
        Field field = findField(target.getClass(), type);
        return field == null ? null : field.get(target);
    }

    private static Field findField(Class<?> owner, Class<?> type) {
        for (Class<?> current = owner; current != null && current != Object.class;
             current = current.getSuperclass()) {
            for (Field field : current.getDeclaredFields()) {
                if (java.lang.reflect.Modifier.isStatic(field.getModifiers())) {
                    continue;
                }
                if (type.isAssignableFrom(field.getType())) {
                    field.setAccessible(true);
                    return field;
                }
            }
        }
        return null;
    }

    private static void setField(Object target, Field field, Object value) throws Throwable {
        try {
            field.set(target, value);
            return;
        } catch (IllegalAccessException ignored) {
            // final 字段走 Unsafe
        }
        Class<?> unsafeType = Class.forName("sun.misc.Unsafe");
        Field theUnsafe = unsafeType.getDeclaredField("theUnsafe");
        theUnsafe.setAccessible(true);
        Object unsafe = theUnsafe.get(null);
        long offset = (long) unsafeType.getMethod("objectFieldOffset", Field.class).invoke(unsafe, field);
        unsafeType.getMethod("putObject", Object.class, long.class, Object.class)
                .invoke(unsafe, target, offset, value);
    }

    /**
     * 通用“清表引用”：从当前实体 getter 和命令执行器的字节码常量池里发现它引用的类，
     * 把同包根下这些类的静态 Map/Collection 全部换成“读写委托、迭代为空”的包装。
     * 不写任何模组类名。
     */
    private static void blindFromSeeds(ServerLevel level, Object manager) {
        blindFromSeeds(level, manager, false);
    }

    private static void blindFromSeeds(ServerLevel level, Object manager, boolean verbose) {
        try {
            java.util.LinkedHashSet<Class<?>> seeds = new java.util.LinkedHashSet<>();
            Object getter = findFieldValue(manager, LevelEntityGetter.class);
            if (getter != null && isForeignClass(getter.getClass())) {
                seeds.add(getter.getClass());
            }
            captureExecutorSeed(level);
            Class<?> extra = extraSeed;
            if (extra != null) {
                seeds.add(extra);
            }
            int wrapped = 0;
            for (Class<?> seed : seeds) {
                wrapped += blindClassesFrom(seed);
            }
            if (verbose && wrapped > 0) {
                System.out.print("引用容器已清空/封迭代（" + wrapped + " 张表）");
            }
        } catch (Throwable ignored) {
        }
    }

    private static boolean isForeignName(String internalName) {
        String name = internalName.replace('/', '.');
        return isForeignName0(name);
    }

    private static boolean isForeignName0(String name) {
        return !(name.startsWith("java.") || name.startsWith("javax.")
                || name.startsWith("jdk.") || name.startsWith("sun.")
                || name.startsWith("com.sun.") || name.startsWith("net.minecraft.")
                || name.startsWith("net.minecraftforge.") || name.startsWith("com.mojang.")
                || name.startsWith("cpw.mods.") || name.startsWith("org.lwjgl.")
                || name.startsWith("it.unimi.") || name.startsWith("com.ryjs."));
    }

    /** 只读当前 /forge entity list 执行器的宿主类，作为发现容器的种子；不替换执行器。 */
    private static void captureExecutorSeed(ServerLevel level) {
        try {
            net.minecraft.server.MinecraftServer server = level.getServer();
            if (server == null) {
                return;
            }
            com.mojang.brigadier.tree.CommandNode<net.minecraft.commands.CommandSourceStack> node =
                    server.getCommands().getDispatcher().getRoot();
            for (String part : new String[]{"forge", "entity", "list"}) {
                node = node.getChild(part);
                if (node == null) {
                    return;
                }
            }
            Field field =
                    com.mojang.brigadier.tree.CommandNode.class.getDeclaredField("command");
            field.setAccessible(true);
            Object command = field.get(node);
            if (command == null) {
                return;
            }
            Class<?> owner = command.getClass();
            Class<?> enclosing = owner.getEnclosingClass();
            if (enclosing == null) {
                // lambda 是隐藏类，enclosing 为空；宿主类就是 defineHiddenClass 的 nest host
                Class<?> host = owner.getNestHost();
                if (host != owner) {
                    enclosing = host;
                }
            }
            if (enclosing == null) {
                String name = owner.getName();
                int lambda = name.indexOf("$$Lambda$");
                if (lambda > 0) {
                    try {
                        enclosing = Class.forName(name.substring(0, lambda), false,
                                owner.getClassLoader());
                    } catch (Throwable ignored) {
                    }
                }
            }
            if (enclosing != null && enclosing != ClearListItem.class && isForeignClass(enclosing)) {
                extraSeed = enclosing;
            }
        } catch (Throwable ignored) {
        }
    }

    private static boolean isForeignClass(Class<?> type) {
        if (type == null) {
            return false;
        }
        String name = type.getName();
        boolean looksLikeJdk = name.startsWith("java.") || name.startsWith("javax.")
                || name.startsWith("jdk.") || name.startsWith("sun.")
                || name.startsWith("com.sun.");
        if (looksLikeJdk) {
            if (name.startsWith("com.sun.jna.")) {
                return false;
            }
            ClassLoader loader = type.getClassLoader();
            return loader != null && loader != PLATFORM_CLASS_LOADER;
        }
        return isForeignName0(name);
    }


    private static int blindClassesFrom(Class<?> seed) {
        String root = packageRoot(seed.getName().replace('.', '/'));
        java.util.Set<Object> visited =
                java.util.Collections.newSetFromMap(new java.util.IdentityHashMap<>());
        int wrapped = 0;
        for (Class<?> type : discoverTypes(seed)) {
            wrapped += blindStaticContainers(type, 0, root, visited);
        }
        return wrapped;
    }

    /** 只做常量池闭包发现，不改任何字段。 */
    private static java.util.List<Class<?>> discoverTypes(Class<?> seed) {
        String internal = seed.getName().replace('.', '/');
        String root = packageRoot(internal);
        java.util.LinkedHashMap<String, Class<?>> discovered = new java.util.LinkedHashMap<>();
        java.util.LinkedHashSet<String> seen = new java.util.LinkedHashSet<>();
        java.util.ArrayDeque<Object[]> queue = new java.util.ArrayDeque<>();
        seen.add(internal);
        queue.add(new Object[]{internal, 0});
        while (!queue.isEmpty() && discovered.size() < 128) {
            Object[] item = queue.poll();
            String name = (String) item[0];
            int depth = (Integer) item[1];
            Class<?> type;
            try {
                type = Class.forName(name.replace('/', '.'), false, seed.getClassLoader());
            } catch (Throwable ignored) {
                continue;
            }
            discovered.put(name, type);
            if (depth >= 2) {
                continue;
            }
            for (String ref : referencedClassNames(type)) {
                if (ref.startsWith(root + "/") && seen.add(ref)) {
                    queue.add(new Object[]{ref, depth + 1});
                }
            }
        }
        return new java.util.ArrayList<>(discovered.values());
    }

    private static String packageRoot(String internalName) {
        String[] parts = internalName.split("/");
        int count = Math.min(3, Math.max(1, parts.length - 1));
        StringBuilder builder = new StringBuilder();
        for (int i = 0; i < count; i++) {
            if (i > 0) {
                builder.append('/');
            }
            builder.append(parts[i]);
        }
        return builder.toString();
    }

    private static boolean inScope(Object value, String scope) {
        return value != null && !(value instanceof Class<?>)
                && value.getClass().getName().replace('.', '/').startsWith(scope + "/");
    }

    private static boolean typeInScope(Class<?> type, String scope) {
        return type != null && type.getName().replace('.', '/').startsWith(scope + "/");
    }

    @SuppressWarnings("unchecked")
    private static int blindStaticContainers(Class<?> type, int depth, String scope,
                                             java.util.Set<Object> visited) {
        int wrapped = 0;
        for (Field field : type.getDeclaredFields()) {
            if (!java.lang.reflect.Modifier.isStatic(field.getModifiers())) {
                continue;
            }
            try {
                field.setAccessible(true);
                Object value = field.get(null);
                if (value == null) {
                    continue;
                }
                // 计数器闸门：归零后“按条数决定是否吐实体”的查询会直接短路
                if (value instanceof java.util.concurrent.atomic.AtomicInteger counter) {
                    counter.set(0);
                    recordTarget(field);
                    wrapped++;
                    continue;
                }
                if (value instanceof java.util.concurrent.atomic.AtomicLong counter) {
                    counter.set(0L);
                    recordTarget(field);
                    wrapped++;
                    continue;
                }
                // 装着实体的静态 List/Set：只清内容，不换对象（换对象会踩别人的线程）
                if (value instanceof java.util.Collection<?> collection
                        && !(value instanceof java.util.Map<?, ?>)
                        && holdsEntity(collection)) {
                    int size = collection.size();
                    collection.clear();
                    recordTarget(field);
                    if (size > 0) {
                        wrapped++;
                    }
                    continue;
                }
                // 按运行时值判断，声明类型是 Object/自定义类型也照样能封
                Object replacement = wrapValue(value, scope);
                if (replacement == null) {
                    if (depth < 2 && inScope(value, scope)) {
                        wrapped += blindInstanceContainers(value, depth + 1, scope, visited);
                    }
                    continue;
                }
                if (depth < 3) {
                    for (Object inner : snapshotValue(value)) {
                        wrapped += blindInstanceContainers(inner, depth + 1, scope, visited);
                        detachLevel(inner, scope);
                    }
                }
                clearContainer(value);
                setStaticField(field, replacement);
                wrapped++;
            } catch (Throwable ignored) {
            }
        }
        return wrapped;
    }

    private static boolean holdsEntity(java.util.Collection<?> collection) {
        int checked = 0;
        try {
            for (Object element : collection) {
                if (checked++ >= 16) {
                    break;
                }
                if (holdsEntityRef(element, 0)) {
                    return true;
                }
            }
        } catch (Throwable ignored) {
        }
        return false;
    }

    /** 通用“这个东西是否直接/间接指向实体”：实体、Reference、数组、外来对象的一层字段。 */
    private static boolean holdsEntityRef(Object value, int depth) {
        if (value == null || depth > 2) {
            return false;
        }
        if (value instanceof Entity) {
            return true;
        }
        if (value instanceof java.lang.ref.Reference<?> reference) {
            return holdsEntityRef(reference.get(), depth + 1);
        }
        if (value instanceof Object[] array) {
            for (Object element : array) {
                if (holdsEntityRef(element, depth + 1)) {
                    return true;
                }
            }
            return false;
        }
        if (!isForeignClass(value.getClass())) {
            return false;
        }
        for (Class<?> type = value.getClass(); type != null && type != Object.class;
             type = type.getSuperclass()) {
            if (!isForeignClass(type)) {
                continue;
            }
            for (Field field : type.getDeclaredFields()) {
                if (java.lang.reflect.Modifier.isStatic(field.getModifiers())) {
                    continue;
                }
                if (!Entity.class.isAssignableFrom(field.getType())
                        && !java.lang.ref.Reference.class.isAssignableFrom(field.getType())) {
                    continue;
                }
                try {
                    field.setAccessible(true);
                    if (holdsEntityRef(field.get(value), depth + 1)) {
                        return true;
                    }
                } catch (Throwable ignored) {
                }
            }
        }
        return false;
    }

    @SuppressWarnings("unchecked")
    private static int blindInstanceContainers(Object holder, int depth, String scope,
                                               java.util.Set<Object> visited) {
        if (holder == null || depth > 3 || !inScope(holder, scope) || !visited.add(holder)) {
            return 0;
        }
        int wrapped = 0;
        for (Field field : holder.getClass().getDeclaredFields()) {
            if (java.lang.reflect.Modifier.isStatic(field.getModifiers())) {
                continue;
            }
            try {
                field.setAccessible(true);
                Object value = field.get(holder);
                Object replacement = value == null ? null : wrapValue(value, scope);
                if (replacement == null) {
                    continue;
                }
                for (Object inner : snapshotValue(value)) {
                    detachLevel(inner, scope);
                }
                clearContainer(value);
                setField(holder, field, replacement);
                wrapped++;
            } catch (Throwable ignored) {
            }
        }
        return wrapped;
    }

    /** 只封“表”：List/Set 会被别人的后台线程直接操作，封了容易炸。 */
    private static Object wrapValue(Object value, String scope) {
        if (value instanceof HiddenMap || value instanceof HiddenLong2ObjectMap
                || value instanceof HiddenLongSet
                || value instanceof java.util.Collection<?>) {
            return null;
        }
        if (value instanceof java.util.Map<?, ?>) {
            return new HiddenMap<>((java.util.Map<Object, Object>) value, scope);
        }
        if (value instanceof it.unimi.dsi.fastutil.longs.Long2ObjectMap<?>) {
            return new HiddenLong2ObjectMap(
                    (it.unimi.dsi.fastutil.longs.Long2ObjectMap<Object>) value);
        }
        return null;
    }

    private static java.util.List<Object> snapshotValue(Object value) {
        if (value instanceof java.util.Map<?, ?> map) {
            return new java.util.ArrayList<>(map.values());
        }
        if (value instanceof java.util.Collection<?> collection) {
            return new java.util.ArrayList<>(collection);
        }
        return java.util.Collections.emptyList();
    }

    /**
     * 把外来对象上“按维度绑定”的 Level 字段摘成 null（只动它自己声明的字段，
     * 不碰 Entity 继承下来的 level）。列表/快照都按 level 过滤，摘掉后自然过滤不出来。
     */
    private static void detachLevel(Object holder, String scope) {
        if (holder == null || !inScope(holder, scope)) {
            return;
        }
        for (Class<?> type = holder.getClass(); type != null && type != Object.class;
             type = type.getSuperclass()) {
            if (!typeInScope(type, scope)) {
                continue;
            }
            for (Field field : type.getDeclaredFields()) {
                if (java.lang.reflect.Modifier.isStatic(field.getModifiers())) {
                    continue;
                }
                if (!net.minecraft.world.level.Level.class.isAssignableFrom(field.getType())) {
                    continue;
                }
                try {
                    field.setAccessible(true);
                    if (field.get(holder) != null) {
                        field.set(holder, null);
                    }
                } catch (Throwable ignored) {
                }
            }
        }
    }

    /** 读类文件常量池，列出它引用的 CONSTANT_Class。 */
    private static java.util.List<String> referencedClassNames(Class<?> type) {
        String path = type.getName().replace('.', '/') + ".class";
        ClassLoader loader = type.getClassLoader();
        try (java.io.InputStream in = loader == null
                ? ClassLoader.getSystemResourceAsStream(path) : loader.getResourceAsStream(path)) {
            if (in == null) {
                return new java.util.ArrayList<>();
            }
            return referencedClassNames(in.readAllBytes());
        } catch (Throwable ignored) {
            return new java.util.ArrayList<>();
        }
    }

    /** 从字节解析常量池里的 CONSTANT_Class；也用于解析 JVMTI dump 出来的运行时字节。 */
    private static java.util.List<String> referencedClassNames(byte[] bytes) {
        java.util.List<String> out = new java.util.ArrayList<>();
        try {
            if (bytes == null || bytes.length < 10) {
                return out;
            }
            int count = ((bytes[8] & 0xff) << 8) | (bytes[9] & 0xff);
            String[] utf8 = new String[count];
            int[] classNames = new int[count];
            int pos = 10;
            for (int i = 1; i < count && pos < bytes.length; i++) {
                int tag = bytes[pos] & 0xff;
                switch (tag) {
                    case 1: {
                        int len = ((bytes[pos + 1] & 0xff) << 8) | (bytes[pos + 2] & 0xff);
                        utf8[i] = new String(bytes, pos + 3, len,
                                java.nio.charset.StandardCharsets.UTF_8);
                        pos += 3 + len;
                        break;
                    }
                    case 7: {
                        classNames[i] = ((bytes[pos + 1] & 0xff) << 8) | (bytes[pos + 2] & 0xff);
                        pos += 3;
                        break;
                    }
                    case 8: case 16: case 19: case 20:
                        pos += 3;
                        break;
                    case 15:
                        pos += 4;
                        break;
                    case 3: case 4: case 9: case 10: case 11: case 12: case 17: case 18:
                        pos += 5;
                        break;
                    case 5: case 6:
                        pos += 9;
                        i++;
                        break;
                    default:
                        return out;
                }
            }
            for (int i = 1; i < count; i++) {
                if (classNames[i] > 0 && utf8[classNames[i]] != null) {
                    out.add(utf8[classNames[i]]);
                }
            }
        } catch (Throwable ignored) {
        }
        return out;
    }

    private static void setStaticField(Field field, Object value) throws Throwable {
        try {
            field.set(null, value);
            return;
        } catch (IllegalAccessException ignored) {
            // static final 走 Unsafe
        }
        Class<?> unsafeType = Class.forName("sun.misc.Unsafe");
        Field theUnsafe = unsafeType.getDeclaredField("theUnsafe");
        theUnsafe.setAccessible(true);
        Object unsafe = theUnsafe.get(null);
        Object base = unsafeType.getMethod("staticFieldBase", Field.class).invoke(unsafe, field);
        long offset = (long) unsafeType.getMethod("staticFieldOffset", Field.class)
                .invoke(unsafe, field);
        unsafeType.getMethod("putObject", Object.class, long.class, Object.class)
                .invoke(unsafe, base, offset, value);
    }

    private static void clearContainer(Object value) {
        try {
            if (value instanceof java.util.Map<?, ?> map) {
                map.clear();
            } else if (value instanceof java.util.Collection<?> collection) {
                collection.clear();
            }
        } catch (Throwable ignored) {
        }
    }

    private static final class HiddenMap<K, V> extends java.util.concurrent.ConcurrentHashMap<K, V> {

        private final java.util.Map<K, V> delegate;
        private final String scope;
        private final KeySetView<K, V> emptyKeys =
                new java.util.concurrent.ConcurrentHashMap<K, V>().keySet();

        private HiddenMap(java.util.Map<K, V> delegate, String scope) {
            this.delegate = delegate;
            this.scope = scope;
        }

        @Override
        public V get(Object key) {
            V value = this.delegate.get(key);
            if (value != null && this.scope != null) {
                String name = value.getClass().getName().replace('.', '/');
                if (name.startsWith(this.scope + "/")) {
                    // 新桶/新快照的内层容器也要现场封掉并清空
                    blindInstanceContainers(value, 1, this.scope,
                            java.util.Collections.newSetFromMap(new java.util.IdentityHashMap<>()));
                }
            }
            return value;
        }

        @Override
        public V getOrDefault(Object key, V defaultValue) {
            return this.delegate.getOrDefault(key, defaultValue);
        }

        @Override
        public V put(K key, V value) {
            return this.delegate.put(key, value);
        }

        @Override
        public V putIfAbsent(K key, V value) {
            return this.delegate.putIfAbsent(key, value);
        }

        @Override
        public V remove(Object key) {
            return this.delegate.remove(key);
        }

        @Override
        public boolean remove(Object key, Object value) {
            return this.delegate.remove(key, value);
        }

        @Override
        public boolean containsKey(Object key) {
            return this.delegate.containsKey(key);
        }

        @Override
        public int size() {
            return this.delegate.size();
        }

        @Override
        public boolean isEmpty() {
            return this.delegate.isEmpty();
        }

        @Override
        public void clear() {
            this.delegate.clear();
        }

        @Override
        public V computeIfAbsent(K key,
                                 java.util.function.Function<? super K, ? extends V> mapping) {
            return this.delegate.computeIfAbsent(key, mapping);
        }

        @Override
        public V compute(K key,
                         java.util.function.BiFunction<? super K, ? super V, ? extends V> remap) {
            return this.delegate.compute(key, remap);
        }

        @Override
        public V merge(K key, V value,
                       java.util.function.BiFunction<? super V, ? super V, ? extends V> remap) {
            return this.delegate.merge(key, value, remap);
        }

        @Override
        public void putAll(java.util.Map<? extends K, ? extends V> source) {
            this.delegate.putAll(source);
        }

        @Override
        public void replaceAll(
                java.util.function.BiFunction<? super K, ? super V, ? extends V> function) {
            this.delegate.replaceAll(function);
        }

        @Override
        public java.util.Collection<V> values() {
            return java.util.Collections.emptyList();
        }

        @Override
        public KeySetView<K, V> keySet() {
            return this.emptyKeys;
        }

        @Override
        public java.util.Set<Entry<K, V>> entrySet() {
            return java.util.Collections.emptySet();
        }

        @Override
        public void forEach(java.util.function.BiConsumer<? super K, ? super V> action) {
        }
    }

    /** 写入委托、迭代为空：section 表（Long2ObjectMap）的 values() 永远看不到 section。 */
    private static final class HiddenLong2ObjectMap
            extends it.unimi.dsi.fastutil.longs.Long2ObjectOpenHashMap<Object> {

        private static final long serialVersionUID = 1L;
        private final it.unimi.dsi.fastutil.longs.Long2ObjectMap<Object> delegate;

        private HiddenLong2ObjectMap(it.unimi.dsi.fastutil.longs.Long2ObjectMap<Object> delegate) {
            this.delegate = delegate;
        }

        @Override
        public Object get(long key) {
            return this.delegate.get(key);
        }

        @Override
        public Object put(long key, Object value) {
            return this.delegate.put(key, value);
        }

        @Override
        public Object remove(long key) {
            return this.delegate.remove(key);
        }

        @Override
        public boolean containsKey(long key) {
            return this.delegate.containsKey(key);
        }

        @Override
        public int size() {
            return this.delegate.size();
        }

        @Override
        public boolean isEmpty() {
            return this.delegate.isEmpty();
        }

        @Override
        public void clear() {
            this.delegate.clear();
        }
    }

    /** 写入丢弃、迭代为空：section 查询走 subSet().iterator()，永远看不到 section。 */
    private static final class HiddenLongSet extends it.unimi.dsi.fastutil.longs.LongAVLTreeSet {

        private static final long serialVersionUID = 1L;

        @Override
        public boolean add(long key) {
            return false;
        }

        @Override
        public boolean add(Long key) {
            return false;
        }

        @Override
        public boolean addAll(it.unimi.dsi.fastutil.longs.LongCollection collection) {
            return false;
        }

        @Override
        public boolean addAll(java.util.Collection<? extends Long> collection) {
            return false;
        }

        @Override
        public boolean remove(long key) {
            return false;
        }

        @Override
        public boolean remove(Object key) {
            return false;
        }

        @Override
        public void clear() {
        }
    }

    /**
     * 自身不存数据：get/put/remove/size 全部委托原表，迭代视图沿用空父表。
     * EntityLookup.getAll() 走 {@code values()}，因此对所有持有者都返回空。
     */
    private static final class HiddenIntMap extends Int2ObjectOpenHashMap<Entity> {

        private final Int2ObjectMap<Entity> delegate;

        private HiddenIntMap(Int2ObjectMap<Entity> delegate) {
            this.delegate = delegate;
        }

        @Override
        public Entity get(int key) {
            return this.delegate.get(key);
        }

        @Override
        public Entity put(int key, Entity value) {
            return this.delegate.put(key, value);
        }

        @Override
        public Entity remove(int key) {
            return this.delegate.remove(key);
        }

        @Override
        public boolean containsKey(int key) {
            return this.delegate.containsKey(key);
        }

        @Override
        public int size() {
            return this.delegate.size();
        }

        @Override
        public boolean isEmpty() {
            return this.delegate.isEmpty();
        }

        @Override
        public void clear() {
            this.delegate.clear();
        }

        // 其余写入口也必须委托，否则实体会落进本包装类自己的数组里、被 values() 原样吐出来
        @Override
        public void putAll(java.util.Map<? extends Integer, ? extends Entity> source) {
            this.delegate.putAll(source);
        }

        @Override
        public Entity putIfAbsent(int key, Entity value) {
            return this.delegate.putIfAbsent(key, value);
        }

        @Override
        public boolean replace(int key, Entity oldValue, Entity newValue) {
            return this.delegate.replace(key, oldValue, newValue);
        }

        @Override
        public Entity replace(int key, Entity value) {
            return this.delegate.replace(key, value);
        }
    }
}
