package com.fcempire.nativecpp;

import android.app.Activity;
import android.os.Bundle;
import android.graphics.Color;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.LinearGradient;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.content.res.AssetManager;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

public class MainActivity extends Activity {
    static { System.loadLibrary("fcempire"); }

    private native String nativeInit(AssetManager assets);
    private native String nativeContinents();
    private native String nativeCountries(String continent);
    private native String nativeCompetitions(String country);
    private native String nativeClubs(String country);

    private FrameLayout root;
    private LinearLayout content;
    private final ArrayDeque<Runnable> backStack = new ArrayDeque<>();
    private String summary = "Chargement DAT...";
    private String selectedContinent = "";
    private String selectedCountry = "";
    private String selectedCompetition = "";
    private String selectedClub = "";
    private long presidentCash = 0L;
    private long academyBudget = 0L;
    private final Set<String> collapsedContinents = new LinkedHashSet<>();

    private final int bgTop = Color.rgb(45, 31, 86);
    private final int bgBottom = Color.rgb(6, 10, 22);
    private final int panel = Color.argb(210, 18, 23, 44);
    private final int panel2 = Color.argb(230, 42, 40, 76);
    private final int border = Color.argb(120, 104, 211, 224);
    private final int purple = Color.rgb(132, 69, 246);
    private final int purple2 = Color.rgb(151, 74, 255);
    private final int muted = Color.rgb(178, 177, 205);
    private final int white = Color.rgb(248, 248, 255);
    private final int blue = Color.rgb(88, 166, 255);

    @Override public void onCreate(Bundle b) {
        super.onCreate(b);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN, WindowManager.LayoutParams.FLAG_FULLSCREEN);
        summary = nativeInit(getAssets());
        showStart(false);
    }

    private int dp(float v) { return (int)(v * getResources().getDisplayMetrics().density + 0.5f); }

    private void base() {
        root = new FrameLayout(this);
        root.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{bgTop, bgBottom}));
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(22), dp(20), dp(22), dp(24));
        scroll.addView(content, new ScrollView.LayoutParams(-1, -2));
        root.addView(scroll, new FrameLayout.LayoutParams(-1, -1));
        setContentView(root);
    }

    private GradientDrawable rounded(int color, float radiusDp, int strokeColor, int strokeDp) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(color);
        g.setCornerRadius(dp(radiusDp));
        if (strokeDp > 0) g.setStroke(dp(strokeDp), strokeColor);
        return g;
    }

    private GradientDrawable gradientButton() {
        GradientDrawable g = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[]{Color.rgb(217, 25, 190), purple2});
        g.setCornerRadius(dp(12));
        return g;
    }

    private TextView text(String s, int sp, int color, int style) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        t.setTypeface(Typeface.DEFAULT, style);
        t.setIncludeFontPadding(true);
        return t;
    }

    private Button button(String s, boolean primary) {
        Button b = new Button(this);
        b.setText(s);
        b.setAllCaps(false);
        b.setTextColor(white);
        b.setTextSize(16);
        b.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        b.setGravity(Gravity.CENTER);
        b.setPadding(dp(12), 0, dp(12), 0);
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        b.setBackground(primary ? gradientButton() : rounded(panel2, 10, Color.argb(55,255,255,255), 1));
        if (android.os.Build.VERSION.SDK_INT >= 21) b.setElevation(dp(primary ? 6 : 2));
        return b;
    }

    private LinearLayout row() {
        LinearLayout r = new LinearLayout(this);
        r.setOrientation(LinearLayout.HORIZONTAL);
        r.setGravity(Gravity.CENTER_VERTICAL);
        return r;
    }

    private void add(View v, int w, int h, int mt) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(w, h);
        lp.topMargin = dp(mt);
        content.addView(v, lp);
    }

    private void addFull(View v, int h, int mt) { add(v, -1, h > 0 ? dp(h) : -2, mt); }

    private void header(String title, String sub, int step, boolean showBack) {
        LinearLayout top = row();
        TextView titleView = text(title, 28, white, Typeface.BOLD);
        LinearLayout titles = new LinearLayout(this);
        titles.setOrientation(LinearLayout.VERTICAL);
        titles.addView(titleView);
        if (sub != null && !sub.isEmpty()) titles.addView(text(sub, 15, muted, Typeface.NORMAL));
        top.addView(titles, new LinearLayout.LayoutParams(0, -2, 1));
        TextView st = text("ÉTAPE " + step + " SUR 4", 14, white, Typeface.BOLD);
        st.setLetterSpacing(0.14f);
        top.addView(st);
        addFull(top, 0, 4);

        View progress = new View(this);
        GradientDrawable p = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[]{purple, Color.argb(90,255,255,255)});
        p.setCornerRadius(dp(10));
        progress.setBackground(p);
        LinearLayout.LayoutParams plp = new LinearLayout.LayoutParams(-1, dp(8));
        plp.topMargin = dp(12);
        plp.leftMargin = dp(0);
        plp.rightMargin = dp(step < 4 ? dp((4-step) * 70) : 0);
        content.addView(progress, plp);

        LinearLayout nav = row();
        if (showBack) {
            Button prev = button("‹ Précédent", false);
            prev.setOnClickListener(v -> goBack());
            nav.addView(prev, new LinearLayout.LayoutParams(0, dp(52), 1));
        }
        Button menu = button("⌂ Menu départ", false);
        menu.setOnClickListener(v -> showStart(true));
        LinearLayout.LayoutParams mlp = new LinearLayout.LayoutParams(0, dp(52), 1);
        mlp.leftMargin = showBack ? dp(12) : 0;
        nav.addView(menu, mlp);
        addFull(nav, 0, 18);
    }

    private void card(String title, String body) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(18), dp(16), dp(18), dp(16));
        box.setBackground(rounded(panel, 14, border, 1));
        box.addView(text(title, 18, white, Typeface.BOLD));
        TextView b = text(body, 15, muted, Typeface.NORMAL);
        b.setLineSpacing(dp(3), 1.0f);
        box.addView(b);
        addFull(box, 0, 18);
    }

    private void push(Runnable current) { backStack.push(current); }

    private void goBack() {
        if (!backStack.isEmpty()) backStack.pop().run();
        else showStart(false);
    }

    private List<String> lines(String s) {
        List<String> out = new ArrayList<>();
        if (s == null) return out;
        for (String x : s.split("\\n")) {
            x = x.trim();
            if (!x.isEmpty()) out.add(x);
        }
        return out;
    }

    private void showStart(boolean clear) {
        if (clear) backStack.clear();
        base();
        TextView h = text("FC Empire", 32, white, Typeface.BOLD);
        addFull(h, 0, 2);
        TextView sub = text("Version native C++ avec l’habillage violet d’avant. Parce qu’un écran noir en police grille-pain, non.", 15, muted, Typeface.NORMAL);
        addFull(sub, 0, 6);
        card("Base DAT chargée", summary + "\nChemin : continent → pays → championnat → club");
        Button n = button("Nouvelle partie", true);
        n.setOnClickListener(v -> { push(() -> showStart(false)); showOwner(); });
        addFull(n, 60, 20);
        Button c = button("Choisir pays et club", false);
        c.setOnClickListener(v -> { push(() -> showStart(false)); showEnvironment(); });
        addFull(c, 60, 12);
        Button m = button("Simulation match démo", false);
        m.setOnClickListener(v -> { push(() -> showStart(false)); showMatchDemo(); });
        addFull(m, 60, 12);
    }

    private void showOwner() {
        base();
        header("Propriétaire du club", "Choisissez le départ financier du club", 4, true);
        card("Injection dès le début", "L’argent va dans les finances globales : stade, formation, staff, médical, scouting, marketing. Le mercato reste limité par le fair-play financier.");
        LinearLayout chips = new LinearLayout(this);
        chips.setOrientation(LinearLayout.VERTICAL);
        long[] amounts = {0L, 50_000_000L, 100_000_000L, 250_000_000L, 500_000_000L, 1_000_000_000L, 2_000_000_000L};
        String[] labels = {"Normal", "50 M€", "100 M€", "250 M€", "500 M€", "1 Md€", "2 Md€"};
        for (int i = 0; i < labels.length; i++) {
            final long val = amounts[i];
            Button b = button(labels[i], i == labels.length - 1);
            b.setOnClickListener(v -> { presidentCash = val == 0 ? 50_000_000L : val; push(() -> showOwner()); showEnvironment(); });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, dp(54));
            lp.topMargin = dp(10);
            chips.addView(b, lp);
        }
        addFull(chips, 0, 8);
    }

    private String frContinent(String c) {
        if (c.equals("Africa")) return "Afrique";
        if (c.equals("Asia")) return "Asie";
        if (c.equals("Europe")) return "Europe";
        if (c.equals("North America")) return "Amérique du Nord";
        if (c.equals("South America")) return "Amérique du Sud";
        if (c.equals("Oceania")) return "Océanie";
        if (c.equals("World")) return "Monde";
        return "Non classé";
    }

    private void sectionTitle(String emoji, String title, String continent) {
        LinearLayout sec = row();
        TextView t = text(emoji + "  " + title.toUpperCase(), 15, Color.rgb(180, 144, 255), Typeface.BOLD);
        t.setLetterSpacing(0.18f);
        sec.addView(t, new LinearLayout.LayoutParams(0, -2, 1));
        Button hide = button(collapsedContinents.contains(continent) ? "Afficher" : "Cacher", false);
        hide.setTextSize(13);
        hide.setOnClickListener(v -> {
            if (collapsedContinents.contains(continent)) collapsedContinents.remove(continent); else collapsedContinents.add(continent);
            showEnvironmentNoPush();
        });
        sec.addView(hide, new LinearLayout.LayoutParams(dp(108), dp(46)));
        addFull(sec, 0, 22);
    }

    private void showEnvironment() { showEnvironmentNoPush(); }

    private void showEnvironmentNoPush() {
        base();
        header("Environnement du jeu", "Choisissez un pays, puis son championnat", 2, true);
        card("Choix par pays", "Tu choisis d’abord le continent, ensuite le pays, ensuite le championnat, ensuite le club. La liste est alphabétique, parce que même une base de données mérite un minimum d’éducation.");
        List<String> conts = lines(nativeContinents());
        for (String cont : conts) {
            List<String> countries = lines(nativeCountries(cont));
            if (countries.isEmpty()) continue;
            sectionTitle("🌍", frContinent(cont), cont);
            if (!collapsedContinents.contains(cont)) {
                Collections.sort(countries);
                for (String country : countries) addCountryCard(cont, country);
            }
        }
    }

    private void addCountryCard(String cont, String country) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(18), dp(14), dp(18), dp(14));
        box.setBackground(rounded(Color.argb(185, 18, 22, 42), 12, Color.argb(45,255,255,255), 1));
        box.setClickable(true);
        box.setOnClickListener(v -> {
            selectedContinent = cont;
            selectedCountry = country;
            push(() -> showEnvironmentNoPush());
            showCompetitions();
        });
        box.addView(text(country, 20, white, Typeface.BOLD));
        int comps = lines(nativeCompetitions(country)).size();
        int clubs = lines(nativeClubs(country)).size();
        box.addView(text(comps + " championnat(s) · " + clubs + " clubs", 15, muted, Typeface.NORMAL));
        addFull(box, 0, 10);
    }

    private void showCompetitions() {
        base();
        header(selectedCountry, "Choisissez le championnat", 3, true);
        List<String> comps = lines(nativeCompetitions(selectedCountry));
        if (comps.isEmpty()) comps = Arrays.asList("Championnat DAT à relier");
        for (String comp : comps) {
            LinearLayout box = new LinearLayout(this);
            box.setOrientation(LinearLayout.VERTICAL);
            box.setPadding(dp(18), dp(14), dp(18), dp(14));
            box.setBackground(rounded(panel, 12, Color.argb(55,255,255,255), 1));
            box.setClickable(true);
            box.setOnClickListener(v -> { selectedCompetition = comp; push(() -> showCompetitions()); showClubs(); });
            box.addView(text(comp, 20, white, Typeface.BOLD));
            box.addView(text(selectedCountry + " · Division / compétition", 15, muted, Typeface.NORMAL));
            addFull(box, 0, 10);
        }
    }

    private void showClubs() {
        base();
        header(selectedCompetition, "Choisissez le club", 4, true);
        List<String> clubs = lines(nativeClubs(selectedCountry));
        if (clubs.isEmpty()) clubs = Arrays.asList("Club DAT à relier");
        Collections.sort(clubs);
        for (String club : clubs) {
            LinearLayout box = new LinearLayout(this);
            box.setOrientation(LinearLayout.VERTICAL);
            box.setPadding(dp(18), dp(14), dp(18), dp(14));
            box.setBackground(rounded(panel, 12, Color.argb(55,255,255,255), 1));
            box.setClickable(true);
            box.setOnClickListener(v -> { selectedClub = club; push(() -> showClubs()); showDashboard(); });
            box.addView(text(club, 20, white, Typeface.BOLD));
            box.addView(text(selectedCountry + " · " + selectedCompetition, 15, muted, Typeface.NORMAL));
            addFull(box, 0, 10);
        }
    }

    private void showDashboard() {
        base();
        header("Club", selectedClub + " · Président : " + money(presidentCash), 4, true);
        card("Tableau de bord", "Club : " + selectedClub + "\nPays : " + selectedCountry + "\nChampionnat : " + selectedCompetition);
        Button a = button("Centre de formation", true);
        a.setOnClickListener(v -> { push(() -> showDashboard()); showAcademy(); });
        addFull(a, 60, 18);
        Button s = button("Scouting", false);
        s.setOnClickListener(v -> { push(() -> showDashboard()); showScouting(); });
        addFull(s, 60, 12);
        Button d = button("Centre de développement", false);
        d.setOnClickListener(v -> { push(() -> showDashboard()); showDevelopment(); });
        addFull(d, 60, 12);
        Button m = button("Match 2D", false);
        m.setOnClickListener(v -> { push(() -> showDashboard()); showMatchDemo(); });
        addFull(m, 60, 12);
    }

    private void showAcademy() {
        base();
        header("Centre de formation", "Sections séparées", 4, true);
        Button f = button("Finance du centre", true);
        f.setOnClickListener(v -> { push(() -> showAcademy()); showAcademyFinance(); });
        addFull(f, 60, 18);
        Button s = button("Rapports scouting", false);
        s.setOnClickListener(v -> { push(() -> showAcademy()); showScouting(); });
        addFull(s, 60, 12);
        Button d = button("Centre de développement", false);
        d.setOnClickListener(v -> { push(() -> showAcademy()); showDevelopment(); });
        addFull(d, 60, 12);
    }

    private void showAcademyFinance() {
        base();
        header("Finance du centre", "Budget : " + money(academyBudget), 4, true);
        long[] vals = {10_000_000L, 25_000_000L, 50_000_000L, 100_000_000L, 250_000_000L};
        for (long val : vals) {
            Button b = button("Investir " + money(val), true);
            b.setOnClickListener(v -> {
                if (presidentCash >= val) { presidentCash -= val; academyBudget += val; }
                showAcademyFinance();
            });
            addFull(b, 58, 12);
        }
    }

    private void showScouting() {
        base();
        header("Scouting", "Rapports des scouts", 4, true);
        card("Rapport scout", "Afrique : talents disponibles à vérifier dans les fichiers DAT.\nEurope : volume élevé.\nAmérique du Sud : potentiel technique important.\nLa vraie liaison club → joueur reste le prochain gros bloc C++.");
    }

    private void showDevelopment() {
        base();
        header("Centre de développement", "Jeunes signés", 4, true);
        String[] fake = {"Zacharie N. · BU · 16 ans · POT 86", "A. Hakizimana · MC · 15 ans · POT 79", "M. Ndikumana · DC · 17 ans · POT 82", "L. Niyonkuru · AIG · 14 ans · POT 77"};
        for (String y : fake) {
            Button b = button(y + "   signer", false);
            addFull(b, 58, 10);
        }
    }

    private void showMatchDemo() {
        base();
        header("Simulation match", "Terrain 2D natif", 4, true);
        MatchView view = new MatchView(this);
        addFull(view, 360, 18);
        card("Démo moteur", "Le rendu garde maintenant le style violet du jeu. Le moteur match C++ complet viendra après la liaison propre des clubs et joueurs.");
    }

    private String money(long v) {
        if (v >= 1_000_000_000L) return (v / 1_000_000_000L) + " Md€";
        if (v >= 1_000_000L) return (v / 1_000_000L) + " M€";
        return v + " €";
    }

    public class MatchView extends View {
        private Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private float t = 0f;
        public MatchView(Activity a) { super(a); setBackground(rounded(Color.rgb(19, 71, 42), 16, Color.argb(140,255,255,255), 2)); }
        @Override protected void onDraw(Canvas c) {
            super.onDraw(c);
            t += 0.035f;
            int w = getWidth(), h = getHeight();
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(2)); p.setColor(Color.argb(210,255,255,255));
            c.drawRect(dp(18), dp(18), w-dp(18), h-dp(18), p);
            c.drawLine(w/2f, dp(18), w/2f, h-dp(18), p);
            c.drawCircle(w/2f, h/2f, dp(46), p);
            p.setStyle(Paint.Style.FILL);
            for (int i=0;i<22;i++) {
                boolean home = i < 11;
                p.setColor(home ? blue : Color.rgb(255, 77, 113));
                float x = (home ? w*0.32f : w*0.68f) + (float)Math.sin(t+i) * dp(36);
                float y = dp(42) + (i%11) * ((h-dp(84))/10f) + (float)Math.cos(t+i*0.4f) * dp(10);
                c.drawCircle(x, y, dp(7), p);
            }
            p.setColor(Color.WHITE);
            c.drawCircle(w/2f + (float)Math.sin(t*1.7f)*dp(95), h/2f + (float)Math.cos(t*1.2f)*dp(70), dp(5), p);
            postInvalidateDelayed(16);
        }
    }
}
