package ch.fischautomatik.monitor;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.media.AudioAttributes;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.media.ToneGenerator;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.os.SystemClock;
import android.os.VibrationEffect;
import android.os.Vibrator;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * Vordergrund-Dienst: fragt den Master alle 2 s über HTTP ab (/state) und
 * alarmiert auch bei ausgeschaltetem Bildschirm. Gleiche Logik wie im Web-Frontend:
 * Fischalarm (fischalarm.wav vom Master, sonst Sirenenton) bei offenem Alarm,
 * tiefer Piepton bei Verbindungsverlust (lokal stummschaltbar).
 */
public class MonitorService extends Service {

    static final String ACTION_START = "ch.fischautomatik.monitor.START";
    static final String ACTION_STOP = "ch.fischautomatik.monitor.STOP";
    static final String ACTION_ACK = "ch.fischautomatik.monitor.ACK";
    static final String ACTION_MUTE = "ch.fischautomatik.monitor.MUTE";
    static final String ACTION_POS = "ch.fischautomatik.monitor.POS";   // Einstellung Position senden geändert

    static final String PREFS = "fischmonitor";
    static final String PREF_HOST = "host";
    static final String DEFAULT_HOST = "fischmaster.local";
    static final String PREF_SEND_POS = "send_pos";  // Handy-Position an den Master senden
    static final String PREF_HOST_HISTORY = "host_history";  // erfolgreich verbundene Adressen, neueste zuerst
    private static final int HOST_HISTORY_MAX = 4;

    private static final String CH_RUN = "monitor";
    private static final String CH_ALARM = "alarm";
    private static final int NOTIF_ID = 1;

    private static final long POLL_MS = 2000;        // Abfrageintervall
    private static final int TIMEOUT_MS = 2500;      // HTTP-Timeout je Abfrage
    private static final long CONN_LOST_MS = 6000;   // ohne Antwort gilt die Verbindung als getrennt
    private static final long CONN_BEEP_MS = 1500;   // Abstand des Verbindungs-Pieptons
    private static final long LOC_INTERVAL_MS = 5000; // Ortungsintervall für die Position an den Master
    private static final long GPS_PREFERRED_MS = 15000; // so lange gilt ein GPS-Fix als besser als Netz-Ortung

    // ---------- Zustand für die Anzeige (MainActivity liest nur) ----------
    static volatile boolean running;
    static volatile JSONObject lastState;   // letzte Antwort von /state
    static volatile long lastOkMs;          // SystemClock.elapsedRealtime() der letzten Antwort
    static volatile boolean online;
    static volatile boolean everOnline;     // erst nach erster Verbindung gilt ein Abbruch als Fehler
    static volatile boolean connMuted;      // Verbindungston quittiert (bis zur Wiederverbindung)
    static volatile String soundKind = "";  // "", "alarm", "conn"
    static volatile String host = DEFAULT_HOST;
    static volatile String lastError = "";
    static volatile String posInfo = "";    // Zustand der Positionsmeldung für die Anzeige

    private volatile boolean stopRequested;
    private Thread worker;
    private PowerManager.WakeLock wakeLock;
    private WifiManager.WifiLock wifiLock;

    private MediaPlayer player;
    private ToneGenerator tone;
    private Vibrator vibrator;
    private long lastConnBeepMs;
    private boolean wavTried;
    private String notifKey = "";

    // Position an den Master (Karte im Web-Frontend)
    private LocationManager lm;
    private boolean locActive;
    private volatile Location lastFix;      // letzte Position
    private volatile long lastFixMs;        // elapsedRealtime der letzten Position
    private volatile long sentFixMs;        // lastFixMs der zuletzt gesendeten Position
    private long lastGpsMs;
    // Alle Methoden ausgeschrieben: unter Android 8/9 sind sie im Interface noch abstrakt
    private final LocationListener locListener = new LocationListener() {
        @Override
        public void onLocationChanged(Location loc) { onLocation(loc); }

        @Override
        public void onStatusChanged(String provider, int st, Bundle extras) { }

        @Override
        public void onProviderEnabled(String provider) { }

        @Override
        public void onProviderDisabled(String provider) { }
    };

    @Override
    public IBinder onBind(Intent intent) { return null; }

    @Override
    public void onCreate() {
        super.onCreate();
        NotificationManager nm = getSystemService(NotificationManager.class);
        NotificationChannel run = new NotificationChannel(CH_RUN, "Überwachung", NotificationManager.IMPORTANCE_LOW);
        run.setShowBadge(false);
        nm.createNotificationChannel(run);
        NotificationChannel alarm = new NotificationChannel(CH_ALARM, "Alarm", NotificationManager.IMPORTANCE_HIGH);
        alarm.setSound(null, null);          // Ton spielt der Dienst selbst (Alarm-Lautstärke)
        alarm.enableVibration(false);        // Vibration ebenfalls im Dienst
        alarm.setLockscreenVisibility(Notification.VISIBILITY_PUBLIC);
        nm.createNotificationChannel(alarm);

        vibrator = getSystemService(Vibrator.class);
        lm = getSystemService(LocationManager.class);
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        String action = intent != null && intent.getAction() != null ? intent.getAction() : ACTION_START;

        switch (action) {
            case ACTION_STOP:
                shutdown();
                stopSelf();
                return START_NOT_STICKY;
            case ACTION_POS:
                // Einstellung geändert: Ortung je nach Einstellung starten oder beenden
                if (!running) {
                    stopSelf();
                    return START_NOT_STICKY;
                }
                goForeground(buildNotification("Überwachung aktiv", "", false, false, false));
                notifKey = "";
                updateLocation();
                evaluate();
                return START_STICKY;
            case ACTION_ACK:
            case ACTION_MUTE:
                // Befehle nur an eine laufende Überwachung (z. B. alte Benachrichtigung nach Prozessende)
                if (!running) {
                    stopSelf();
                    return START_NOT_STICKY;
                }
                if (ACTION_ACK.equals(action)) {
                    new Thread(this::sendAck, "ack").start();
                } else {
                    connMuted = true;
                    evaluate();
                }
                return START_STICKY;
            default:
                break;
        }

        // Start (auch Neustart durch das System nach START_STICKY)
        SharedPreferences p = getSharedPreferences(PREFS, MODE_PRIVATE);
        host = normalizeHost(p.getString(PREF_HOST, DEFAULT_HOST));
        Notification n = buildNotification("Überwachung startet …", "Verbinde mit " + host, false, false, false);
        goForeground(n);
        notifKey = "";

        if (worker == null) {
            acquireLocks();
            stopRequested = false;
            running = true;
            online = false;
            everOnline = false;
            connMuted = false;
            lastState = null;
            lastError = "";
            worker = new Thread(this::loop, "poll");
            worker.start();
        }
        updateLocation();
        return START_STICKY;
    }

    // ---------- Vordergrund-Dienst ----------
    // Ab Android 14 braucht der Dienst den Typ "location", um im Hintergrund zu orten.
    // Wird der Typ abgelehnt (keine Berechtigung, Start aus dem Hintergrund), läuft er ohne Ortung.
    private boolean locationTypeOk = true;

    private void goForeground(Notification n) {
        if (Build.VERSION.SDK_INT < 34) {
            startForeground(NOTIF_ID, n);
            locationTypeOk = true;
            return;
        }
        if (wantLocation()) {
            try {
                startForeground(NOTIF_ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE
                        | ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION);
                locationTypeOk = true;
                return;
            } catch (SecurityException e) {
                locationTypeOk = false;
            }
        }
        startForeground(NOTIF_ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
    }

    // ---------- Handy-Position an den Master ----------
    private boolean hasLocationPermission() {
        return checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED
                || checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED;
    }

    private boolean wantLocation() {
        return getSharedPreferences(PREFS, MODE_PRIVATE).getBoolean(PREF_SEND_POS, true) && hasLocationPermission();
    }

    @SuppressLint("MissingPermission")
    private void updateLocation() {
        boolean enabled = getSharedPreferences(PREFS, MODE_PRIVATE).getBoolean(PREF_SEND_POS, true);
        stopLocation();
        if (!enabled) {
            posInfo = "";
            return;
        }
        if (!hasLocationPermission()) {
            posInfo = "Position wird nicht gesendet: Standortberechtigung fehlt";
            return;
        }
        if (!locationTypeOk) {
            posInfo = "Position wird nicht gesendet: Überwachung in der App neu starten";
            return;
        }
        boolean gps = lm.isProviderEnabled(LocationManager.GPS_PROVIDER);
        boolean net = lm.isProviderEnabled(LocationManager.NETWORK_PROVIDER);
        if (!gps && !net) {
            posInfo = "Position wird nicht gesendet: Standort am Handy ausgeschaltet";
            return;
        }
        try {
            if (gps) lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, LOC_INTERVAL_MS, 0, locListener, Looper.getMainLooper());
            if (net) lm.requestLocationUpdates(LocationManager.NETWORK_PROVIDER, LOC_INTERVAL_MS, 0, locListener, Looper.getMainLooper());
            locActive = true;
            posInfo = "Position: warte auf Ortung …";
        } catch (Exception e) {
            posInfo = "Position wird nicht gesendet: " + e.getMessage();
        }
    }

    private void stopLocation() {
        if (lm != null && locActive) lm.removeUpdates(locListener);
        locActive = false;
    }

    private void onLocation(Location loc) {
        long now = SystemClock.elapsedRealtime();
        boolean isGps = LocationManager.GPS_PROVIDER.equals(loc.getProvider());
        // Netz-Position nur verwenden, solange kein aktueller GPS-Fix vorliegt
        if (isGps) lastGpsMs = now;
        else if (lastGpsMs != 0 && now - lastGpsMs < GPS_PREFERRED_MS) return;
        lastFix = loc;
        lastFixMs = now;
    }

    // Neue Position an den Master senden (aus der Abfrageschleife)
    private void sendPosition() {
        Location loc = lastFix;
        long fixMs = lastFixMs;
        if (loc == null || fixMs == sentFixMs) return;
        String q = String.format(Locale.ROOT, "/phone?lat=%.7f&lon=%.7f&acc=%.0f",
                loc.getLatitude(), loc.getLongitude(), loc.hasAccuracy() ? loc.getAccuracy() : 9999f);
        try {
            http("POST", q);
            sentFixMs = fixMs;
            posInfo = String.format(Locale.ROOT, "Position an Master gesendet (± %.0f m)",
                    loc.hasAccuracy() ? loc.getAccuracy() : 9999f);
        } catch (Exception e) {
            // nächster Versuch bei der nächsten Abfrage
        }
    }

    @Override
    public void onDestroy() {
        shutdown();
        super.onDestroy();
    }

    // Adressen für die Auswahl: fischmaster.local, dann die zuletzt verbundenen
    static java.util.List<String> hostHistory(Context ctx) {
        java.util.List<String> list = new java.util.ArrayList<>();
        list.add(DEFAULT_HOST);
        String saved = ctx.getSharedPreferences(PREFS, MODE_PRIVATE).getString(PREF_HOST_HISTORY, "");
        for (String h : saved.split("\n")) {
            if (!h.isEmpty() && !list.contains(h)) list.add(h);
        }
        return list;
    }

    // Adresse nach erfolgreicher Verbindung vorne in die Auswahl aufnehmen
    static void rememberHost(Context ctx, String host) {
        if (DEFAULT_HOST.equals(host)) return;  // steht ohnehin immer oben
        java.util.List<String> list = hostHistory(ctx);
        list.remove(DEFAULT_HOST);
        list.remove(host);
        list.add(0, host);
        while (list.size() > HOST_HISTORY_MAX) list.remove(list.size() - 1);
        ctx.getSharedPreferences(PREFS, MODE_PRIVATE).edit()
                .putString(PREF_HOST_HISTORY, String.join("\n", list)).apply();
    }

    static String normalizeHost(String h) {
        h = h == null ? "" : h.trim();
        if (h.startsWith("http://")) h = h.substring(7);
        while (h.endsWith("/")) h = h.substring(0, h.length() - 1);
        return h.isEmpty() ? DEFAULT_HOST : h;
    }

    // ---------- Abfrageschleife ----------
    private void loop() {
        while (!stopRequested) {
            long t0 = SystemClock.elapsedRealtime();
            poll();
            evaluate();
            long wait = POLL_MS - (SystemClock.elapsedRealtime() - t0);
            try {
                Thread.sleep(Math.max(200, wait));
            } catch (InterruptedException e) {
                break;
            }
        }
    }

    private void poll() {
        try {
            String body = new String(http("GET", "/state"), StandardCharsets.UTF_8);
            JSONObject d = new JSONObject(body);
            lastState = d;
            lastOkMs = SystemClock.elapsedRealtime();
            lastError = "";
            if (!online) {
                online = true;
                everOnline = true;
                rememberHost(this, host);
                connMuted = false;   // nächster Verbindungsverlust warnt wieder
            }
            if (!wavTried) {
                wavTried = true;
                fetchWav();
            }
            sendPosition();
        } catch (Exception e) {
            lastError = e.getClass().getSimpleName() + (e.getMessage() != null ? ": " + e.getMessage() : "");
            if (online && SystemClock.elapsedRealtime() - lastOkMs > CONN_LOST_MS) online = false;
        }
    }

    private byte[] http(String method, String path) throws Exception {
        HttpURLConnection c = (HttpURLConnection) new URL("http://" + host + path).openConnection();
        c.setConnectTimeout(TIMEOUT_MS);
        c.setReadTimeout(TIMEOUT_MS);
        c.setRequestMethod(method);
        c.setUseCaches(false);
        if ("POST".equals(method)) {
            c.setDoOutput(true);
            c.setFixedLengthStreamingMode(0);
            c.getOutputStream().close();
        }
        try {
            int code = c.getResponseCode();
            if (code != 200) throw new Exception("HTTP " + code);
            try (InputStream in = c.getInputStream()) {
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                byte[] buf = new byte[4096];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
                return out.toByteArray();
            }
        } finally {
            c.disconnect();
        }
    }

    private void sendAck() {
        try {
            http("POST", "/ack");
            // Sofort neuen Stand holen, damit der Ton ohne Wartezeit stoppt
            poll();
            evaluate();
        } catch (Exception e) {
            lastError = "Quittieren fehlgeschlagen: " + e.getMessage();
        }
    }

    // Fischalarm-Ton einmalig vom Master laden (sonst Sirenenton als Ersatz)
    private File wavFile() { return new File(getCacheDir(), "fischalarm.wav"); }

    private void fetchWav() {
        File f = wavFile();
        if (f.length() > 0) return;
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL("http://" + host + "/fischalarm.wav").openConnection();
            c.setConnectTimeout(TIMEOUT_MS);
            c.setReadTimeout(10000);
            if (c.getResponseCode() != 200) return;
            File tmp = new File(getCacheDir(), "fischalarm.tmp");
            try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(tmp)) {
                byte[] buf = new byte[8192];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
            if (!tmp.renameTo(f)) tmp.delete();
        } catch (Exception ignored) {
            // kein WAV: Sirenenton
        } finally {
            if (c != null) c.disconnect();
        }
    }

    // ---------- Alarmlogik (wie app.js im Web-Frontend) ----------
    private synchronized void evaluate() {
        if (!running) return;
        JSONObject d = lastState;
        boolean alarmOn = d != null && d.optBoolean("alarm", false);
        boolean connLost = everOnline && !online;

        String kind = "";
        if (!(connLost && connMuted)) {
            if (alarmOn) kind = "alarm";
            else if (connLost) kind = "conn";
        }
        setSound(kind);

        if ("conn".equals(kind)) {
            long now = SystemClock.elapsedRealtime();
            if (now - lastConnBeepMs >= CONN_BEEP_MS) {
                lastConnBeepMs = now;
                tone().startTone(ToneGenerator.TONE_PROP_BEEP2, 350);
            }
        }

        // Benachrichtigung nur bei Änderung neu setzen
        String title;
        String text;
        if (!everOnline) {
            title = "Verbinde mit " + host + " …";
            text = lastError.isEmpty() ? "Noch keine Antwort" : lastError;
        } else if (connLost) {
            title = "Verbindung zum Master getrennt";
            text = connMuted ? "Warnton quittiert" : "Warnton aktiv";
        } else if (alarmOn) {
            title = "ALARM Fischautomatik";
            text = alarmLines(d);
        } else {
            title = "Überwachung aktiv";
            text = "Keine offenen Alarme";
        }
        String key = title + "|" + text + "|" + kind;
        if (!key.equals(notifKey)) {
            boolean alert = !kind.isEmpty() && !notifKey.endsWith("|" + kind);
            notifKey = key;
            // Ohne Verbindung kann am Master nicht quittiert werden: dann lokal stummschalten
            Notification n = buildNotification(title, text, alarmOn && online, connLost && !kind.isEmpty(), alert);
            getSystemService(NotificationManager.class).notify(NOTIF_ID, n);
        }
    }

    static String alarmLines(JSONObject d) {
        StringBuilder sb = new StringBuilder();
        JSONArray arr = d == null ? null : d.optJSONArray("slaves");
        if (arr == null) return "Alarm offen";
        for (int i = 0; i < arr.length(); i++) {
            JSONObject s = arr.optJSONObject(i);
            if (s == null) continue;
            String who = "Slave " + s.optInt("number") + " (" + s.optString("name") + ")";
            if (s.optBoolean("tilt_open")) append(sb, "Neigungsalarm: " + who);
            if (s.optBoolean("offline_open")) append(sb, "Offline: " + who);
        }
        return sb.length() == 0 ? "Alarm offen" : sb.toString();
    }

    private static void append(StringBuilder sb, String line) {
        if (sb.length() > 0) sb.append('\n');
        sb.append(line);
    }

    // ---------- Ton und Vibration ----------
    private ToneGenerator tone() {
        if (tone == null) tone = new ToneGenerator(AudioManager.STREAM_ALARM, 100);
        return tone;
    }

    private void setSound(String kind) {
        if (kind.equals(soundKind)) return;
        stopSound();
        soundKind = kind;
        if (!"alarm".equals(kind)) return;

        File f = wavFile();
        boolean ok = false;
        if (f.length() > 0) {
            try {
                player = new MediaPlayer();
                player.setAudioAttributes(new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_ALARM)
                        .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                        .build());
                player.setDataSource(f.getAbsolutePath());
                player.setLooping(true);
                player.prepare();
                player.start();
                ok = true;
            } catch (Exception e) {
                if (player != null) player.release();
                player = null;
                f.delete();
            }
        }
        if (!ok) tone().startTone(ToneGenerator.TONE_CDMA_EMERGENCY_RINGBACK, -1);

        if (vibrator != null && vibrator.hasVibrator()) {
            vibrator.vibrate(VibrationEffect.createWaveform(new long[]{0, 700, 500}, 0),
                    new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM).build());
        }
    }

    private void stopSound() {
        if (player != null) {
            try { player.stop(); } catch (Exception ignored) { }
            player.release();
            player = null;
        }
        if (tone != null) tone.stopTone();
        if (vibrator != null) vibrator.cancel();
        soundKind = "";
    }

    // ---------- Benachrichtigung ----------
    private Notification buildNotification(String title, String text, boolean ackAction, boolean muteAction, boolean alert) {
        Intent open = new Intent(this, MainActivity.class).setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP);
        PendingIntent openPi = PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);

        Notification.Builder b = new Notification.Builder(this, alert || ackAction || muteAction ? CH_ALARM : CH_RUN)
                .setSmallIcon(R.drawable.ic_fisch)
                .setContentTitle(title)
                .setContentText(text)
                .setStyle(new Notification.BigTextStyle().bigText(text))
                .setContentIntent(openPi)
                .setOngoing(true)
                .setOnlyAlertOnce(!alert)
                .setCategory(alert || ackAction ? Notification.CATEGORY_ALARM : Notification.CATEGORY_SERVICE)
                .setVisibility(Notification.VISIBILITY_PUBLIC);

        if (ackAction) b.addAction(action("Quittieren", ACTION_ACK, 1));
        if (muteAction) b.addAction(action("Warnton quittieren", ACTION_MUTE, 2));
        b.addAction(action("Beenden", ACTION_STOP, 3));
        return b.build();
    }

    private Notification.Action action(String label, String act, int req) {
        Intent i = new Intent(this, MonitorService.class).setAction(act);
        PendingIntent pi = PendingIntent.getService(this, req, i, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        return new Notification.Action.Builder(null, label, pi).build();
    }

    // ---------- CPU und WLAN wach halten ----------
    @SuppressWarnings("deprecation")
    private void acquireLocks() {
        PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
        wakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "fischmonitor:poll");
        wakeLock.acquire();
        WifiManager wm = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        wifiLock = wm.createWifiLock(WifiManager.WIFI_MODE_FULL_HIGH_PERF, "fischmonitor:wifi");
        wifiLock.acquire();
    }

    private void releaseLocks() {
        if (wakeLock != null && wakeLock.isHeld()) wakeLock.release();
        if (wifiLock != null && wifiLock.isHeld()) wifiLock.release();
        wakeLock = null;
        wifiLock = null;
    }

    private synchronized void shutdown() {
        running = false;
        stopRequested = true;
        if (worker != null) worker.interrupt();
        worker = null;
        stopSound();
        stopLocation();
        posInfo = "";
        if (tone != null) {
            tone.release();
            tone = null;
        }
        releaseLocks();
        online = false;
        stopForeground(STOP_FOREGROUND_REMOVE);
    }
}
