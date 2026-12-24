package de.bockborne.app;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.WindowInsets;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

// Zeigt die Web-App als eigene Android-App. Neuerungen der Web-App kommen dadurch von selbst an,
// eine neue APK ist nur noetig, wenn sich hier etwas aendert.
public class Hauptfenster extends Activity {
  private static final Uri START = Uri.parse("https://o0kami0o.github.io/zockenlampe/");
  private static final int DATEI = 1;
  private WebView web;
  private ValueCallback<Uri[]> dateiWahl;

  @Override protected void onCreate(Bundle stand) {
    super.onCreate(stand);
    web = new WebView(this);
    web.setBackgroundColor(getColor(R.color.nacht));
    WebSettings e = web.getSettings();
    e.setJavaScriptEnabled(true);
    e.setDomStorageEnabled(true);
    e.setMediaPlaybackRequiresUserGesture(false);  // Ton bei neuen Nachrichten
    e.setAllowFileAccess(false);
    e.setAllowContentAccess(true);  // ausgewaehlte Bilder und Videos lesen
    web.setWebViewClient(new WebViewClient() {
      @Override public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest r) {
        Uri u = r.getUrl();
        if ("https".equals(u.getScheme()) && START.getHost().equals(u.getHost())) return false;
        // fremde Seiten im Browser oeffnen, nie in der App
        if ("https".equals(u.getScheme())) {
          try { startActivity(new Intent(Intent.ACTION_VIEW, u)); } catch (ActivityNotFoundException x) { /* kein Browser da */ }
        }
        return true;
      }
    });
    web.setWebChromeClient(new WebChromeClient() {  // auch noetig fuer Rueckfragen wie "WLAN vergessen?"
      @Override public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> rueck, FileChooserParams p) {
        if (dateiWahl != null) dateiWahl.onReceiveValue(null);
        dateiWahl = rueck;
        try {
          startActivityForResult(p.createIntent(), DATEI);
        } catch (ActivityNotFoundException x) {
          dateiWahl = null;
          return false;
        }
        return true;
      }
    });
    // Ab Android 15 zeichnen Apps unter Status- und Navigationsleiste: Platz dafuer lassen, auch fuer die Tastatur
    if (Build.VERSION.SDK_INT >= 35) {
      web.setOnApplyWindowInsetsListener((v, w) -> {
        Insets i = w.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
        ((android.view.View) v.getParent()).setPadding(i.left, i.top, i.right, i.bottom);
        return WindowInsets.CONSUMED;
      });
    }
    setContentView(web);
    if (Build.VERSION.SDK_INT >= 33) {
      getOnBackInvokedDispatcher().registerOnBackInvokedCallback(0, this::zurueck);
    }
    if (stand == null || web.restoreState(stand) == null) web.loadUrl(START.toString());
  }

  private void zurueck() {
    if (web.canGoBack()) web.goBack(); else moveTaskToBack(true);
  }
  @SuppressWarnings("deprecation")
  @Override public void onBackPressed() { zurueck(); }

  @Override protected void onSaveInstanceState(Bundle b) { super.onSaveInstanceState(b); web.saveState(b); }
  @Override protected void onDestroy() { web.destroy(); super.onDestroy(); }

  @Override protected void onActivityResult(int nr, int ergebnis, Intent daten) {
    super.onActivityResult(nr, ergebnis, daten);
    if (nr != DATEI || dateiWahl == null) return;
    dateiWahl.onReceiveValue(WebChromeClient.FileChooserParams.parseResult(ergebnis, daten));
    dateiWahl = null;
  }
}
