#include <android_native_app_glue.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#define LOGI(...) ((void)__android_log_print(ANDROID_LOG_INFO, "FCEmpireCPP", __VA_ARGS__))
#define LOGE(...) ((void)__android_log_print(ANDROID_LOG_ERROR, "FCEmpireCPP", __VA_ARGS__))

struct Rect { float x, y, w, h; };
static bool inside(const Rect& r, float x, float y) { return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h; }
static std::string upper(std::string s) { for (auto& c: s) c = (char)std::toupper((unsigned char)c); return s; }
static std::string lower(std::string s) { for (auto& c: s) c = (char)std::tolower((unsigned char)c); return s; }
static bool containsLower(const std::string& hay, const std::string& needle) { return lower(hay).find(lower(needle)) != std::string::npos; }
static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b-1])) b--;
    return s.substr(a, b-a);
}
static std::string money(long long v) {
    std::ostringstream oss;
    if (v >= 1000000000LL) oss << (v / 1000000000LL) << " Md";
    else if (v >= 1000000LL) oss << (v / 1000000LL) << " M";
    else oss << v;
    return oss.str();
}

struct Vertex { float x, y, r, g, b, a; };
struct Color { float r, g, b, a; };

static const Color BG{0.045f,0.055f,0.07f,1};
static const Color PANEL{0.08f,0.105f,0.13f,1};
static const Color PANEL2{0.11f,0.145f,0.18f,1};
static const Color LINE{0.17f,0.25f,0.31f,1};
static const Color TEXT{0.86f,0.92f,0.93f,1};
static const Color MUTED{0.55f,0.66f,0.70f,1};
static const Color ACCENT{0.10f,0.59f,0.80f,1};
static const Color GOOD{0.17f,0.73f,0.36f,1};
static const Color WARN{0.92f,0.62f,0.20f,1};
static const Color BAD{0.84f,0.22f,0.22f,1};
static const Color PITCH{0.05f,0.33f,0.16f,1};

static std::vector<unsigned char> readAsset(AAssetManager* mgr, const std::string& path) {
    std::vector<unsigned char> out;
    if (!mgr) return out;
    AAsset* asset = AAssetManager_open(mgr, path.c_str(), AASSET_MODE_BUFFER);
    if (!asset) return out;
    off_t len = AAsset_getLength(asset);
    out.resize((size_t)len);
    int64_t rd = AAsset_read(asset, out.data(), (size_t)len);
    (void)rd;
    AAsset_close(asset);
    return out;
}

static bool looksUseful(const std::string& s) {
    if (s.size() < 2 || s.size() > 80) return false;
    int letters = 0, bad = 0;
    for (char c: s) {
        unsigned char uc = (unsigned char)c;
        if (std::isalpha(uc)) letters++;
        if (!(std::isalnum(uc) || c==' ' || c=='-' || c=='\'' || c=='.' || c=='&' || c=='/' || c=='(' || c==')')) bad++;
    }
    if (letters == 0) return false;
    if (bad > (int)s.size()/3) return false;
    return true;
}

static std::vector<std::string> extractStrings(AAssetManager* mgr, const std::string& path, int minLen=2) {
    auto bytes = readAsset(mgr, path);
    std::vector<std::string> result;
    std::string cur;
    auto flush = [&]() {
        std::string t = trim(cur);
        if ((int)t.size() >= minLen && looksUseful(t)) result.push_back(t);
        cur.clear();
    };
    for (unsigned char b: bytes) {
        if ((b >= 32 && b <= 126) || b == 9) cur.push_back((char)b);
        else flush();
    }
    flush();
    return result;
}

static bool isCode3(const std::string& s) {
    if (s.size() != 3) return false;
    return std::isupper((unsigned char)s[0]) && std::isupper((unsigned char)s[1]) && std::isupper((unsigned char)s[2]);
}

struct Nation { std::string name, adjective, code, continent; };
struct Competition { std::string name, country; };
struct Youth { std::string name, pos, nation; int age=15, potential=70; bool signedPlayer=false; };
struct ScoutReport { std::string country, summary; int grade=0; };
struct Button { Rect r; std::string label, action, payload; Color color; };
struct Snapshot { int screen; std::string continent, country, competition, club; };

class Renderer {
public:
    int width = 1, height = 1;
    GLuint program = 0, vbo = 0;
    GLint aPos = -1, aColor = -1, uScreen = -1;
    std::vector<Vertex> verts;

    bool init() {
        const char* vs =
            "attribute vec2 a_pos;\n"
            "attribute vec4 a_color;\n"
            "uniform vec2 u_screen;\n"
            "varying vec4 v_color;\n"
            "void main(){ vec2 p = a_pos / u_screen * 2.0 - 1.0; gl_Position = vec4(p.x, -p.y, 0.0, 1.0); v_color = a_color; }";
        const char* fs =
            "precision mediump float;\n"
            "varying vec4 v_color;\n"
            "void main(){ gl_FragColor = v_color; }";
        GLuint v = compile(GL_VERTEX_SHADER, vs);
        GLuint f = compile(GL_FRAGMENT_SHADER, fs);
        program = glCreateProgram();
        glAttachShader(program, v); glAttachShader(program, f); glLinkProgram(program);
        GLint ok = 0; glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) { LOGE("shader link failed"); return false; }
        glDeleteShader(v); glDeleteShader(f);
        aPos = glGetAttribLocation(program, "a_pos");
        aColor = glGetAttribLocation(program, "a_color");
        uScreen = glGetUniformLocation(program, "u_screen");
        glGenBuffers(1, &vbo);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        return true;
    }
    void begin(int w, int h) {
        width = std::max(1,w); height = std::max(1,h);
        glViewport(0,0,width,height);
        glClearColor(BG.r,BG.g,BG.b,BG.a);
        glClear(GL_COLOR_BUFFER_BIT);
        verts.clear();
    }
    void rect(float x,float y,float w,float h, Color c) {
        float x2=x+w,y2=y+h;
        push(x,y,c); push(x2,y,c); push(x2,y2,c);
        push(x,y,c); push(x2,y2,c); push(x,y2,c);
    }
    void outline(float x,float y,float w,float h, Color c, float t=2.0f) {
        rect(x,y,w,t,c); rect(x,y+h-t,w,t,c); rect(x,y,t,h,c); rect(x+w-t,y,t,h,c);
    }
    void text(float x, float y, const std::string& s, float scale, Color c) {
        float ox = x;
        for (char raw: s) {
            if (raw == '\n') { y += 8 * scale; x = ox; continue; }
            char ch = (char)std::toupper((unsigned char)raw);
            const unsigned char* g = glyph(ch);
            if (g) {
                for (int row=0; row<7; row++) {
                    for (int col=0; col<5; col++) {
                        if (g[row] & (1 << (4-col))) rect(x + col*scale, y + row*scale, scale, scale, c);
                    }
                }
            }
            x += 6 * scale;
        }
    }
    void flush() {
        if (verts.empty()) return;
        glUseProgram(program);
        glUniform2f(uScreen, (float)width, (float)height);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, verts.size()*sizeof(Vertex), verts.data(), GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(aPos);
        glEnableVertexAttribArray(aColor);
        glVertexAttribPointer(aPos, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
        glVertexAttribPointer(aColor, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(sizeof(float)*2));
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts.size());
    }
private:
    GLuint compile(GLenum type, const char* src) {
        GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
        GLint ok=0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512]; glGetShaderInfoLog(s,512,nullptr,log); LOGE("shader compile: %s", log); }
        return s;
    }
    void push(float x,float y, Color c) { verts.push_back({x,y,c.r,c.g,c.b,c.a}); }
    const unsigned char* glyph(char c) {
        static const unsigned char A[7]={14,17,17,31,17,17,17}; static const unsigned char B[7]={30,17,17,30,17,17,30};
        static const unsigned char C[7]={14,17,16,16,16,17,14}; static const unsigned char D[7]={30,17,17,17,17,17,30};
        static const unsigned char E[7]={31,16,16,30,16,16,31}; static const unsigned char F[7]={31,16,16,30,16,16,16};
        static const unsigned char G[7]={14,17,16,23,17,17,15}; static const unsigned char H[7]={17,17,17,31,17,17,17};
        static const unsigned char I[7]={14,4,4,4,4,4,14}; static const unsigned char J[7]={7,2,2,2,18,18,12};
        static const unsigned char K[7]={17,18,20,24,20,18,17}; static const unsigned char L[7]={16,16,16,16,16,16,31};
        static const unsigned char M[7]={17,27,21,21,17,17,17}; static const unsigned char N[7]={17,25,21,19,17,17,17};
        static const unsigned char O[7]={14,17,17,17,17,17,14}; static const unsigned char P[7]={30,17,17,30,16,16,16};
        static const unsigned char Q[7]={14,17,17,17,21,18,13}; static const unsigned char R[7]={30,17,17,30,20,18,17};
        static const unsigned char S[7]={15,16,16,14,1,1,30}; static const unsigned char T[7]={31,4,4,4,4,4,4};
        static const unsigned char U[7]={17,17,17,17,17,17,14}; static const unsigned char V[7]={17,17,17,17,17,10,4};
        static const unsigned char W[7]={17,17,17,21,21,21,10}; static const unsigned char X[7]={17,17,10,4,10,17,17};
        static const unsigned char Y[7]={17,17,10,4,4,4,4}; static const unsigned char Z[7]={31,1,2,4,8,16,31};
        static const unsigned char n0[7]={14,17,19,21,25,17,14}; static const unsigned char n1[7]={4,12,4,4,4,4,14};
        static const unsigned char n2[7]={14,17,1,2,4,8,31}; static const unsigned char n3[7]={30,1,1,14,1,1,30};
        static const unsigned char n4[7]={2,6,10,18,31,2,2}; static const unsigned char n5[7]={31,16,16,30,1,1,30};
        static const unsigned char n6[7]={14,16,16,30,17,17,14}; static const unsigned char n7[7]={31,1,2,4,8,8,8};
        static const unsigned char n8[7]={14,17,17,14,17,17,14}; static const unsigned char n9[7]={14,17,17,15,1,1,14};
        static const unsigned char sp[7]={0,0,0,0,0,0,0}; static const unsigned char dash[7]={0,0,0,31,0,0,0};
        static const unsigned char dot[7]={0,0,0,0,0,12,12}; static const unsigned char colon[7]={0,12,12,0,12,12,0};
        static const unsigned char slash[7]={1,2,2,4,8,8,16}; static const unsigned char apos[7]={4,4,8,0,0,0,0};
        static const unsigned char amp[7]={12,18,20,8,21,18,13}; static const unsigned char lp[7]={2,4,8,8,8,4,2}; static const unsigned char rp[7]={8,4,2,2,2,4,8};
        switch(c){
            case 'A':return A; case 'B':return B; case 'C':return C; case 'D':return D; case 'E':return E; case 'F':return F; case 'G':return G; case 'H':return H; case 'I':return I; case 'J':return J; case 'K':return K; case 'L':return L; case 'M':return M; case 'N':return N; case 'O':return O; case 'P':return P; case 'Q':return Q; case 'R':return R; case 'S':return S; case 'T':return T; case 'U':return U; case 'V':return V; case 'W':return W; case 'X':return X; case 'Y':return Y; case 'Z':return Z;
            case '0':return n0; case '1':return n1; case '2':return n2; case '3':return n3; case '4':return n4; case '5':return n5; case '6':return n6; case '7':return n7; case '8':return n8; case '9':return n9;
            case ' ':return sp; case '-':return dash; case '.':return dot; case ':':return colon; case '/':return slash; case '\'':return apos; case '&':return amp; case '(':return lp; case ')':return rp; default:return sp;
        }
    }
};

enum Screen { START=0, OWNER=1, CONTINENTS=2, COUNTRIES=3, COMPETITIONS=4, CLUBS=5, DASHBOARD=6, ACADEMY=7, ACADEMY_FIN=8, SCOUTING=9, DEVELOPMENT=10, MATCH=11 };

class DataStore {
public:
    std::vector<Nation> nations;
    std::vector<std::string> continents;
    std::map<std::string, std::vector<std::string>> countriesByContinent;
    std::map<std::string, std::vector<std::string>> competitionsByCountry;
    std::map<std::string, std::vector<std::string>> clubsByCountry;
    std::vector<std::string> firstNames, secondNames;
    int rawPlayersBytes = 0, rawPeopleBytes = 0;

    void load(AAssetManager* mgr) {
        continents = {"Africa", "Asia", "Europe", "North America", "South America", "Oceania", "World", "Unclassified"};
        loadNations(mgr);
        loadCompetitions(mgr);
        loadClubs(mgr);
        firstNames = uniqueClean(extractStrings(mgr, "db/first_names.dat", 2), 2000);
        secondNames = uniqueClean(extractStrings(mgr, "db/second_names.dat", 2), 2000);
        rawPlayersBytes = (int)readAsset(mgr, "db/players.dat").size();
        rawPeopleBytes = (int)readAsset(mgr, "db/people.dat").size();
        LOGI("loaded nations=%d comps-countries=%d clubs-countries=%d", (int)nations.size(), (int)competitionsByCountry.size(), (int)clubsByCountry.size());
    }

    std::vector<std::string> countries(const std::string& continent) const {
        auto it = countriesByContinent.find(continent);
        if (it == countriesByContinent.end()) return {};
        return it->second;
    }
    std::vector<std::string> competitions(const std::string& country) const {
        auto it = competitionsByCountry.find(country);
        if (it == competitionsByCountry.end() || it->second.empty()) return {"Ligues locales DAT - index relationnel a finir"};
        return it->second;
    }
    std::vector<std::string> clubs(const std::string& country) const {
        auto it = clubsByCountry.find(country);
        if (it == clubsByCountry.end() || it->second.empty()) return {"Clubs presents dans club.dat - relation exacte a finir"};
        return it->second;
    }

private:
    static std::vector<std::string> uniqueClean(const std::vector<std::string>& in, int max=99999) {
        std::vector<std::string> out; std::set<std::string> seen;
        for (auto s: in) {
            s = trim(s); if (!looksUseful(s)) continue;
            if (seen.insert(s).second) out.push_back(s);
            if ((int)out.size() >= max) break;
        }
        return out;
    }
    bool inList(const std::string& c, const std::vector<std::string>& v) {
        for (const auto& x: v) if (x == c) return true;
        return false;
    }
    std::string continentFor(const std::string& c) {
        static const std::vector<std::string> africa = {"Algeria","Angola","Benin","Botswana","Burkina Faso","Burundi","Cameroon","Cape Verde","Central African Rep.","Chad","Djibouti","Egypt","Eq. Guinea","Ethiopia","Gabon","The Gambia","Ghana","Guinea","Guinea-Bissau","Ivory Coast","Kenya","Lesotho","Liberia","Libya","Madagascar","Malawi","Mali","Mauritania","Mauritius","Morocco","Mozambique","Namibia","Niger","Nigeria","Rwanda","Sao Tome & Principe","Senegal","Seychelles","Sierra Leone","Somalia","South Africa","Sudan","Eswatini","Tanzania","Congo","Togo","Tunisia","Uganda","DR Congo","Zambia","Zimbabwe","Eritrea","Comoros","Somaliland","Zanzibar","Reunion"};
        static const std::vector<std::string> europe = {"Albania","Andorra","Armenia","Austria","Azerbaijan","Belarus","Belgium","Bosnia & Herz.","Bulgaria","Croatia","Cyprus","Czech Republic","Denmark","England","Estonia","Faroe Islands","Finland","France","Georgia","Germany","Gibraltar","Greece","Hungary","Iceland","Ireland","Israel","Italy","Kazakhstan","Kosovo","Latvia","Liechtenstein","Lithuania","Luxembourg","Malta","Moldova","Montenegro","Netherlands","North Macedonia","Northern Ireland","Norway","Poland","Portugal","Romania","Russia","San Marino","Scotland","Serbia","Slovakia","Slovenia","Spain","Sweden","Switzerland","Turkey","Ukraine","Wales"};
        static const std::vector<std::string> asia = {"Afghanistan","Bahrain","Bangladesh","Bhutan","Brunei Darussalam","Cambodia","China PR","Chinese Taipei","Guam","Hong Kong","India","Indonesia","Iran","Iraq","Japan","Jordan","Korea DPR","South Korea","Kuwait","Kyrgyzstan","Laos","Lebanon","Macau","Malaysia","Maldives","Mongolia","Myanmar","Nepal","Oman","Pakistan","Palestine","Philippines","Qatar","Saudi Arabia","Singapore","Sri Lanka","Syria","Tajikistan","Thailand","Timor-Leste","Turkmenistan","United Arab Emirates","Uzbekistan","Vietnam","Yemen"};
        static const std::vector<std::string> north = {"Anguilla","Antigua & Barbuda","Aruba","Bahamas","Barbados","Belize","Bermuda","British Virgin Islands","Canada","Cayman Islands","Costa Rica","Cuba","Curacao","Dominica","Dominican Republic","El Salvador","Grenada","Guatemala","Guyana","Haiti","Honduras","Jamaica","Mexico","Montserrat","Nicaragua","Panama","Puerto Rico","St. Kitts & Nevis","St. Lucia","St. Vincent","Suriname","Trinidad & Tobago","Turks & Caicos","United States","US Virgin Islands"};
        static const std::vector<std::string> south = {"Argentina","Bolivia","Brazil","Chile","Colombia","Ecuador","Paraguay","Peru","Uruguay","Venezuela"};
        static const std::vector<std::string> oceania = {"American Samoa","Australia","Cook Islands","Fiji","New Caledonia","New Zealand","Papua New Guinea","Samoa","Solomon Islands","Tahiti","Tonga","Vanuatu"};
        if (inList(c, africa)) return "Africa"; if (inList(c, europe)) return "Europe"; if (inList(c, asia)) return "Asia"; if (inList(c, north)) return "North America"; if (inList(c, south)) return "South America"; if (inList(c, oceania)) return "Oceania"; if (c == "World") return "World"; return "Unclassified";
    }
    void loadNations(AAssetManager* mgr) {
        auto raw = extractStrings(mgr, "db/nation.dat", 2);
        std::set<std::string> seen;
        for (size_t i=0; i+2<raw.size(); ++i) {
            std::string country = trim(raw[i]);
            std::string adj = trim(raw[i+1]);
            std::string code = trim(raw[i+2]);
            if (country == "tad." || country.size() < 2) continue;
            if (!isCode3(code)) continue;
            if (isCode3(country)) continue;
            if (!seen.insert(country).second) continue;
            std::string cont = continentFor(country);
            nations.push_back({country, adj, code, cont});
            countriesByContinent[cont].push_back(country);
            i += 2;
        }
        for (auto& kv: countriesByContinent) std::sort(kv.second.begin(), kv.second.end());
    }
    std::string assignCompetitionCountry(const std::string& s) {
        struct Rule { const char* key; const char* country; };
        static const Rule rules[] = {
            {"South African","South Africa"},{"African Champions","World"},{"African Cup","World"},
            {"Belgian","Belgium"},{"Jupiler","Belgium"},{"Challenger Pro","Belgium"},
            {"Danish","Denmark"},{"3F Superliga","Denmark"},{"Betinia","Denmark"},{"CampoBet","Denmark"},
            {"English","England"},{"Sky Bet","England"},{"Premier League","England"},{"Vanarama","England"},{"Enterprise National","England"},
            {"French","France"},{"Ligue 1","France"},{"Ligue 2","France"},{"National 2","France"},
            {"German","Germany"},{"Bundesliga","Germany"},
            {"Dutch","Netherlands"},{"Eredivisie","Netherlands"},{"Keuken","Netherlands"},
            {"Italian","Italy"},{"Serie A","Italy"},{"Serie B","Italy"},
            {"United States","United States"},{"USSL","United States"},{"Major League Soccer","United States"},
            {"Scottish","Scotland"},{"William Hill","Scotland"},{"Highland","Scotland"},
            {"Swedish","Sweden"},{"Portuguese","Portugal"},{"Spanish","Spain"},{"LaLiga","Spain"},
            {"Argentine","Argentina"},{"Mexican","Mexico"},{"Japanese","Japan"},{"J1 League","Japan"},{"J2 League","Japan"},{"Nippon","Japan"},
            {"Irish","Ireland"},{"Polish","Poland"},{"Croatian","Croatia"},{"Greek","Greece"},{"Australian","Australia"},{"Isuzu","Australia"},
            {"Turkish","Turkey"},{"Russian","Russia"},{"Welsh","Wales"},{"Chinese","China PR"},{"Korean","South Korea"},{"K League","South Korea"},
            {"Austrian","Austria"},{"Swiss","Switzerland"},{"Czech","Czech Republic"},{"Serbian","Serbia"},{"Canadian","Canada"},
            {"Brazilian","Brazil"},{"Norwegian","Norway"},{"Finnish","Finland"}
        };
        for (const auto& r: rules) if (containsLower(s, r.key)) return r.country;
        return "";
    }
    void loadCompetitions(AAssetManager* mgr) {
        auto raw = uniqueClean(extractStrings(mgr, "db/competition.dat", 3), 5000);
        for (const auto& s: raw) {
            if (isCode3(s)) continue;
            std::string c = assignCompetitionCountry(s);
            if (!c.empty()) {
                auto& v = competitionsByCountry[c];
                if (std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s);
            }
        }
    }
    bool clubNameCandidate(const std::string& s) {
        if (!looksUseful(s) || s.size() < 4 || s.size() > 64) return false;
        if (isCode3(s)) return false;
        if (s == "tad.") return false;
        int spaces = (int)std::count(s.begin(), s.end(), ' ');
        return spaces >= 0;
    }
    void addClubIfMatches(const std::string& country, const std::vector<std::string>& keys, const std::string& s) {
        for (const auto& k: keys) {
            if (containsLower(s, k)) {
                auto& v = clubsByCountry[country];
                if (std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s);
            }
        }
    }
    void loadClubs(AAssetManager* mgr) {
        auto raw = uniqueClean(extractStrings(mgr, "db/club.dat", 3), 20000);
        std::map<std::string, std::vector<std::string>> keys = {
            {"Burundi", {"Vital", "Bumamuru", "Aigle Noir", "Flambeau", "Rukinzo", "Musongati", "Messager Ngozi"}},
            {"Angola", {"Petro Luanda", "Primeiro de Agosto", "Sagrada", "Maio Benguela"}},
            {"Morocco", {"Wydad", "Raja", "FAR Rabat", "Berkane", "FUS Rabat", "Hassania", "Ittihad Tanger"}},
            {"Egypt", {"Al Ahly", "Zamalek", "Pyramids", "Ismaily", "Al Masry", "ENPPI", "Ghazl"}},
            {"South Africa", {"Kaizer", "Mamelodi", "Orlando Pirates", "SuperSport", "AmaZulu", "Cape Town", "Stellenbosch", "Sekhukhune"}},
            {"DR Congo", {"Mazembe", "Vita Club", "Lupopo", "Maniema", "Aigles du Congo"}},
            {"Tunisia", {"Esperance", "Club Africain", "Etoile", "Sfaxien", "Stade Tunisien"}},
            {"Algeria", {"USM Alger", "MC Alger", "Kabylie", "Belouizdad", "Setif"}},
            {"Nigeria", {"Enyimba", "Kano Pillars", "Rivers United", "Remo Stars"}},
            {"Ghana", {"Asante", "Hearts of Oak", "Medeama", "Dreams FC"}},
            {"England", {"Manchester", "Liverpool", "Arsenal", "Chelsea", "Tottenham", "Newcastle", "Aston Villa"}},
            {"Spain", {"Real Madrid", "Barcelona", "Atletico", "Sevilla", "Valencia", "Villarreal"}},
            {"France", {"Paris Saint-Germain", "Marseille", "Lyon", "Monaco", "Lille", "Rennes"}},
            {"Germany", {"Bayern", "Dortmund", "Leverkusen", "RB Leipzig", "Schalke"}},
            {"Italy", {"Juventus", "Inter", "Milan", "Napoli", "Roma", "Lazio"}},
            {"Brazil", {"Flamengo", "Palmeiras", "Santos", "Corinthians", "Gremio", "Fluminense"}},
            {"Argentina", {"Boca", "River Plate", "Independiente", "Racing", "San Lorenzo"}},
            {"United States", {"Atlanta United", "LA Galaxy", "Inter Miami", "Seattle", "Orlando City", "New York"}},
            {"Japan", {"Urawa", "Yokohama", "Kashima", "Gamba", "Cerezo"}},
            {"South Korea", {"Jeonbuk", "Ulsan", "Seoul", "Pohang"}}
        };
        for (const auto& s: raw) {
            if (!clubNameCandidate(s)) continue;
            for (auto& kv: keys) addClubIfMatches(kv.first, kv.second, s);
        }
        for (auto& kv: clubsByCountry) {
            std::sort(kv.second.begin(), kv.second.end());
            if (kv.second.size() > 60) kv.second.resize(60);
        }
    }
};

struct MatchEngine {
    bool running = false;
    float t = 0.f;
    int minute = 0, home = 0, away = 0;
    std::vector<std::string> events;
    struct P { float x,y; bool team; };
    std::vector<P> players;
    float bx=.5f, by=.5f;
    MatchEngine(){ reset(); }
    void reset(){ running=false; t=0; minute=0; home=away=0; events.clear(); players.clear(); for(int i=0;i<22;i++){ bool team=i<11; float col= team?0.25f:0.75f; players.push_back({col + ((i%5)-2)*0.025f, 0.15f+(i%11)*0.07f, team}); } bx=.5f; by=.5f; }
    void update(float dt){
        if(!running) return; t+=dt; minute=std::min(90,(int)(t*4));
        bx = .5f + .38f*std::sin(t*.8f) * std::cos(t*.21f); by = .5f + .38f*std::sin(t*.53f);
        for(size_t i=0;i<players.size();++i){ float phase=t*(0.5f+(i%7)*.07f)+(float)i; players[i].x += (bx-players[i].x)*dt*(players[i].team?0.28f:0.24f) + std::sin(phase)*dt*.05f; players[i].y += (by-players[i].y)*dt*.20f + std::cos(phase*.8f)*dt*.04f; players[i].x=std::min(.96f,std::max(.04f,players[i].x)); players[i].y=std::min(.94f,std::max(.06f,players[i].y)); }
        if (minute > 0 && minute % 17 == 0 && events.empty()) { events.push_back("17: grosse occasion, gardien vigilant"); }
        if (minute > 24 && minute % 29 == 0 && home+away==0) { home++; events.push_back("29: BUT equipe domicile"); }
        if (minute > 60 && away==0 && std::sin(t)>0.92f) { away++; events.push_back("64: egalisation equipe exterieure"); }
    }
};

class GameApp {
public:
    android_app* app = nullptr;
    AAssetManager* assets = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    Renderer ren;
    DataStore db;
    MatchEngine match;
    std::vector<Button> buttons;
    std::vector<Snapshot> history;
    Screen screen = START;
    std::string selContinent, selCountry, selCompetition, selClub;
    long long cash = 0, academyBudget = 0;
    int scroll = 0;
    float lastX=0, lastY=0;
    bool loaded = false;
    std::mt19937 rng{12345};
    std::vector<Youth> youth;
    std::vector<ScoutReport> reports;
    std::chrono::steady_clock::time_point lastFrame = std::chrono::steady_clock::now();

    explicit GameApp(android_app* a): app(a), assets(a->activity->assetManager) {}
    ~GameApp(){ termDisplay(); }

    void initDisplay() {
        if (app->window == nullptr) return;
        const EGLint attribs[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_BLUE_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_RED_SIZE, 8, EGL_DEPTH_SIZE, 0, EGL_NONE };
        EGLint w,h,format,numConfigs; EGLConfig config;
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(display, nullptr, nullptr);
        eglChooseConfig(display, attribs, &config, 1, &numConfigs);
        eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &format);
        ANativeWindow_setBuffersGeometry(app->window, 0,0,format);
        const EGLint ctxAttribs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
        surface = eglCreateWindowSurface(display, config, app->window, nullptr);
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttribs);
        eglMakeCurrent(display, surface, surface, context);
        eglQuerySurface(display, surface, EGL_WIDTH, &w); eglQuerySurface(display, surface, EGL_HEIGHT, &h);
        ren.init();
        if (!loaded) { db.load(assets); loaded = true; makeInitialYouth(); }
        ren.width=w; ren.height=h;
    }
    void termDisplay() {
        if (display != EGL_NO_DISPLAY) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
            if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
            eglTerminate(display);
        }
        display=EGL_NO_DISPLAY; context=EGL_NO_CONTEXT; surface=EGL_NO_SURFACE;
    }
    void saveSnap(){ history.push_back({(int)screen, selContinent, selCountry, selCompetition, selClub}); if(history.size()>40) history.erase(history.begin()); }
    void go(Screen s){ saveSnap(); screen=s; scroll=0; }
    void back(){ if(history.empty()) return; auto sn=history.back(); history.pop_back(); screen=(Screen)sn.screen; selContinent=sn.continent; selCountry=sn.country; selCompetition=sn.competition; selClub=sn.club; scroll=0; }
    void menu(){ history.clear(); screen=START; selContinent=selCountry=selCompetition=selClub=""; scroll=0; }

    void onTouch(float x, float y) {
        lastX=x; lastY=y;
        for (auto& b: buttons) if (inside(b.r,x,y)) { handleAction(b.action, b.payload); return; }
    }
    void handleAction(const std::string& action, const std::string& payload) {
        if(action=="back") { back(); return; }
        if(action=="menu") { menu(); return; }
        if(action=="go") { go((Screen)std::atoi(payload.c_str())); return; }
        if(action=="scroll") { scroll = std::max(0, scroll + std::atoi(payload.c_str())); return; }
        if(action=="continent") { selContinent=payload; go(COUNTRIES); return; }
        if(action=="country") { selCountry=payload; go(COMPETITIONS); return; }
        if(action=="competition") { selCompetition=payload; go(CLUBS); return; }
        if(action=="club") { selClub=payload; go(DASHBOARD); return; }
        if(action=="owner") { cash = std::atoll(payload.c_str()); go(CONTINENTS); return; }
        if(action=="academyInvest") { long long v=std::atoll(payload.c_str()); if(cash>=v){cash-=v; academyBudget+=v;} return; }
        if(action=="scout") { makeReports(); return; }
        if(action=="sign") { int i=std::atoi(payload.c_str()); if(i>=0 && i<(int)youth.size()) youth[i].signedPlayer=true; return; }
        if(action=="matchToggle") { match.running=!match.running; return; }
        if(action=="matchReset") { match.reset(); return; }
    }

    void update() {
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now-lastFrame).count(); lastFrame=now;
        if (dt > .05f) dt=.05f;
        match.update(dt);
    }
    void render() {
        if (display == EGL_NO_DISPLAY) return;
        update();
        int w=1,h=1; eglQuerySurface(display, surface, EGL_WIDTH, &w); eglQuerySurface(display, surface, EGL_HEIGHT, &h);
        ren.begin(w,h); buttons.clear();
        switch(screen) {
            case START: drawStart(); break; case OWNER: drawOwner(); break; case CONTINENTS: drawContinents(); break; case COUNTRIES: drawCountries(); break; case COMPETITIONS: drawCompetitions(); break; case CLUBS: drawClubs(); break; case DASHBOARD: drawDashboard(); break; case ACADEMY: drawAcademy(); break; case ACADEMY_FIN: drawAcademyFinance(); break; case SCOUTING: drawScouting(); break; case DEVELOPMENT: drawDevelopment(); break; case MATCH: drawMatch(); break;
        }
        ren.flush(); eglSwapBuffers(display, surface);
    }

    void addButton(float x,float y,float w,float h,const std::string& label,const std::string& action,const std::string& payload, Color c=ACCENT) {
        buttons.push_back({{x,y,w,h},label,action,payload,c});
        ren.rect(x,y,w,h,c); ren.outline(x,y,w,h,LINE,1.5f);
        float sc = std::max(2.0f, std::min(3.0f, h/18.f));
        ren.text(x+12,y+h/2-3.5f*sc,label,sc,TEXT);
    }
    void header(const std::string& title) {
        ren.rect(0,0,(float)ren.width,76,PANEL);
        addButton(12,14,84,48,"Retour","back","",PANEL2);
        addButton(104,14,104,48,"Depart","menu","",PANEL2);
        ren.text(224,22,title,3.0f,TEXT);
        std::string stat = "Cash " + money(cash) + " | Academy " + money(academyBudget);
        ren.text(18,82,stat,2.0f,MUTED);
    }
    float rowY(int idx){ return 124 + idx*58.f; }
    int rowsVisible(){ return std::max(3, (ren.height-150)/58); }
    void pager(int total){ if(total>rowsVisible()) { addButton(ren.width-124,82,48,36,"Up","scroll","-5",PANEL2); addButton(ren.width-66,82,52,36,"Down","scroll","5",PANEL2); } }

    void drawStart(){
        ren.rect(0,0,(float)ren.width,(float)ren.height,BG);
        ren.text(28,50,"FC EMPIRE C++",5.0f,TEXT);
        ren.text(30,108,"Version native. Pas de Capacitor. Pas de boutons HTML qui paniquent.",2.0f,MUTED);
        ren.rect(24,150,ren.width-48,150,PANEL);
        ren.text(42,170,"Base DAT chargee directement depuis assets/db",2.3f,TEXT);
        ren.text(42,205,("Nations: "+std::to_string(db.nations.size())+" | players.dat: "+std::to_string(db.rawPlayersBytes/1024/1024)+" MB").c_str(),2.0f,MUTED);
        ren.text(42,235,"Chemin: continent -> pays -> championnat -> club",2.0f,MUTED);
        addButton(30,340,ren.width-60,58,"Nouvelle partie","go",std::to_string((int)OWNER));
        addButton(30,412,ren.width-60,58,"Choisir pays et club","go",std::to_string((int)CONTINENTS),PANEL2);
        addButton(30,484,ren.width-60,58,"Simulation match demo","go",std::to_string((int)MATCH),PANEL2);
    }
    void drawOwner(){
        header("Choix proprietaire");
        ren.text(24,122,"Normal = budget realiste basique. Riche = injection depart.",2.0f,MUTED);
        std::vector<std::pair<std::string,long long>> opts = {{"Proprietaire normal",50000000LL},{"Riche 50 M",50000000LL},{"Riche 100 M",100000000LL},{"Riche 250 M",250000000LL},{"Riche 500 M",500000000LL},{"Riche 1 Md",1000000000LL},{"Riche 2 Md",2000000000LL}};
        for(int i=0;i<(int)opts.size();++i) addButton(26,rowY(i),ren.width-52,50,opts[i].first,"owner",std::to_string(opts[i].second), i==0?PANEL2:ACCENT);
    }
    void drawContinents(){
        header("Continents");
        std::vector<std::string> list;
        for(auto& c: db.continents) if(!db.countries(c).empty()) list.push_back(c);
        pager((int)list.size());
        int maxRows=rowsVisible();
        int start=std::min(scroll,std::max(0,(int)list.size()-maxRows));
        for(int i=0;i<maxRows && start+i<(int)list.size();++i){ auto c=list[start+i]; auto n=db.countries(c).size(); addButton(24,rowY(i),ren.width-48,50,c+" ("+std::to_string(n)+")","continent",c,PANEL2); }
    }
    void drawCountries(){
        header(selContinent + " / Pays");
        auto list=db.countries(selContinent); pager((int)list.size()); int maxRows=rowsVisible(); int start=std::min(scroll,std::max(0,(int)list.size()-maxRows));
        for(int i=0;i<maxRows && start+i<(int)list.size();++i){ auto c=list[start+i]; int comps=(int)db.competitionsByCountry[c].size(); int clubs=(int)db.clubsByCountry[c].size(); addButton(24,rowY(i),ren.width-48,50,c+" | champ " + std::to_string(comps)+" | clubs "+std::to_string(clubs),"country",c,PANEL2); }
    }
    void drawCompetitions(){
        header(selCountry + " / Championnats");
        auto list=db.competitions(selCountry); pager((int)list.size()); int maxRows=rowsVisible(); int start=std::min(scroll,std::max(0,(int)list.size()-maxRows));
        for(int i=0;i<maxRows && start+i<(int)list.size();++i){ auto c=list[start+i]; addButton(24,rowY(i),ren.width-48,50,c,"competition",c,PANEL2); }
    }
    void drawClubs(){
        header(selCompetition + " / Equipes");
        auto list=db.clubs(selCountry); pager((int)list.size()); int maxRows=rowsVisible(); int start=std::min(scroll,std::max(0,(int)list.size()-maxRows));
        for(int i=0;i<maxRows && start+i<(int)list.size();++i){ auto c=list[start+i]; addButton(24,rowY(i),ren.width-48,50,c,"club",c,PANEL2); }
    }
    void drawDashboard(){
        header("Club: " + selClub);
        ren.rect(24,124,ren.width-48,110,PANEL);
        ren.text(42,144,("Pays: "+selCountry).c_str(),2.2f,TEXT);
        ren.text(42,174,("Championnat: "+selCompetition).c_str(),2.0f,MUTED);
        ren.text(42,204,"Projet C++ natif: donnees, academy, scouting, match sim",2.0f,MUTED);
        addButton(28,260,ren.width-56,56,"Centre de formation","go",std::to_string((int)ACADEMY));
        addButton(28,330,ren.width-56,56,"Scouting","go",std::to_string((int)SCOUTING),PANEL2);
        addButton(28,400,ren.width-56,56,"Centre de developpement","go",std::to_string((int)DEVELOPMENT),PANEL2);
        addButton(28,470,ren.width-56,56,"Lancer match 2D","go",std::to_string((int)MATCH),ACCENT);
    }
    void drawAcademy(){
        header("Centre de formation");
        ren.text(28,124,"Sections separees, comme demande. L'investissement est dans Finance.",2.0f,MUTED);
        addButton(28,170,ren.width-56,60,"Finance du centre","go",std::to_string((int)ACADEMY_FIN));
        addButton(28,244,ren.width-56,60,"Rapports scouting","go",std::to_string((int)SCOUTING),PANEL2);
        addButton(28,318,ren.width-56,60,"Centre de developpement","go",std::to_string((int)DEVELOPMENT),PANEL2);
    }
    void drawAcademyFinance(){
        header("Finance centre formation");
        ren.text(28,126,("Budget centre: "+money(academyBudget)).c_str(),2.4f,TEXT);
        std::vector<long long> vals={10000000LL,25000000LL,50000000LL,100000000LL,250000000LL};
        for(int i=0;i<(int)vals.size();++i) addButton(28,rowY(i+1),ren.width-56,52,"Investir "+money(vals[i]),"academyInvest",std::to_string(vals[i]),ACCENT);
    }
    void drawScouting(){
        header("Scouting");
        addButton(24,124,ren.width-48,52,"Generer rapports scouts","scout","",ACCENT);
        if(reports.empty()) ren.text(30,200,"Aucun rapport. Clique pour lancer les scouts.",2.0f,MUTED);
        int maxRows=std::max(2,(ren.height-210)/70); pager((int)reports.size()); int start=std::min(scroll,std::max(0,(int)reports.size()-maxRows));
        for(int i=0;i<maxRows && start+i<(int)reports.size();++i){ auto& r=reports[start+i]; float y=196+i*70; ren.rect(24,y,ren.width-48,62,PANEL); ren.text(40,y+10,(r.country+" | note "+std::to_string(r.grade)).c_str(),2.1f,TEXT); ren.text(40,y+36,r.summary,1.8f,MUTED); }
    }
    void drawDevelopment(){
        header("Centre de developpement");
        pager((int)youth.size()); int maxRows=std::max(3,(ren.height-150)/68); int start=std::min(scroll,std::max(0,(int)youth.size()-maxRows));
        for(int i=0;i<maxRows && start+i<(int)youth.size();++i){ auto& yth=youth[start+i]; float y=124+i*68; Color c=yth.signedPlayer?GOOD:PANEL2; addButton(24,y,ren.width-48,60,yth.name+" | "+yth.pos+" | age "+std::to_string(yth.age)+" | pot "+std::to_string(yth.potential)+(yth.signedPlayer?" | signe":" | signer"),"sign",std::to_string(start+i),c); }
    }
    void drawMatch(){
        header("Match 2D C++");
        float x=24,y=128,w=ren.width-48,h=ren.height-270;
        ren.rect(x,y,w,h,PITCH); ren.outline(x,y,w,h,TEXT,2);
        ren.rect(x+w/2-1,y,2,h,TEXT); ren.outline(x+w/2-55,y+h/2-55,110,110,TEXT,2);
        ren.outline(x,y+h/2-80,70,160,TEXT,2); ren.outline(x+w-70,y+h/2-80,70,160,TEXT,2);
        for(auto& p: match.players){ Color c=p.team?Color{0.15f,0.55f,1,1}:Color{1,0.25f,0.25f,1}; ren.rect(x+p.x*w-6,y+p.y*h-6,12,12,c); }
        ren.rect(x+match.bx*w-4,y+match.by*h-4,8,8,Color{1,1,1,1});
        ren.text(28,ren.height-132,("Minute "+std::to_string(match.minute)+" | "+std::to_string(match.home)+" - "+std::to_string(match.away)).c_str(),2.6f,TEXT);
        if(!match.events.empty()) ren.text(28,ren.height-104,match.events.back(),2.0f,MUTED);
        addButton(24,ren.height-72,(ren.width-60)/2,52,match.running?"Pause":"Jouer","matchToggle","",ACCENT);
        addButton(36+(ren.width-60)/2,ren.height-72,(ren.width-60)/2,52,"Reset","matchReset","",PANEL2);
    }

    void makeInitialYouth(){
        youth.clear();
        std::uniform_int_distribution<int> age(14,18), pot(58,92), fn(0,std::max(0,(int)db.firstNames.size()-1)), sn(0,std::max(0,(int)db.secondNames.size()-1));
        std::vector<std::string> pos={"GK","DC","DR","DL","MC","MOC","AIG","BU"};
        for(int i=0;i<18;i++){
            std::string a = db.firstNames.empty()?"Jeune":db.firstNames[fn(rng)];
            std::string b = db.secondNames.empty()?"Talent":db.secondNames[sn(rng)];
            youth.push_back({a+" "+b,pos[i%pos.size()],"DAT",age(rng),pot(rng),false});
        }
    }
    void makeReports(){
        reports.clear(); std::uniform_int_distribution<int> pick(0,std::max(0,(int)db.nations.size()-1)), grade(55,95);
        for(int i=0;i<8 && !db.nations.empty();++i){ auto& n=db.nations[pick(rng)]; int g=grade(rng); reports.push_back({n.name, g>82?"Generation tres forte detectee":"Quelques jeunes suivis", g}); }
    }
};

static void handle_cmd(struct android_app* app, int32_t cmd) {
    GameApp* g = (GameApp*)app->userData;
    switch(cmd) {
        case APP_CMD_INIT_WINDOW: if (app->window != nullptr) g->initDisplay(); break;
        case APP_CMD_TERM_WINDOW: g->termDisplay(); break;
        default: break;
    }
}
static int32_t handle_input(struct android_app* app, AInputEvent* event) {
    GameApp* g = (GameApp*)app->userData;
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION) {
        int action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
        if (action == AMOTION_EVENT_ACTION_UP) g->onTouch(AMotionEvent_getX(event,0), AMotionEvent_getY(event,0));
        return 1;
    }
    return 0;
}

void android_main(struct android_app* state) {
    app_dummy();
    GameApp game(state);
    state->userData = &game;
    state->onAppCmd = handle_cmd;
    state->onInputEvent = handle_input;
    while (true) {
        int ident, events; android_poll_source* source;
        while ((ident = ALooper_pollOnce(game.display == EGL_NO_DISPLAY ? -1 : 0, nullptr, &events, (void**)&source)) >= 0) {
            if (source) source->process(state, source);
            if (state->destroyRequested != 0) return;
        }
        game.render();
    }
}
