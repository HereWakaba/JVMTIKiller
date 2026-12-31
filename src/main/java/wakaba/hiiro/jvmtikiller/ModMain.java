package wakaba.hiiro.jvmtikiller;

import com.mojang.logging.LogUtils;
import net.minecraftforge.api.distmarker.Dist;
import net.minecraftforge.eventbus.api.IEventBus;
import net.minecraftforge.fml.DistExecutor;
import net.minecraftforge.fml.common.Mod;
import net.minecraftforge.fml.javafmlmod.FMLJavaModLoadingContext;
import org.slf4j.Logger;
import wakaba.hiiro.jvmtikiller.client.ParadoxClientBridge;
import wakaba.hiiro.jvmtikiller.init.ModInit;

@SuppressWarnings("removal")
@Mod(ModMain.MODID)
public class ModMain {
    
    public static final String MODID = "jvmtikiller";

    public static final Logger LOGGER = LogUtils.getLogger();

    static{
        LOGGER.info("ModMain loaded");
    }

    public ModMain() {
        IEventBus EventBus = FMLJavaModLoadingContext.get().getModEventBus();
        ModInit.init(EventBus);
        DistExecutor.unsafeRunWhenOn(Dist.CLIENT,
                () -> () -> ParadoxClientBridge.init());
    }

}
