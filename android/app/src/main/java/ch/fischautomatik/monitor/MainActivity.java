package ch.fischautomatik.monitor;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.os.SystemClock;
import android.provider.Settings;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.AutoCompleteTextView;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Locale;

/**
 * Anzeige: je Slave vier Kacheln (zwei Temperaturen, Ankerschutz, Neigungsereignisse).
 * Die Überwachung selbst läuft im MonitorService weiter, auch bei dunklem Bildschirm.
 */
public class MainActivity extends Activity {

    // Farben wie im Web-Frontend (dunkles Schema)
    private static final int BG = 0xFF14191F;
    private static final int FG = 0xFFE6EBF0;
    private static final int MUTED = 0xFF9AA7B4;
    private static final int CARD = 0xFF1F2730;
    private static final int BORDER = 0xFF2E3945;
    private static final int ACCENT = 0xFF5AA9E6;
    private static final int OK = 0xFF4CC27F;
    private static final int WARN = 0xFFFF6B5B;
    private static final int ORANGE = 0xFFF5A623;  // Hinweis: Funktion erst mit Master-Verbindung

    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            render();
            ui.postDelayed(this, 1000);
        }
    };

    private AutoCompleteTextView hostEdit;
    private Button startBtn;
    private TextView connText;
    private LinearLayout alarmBox;
    private TextView alarmText;
    private Button muteBtn;
    private Button batteryBtn;
    private CheckBox sendPosBox;
    private TextView posText;
    private LinearLayout pageRow;   // Knöpfe Karte und Positionen, nur mit Master-Verbindung
    private TextView pageHint;
    private LinearLayout slavesBox;
    private String lastRendered = "";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().setStatusBarColor(BG);
        getWindow().setNavigationBarColor(BG);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(14), dp(14), dp(14), dp(14));

        TextView title = text("Fischmonitor" + versionSuffix(), 22, FG, true);
        root.addView(title);

        // Adresse des Masters
        LinearLayout hostRow = new LinearLayout(this);
        hostRow.setOrientation(LinearLayout.HORIZONTAL);
        hostRow.setGravity(Gravity.CENTER_VERTICAL);
        // Eingabe oder Auswahl: fischmaster.local und die bisher verbundenen Adressen
        hostEdit = new AutoCompleteTextView(this);
        hostEdit.setSingleLine(true);
        hostEdit.setThreshold(1);
        hostEdit.setOnClickListener(v -> showHostList());
        hostEdit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        hostEdit.setTextColor(FG);
        hostEdit.setHintTextColor(MUTED);
        hostEdit.setHint("fischmaster.local oder IP");
        SharedPreferences p = getSharedPreferences(MonitorService.PREFS, MODE_PRIVATE);
        hostEdit.setText(p.getString(MonitorService.PREF_HOST, MonitorService.DEFAULT_HOST));
        hostRow.addView(hostEdit, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        Button listBtn = button("▾", MUTED);
        listBtn.setOnClickListener(v -> showHostList());
        hostRow.addView(listBtn);
        startBtn = button("Start", ACCENT);
        startBtn.setOnClickListener(v -> toggleService());
        hostRow.addView(startBtn);
        root.addView(hostRow, matchWrap(dp(8)));

        // Karte und Positionen des Masters (Ortung über die App)
        // Die Seiten kommen vom Master: ohne Verbindung statt der Knöpfe ein Hinweis
        pageHint = text("", 14, ORANGE, false);
        root.addView(pageHint, matchWrap(dp(8)));
        pageRow = new LinearLayout(this);
        pageRow.setOrientation(LinearLayout.HORIZONTAL);
        Button mapBtn = button("Karte", ACCENT);
        mapBtn.setOnClickListener(v -> openPage("karte.html"));
        Button posBtn = button("Positionen einmessen", ACCENT);
        posBtn.setOnClickListener(v -> openPage("positionen.html"));
        pageRow.addView(mapBtn, tileParams(true));
        pageRow.addView(posBtn, tileParams(false));
        root.addView(pageRow, matchWrap(dp(8)));

        connText = text("", 15, MUTED, false);
        root.addView(connText, matchWrap(dp(6)));

        // Handy-Position an den Master senden (Karte im Web-Frontend)
        sendPosBox = new CheckBox(this);
        sendPosBox.setText("Handy-Position an den Master senden (Karte im Web-Frontend)");
        sendPosBox.setTextColor(FG);
        sendPosBox.setButtonTintList(android.content.res.ColorStateList.valueOf(ACCENT));
        sendPosBox.setChecked(p.getBoolean(MonitorService.PREF_SEND_POS, true));
        sendPosBox.setOnCheckedChangeListener((b, on) -> {
            getSharedPreferences(MonitorService.PREFS, MODE_PRIVATE).edit()
                    .putBoolean(MonitorService.PREF_SEND_POS, on).apply();
            if (on && !hasLocationPermission()) requestLocationPermission();
            serviceAction(MonitorService.ACTION_POS);
        });
        root.addView(sendPosBox, matchWrap(dp(4)));
        posText = text("", 13, MUTED, false);
        root.addView(posText, matchWrap(0));

        batteryBtn = button("Akku-Optimierung für diese App ausschalten", MUTED);
        batteryBtn.setOnClickListener(v -> requestBatteryExemption());
        root.addView(batteryBtn, matchWrap(dp(8)));

        // Alarmbanner mit Quittieren
        alarmBox = new LinearLayout(this);
        alarmBox.setOrientation(LinearLayout.VERTICAL);
        alarmBox.setPadding(dp(14), dp(12), dp(14), dp(12));
        alarmBox.setBackground(rounded(WARN, WARN));
        alarmText = text("", 17, Color.WHITE, true);
        alarmBox.addView(alarmText);
        Button ackBtn = button("Quittieren", Color.WHITE);
        ackBtn.setTextColor(WARN);
        ackBtn.setOnClickListener(v -> serviceAction(MonitorService.ACTION_ACK));
        alarmBox.addView(ackBtn, matchWrap(dp(8)));
        root.addView(alarmBox, matchWrap(dp(10)));

        muteBtn = button("Warnton quittieren", WARN);
        muteBtn.setOnClickListener(v -> serviceAction(MonitorService.ACTION_MUTE));
        root.addView(muteBtn, matchWrap(dp(8)));

        slavesBox = new LinearLayout(this);
        slavesBox.setOrientation(LinearLayout.VERTICAL);
        root.addView(slavesBox, matchWrap(dp(4)));

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(BG);
        scroll.addView(root);
        setContentView(scroll);

        if (Build.VERSION.SDK_INT >= 33
                && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, 1);
        } else if (sendPosBox.isChecked() && !hasLocationPermission()) {
            requestLocationPermission();
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        // Nach den Benachrichtigungen die Standortberechtigung erfragen (immer nur eine Anfrage gleichzeitig)
        if (requestCode == 1 && sendPosBox.isChecked() && !hasLocationPermission()) {
            requestLocationPermission();
        } else if (requestCode == 2) {
            serviceAction(MonitorService.ACTION_POS);
        }
    }

    private boolean hasLocationPermission() {
        return checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED
                || checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED;
    }

    private void requestLocationPermission() {
        requestPermissions(new String[]{
                Manifest.permission.ACCESS_FINE_LOCATION,
                Manifest.permission.ACCESS_COARSE_LOCATION}, 2);
    }

    @Override
    protected void onResume() {
        super.onResume();
        lastRendered = "";
        ui.post(tick);
    }

    @Override
    protected void onPause() {
        ui.removeCallbacks(tick);
        super.onPause();
    }

    // ---------- Dienst steuern ----------
    private void toggleService() {
        if (MonitorService.running) {
            serviceAction(MonitorService.ACTION_STOP);
        } else {
            String h = MonitorService.normalizeHost(hostEdit.getText().toString());
            hostEdit.setText(h);
            getSharedPreferences(MonitorService.PREFS, MODE_PRIVATE).edit()
                    .putString(MonitorService.PREF_HOST, h).apply();
            Intent i = new Intent(this, MonitorService.class).setAction(MonitorService.ACTION_START);
            startForegroundService(i);
        }
        ui.postDelayed(this::render, 200);
    }

    // Seite des Masters in der App öffnen; Adresse aus dem Eingabefeld übernehmen
    private void openPage(String page) {
        if (!MonitorService.running) {
            String h = MonitorService.normalizeHost(hostEdit.getText().toString());
            hostEdit.setText(h);
            getSharedPreferences(MonitorService.PREFS, MODE_PRIVATE).edit()
                    .putString(MonitorService.PREF_HOST, h).apply();
        }
        startActivity(WebActivity.open(this, page));
    }

    // Auswahlliste der Adressen öffnen. Neuer Adapter = ungefiltert, also alle Einträge.
    private void showHostList() {
        if (!hostEdit.isEnabled()) return;
        hostEdit.setAdapter(new ArrayAdapter<>(this, android.R.layout.simple_dropdown_item_1line,
                MonitorService.hostHistory(this)));
        hostEdit.showDropDown();
    }

    private void serviceAction(String action) {
        if (!MonitorService.running) return;
        startService(new Intent(this, MonitorService.class).setAction(action));
        ui.postDelayed(this::render, 300);
    }

    private void requestBatteryExemption() {
        try {
            Intent i = new Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                    Uri.parse("package:" + getPackageName()));
            startActivity(i);
        } catch (Exception e) {
            startActivity(new Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS));
        }
    }

    // ---------- Darstellung ----------
    private void render() {
        boolean running = MonitorService.running;
        startBtn.setText(running ? "Stop" : "Start");
        hostEdit.setEnabled(!running);

        PowerManager pm = getSystemService(PowerManager.class);
        batteryBtn.setVisibility(pm.isIgnoringBatteryOptimizations(getPackageName()) ? View.GONE : View.VISIBLE);

        posText.setText(running ? MonitorService.posInfo : "");
        posText.setVisibility(running && !MonitorService.posInfo.isEmpty() ? View.VISIBLE : View.GONE);

        JSONObject d = MonitorService.lastState;
        boolean online = running && MonitorService.online;

        // Karte und Positionen erst mit Verbindung zum Master
        pageRow.setVisibility(online ? View.VISIBLE : View.GONE);
        pageHint.setVisibility(online ? View.GONE : View.VISIBLE);
        pageHint.setText(running
                ? "Karte und Positionen einmessen sind verfügbar, sobald die Verbindung zum Master steht."
                : "Karte und Positionen einmessen sind verfügbar, sobald die Verbindung zum Master steht. Dazu Start antippen.");
        boolean connLost = running && MonitorService.everOnline && !MonitorService.online;

        // Verbindungszeile
        if (!running) {
            connText.setText("Überwachung aus. Mit Start wird der Master auch bei dunklem Bildschirm überwacht.");
            connText.setTextColor(MUTED);
        } else if (online) {
            connText.setText("verbunden mit " + MonitorService.host + " · " + age());
            connText.setTextColor(OK);
        } else if (connLost) {
            connText.setText("Verbindung getrennt · letzte Daten " + age());
            connText.setTextColor(WARN);
        } else {
            String err = MonitorService.lastError;
            connText.setText("verbinde mit " + MonitorService.host + " …" + (err.isEmpty() ? "" : "\n" + err));
            connText.setTextColor(MUTED);
        }

        boolean alarmOn = running && d != null && d.optBoolean("alarm", false);
        alarmBox.setVisibility(alarmOn && online ? View.VISIBLE : View.GONE);
        if (alarmOn) alarmText.setText(MonitorService.alarmLines(d));
        muteBtn.setVisibility(connLost && !MonitorService.soundKind.isEmpty() ? View.VISIBLE : View.GONE);

        // Kacheln nur bei geändertem Stand neu aufbauen
        String key = (d == null ? "" : d.toString()) + online;
        if (key.equals(lastRendered)) return;
        lastRendered = key;
        slavesBox.removeAllViews();
        if (d == null || !running) return;

        View master = masterView(d, online);
        if (master != null) slavesBox.addView(master, matchWrap(dp(14)));

        JSONArray arr = d.optJSONArray("slaves");
        if (arr == null) return;
        for (int i = 0; i < arr.length(); i++) {
            JSONObject s = arr.optJSONObject(i);
            if (s != null) slavesBox.addView(slaveView(s, online), matchWrap(dp(14)));
        }
    }

    private String age() {
        long s = (SystemClock.elapsedRealtime() - MonitorService.lastOkMs) / 1000;
        return s < 60 ? "vor " + s + " s" : "vor " + (s / 60) + " min";
    }

    // Temperaturen des Masters, je zwei Kacheln pro Zeile. null, wenn der Master keine meldet.
    private View masterView(JSONObject d, boolean online) {
        JSONObject m = d.optJSONObject("master");
        JSONArray temps = m == null ? null : m.optJSONArray("temps");
        if (temps == null || temps.length() == 0) return null;

        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.addView(text("Master", 17, FG, true));
        LinearLayout r = null;
        for (int i = 0; i < temps.length(); i++) {
            JSONObject t = temps.optJSONObject(i);
            if (t == null) continue;
            if (r == null || r.getChildCount() == 2) {
                r = row();
                box.addView(r, matchWrap(dp(8)));
            }
            String name = t.optString("name", "");
            r.addView(tile(name.isEmpty() ? "Temperatur " + (i + 1) : name, temp(t, "value"), false, !online),
                    tileParams(r.getChildCount() == 0));
        }
        // Einzelne Kachel in der letzten Zeile nur halb breit
        if (r != null && r.getChildCount() == 1) r.addView(new View(this), tileParams(false));
        return box;
    }

    private View slaveView(JSONObject s, boolean online) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);

        boolean seen = s.optBoolean("seen");
        boolean sOnline = s.optBoolean("online");
        String status = !seen ? "nicht gesehen" : sOnline ? "online" : "offline";
        int statusColor = !seen ? MUTED : sOnline ? OK : WARN;

        LinearLayout head = new LinearLayout(this);
        head.setOrientation(LinearLayout.HORIZONTAL);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.addView(text(s.optString("name", "Slave " + s.optInt("number")), 17, FG, true),
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        head.addView(text(status, 14, statusColor, false));
        box.addView(head);

        // Daten veraltet: Slave offline oder keine Verbindung zum Master
        boolean stale = !online || !sOnline;

        String nameAir = s.optString("name_air", "");
        String nameWater = s.optString("name_water", "");
        String anchor = s.isNull("anchorswitch") ? "–" : s.optBoolean("anchorswitch") ? "geschlossen" : "offen";
        boolean tiltOpen = s.optBoolean("tilt_open");

        LinearLayout row1 = row();
        row1.addView(tile(nameAir.isEmpty() ? "Lufttemperatur" : nameAir, temp(s, "temp_air"), false, stale), tileParams(true));
        row1.addView(tile(nameWater.isEmpty() ? "Wassertemperatur" : nameWater, temp(s, "temp_water"), false, stale), tileParams(false));
        box.addView(row1, matchWrap(dp(8)));

        LinearLayout row2 = row();
        row2.addView(tile("Ankerschutz", anchor, false, stale), tileParams(true));
        row2.addView(tile("Neigungsereignisse", s.has("tilt_count") ? String.valueOf(s.optInt("tilt_count")) : "–",
                tiltOpen, stale), tileParams(false));
        box.addView(row2, matchWrap(dp(8)));

        // Neigungsschalter beim letzten Paket geneigt (dauerhaft geneigt = nur Status, kein neuer Alarm)
        String tiltSwitch = !seen ? "–" : s.optBoolean("tilt_low") ? "geneigt" : "frei";
        LinearLayout row3 = row();
        row3.addView(tile("Neigungsschalter", tiltSwitch, false, stale), tileParams(true));
        row3.addView(new View(this), tileParams(false));  // halb breit wie die übrigen Kacheln
        box.addView(row3, matchWrap(dp(8)));
        return box;
    }

    private static String temp(JSONObject s, String key) {
        if (s.isNull(key) || !s.has(key)) return "–";
        return String.format(Locale.ROOT, "%.1f °C", s.optDouble(key));
    }

    private View tile(String label, String value, boolean alarm, boolean stale) {
        LinearLayout t = new LinearLayout(this);
        t.setOrientation(LinearLayout.VERTICAL);
        t.setPadding(dp(12), dp(12), dp(12), dp(14));
        t.setBackground(rounded(CARD, alarm ? WARN : BORDER));
        t.setMinimumHeight(dp(96));
        TextView l = text(label, 13, MUTED, false);
        l.setMaxLines(2);
        t.addView(l);
        TextView v = text(value, 28, alarm ? WARN : (stale ? MUTED : FG), true);
        t.addView(v, matchWrap(dp(6)));
        return t;
    }

    // ---------- kleine Helfer ----------

    // " (1.7)" aus versionName in build.gradle, leer falls nicht lesbar
    private String versionSuffix() {
        try {
            String v = getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
            return v == null || v.isEmpty() ? "" : " (" + v + ")";
        } catch (PackageManager.NameNotFoundException e) {
            return "";
        }
    }
    private LinearLayout row() {
        LinearLayout r = new LinearLayout(this);
        r.setOrientation(LinearLayout.HORIZONTAL);
        return r;
    }

    private LinearLayout.LayoutParams tileParams(boolean left) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1);
        if (left) lp.rightMargin = dp(4);
        else lp.leftMargin = dp(4);
        return lp;
    }

    private LinearLayout.LayoutParams matchWrap(int top) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = top;
        return lp;
    }

    private TextView text(String s, float sp, int color, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    private Button button(String label, int color) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(false);
        b.setTextColor(color == Color.WHITE ? WARN : color);
        b.setBackground(rounded(color == Color.WHITE ? Color.WHITE : Color.TRANSPARENT, color));
        b.setPadding(dp(14), dp(8), dp(14), dp(8));
        return b;
    }

    private GradientDrawable rounded(int fill, int stroke) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(dp(10));
        g.setStroke(dp(1), stroke);
        return g;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
