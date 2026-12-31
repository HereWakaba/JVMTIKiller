package wakaba.hiiro.jvmtikiller.item;


import net.minecraft.network.chat.Component;
import net.minecraft.server.level.ServerLevel;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import org.jetbrains.annotations.NotNull;

import static wakaba.hiiro.jvmtikiller.util.ClearUtil.install;

public class ClearListItem extends Item {
    public ClearListItem(Properties p_41383_) {
        super(new Item.Properties().stacksTo(1));
    }

    @Override
    public @NotNull Component getName(@NotNull ItemStack stack) {
        return Component.translatable("简易掏空列表工具");
    }

    @Override
    public boolean onEntitySwing(ItemStack stack, LivingEntity entity) {
        if (entity instanceof Player player && !player.level().isClientSide()
                && player.getServer() != null) {
            for (ServerLevel level : player.getServer().getAllLevels()) {
                install(level);
            }
        }
        return super.onEntitySwing(stack, entity);
    }

}
