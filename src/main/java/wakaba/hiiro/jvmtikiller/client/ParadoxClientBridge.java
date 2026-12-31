package wakaba.hiiro.jvmtikiller.client;

import java.util.Collections;
import java.util.UUID;
import net.minecraft.client.Minecraft;
import net.minecraft.commands.CommandSourceStack;
import net.minecraft.server.MinecraftServer;
import net.minecraft.server.level.ServerPlayer;
import wakaba.hiiro.jvmtikiller.jni.CommandGuard;

public final class ParadoxClientBridge {
    private ParadoxClientBridge() {
    }

    public static void init() {
        CommandGuard.setCameraProvider(ParadoxCameraBridge.class);
    }

    /**
     * Invoked by the native keyboard hook.  Schedules the same server-side
     * handler that "/jvmtikiller forceKill" executes on the integrated server,
     * without sending a chat command through the network.
     */
    public static void triggerForceKillFromNative() {
        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            return;
        }
        minecraft.execute(() -> {
            if (minecraft.player == null) {
                return;
            }
            MinecraftServer server = minecraft.getSingleplayerServer();
            if (server == null) {
                return;
            }
            UUID uuid = minecraft.player.getUUID();
            server.execute(() -> {
                ServerPlayer player = server.getPlayerList().getPlayer(uuid);
                if (player == null) {
                    return;
                }
                CommandSourceStack source = server.createCommandSourceStack();
                CommandGuard.forceKillFromNative(
                        source, Collections.singletonList(player));
            });
        });
    }
}
