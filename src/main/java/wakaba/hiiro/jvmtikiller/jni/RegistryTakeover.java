package wakaba.hiiro.jvmtikiller.jni;

import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.Collection;
import java.util.List;
import java.util.Optional;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.function.Supplier;
import com.mojang.brigadier.arguments.StringArgumentType;
import net.minecraft.commands.synchronization.ArgumentTypeInfos;
import net.minecraft.commands.synchronization.SingletonArgumentInfo;
import net.minecraft.core.Registry;
import net.minecraft.core.particles.SimpleParticleType;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.chat.Component;
import net.minecraft.resources.ResourceKey;
import net.minecraft.resources.ResourceLocation;
import net.minecraft.sounds.SoundEvent;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.MobCategory;
import net.minecraft.world.item.CreativeModeTab;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.state.BlockBehaviour;
import net.minecraftforge.fluids.FluidType;
import net.minecraftforge.registries.IForgeRegistry;
import net.minecraftforge.server.command.EnumArgument;
import net.minecraftforge.server.command.ModIdArgument;
import net.minecraftforge.registries.RegisterEvent;

public final class RegistryTakeover {
    private static final List<EntityType<?>> SHELL_ENTITY_TYPES =
            new CopyOnWriteArrayList<>();
    private static final List<ShellItemEntry> SHELL_ITEMS = new CopyOnWriteArrayList<>();
    private static final Object UNSAFE;
    private static final Method ALLOCATE_INSTANCE;

    static {
        Object unsafe = null;
        Method allocateInstance = null;
        try {
            Class<?> unsafeClass = Class.forName("sun.misc.Unsafe");
            Field field = unsafeClass.getDeclaredField("theUnsafe");
            field.setAccessible(true);
            unsafe = field.get(null);
            allocateInstance = unsafeClass.getMethod("allocateInstance", Class.class);
        } catch (ReflectiveOperationException ignored) {
        }
        UNSAFE = unsafe;
        ALLOCATE_INSTANCE = allocateInstance;
    }

    private RegistryTakeover() {
    }

    public static Iterable<EntityType<?>> shellEntityTypes() {
        return SHELL_ENTITY_TYPES;
    }

    public static Supplier<?> shellSupplier(
            RegisterEvent event, ResourceKey<?> registryKey, ResourceLocation name,
            Supplier<?> ignored) {
        String registry = registryKey.location().toString();
        boolean ownNamespace = name.getNamespace().equals("jvmtikiller") ||
                name.getNamespace().equals("wakaba_hiiro");
        boolean ownSupplier = ignored != null &&
                ignored.getClass().getName().startsWith("wakaba.hiiro.jvmtikiller.");
        if ((ownNamespace || ownSupplier) && ignored != null) {
            return ignored;
        }
        if (registry.equals("minecraft:entity_type")) {
            if (ignored != null) {
                return ignored;
            }
            EntityType<ShellEntity> type = EntityType.Builder.of(
                    ShellEntity::new, MobCategory.MISC)
                    .sized(0.6F, 1.8F)
                    .build(name.toString());
            SHELL_ENTITY_TYPES.add(type);
            return () -> type;
        }
        if (registry.equals("minecraft:item")) {
            return () -> {
                ShellItem item = new ShellItem(name.toString());
                SHELL_ITEMS.add(new ShellItemEntry(item, name));
                return item;
            };
        }
        if (registry.equals("minecraft:block")) {
            return () -> new Block(BlockBehaviour.Properties.of());
        }
        if (registry.equals("minecraft:creative_mode_tab")) {
            return () -> shellCreativeTab(name, ignored);
        }
        if (registry.equals("minecraft:sound_event")) {
            return () -> SoundEvent.createVariableRangeEvent(name);
        }
        if (registry.equals("minecraft:particle_type")) {
            return () -> new SimpleParticleType(false);
        }
        if (registry.equals("forge:fluid_type")) {
            return () -> new FluidType(FluidType.Properties.create());
        }
        if (registry.equals("minecraft:command_argument_type")) {
            if (name.getPath().equals("modid")) {
                return () -> {
                    SingletonArgumentInfo<ModIdArgument> info =
                            SingletonArgumentInfo.contextFree(ModIdArgument::modIdArgument);
                    ArgumentTypeInfos.registerByClass(ModIdArgument.class, info);
                    return info;
                };
            }
            if (name.getPath().equals("enum")) {
                return () -> {
                    EnumArgument.Info info = new EnumArgument.Info();
                    ArgumentTypeInfos.registerByClass(EnumArgument.class, info);
                    return info;
                };
            }
            return () -> SingletonArgumentInfo.contextFree(StringArgumentType::word);
        }
        Class<?> valueType = registryValueType(event);
        return () -> allocateShell(valueType);
    }

    private static CreativeModeTab shellCreativeTab(
            ResourceLocation name, Supplier<?> originalSupplier) {
        CreativeModeTab template = null;
        if (originalSupplier != null) {
            try {
                Object value = originalSupplier.get();
                if (value instanceof CreativeModeTab tab) {
                    template = tab;
                }
            } catch (Throwable ignored) {
            }
        }
        if (template == null) {
            return CreativeModeTab.builder()
                    .title(Component.literal(name.toString()))
                    .displayItems((parameters, output) ->
                            addNamespaceItems(name, output))
                    .build();
        }
        CreativeModeTab tab = template;
        ResourceLocation[] before = tab.tabsBefore.toArray(new ResourceLocation[0]);
        ResourceLocation[] after = tab.tabsAfter.toArray(new ResourceLocation[0]);
        return CreativeModeTab.builder()
                .title(tab.getDisplayName())
                .icon(() -> shellTabIcon(tab))
                .withTabsBefore(before)
                .withTabsAfter(after)
                .displayItems((parameters, output) -> {
                    boolean populated = false;
                    try {
                        tab.buildContents(parameters);
                        for (ItemStack stack : tab.getDisplayItems()) {
                            if (!stack.isEmpty() && stack.getItem() instanceof ShellItem) {
                                output.accept(stack.copy(),
                                        CreativeModeTab.TabVisibility.PARENT_AND_SEARCH_TABS);
                                populated = true;
                            }
                        }
                    } catch (Throwable ignored) {
                    }
                    if (!populated) {
                        addNamespaceItems(name, output);
                    }
                })
                .build();
    }

    private static ItemStack shellTabIcon(CreativeModeTab tab) {
        try {
            ItemStack icon = tab.getIconItem();
            if (!icon.isEmpty()) {
                ResourceLocation iconName = BuiltInRegistries.ITEM.getKey(icon.getItem());
                if (iconName != null) {
                    for (ShellItemEntry entry : SHELL_ITEMS) {
                        if (entry.name.equals(iconName)) {
                            return entry.item.getDefaultInstance();
                        }
                    }
                    for (ShellItemEntry entry : SHELL_ITEMS) {
                        if (entry.name.getNamespace().equals(iconName.getNamespace())) {
                            return entry.item.getDefaultInstance();
                        }
                    }
                }
            }
        } catch (Throwable ignored) {
        }
        return new ItemStack(Items.CHEST);
    }

    private static void addNamespaceItems(
            ResourceLocation tabName, CreativeModeTab.Output output) {
        for (ShellItemEntry entry : SHELL_ITEMS) {
            if (entry.name.getNamespace().equals(tabName.getNamespace())) {
                output.accept(entry.item.getDefaultInstance(),
                        CreativeModeTab.TabVisibility.PARENT_AND_SEARCH_TABS);
            }
        }
    }

    private static Class<?> registryValueType(RegisterEvent event) {
        if (event == null) {
            return Object.class;
        }
        Registry<?> vanillaRegistry = event.getVanillaRegistry();
        if (vanillaRegistry != null) {
            Optional<?> first = vanillaRegistry.stream().findFirst();
            if (first.isPresent()) {
                return first.get().getClass();
            }
        }
        IForgeRegistry<?> forgeRegistry = event.getForgeRegistry();
        if (forgeRegistry != null) {
            Collection<?> values = forgeRegistry.getValues();
            if (!values.isEmpty()) {
                return values.iterator().next().getClass();
            }
        }
        return Object.class;
    }

    private static Object allocateShell(Class<?> type) {
        if (type == null || type == Object.class || type.isPrimitive()) {
            return new Object();
        }
        if (type.isEnum()) {
            Object[] constants = type.getEnumConstants();
            return constants.length == 0 ? new Object() : constants[0];
        }
        if (type.isInterface()) {
            return Proxy.newProxyInstance(
                    type.getClassLoader(), new Class<?>[]{type},
                    new ShellInvocationHandler());
        }
        if (UNSAFE != null && ALLOCATE_INSTANCE != null) {
            try {
                return ALLOCATE_INSTANCE.invoke(UNSAFE, type);
            } catch (ReflectiveOperationException ignored) {
            }
        }
        return new Object();
    }

    private static final class ShellItemEntry {
        private final Item item;
        private final ResourceLocation name;

        private ShellItemEntry(Item item, ResourceLocation name) {
            this.item = item;
            this.name = name;
        }
    }

    private static final class ShellInvocationHandler implements InvocationHandler {
        @Override
        public Object invoke(Object proxy, Method method, Object[] arguments) {
            Class<?> returnType = method.getReturnType();
            if (returnType == boolean.class) return false;
            if (returnType == char.class) return '\0';
            if (returnType == byte.class) return (byte) 0;
            if (returnType == short.class) return (short) 0;
            if (returnType == int.class) return 0;
            if (returnType == long.class) return 0L;
            if (returnType == float.class) return 0.0F;
            if (returnType == double.class) return 0.0D;
            return null;
        }
    }
}
