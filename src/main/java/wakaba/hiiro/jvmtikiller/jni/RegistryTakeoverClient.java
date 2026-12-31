package wakaba.hiiro.jvmtikiller.jni;

import net.minecraft.world.entity.EntityType;
import net.minecraftforge.api.distmarker.Dist;
import net.minecraftforge.client.event.EntityRenderersEvent;
import net.minecraftforge.eventbus.api.SubscribeEvent;
import net.minecraftforge.fml.common.Mod;

@Mod.EventBusSubscriber(bus = Mod.EventBusSubscriber.Bus.MOD, value = Dist.CLIENT)
public final class RegistryTakeoverClient {
    private RegistryTakeoverClient() {
    }

    @SubscribeEvent
    @SuppressWarnings({"rawtypes", "unchecked"})
    public static void onRegisterRenderers(EntityRenderersEvent.RegisterRenderers event) {
        int registered = 0;
        for (EntityType type : RegistryTakeover.shellEntityTypes()) {
            event.registerEntityRenderer(type, ShellEntityRenderer::new);
            registered++;
        }
        System.out.println("[JVMTIKiller] Shell renderers registered count=" + registered);
    }
}
