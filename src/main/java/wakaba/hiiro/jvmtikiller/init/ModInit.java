package wakaba.hiiro.jvmtikiller.init;

import net.minecraft.core.registries.Registries;
import net.minecraft.network.chat.Component;
import net.minecraft.world.item.CreativeModeTab;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraftforge.eventbus.api.IEventBus;
import net.minecraftforge.registries.DeferredRegister;
import net.minecraftforge.registries.ForgeRegistries;
import net.minecraftforge.registries.RegistryObject;
import wakaba.hiiro.jvmtikiller.item.*;

@SuppressWarnings("removal")
public class ModInit {

    private static final DeferredRegister<Item> ITEMS
            = DeferredRegister.create(ForgeRegistries.ITEMS, "wakaba_hiiro");

    private static final DeferredRegister<CreativeModeTab> TABS
            = DeferredRegister.create(Registries.CREATIVE_MODE_TAB, "wakaba_hiiro");

    private static final RegistryObject<Item> CLEARLIST_ITEM
            = ITEMS.register("clearlistitem", () -> new ClearListItem(new Item.Properties()));

    private static final RegistryObject<Item> DEATH_ITEM
            = ITEMS.register("deathitem", () -> new DeathItem(new Item.Properties()));

    private static final RegistryObject<CreativeModeTab> MOD_TAB
            = TABS.register("jvmtikiller_tab",
            () -> CreativeModeTab.builder().icon(() -> new ItemStack(CLEARLIST_ITEM.get()))
            .title(Component.translatable("Mod Tab"))
            .icon(() -> new ItemStack(CLEARLIST_ITEM.get()))
            .displayItems((p_259814_, p_259752_)
                    ->{
                p_259752_.accept(CLEARLIST_ITEM.get());
                //p_259752_.accept(DEATH_ITEM.get());
            })
            .build());

    public static void init(IEventBus EventBus) {
        ITEMS.register(EventBus);
        TABS.register(EventBus);
    }

}
