package wakaba.hiiro.jvmtikiller.mixin;

import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.player.Player;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

@Mixin(net.minecraft.world.entity.LivingEntity.class)
public class LivingEntityMixin {

    @Inject(method = "getHealth", at = @At("HEAD"), cancellable = true)
    private void TestgetHealth(CallbackInfoReturnable<Float> cir){
        LivingEntity livingEntity = (LivingEntity) (Object) this;
        if(!(livingEntity instanceof Player)){
            cir.setReturnValue((float) 0.0);
        }
    }

    @Inject(method = "getMaxHealth", at = @At("HEAD"), cancellable = true)
    private void TestgetMaxHealth(CallbackInfoReturnable<Float> cir){
        LivingEntity livingEntity = (LivingEntity) (Object) this;
        if(!(livingEntity instanceof Player)){
            cir.setReturnValue((float) 0.0);
        }
    }


}
