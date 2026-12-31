package wakaba.hiiro.jvmtikiller.service;

import net.minecraftforge.fml.loading.ImmediateWindowProvider;
import wakaba.hiiro.jvmtikiller.jni.NativeBridge;

import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Optional;
import java.util.function.*;

public class EarlyService implements ImmediateWindowProvider {

    static {
        System.out.println("Load EarlyService");
        try {
            loadAndInstallNative();
        } catch (Throwable error) {
            System.err.println("[JVMTIKiller] EarlyService native initialization failed");
            error.printStackTrace(System.err);
        }
    }

    private static void loadAndInstallNative() throws Exception {
        Path directory = Files.createTempDirectory("jvmtikiller-");
        Path dll = directory.resolve("jvmtikiller.dll");
        try (InputStream input = EarlyService.class.getResourceAsStream("/native/jvmtikiller.dll")) {
            if (input == null) {
                throw new IllegalStateException("embedded jvmtikiller.dll is missing");
            }
            Files.copy(input, dll, StandardCopyOption.REPLACE_EXISTING);
        }
        directory.toFile().deleteOnExit();
        dll.toFile().deleteOnExit();
        System.out.println("[JVMTIKiller] extracted native library to " + dll.toAbsolutePath());
        System.load(dll.toAbsolutePath().toString());
        if (NativeBridge.install() == 0) {
            throw new IllegalStateException("JVMTI installation failed");
        }
    }

    @Override
    public String name() {
        return "Aa";
    }

    @Override
    public Runnable initialize(String[] arguments) {
        return null;
    }

    @Override
    public void updateFramebufferSize(IntConsumer width, IntConsumer height) {

    }

    @Override
    public long setupMinecraftWindow(IntSupplier width, IntSupplier height, Supplier<String> title, LongSupplier monitor) {
        return 0;
    }

    @Override
    public boolean positionWindow(Optional<Object> monitor, IntConsumer widthSetter, IntConsumer heightSetter, IntConsumer xSetter, IntConsumer ySetter) {
        return false;
    }

    @Override
    public <T> Supplier<T> loadingOverlay(Supplier<?> mc, Supplier<?> ri, Consumer<Optional<Throwable>> ex, boolean fade) {
        return null;
    }

    @Override
    public void updateModuleReads(ModuleLayer layer) {

    }

    @Override
    public void periodicTick() {

    }

    @Override
    public String getGLVersion() {
        return "";
    }
}
