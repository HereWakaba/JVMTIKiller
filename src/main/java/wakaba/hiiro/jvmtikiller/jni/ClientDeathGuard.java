package wakaba.hiiro.jvmtikiller.jni;

import java.util.UUID;
import net.minecraft.client.Minecraft;
import net.minecraft.client.gui.screens.TitleScreen;
import net.minecraft.network.protocol.game.ServerboundClientCommandPacket;
import net.minecraft.network.protocol.game.ServerboundClientCommandPacket.Action;
import net.minecraft.server.MinecraftServer;
import net.minecraft.server.level.ServerPlayer;
import net.minecraft.world.entity.player.Inventory;
import net.minecraft.world.item.ItemStack;
import wakaba.hiiro.jvmtikiller.ModMain;

/**
 * Callbacks used by the native JVMTIKiller death screen.
 *
 * <p>The native side renders and owns the death screen itself.  This class
 * deliberately does NOT touch the vanilla {@code Screen} stack, does not
 * block foreign screens and does not grab the mouse every tick: doing so
 * fights the game's own input handling (keys appear to need many presses)
 * and other mods' GUIs.  The vanilla death screen is not needed either,
 * because other modules may replace it; the native popup is the real UI.</p>
 */
public final class ClientDeathGuard {
    private ClientDeathGuard() {
    }

    /**
     * Clears every slot through the per-slot Container methods instead of
     * relying on Inventory.clearContent(): another module can replace the
     * latter with a no-op (some modules do this for inventory protection), which
     * was observed as "empty=false" after clearContent().
     *
     * @return number of slots that still contain an item afterwards
     */
    private static int clearInventory(Inventory inventory) {
        int slots = inventory.getContainerSize();
        for (int slot = 0; slot < slots; slot++) {
            if (!inventory.getItem(slot).isEmpty()) {
                inventory.setItem(slot, ItemStack.EMPTY);
                inventory.removeItem(slot, 64);
            }
        }
        int remaining = 0;
        for (int slot = 0; slot < slots; slot++) {
            if (!inventory.getItem(slot).isEmpty()) {
                remaining++;
            }
        }
        return remaining;
    }

    /**
     * Respawn button of the native death screen.
     *
     * <p>On an integrated server the respawn is forced directly on the server
     * thread instead of relying on the client's PERFORM_RESPAWN request: the
     * client-side death state may have been replaced by another module (for
     * example by faking isDeadOrDying/getHealth), which would otherwise swallow the
     * vanilla respawn path.  The player's inventory is emptied on both sides
     * before respawning, so the fresh ServerPlayer never inherits items (even
     * with keepInventory or a restoring transformer).</p>
     */
    public static void nativeRespawn() {
        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null || minecraft.player == null) {
            return;
        }
        UUID uuid = minecraft.player.getUUID();
        clearInventory(minecraft.player.getInventory());
        MinecraftServer server = minecraft.getSingleplayerServer();
        if (server != null) {
            server.execute(() -> {
                ServerPlayer player = server.getPlayerList().getPlayer(uuid);
                if (player == null) {
                    ModMain.LOGGER.warn(
                            "[JVMTIKiller] nativeRespawn: server player {} not found", uuid);
                    return;
                }
                int remaining = clearInventory(player.getInventory());
                server.getPlayerList().respawn(player, false);
                ModMain.LOGGER.info(
                        "[JVMTIKiller] nativeRespawn: cleared inventory (remaining={}) and force-respawned {}",
                        remaining, uuid);
            });
            return;
        }
        if (minecraft.getConnection() != null) {
            minecraft.getConnection().send(
                    new ServerboundClientCommandPacket(Action.PERFORM_RESPAWN));
        }
    }

    public static void nativeTitleScreen() {
        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft != null) {
            minecraft.clearLevel(new TitleScreen());
        }
    }

    public static void markDeathExpected() {
        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            return;
        }
        minecraft.execute(() -> {
            if (minecraft.player != null) {
                minecraft.player.setHealth(0.0F);
            }
        });
    }
}
