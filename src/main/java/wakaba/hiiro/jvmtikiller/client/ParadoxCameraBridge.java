package wakaba.hiiro.jvmtikiller.client;

import java.lang.reflect.Method;
import net.minecraft.client.Camera;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.GameRenderer;
import net.minecraft.world.phys.Vec3;

/**
 * Read-only camera state provider for the native D3D11 overlay.  It does not
 * render anything; the native overlay thread polls it independently of
 * GameRenderer's rendering pipeline.
 */
public final class ParadoxCameraBridge {
    private static Method fovMethod;
    private static boolean fovReady;

    private ParadoxCameraBridge() {
    }

    public static boolean fillCamera(double[] out) {
        if (out == null || out.length < 10) {
            return false;
        }
        Minecraft mc = Minecraft.getInstance();
        if (mc == null || mc.player == null || mc.level == null
                || mc.gameRenderer == null) {
            return false;
        }
        Camera camera = mc.gameRenderer.getMainCamera();
        if (camera == null) {
            return false;
        }
        Vec3 position = camera.getPosition();
        out[0] = position.x;
        out[1] = position.y;
        out[2] = position.z;
        out[3] = camera.getXRot();
        out[4] = camera.getYRot();
        out[5] = readFov(mc, camera);
        out[6] = (double) mc.getWindow().getWidth()
                / Math.max(1, mc.getWindow().getHeight());
        out[7] = mc.player.getX();
        out[8] = mc.player.getY();
        out[9] = mc.player.getZ();
        return true;
    }

    private static double readFov(Minecraft mc, Camera camera) {
        if (!fovReady) {
            fovReady = true;
            for (Method method : GameRenderer.class.getDeclaredMethods()) {
                Class<?>[] types = method.getParameterTypes();
                if (types.length == 3 && types[0] == Camera.class
                        && types[1] == float.class && types[2] == boolean.class
                        && method.getReturnType() == double.class) {
                    try {
                        method.setAccessible(true);
                        fovMethod = method;
                    } catch (Throwable ignored) {
                        fovMethod = null;
                    }
                    break;
                }
            }
        }
        if (fovMethod != null) {
            try {
                return (double) fovMethod.invoke(
                        mc.gameRenderer, camera, mc.getPartialTick(), true);
            } catch (Throwable ignored) {
            }
        }
        return mc.options.fov().get().doubleValue();
    }
}
