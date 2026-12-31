package wakaba.hiiro.jvmtikiller.item;

import net.minecraft.server.level.ServerLevel;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraftforge.common.MinecraftForge;
import wakaba.hiiro.jvmtikiller.reclasses.StopEventBus;
import wakaba.hiiro.jvmtikiller.util.UnsafeUtil;

import static wakaba.hiiro.jvmtikiller.util.ClearUtil.install;

public class DeathItem extends Item {
    public DeathItem(Properties properties) {
        super(properties);
    }


    @Override
    public boolean onEntitySwing(ItemStack stack, LivingEntity entity) {
        if (entity instanceof Player player && !player.level().isClientSide()
                && player.getServer() != null) {
            SwapEventBus();
        }
        return super.onEntitySwing(stack, entity);
    }

    private static void SwapEventBus(){
        try {
            MinecraftForge.EVENT_BUS.shutdown();
            UnsafeUtil.setKlass(MinecraftForge.EVENT_BUS, StopEventBus.class);
        }
        catch (Throwable e){
            throw new RuntimeException(e);
        }
    }

}
