package wakaba.hiiro.jvmtikiller.jni;

import java.util.List;
import net.minecraft.network.chat.Component;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.TooltipFlag;
import net.minecraft.world.level.Level;

public final class ShellItem extends Item {
    private final String shellName;

    public ShellItem(String shellName) {
        super(new Properties());
        this.shellName = shellName;
    }

    @Override
    public Component getName(ItemStack stack) {
        return Component.literal(shellName);
    }

    @Override
    public Component getDescription() {
        return Component.literal(shellName);
    }

    @Override
    public void appendHoverText(ItemStack stack, Level level, List<Component> tooltip,
                                TooltipFlag flag) {
    }
}
