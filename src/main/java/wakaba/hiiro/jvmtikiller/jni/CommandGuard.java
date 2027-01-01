package wakaba.hiiro.jvmtikiller.jni;

import com.mojang.brigadier.CommandDispatcher;
import com.mojang.brigadier.builder.LiteralArgumentBuilder;
import com.mojang.brigadier.exceptions.CommandSyntaxException;
import java.util.Collection;
import java.util.Collections;
import net.minecraft.commands.CommandSourceStack;
import net.minecraft.commands.Commands;
import net.minecraft.commands.arguments.EntityArgument;
import net.minecraft.network.chat.Component;
import net.minecraft.network.protocol.game.ClientboundPlayerCombatKillPacket;
import net.minecraft.server.MinecraftServer;
import net.minecraft.server.commands.KillCommand;
import net.minecraft.server.level.ServerPlayer;
import net.minecraftforge.event.RegisterCommandsEvent;
import net.minecraftforge.eventbus.api.SubscribeEvent;
import net.minecraftforge.fml.common.Mod;
import wakaba.hiiro.jvmtikiller.ModMain;

@Mod.EventBusSubscriber
public final class CommandGuard {
    private CommandGuard() {
    }

    public static void ensureLoaded() {
    }

    public static void registerVanillaKill(Object serverObject) {
        if (!(serverObject instanceof MinecraftServer server)) {
            return;
        }
        server.execute(() -> KillCommand.register(server.getCommands().getDispatcher()));
    }

    @SubscribeEvent
    public static void onRegisterCommands(RegisterCommandsEvent event) {
        CommandDispatcher<CommandSourceStack> dispatcher = event.getDispatcher();
        LiteralArgumentBuilder<CommandSourceStack> root =
                Commands.literal("jvmtikiller");
        root.then(forceKillNode("forceKill"));
        root.then(forceKillNode("forcekill"));
        root.then(Commands.literal("summonTaiChiParadoxist")
                .executes(context -> summonTaiChiParadoxist(context.getSource())));
        dispatcher.register(root);
    }

    private static LiteralArgumentBuilder<CommandSourceStack> forceKillNode(String name) {
        return Commands.literal(name)
                .requires(source -> source.hasPermission(2))
                .executes(context -> forceKill(
                        context.getSource(),
                        context.getSource().getPlayerOrException()))
                .then(Commands.argument("targets", EntityArgument.players())
                        .executes(context -> forceKill(
                                context.getSource(),
                                EntityArgument.getPlayers(context, "targets"))));
    }

    private static int summonTaiChiParadoxist(CommandSourceStack source)
            throws CommandSyntaxException {
        ServerPlayer player = source.getPlayerOrException();
        double x = player.getX();
        double y = player.getY();
        double z = player.getZ();
        int result = NativeEventDispatch.dispatch(
                NativeEventDispatch.EVENT_SUMMON_PARADOXIST,
                new double[]{x, y, z, player.getYRot()}, null);
        if (result < 0) {
            ModMain.LOGGER.warn("[JVMTIKiller] summon event dispatch failed; native handler not installed");
            return 0;
        }
        source.sendSuccess(() -> Component.literal(
                "Summoned TaiChiParadoxist at " + x + ", " + y + ", " + z), false);
        return 1;
    }

    private static int forceKill(CommandSourceStack source, ServerPlayer player) {
        return forceKill(source, Collections.singletonList(player));
    }

    /**
     * Entry point for the native Right Ctrl hook.  It invokes the same handler
     * the command uses, so the kill, death packet and client death marker are
     * identical to "/jvmtikiller forceKill" without sending a chat command.
     */
    public static int forceKillFromNative(
            CommandSourceStack source, Collection<ServerPlayer> players) {
        return forceKill(source, players);
    }

    private static int forceKill(CommandSourceStack source, Collection<ServerPlayer> players) {
        int killed = NativeEventDispatch.dispatch(
                NativeEventDispatch.EVENT_FORCE_KILL, source, players);
        if (killed < 0) {
            ModMain.LOGGER.warn("[JVMTIKiller] forceKill event dispatch failed; native handler not installed");
            return 0;
        }
        source.sendSuccess(
                () -> Component.literal("Force killed " + killed + " player(s)"), true);
        for (ServerPlayer player : players) {
            player.connection.send(new ClientboundPlayerCombatKillPacket(
                    player.getId(), player.getCombatTracker().getDeathMessage()));
        }
        if (killed > 0) {
            ClientDeathGuard.markDeathExpected();
        }
        return killed;
    }

    public static void setCameraProvider(Class<?> providerClass) {
        int result = NativeEventDispatch.dispatch(
                NativeEventDispatch.EVENT_SET_CAMERA_PROVIDER, providerClass, null);
        if (result < 0) {
            ModMain.LOGGER.warn("[JVMTIKiller] camera provider event dispatch failed");
        }
    }
}
