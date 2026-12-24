package io.github.xaiconcoder.planetport;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Il primo avvio: l'app non contiene il gioco e lo prende dal pacchetto preparato sul computer
 * (planetport/telefono/telefono.py). Poi, e a ogni avvio successivo, apre subito il gioco.
 */
public class ImportaActivity extends Activity {
    private static final int SCELTA = 1;
    private static final String FORMATO = "1";
    // i file del gioco stanno dove li cerca il motore; il codice nella memoria interna, l'unica da cui Android lo carica
    private static final String LIBRERIA = "gioco.so";
    private static final String PACCHETTO = "gioco.planetport";

    private static volatile boolean inCorso;
    private static volatile int megabyte;
    private static volatile String errore;

    private TextView testo;
    private ProgressBar barra;
    private Button scegli;

    @Override
    protected void onCreate(Bundle stato) {
        super.onCreate(stato);
        if (!inCorso && pronto()) {
            apriGioco();
            return;
        }
        final int margine = Math.round(24 * getResources().getDisplayMetrics().density);
        LinearLayout colonna = new LinearLayout(this);
        colonna.setOrientation(LinearLayout.VERTICAL);
        colonna.setGravity(Gravity.CENTER);
        colonna.setPadding(margine, margine, margine, margine);
        testo = new TextView(this);
        testo.setTextSize(18);
        testo.setTextColor(0xffffffff);
        testo.setGravity(Gravity.CENTER);
        barra = new ProgressBar(this);
        scegli = new Button(this);
        scegli.setText(R.string.scegli);
        scegli.setOnClickListener(v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, SCELTA);
        });
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        p.topMargin = margine;
        colonna.addView(testo);
        colonna.addView(barra, p);
        colonna.addView(scegli, p);
        setContentView(colonna);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        // un pacchetto copiato con il cavo in Android/data/<app>/files/ viene importato da solo, e poi tolto
        File copiato = new File(getExternalFilesDir(null), PACCHETTO);
        if (!inCorso && copiato.isFile()) importa(Uri.fromFile(copiato), copiato);
        aggiorna();
    }

    @Override
    protected void onActivityResult(int richiesta, int esito, Intent dati) {
        super.onActivityResult(richiesta, esito, dati);
        if (richiesta == SCELTA && esito == RESULT_OK && dati != null && dati.getData() != null && !inCorso) {
            importa(dati.getData(), null);
            aggiorna();
        }
    }

    private File cartellaGioco() {
        return new File(getExternalFilesDir(null), "game");
    }

    private boolean pronto() {
        // (chi compila l'app da sé può averci messo il codice: tools/build_android.sh)
        boolean codice = !getResources().getBoolean(R.bool.senza_gioco) || new File(getFilesDir(), LIBRERIA).isFile();
        return codice && new File(cartellaGioco(), "exheader.bin").isFile();
    }

    private void apriGioco() {
        startActivity(new Intent(this, PlanetPortActivity.class));
        finish();
    }

    /** Finché l'importazione è in corso, la finestra ne mostra lo stato (anche dopo una rotazione dello schermo). */
    private void aggiorna() {
        if (isFinishing() || isDestroyed()) return;
        barra.setVisibility(inCorso ? View.VISIBLE : View.GONE);
        scegli.setVisibility(inCorso ? View.GONE : View.VISIBLE);
        if (inCorso) {
            testo.setText(getString(R.string.importazione, megabyte));
            testo.postDelayed(this::aggiorna, 250);
        } else if (errore != null) {
            testo.setText(getString(R.string.errore, errore));
        } else if (pronto()) {
            apriGioco();
        } else {
            testo.setText(R.string.benvenuto);
        }
    }

    private void importa(Uri pacchetto, File daTogliere) {
        inCorso = true;
        megabyte = 0;
        errore = null;
        new Thread(() -> {
            try {
                estrai(pacchetto);
                if (daTogliere != null) daTogliere.delete();
            } catch (IOException | RuntimeException e) {
                errore = e.getMessage() != null ? e.getMessage() : e.toString();
            }
            inCorso = false;
        }, "importazione").start();
    }

    /** Il gioco di prima resta al suo posto finché quello nuovo non è completo. */
    private void estrai(Uri pacchetto) throws IOException {
        File nuova = new File(getExternalFilesDir(null), "game.nuovo");
        File libreria = new File(getFilesDir(), LIBRERIA + ".nuovo");
        cancella(nuova);
        libreria.delete();
        String codice = "lib/" + Build.SUPPORTED_ABIS[0] + "/" + LIBRERIA;
        boolean formato = false;
        try (InputStream origine = "file".equals(pacchetto.getScheme())
                ? new FileInputStream(pacchetto.getPath()) : getContentResolver().openInputStream(pacchetto);
             ZipInputStream zip = new ZipInputStream(new BufferedInputStream(origine, 1 << 20))) {
            String radice = nuova.getCanonicalPath() + File.separator;
            long[] scritti = {0};
            for (ZipEntry voce; (voce = zip.getNextEntry()) != null; ) {
                String nome = voce.getName();
                if (nome.equals("planetport-gioco.txt")) {
                    byte[] b = new byte[16];
                    int n = Math.max(zip.read(b), 0);
                    if (!new String(b, 0, n, "UTF-8").trim().equals(FORMATO))
                        throw new IOException(getString(R.string.altra_versione));
                    formato = true;
                    continue;
                }
                if (!formato) break;
                if (nome.equals(codice)) {
                    copia(zip, libreria, scritti);
                } else if (nome.startsWith("game/") && !voce.isDirectory()) {
                    File f = new File(nuova, nome.substring(5));
                    if (!f.getCanonicalPath().startsWith(radice)) throw new IOException(nome);
                    File cartella = f.getParentFile();
                    if (!cartella.isDirectory() && !cartella.mkdirs()) throw new IOException(cartella.getPath());
                    copia(zip, f, scritti);
                }
            }
        } catch (IOException | RuntimeException e) {
            cancella(nuova);
            libreria.delete();
            throw e;
        }
        boolean codiceTrovato = libreria.isFile();
        boolean datiTrovati = new File(nuova, "exheader.bin").isFile() && new File(nuova, "code.bin").isFile();
        if (!codiceTrovato || !datiTrovati) {
            cancella(nuova);
            libreria.delete();
            throw new IOException(getString(datiTrovati ? R.string.altro_telefono : R.string.non_valido));
        }
        libreria.setReadOnly();
        File codiceFinale = new File(getFilesDir(), LIBRERIA);
        codiceFinale.delete();
        cancella(cartellaGioco());
        if (!nuova.renameTo(cartellaGioco()) || !libreria.renameTo(codiceFinale))
            throw new IOException(getString(R.string.non_scritto));
    }

    private static void copia(InputStream da, File a, long[] scritti) throws IOException {
        byte[] b = new byte[1 << 18];
        try (OutputStream f = new FileOutputStream(a)) {
            for (int n; (n = da.read(b)) > 0; ) {
                f.write(b, 0, n);
                scritti[0] += n;
                megabyte = (int) (scritti[0] >> 20);
            }
        }
    }

    private static void cancella(File f) {
        File[] dentro = f.listFiles();
        if (dentro != null) for (File g : dentro) cancella(g);
        f.delete();
    }
}
