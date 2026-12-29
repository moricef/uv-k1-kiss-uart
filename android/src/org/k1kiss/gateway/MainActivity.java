package org.k1kiss.gateway;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

public class MainActivity extends Activity {
    private static final String[] PERMS = {Manifest.permission.BLUETOOTH_SCAN,
            Manifest.permission.BLUETOOTH_CONNECT, Manifest.permission.POST_NOTIFICATIONS};
    private final Handler ui = new Handler(Looper.getMainLooper());
    private TextView status;
    private Button toggle;

    private final Runnable refresh = new Runnable() {
        @Override public void run() {
            status.setText(BridgeService.describe());
            toggle.setText(BridgeService.running ? "Arrêter" : "Démarrer");
            ui.postDelayed(this, 500);
        }
    };

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        int pad = (int) (20 * getResources().getDisplayMetrics().density);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(pad, pad, pad, pad);
        status = new TextView(this);
        status.setTextSize(18);
        toggle = new Button(this);
        toggle.setOnClickListener(v -> {
            if (BridgeService.running) stopService(new Intent(this, BridgeService.class));
            else start();
        });
        TextView help = new TextView(this);
        help.setText("Dans APRS Connect : canal Network TNC, hôte 127.0.0.1, port "
                + BridgeService.PORT + ", port KISS 0.\n\n"
                + "Sur le K1 : KISS TNC en mode K-PLUG, au même débit que le kit. "
                + "Fermer Odmaster, le kit n’accepte qu’une connexion.");
        box.addView(status);
        box.addView(toggle);
        box.addView(help);
        LinearLayout root = new LinearLayout(this);
        root.setFitsSystemWindows(true);
        root.addView(box);
        setContentView(root);
        if (state == null) start();
    }

    private void start() {
        for (String p : PERMS) {
            // Notifications are optional, Bluetooth is not.
            if (!p.equals(Manifest.permission.POST_NOTIFICATIONS)
                    && checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED) {
                requestPermissions(PERMS, 1);
                return;
            }
        }
        startForegroundService(new Intent(this, BridgeService.class));
    }

    @Override public void onRequestPermissionsResult(int code, String[] perms, int[] results) {
        for (int i = 0; i < perms.length; i++) {
            if (!perms[i].equals(Manifest.permission.POST_NOTIFICATIONS)
                    && results[i] != PackageManager.PERMISSION_GRANTED) {
                BridgeService.ble = "Autorisation Bluetooth refusée";
                return;
            }
        }
        if (perms.length > 0) start();
    }

    @Override protected void onStart() { super.onStart(); ui.post(refresh); }
    @Override protected void onStop() { ui.removeCallbacks(refresh); super.onStop(); }
}
