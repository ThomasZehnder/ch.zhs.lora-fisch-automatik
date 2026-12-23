package ch.fischautomatik.monitor;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.Bundle;
import android.os.Looper;
import android.os.SystemClock;
import android.webkit.JavascriptInterface;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import org.json.JSONObject;

/**
 * Zeigt eine Seite des Master-Frontends (Karte, Positionen) in einer Web-Ansicht.
 * Die Web-Ansicht gibt die Ortung über HTTP nicht frei (kein sicherer Kontext), daher
 * liest die App die Position selbst vom Handy und reicht sie über das JavaScript-Objekt
 * "FischApp" an die Seite weiter (siehe data/master/geo.js). Über FischApp.close()
 * kehrt die Seite zur App-Hauptseite zurück; ihre Web-Navigation blendet sie in der App aus.
 */
public class WebActivity extends Activity {

    static final String EXTRA_PAGE = "page";   // z. B. "karte.html"

    private static final int REQ_LOCATION = 10;
    private static final long GPS_PREFERRED_MS = 10000;  // so lange gilt ein GPS-Fix als besser als Netz-Ortung

    private WebView web;
    private LocationManager lm;

    // Letzte Position für die Seite (Zugriff aus dem JavaScript-Thread)
    private volatile String positionJson = "";
    private volatile String status = "Ortung startet …";
    private long lastGpsMs;  // elapsedRealtime des letzten GPS-Fixes

    // Alle Methoden ausgeschrieben: unter Android 8/9 sind sie im Interface noch abstrakt
    private final LocationListener listener = new LocationListener() {
        @Override
        public void onLocationChanged(Location loc) { onLocation(loc); }

        @Override
        public void onStatusChanged(String provider, int st, Bundle extras) { }

        @Override
        public void onProviderEnabled(String provider) { startLocation(); }

        @Override
        public void onProviderDisabled(String provider) { startLocation(); }
    };

    @SuppressLint("SetJavaScriptEnabled")
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().setStatusBarColor(0xFF14191F);
        getWindow().setNavigationBarColor(0xFF14191F);

        web = new WebView(this);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);  // localStorage (gewählte Grundkarte)
        web.addJavascriptInterface(new Bridge(), "FischApp");
        // Links des Frontends in der App öffnen, nicht im Browser
        web.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return false;
            }
        });
        // Ohne WebChromeClient zeigt die Web-Ansicht keine Rückfragen (confirm) an
        web.setWebChromeClient(new WebChromeClient());
        setContentView(web);

        lm = getSystemService(LocationManager.class);

        String host = MonitorService.normalizeHost(
                getSharedPreferences(MonitorService.PREFS, MODE_PRIVATE)
                        .getString(MonitorService.PREF_HOST, MonitorService.DEFAULT_HOST));
        String page = getIntent().getStringExtra(EXTRA_PAGE);
        if (savedInstanceState == null) web.loadUrl("http://" + host + "/" + (page == null ? "karte.html" : page));
        else web.restoreState(savedInstanceState);

        if (!hasPermission()) {
            requestPermissions(new String[]{
                    Manifest.permission.ACCESS_FINE_LOCATION,
                    Manifest.permission.ACCESS_COARSE_LOCATION}, REQ_LOCATION);
        }
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        web.saveState(out);
    }

    @Override
    protected void onResume() {
        super.onResume();
        web.onResume();
        startLocation();
    }

    @Override
    protected void onPause() {
        stopLocation();
        web.onPause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        web.destroy();
        super.onDestroy();
    }

    @SuppressWarnings("deprecation")
    @Override
    public void onBackPressed() {
        if (web.canGoBack()) web.goBack();
        else super.onBackPressed();
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        if (requestCode == REQ_LOCATION) startLocation();
    }

    // ---------- Ortung ----------
    private boolean hasPermission() {
        return checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED
                || checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) == PackageManager.PERMISSION_GRANTED;
    }

    @SuppressLint("MissingPermission")
    private void startLocation() {
        stopLocation();
        if (!hasPermission()) {
            status = "Standortberechtigung fehlt. In den Android-Einstellungen der App „Fischmonitor“ den Standort erlauben.";
            return;
        }
        boolean gps = lm.isProviderEnabled(LocationManager.GPS_PROVIDER);
        boolean net = lm.isProviderEnabled(LocationManager.NETWORK_PROVIDER);
        if (!gps && !net) {
            status = "Standort ist am Handy ausgeschaltet. Bitte in den Schnelleinstellungen einschalten.";
            return;
        }
        if (positionJson.isEmpty()) status = "Warte auf GPS-Signal …";
        try {
            if (gps) lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000, 0, listener, Looper.getMainLooper());
            // Netz-Ortung liefert schneller eine erste, ungenauere Position
            if (net) lm.requestLocationUpdates(LocationManager.NETWORK_PROVIDER, 1000, 0, listener, Looper.getMainLooper());
        } catch (Exception e) {
            status = "Ortung nicht möglich: " + e.getMessage();
        }
    }

    private void stopLocation() {
        if (lm != null) lm.removeUpdates(listener);
    }

    private void onLocation(Location loc) {
        long now = SystemClock.elapsedRealtime();
        boolean isGps = LocationManager.GPS_PROVIDER.equals(loc.getProvider());
        // Netz-Position nur verwenden, solange kein aktueller GPS-Fix vorliegt
        if (isGps) lastGpsMs = now;
        else if (lastGpsMs != 0 && now - lastGpsMs < GPS_PREFERRED_MS) return;
        try {
            JSONObject o = new JSONObject();
            o.put("lat", loc.getLatitude());
            o.put("lon", loc.getLongitude());
            o.put("acc", loc.hasAccuracy() ? loc.getAccuracy() : 9999);
            o.put("time", loc.getTime());
            o.put("source", isGps ? "gps" : "netz");
            positionJson = o.toString();
            status = "";
        } catch (Exception ignored) {
            // JSON mit Zahlen schlägt nicht fehl
        }
    }

    /** Für die Seite: window.FischApp.getPosition() / getStatus() */
    private class Bridge {
        /** Letzte Position als JSON {lat, lon, acc, time, source}, leer = noch keine */
        @JavascriptInterface
        public String getPosition() { return positionJson; }

        /** Hinweis zur Ortung (fehlende Berechtigung, GPS aus, …), leer = alles gut */
        @JavascriptInterface
        public String getStatus() { return status; }

        /** Zurück zur App-Hauptseite (Knopf "Zurück" der Seite) */
        @JavascriptInterface
        public void close() { runOnUiThread(WebActivity.this::finish); }
    }

    static Intent open(Context ctx, String page) {
        return new Intent(ctx, WebActivity.class).putExtra(EXTRA_PAGE, page);
    }
}
