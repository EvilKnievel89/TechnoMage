package tm.recomp;

import android.content.Intent;
import android.content.IntentFilter;
import android.os.BatteryManager;
import android.view.Display;
import android.view.WindowManager;

import java.util.Arrays;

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

    /** Fuer lin/android_lin.c: alle Bildraten des Bildschirms in seiner jetzigen Aufloesung, gerundet auf ganze Hz. */
    public int[] raten() {
        Display d = getWindowManager().getDefaultDisplay();
        Display.Mode jetzt = d.getMode();
        return Arrays.stream(d.getSupportedModes()).filter(m -> gleichGross(m, jetzt))
            .mapToInt(m -> Math.round(m.getRefreshRate())).distinct().toArray();
    }

    /**
     * Fuer lin/android_lin.c: Bildrate des Bildschirms fuer das Spiel anfordern, die niedrigste ab hz,
     * sonst die hoechste (auch bei 0 = ohne Grenze). Ohne das bleiben viele Handys im Spiel bei 60.
     */
    public void bildrate(int hz) {
        runOnUiThread(() -> {
            Display d = getWindowManager().getDefaultDisplay();
            Display.Mode jetzt = d.getMode(), wahl = null;
            for (Display.Mode m : d.getSupportedModes()) {
                if (!gleichGross(m, jetzt)) continue;
                int r = Math.round(m.getRefreshRate()), w = wahl == null ? 0 : Math.round(wahl.getRefreshRate());
                boolean reicht = hz > 0 && r >= hz, bisher = hz > 0 && w >= hz;
                if (wahl == null || (reicht && bisher ? r < w : reicht || (!bisher && r > w))) wahl = m;
            }
            if (wahl == null) return;
            WindowManager.LayoutParams p = getWindow().getAttributes();
            p.preferredDisplayModeId = wahl.getModeId();
            getWindow().setAttributes(p);
        });
    }

    private static boolean gleichGross(Display.Mode a, Display.Mode b) {
        return a.getPhysicalWidth() == b.getPhysicalWidth() && a.getPhysicalHeight() == b.getPhysicalHeight();
    }

    /** Optionen wie beim Programm fuer Linux: am start -n tm.recomp/.TechnoMage --es optionen "--laden 4 --messen" */
    @Override
    protected String[] getArguments() {
        String o = getIntent().getStringExtra("optionen");
        return o == null || o.trim().isEmpty() ? new String[0] : o.trim().split("\\s+");
    }
}
