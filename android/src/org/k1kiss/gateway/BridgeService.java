package org.k1kiss.gateway;

import android.annotation.SuppressLint;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.BluetoothStatusCodes;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.IBinder;
import android.util.Log;

import java.io.IOException;
import java.io.InputStream;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.util.ArrayDeque;
import java.util.Arrays;
import java.util.List;
import java.util.UUID;
import java.util.concurrent.ArrayBlockingQueue;

/**
 * Transparent byte bridge between the stock TIDRADIO KIT (FF01 notify, FF02 write)
 * and one TCP client on the loopback interface. All BLE state lives on one handler.
 */
@SuppressLint("MissingPermission")
public class BridgeService extends Service {
    static final int PORT = 8001;
    private static final String TAG = "K1Gateway", KIT = "TIDRADIO KIT";
    private static final int UART_BAUD = 38400, MAX_PENDING = 8192;
    private static final long RETRY_MS = 7000, SETUP_TIMEOUT_MS = 20000;

    static volatile boolean running;
    static volatile String ble = "Arrêté", tcp = "Aucun client";
    static volatile long rxBytes, txBytes;

    static String describe() {
        return "Kit : " + ble + "\nTCP : " + tcp
                + "\nReçu du K1 : " + rxBytes + " octets\nEnvoyé au K1 : " + txBytes + " octets\n";
    }

    private HandlerThread thread;
    private Handler h;
    private volatile boolean stopped;
    private BluetoothAdapter adapter;
    private BluetoothLeScanner scanner;
    private ScanCallback scan;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic tx;
    private int chunk = 20;
    private boolean ready, writing;
    private final ArrayDeque<byte[]> pending = new ArrayDeque<>();
    private int pendingBytes;
    private ServerSocket server;
    private volatile Client client;

    private static UUID uuid(String s) {
        return UUID.fromString("0000" + s + "-0000-1000-8000-00805f9b34fb");
    }

    @Override public IBinder onBind(Intent i) { return null; }

    @Override public void onCreate() {
        NotificationManager nm = getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel("bridge", "Passerelle",
                NotificationManager.IMPORTANCE_LOW));
        PendingIntent open = PendingIntent.getActivity(this, 0,
                new Intent(this, MainActivity.class), PendingIntent.FLAG_IMMUTABLE);
        startForeground(1, new Notification.Builder(this, "bridge")
                .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
                .setContentTitle("K1 KISS Gateway").setContentText("127.0.0.1:" + PORT)
                .setContentIntent(open).setOngoing(true).build(),
                ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
        running = true;
        rxBytes = txBytes = 0;
        adapter = getSystemService(BluetoothManager.class).getAdapter();
        thread = new HandlerThread("ble");
        thread.start();
        h = new Handler(thread.getLooper());
        h.post(this::startScan);
        new Thread(this::serve, "tcp-accept").start();
    }

    @Override public int onStartCommand(Intent i, int flags, int id) { return START_NOT_STICKY; }

    @Override public void onDestroy() {
        stopped = true;
        synchronized (this) { closeQuietly(server); }
        Client c = client;
        if (c != null) c.close();
        h.removeCallbacksAndMessages(null);
        h.post(() -> { stopScan(); closeGatt(); });
        thread.quitSafely();
        running = false;
        ble = "Arrêté";
        tcp = "Aucun client";
    }

    // ---- BLE, handler thread only ----

    private void startScan() {
        if (stopped) return;
        scanner = adapter != null && adapter.isEnabled() ? adapter.getBluetoothLeScanner() : null;
        if (scanner == null) { retry("Bluetooth désactivé"); return; }
        ble = "Recherche de " + KIT + "…";
        scan = new ScanCallback() {
            @Override public void onScanResult(int type, ScanResult r) {
                h.post(() -> { if (scan == this) { stopScan(); connect(r.getDevice()); } });
            }
            @Override public void onScanFailed(int error) {
                h.post(() -> { if (scan == this) { scan = null; retry("Échec de la recherche (" + error + ")"); } });
            }
        };
        scanner.startScan(List.of(new ScanFilter.Builder().setDeviceName(KIT).build()),
                new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), scan);
        // Bluetooth may be switched off mid-scan without a callback.
        h.postDelayed(watchScan, 5000);
    }

    private final Runnable watchScan = new Runnable() {
        @Override public void run() {
            if (scan == null) return;
            if (!adapter.isEnabled()) { stopScan(); retry("Bluetooth désactivé"); }
            else h.postDelayed(this, 5000);
        }
    };

    private void stopScan() {
        h.removeCallbacks(watchScan);
        if (scan != null && adapter.isEnabled()) scanner.stopScan(scan);
        scan = null;
    }

    private final Runnable setupTimeout = () -> retry("Connexion sans réponse");

    private void connect(BluetoothDevice d) {
        if (stopped) return;
        ble = "Connexion à " + d.getAddress() + "…";
        h.postDelayed(setupTimeout, SETUP_TIMEOUT_MS);
        gatt = d.connectGatt(this, false, callback, BluetoothDevice.TRANSPORT_LE,
                BluetoothDevice.PHY_LE_1M_MASK, h);
        if (gatt == null) retry("Connexion refusée");
    }

    private void closeGatt() {
        h.removeCallbacks(setupTimeout);
        ready = writing = false;
        tx = null;
        pending.clear();
        pendingBytes = 0;
        if (gatt != null) { gatt.disconnect(); gatt.close(); gatt = null; }
    }

    private void retry(String why) {
        Log.i(TAG, why);
        closeGatt();
        ble = why + ", nouvel essai…";
        if (!stopped) h.postDelayed(this::startScan, RETRY_MS);
    }

    private final BluetoothGattCallback callback = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt g, int status, int state) {
            if (g != gatt) return;
            if (state == BluetoothProfile.STATE_DISCONNECTED) { retry("Déconnecté (" + status + ")"); return; }
            if (state == BluetoothProfile.STATE_CONNECTED) {
                chunk = 20;
                if (!g.requestMtu(247)) g.discoverServices();
            }
        }

        @Override public void onMtuChanged(BluetoothGatt g, int mtu, int status) {
            if (g != gatt) return;
            if (status == BluetoothGatt.GATT_SUCCESS) chunk = Math.max(20, Math.min(mtu - 3, 244));
            Log.i(TAG, "MTU " + mtu + " status " + status);
            if (tx == null) g.discoverServices();
        }

        @Override public void onServicesDiscovered(BluetoothGatt g, int status) {
            if (g != gatt || tx != null) return;
            BluetoothGattService s = g.getService(uuid("ff00"));
            BluetoothGattCharacteristic rx = s == null ? null : s.getCharacteristic(uuid("ff01"));
            BluetoothGattCharacteristic out = s == null ? null : s.getCharacteristic(uuid("ff02"));
            BluetoothGattDescriptor cccd = rx == null ? null : rx.getDescriptor(uuid("2902"));
            if (out == null || cccd == null) { retry("Service FF00 absent"); return; }
            tx = out;
            if (!g.setCharacteristicNotification(rx, true)
                    || g.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
                    != BluetoothStatusCodes.SUCCESS) retry("Abonnement FF01 impossible");
        }

        @Override public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor d, int status) {
            if (g != gatt) return;
            if (status != BluetoothGatt.GATT_SUCCESS) { retry("Abonnement FF01 refusé (" + status + ")"); return; }
            h.removeCallbacks(setupTimeout);
            ready = true;
            ble = "Connecté à " + g.getDevice().getAddress();
            Log.i(TAG, "Ready, chunk " + chunk);
        }

        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c, byte[] v) {
            if (g != gatt) return;
            rxBytes += v.length;
            Client peer = client;
            if (peer != null && !peer.out.offer(v.clone())) {
                Log.w(TAG, "Client too slow, closed");
                peer.close();
            }
        }

        @Override public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            if (g != gatt) return;
            if (status != BluetoothGatt.GATT_SUCCESS) { retry("Écriture FF02 refusée (" + status + ")"); return; }
            byte[] done = pending.poll();
            if (done == null) return;
            pendingBytes -= done.length;
            txBytes += done.length;
            // The kit acknowledges before its UART has drained: pace to the line rate.
            h.postDelayed(() -> { if (g == gatt) { writing = false; pump(); } },
                    done.length * 10_000L / UART_BAUD + 1);
        }
    };

    private void send(byte[] data) {
        // Without a link, drop rather than transmit stale frames later.
        if (!ready) return;
        if (pendingBytes + data.length > MAX_PENDING) {
            // Dropping bytes would corrupt a frame: cut the client instead.
            Log.w(TAG, "TX queue full");
            Client c = client;
            if (c != null) c.close();
            return;
        }
        for (int i = 0; i < data.length; i += chunk)
            pending.add(Arrays.copyOfRange(data, i, Math.min(data.length, i + chunk)));
        pendingBytes += data.length;
        pump();
    }

    private void pump() {
        if (!ready || writing || pending.isEmpty()) return;
        writing = true;
        int r = gatt.writeCharacteristic(tx, pending.peek(), BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
        if (r != BluetoothStatusCodes.SUCCESS) retry("Écriture FF02 impossible (" + r + ")");
    }

    // ---- TCP, loopback only, one client (the latest replaces the previous) ----

    private void serve() {
        try {
            ServerSocket s = new ServerSocket();
            synchronized (this) {
                if (stopped) { s.close(); return; }
                server = s;
            }
            s.setReuseAddress(true);
            s.bind(new InetSocketAddress(InetAddress.getByAddress(new byte[]{127, 0, 0, 1}), PORT));
            while (!stopped) {
                Client next = new Client(s.accept());
                Client old = client;
                client = next;
                if (old != null) old.close();
                if (stopped) { next.close(); return; }
                tcp = "Client connecté";
                new Thread(next::read, "tcp-read").start();
                new Thread(next::write, "tcp-write").start();
            }
        } catch (IOException e) {
            if (!stopped) { Log.e(TAG, "TCP", e); tcp = "Port " + PORT + " indisponible : " + e.getMessage(); }
        }
    }

    private static void closeQuietly(java.io.Closeable c) {
        try { if (c != null) c.close(); } catch (IOException ignored) { }
    }

    private final class Client {
        final Socket socket;
        final ArrayBlockingQueue<byte[]> out = new ArrayBlockingQueue<>(256);
        private volatile boolean closed;

        Client(Socket s) { socket = s; }

        void read() {
            byte[] buf = new byte[1024];
            try {
                socket.setTcpNoDelay(true);
                InputStream in = socket.getInputStream();
                for (int n; (n = in.read(buf)) > 0; ) {
                    byte[] data = Arrays.copyOf(buf, n);
                    h.post(() -> { if (client == this) send(data); });
                }
            } catch (IOException ignored) {
            } finally { close(); }
        }

        void write() {
            try {
                while (!closed) {
                    byte[] data = out.poll(1, java.util.concurrent.TimeUnit.SECONDS);
                    if (data != null) socket.getOutputStream().write(data);
                }
            } catch (IOException | InterruptedException ignored) {
            } finally { close(); }
        }

        void close() {
            closed = true;
            closeQuietly(socket);
            if (client == this && !stopped) { tcp = "Aucun client"; }
        }
    }
}
