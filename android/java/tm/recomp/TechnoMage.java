package tm.recomp;

import android.content.Intent;
import android.content.IntentFilter;
import android.os.BatteryManager;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

/** Das Spiel als App: SDLActivity laedt libmain.so und ruft dort SDL_main (lin/main_lin.c). */
public class TechnoMage extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "openal", "main" };
    }

    /** Fuer lin/android_lin.c: Ladung in Prozent, laedt (0/1), Temperatur des Akkus in Zehntelgrad. */
    public int[] akku() {
        Intent i = registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        if (i == null) return null;
        int scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
        int status = i.getIntExtra(BatteryManager.EXTRA_STATUS, 0);
        return new int[] { i.getIntExtra(BatteryManager.EXTRA_LEVEL, 0) * 100 / Math.max(scale, 1),
            status == BatteryManager.BATTERY_STATUS_CHARGING ? 1 : 0,
            i.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 0) };
    }

    /** Fuer lin/android_lin.c: Helligkeit nur fuer dieses Fenster, 1..10 = 10..100 %, 0 = die des Handys. */
    public void helligkeit(int zehntel) {
        runOnUiThread(() -> {
            WindowManager.LayoutParams p = getWindow().getAttributes();
            p.screenBrightness = zehntel > 0 ? zehntel / 10f : WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE;
            getWindow().setAttributes(p);
        });
    }

    /** Optionen wie beim Programm fuer Linux: am start -n tm.recomp/.TechnoMage --es optionen "--laden 4 --messen" */
    @Override
    protected String[] getArguments() {
        String o = getIntent().getStringExtra("optionen");
        return o == null || o.trim().isEmpty() ? new String[0] : o.trim().split("\\s+");
    }
}
