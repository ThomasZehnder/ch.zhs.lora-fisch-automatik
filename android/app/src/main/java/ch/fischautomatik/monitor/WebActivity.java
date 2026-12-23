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
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.os.Bundle;
import android.os.Looper;
import android.os.SystemClock;
import android.webkit.JavascriptInterface;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import org.json.JSONObject;

import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Zeigt eine Seite des Master-Frontends (Karte, Positionen) in einer Web-Ansicht.
 * Die Web-Ansicht gibt die Ortung über HTTP nicht frei (kein sicherer Kontext), daher
 * liest die App die Position selbst vom Handy und reicht sie über das JavaScript-Objekt
 * "FischApp" an die Seite weiter (siehe data/master/geo.js). Über FischApp.close()
 * kehrt die Seite zur App-Hauptseite zurück; ihre Web-Navigation blendet sie in der App aus.
 *
 * Hängt das Handy am Access Point des Masters (WLAN ohne Internet), schickt Android die
 * Anfragen der Web-Ansicht trotzdem ins WLAN. Leaflet und die Kartenkacheln (alle über
 * HTTPS, der Master spricht nur HTTP) holt die App dann selbst über die mobilen Daten.
 */
public class WebActivity extends Activity {

    static final String EXTRA_PAGE = "page";   // z. B. "karte.html"

    private static final int REQ_LOCATION = 10;
    private static final long GPS_PREFERRED_MS = 10000;  // so lange gilt ein GPS-Fix als besser als Netz-Ortung

    private static final int NET_TIMEOUT_MS = 15000;

    private WebView web;
    private LocationManager lm;
    private ConnectivityManager cm;

    // Mobile Daten für Internet-Anfragen, solange das WLAN kein Internet hat
    private volatile Network cellular;
    private final ConnectivityManager.NetworkCallback cellCallback = new ConnectivityManager.NetworkCallback() {
        @Override
        public void onAvailable(Network n) { cellular = n; }

        @Override
        public void onLost(Network n) { if (n.equals(cellular)) cellular = null; }
    };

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

            // Läuft im Hintergrund-Thread der Web-Ansicht, darf also blockieren
            @Override
            public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
                return viaCellular(request);
            }
        });
        // Ohne WebChromeClient zeigt die Web-Ansicht keine Rückfragen (confirm) an
        web.setWebChromeClient(new WebChromeClient());
        setContentView(web);

        lm = getSystemService(LocationManager.class);
        cm = getSystemService(ConnectivityManager.class);
        try {
            cm.requestNetwork(new NetworkRequest.Builder()
                    .addTransportType(NetworkCapabilities.TRANSPORT_CELLULAR)
                    .addCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                    .build(), cellCallback);
        } catch (Exception ignored) {
            // ohne mobile Daten geht alles wie bisher über das Standardnetz
        }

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
        try {
            cm.unregisterNetworkCallback(cellCallback);
        } catch (Exception ignored) {
            // war nicht angemeldet
        }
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

    // ---------- Internet über mobile Daten ----------

    /**
     * HTTPS-GET über die mobilen Daten holen, wenn das Standardnetz kein Internet hat
     * (Access Point des Masters). null = Web-Ansicht lädt selbst wie bisher.
     */
    private WebResourceResponse viaCellular(WebResourceRequest req) {
        Network cell = cellular;
        if (cell == null || !"GET".equals(req.getMethod())) return null;
        if (!"https".equalsIgnoreCase(req.getUrl().getScheme())) return null;  // Master: nur HTTP
        NetworkCapabilities nc = cm.getNetworkCapabilities(cm.getActiveNetwork());
        if (nc != null && nc.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED)) return null;

        try {
            HttpURLConnection c = (HttpURLConnection) cell.openConnection(new URL(req.getUrl().toString()));
            c.setConnectTimeout(NET_TIMEOUT_MS);
            c.setReadTimeout(NET_TIMEOUT_MS);
            // Kopfzeilen der Web-Ansicht übernehmen (User-Agent, Referer: OSM verlangt sie).
            // Kompression handelt HttpURLConnection selbst aus und entpackt.
            for (Map.Entry<String, String> h : req.getRequestHeaders().entrySet()) {
                if (!"Accept-Encoding".equalsIgnoreCase(h.getKey())) c.setRequestProperty(h.getKey(), h.getValue());
            }
            int code = c.getResponseCode();
            if (code >= 300 && code < 400) {  // Umleitung, die HttpURLConnection nicht folgt
                c.disconnect();
                return null;
            }
            InputStream body = code >= 400 ? c.getErrorStream() : c.getInputStream();

            Map<String, String> headers = new HashMap<>();
            for (Map.Entry<String, List<String>> h : c.getHeaderFields().entrySet()) {
                String k = h.getKey();
                if (k == null || h.getValue().isEmpty()) continue;  // Statuszeile
                // Inhalt ist bereits entpackt, Länge stimmt nicht mehr
                if ("Content-Encoding".equalsIgnoreCase(k) || "Content-Length".equalsIgnoreCase(k)) continue;
                headers.put(k, h.getValue().get(0));
            }
            String type = c.getContentType();
            String mime = "application/octet-stream";
            String charset = null;
            if (type != null) {
                String[] parts = type.split(";");
                mime = parts[0].trim();
                for (String p : parts) {
                    p = p.trim();
                    if (p.toLowerCase().startsWith("charset=")) charset = p.substring(8);
                }
            }
            String reason = c.getResponseMessage();
            if (reason == null || reason.isEmpty()) reason = code >= 400 ? "Error" : "OK";
            return new WebResourceResponse(mime, charset, code, reason, headers, body);
        } catch (Exception e) {
            return null;
        }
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
