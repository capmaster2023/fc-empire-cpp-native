#include <jni.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#define LOGI(...) ((void)__android_log_print(ANDROID_LOG_INFO, "FCEngineJNI", __VA_ARGS__))

static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b-1])) b--;
    return s.substr(a, b-a);
}
static std::string lower(std::string s) { for (auto& c: s) c = (char)std::tolower((unsigned char)c); return s; }
static bool containsLower(const std::string& hay, const std::string& needle) { return lower(hay).find(lower(needle)) != std::string::npos; }
static bool isCode3(const std::string& s) {
    if (s.size() != 3) return false;
    return std::isupper((unsigned char)s[0]) && std::isupper((unsigned char)s[1]) && std::isupper((unsigned char)s[2]);
}
static bool looksUseful(const std::string& s) {
    if (s.size() < 2 || s.size() > 90) return false;
    int letters = 0, bad = 0;
    for (char c: s) {
        unsigned char uc = (unsigned char)c;
        if (std::isalpha(uc)) letters++;
        if (!(std::isalnum(uc) || c==' ' || c=='-' || c=='\'' || c=='.' || c=='&' || c=='/' || c=='(' || c==')')) bad++;
    }
    return letters > 0 && bad <= (int)s.size()/3;
}

static std::vector<unsigned char> readAsset(AAssetManager* mgr, const std::string& path) {
    std::vector<unsigned char> out;
    if (!mgr) return out;
    AAsset* asset = AAssetManager_open(mgr, path.c_str(), AASSET_MODE_BUFFER);
    if (!asset) return out;
    off_t len = AAsset_getLength(asset);
    out.resize((size_t)len);
    AAsset_read(asset, out.data(), (size_t)len);
    AAsset_close(asset);
    return out;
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

static std::vector<std::string> uniqueClean(const std::vector<std::string>& in, int max=999999) {
    std::vector<std::string> out;
    std::set<std::string> seen;
    for (std::string s: in) {
        s = trim(s);
        if (!looksUseful(s)) continue;
        if (seen.insert(s).second) out.push_back(s);
        if ((int)out.size() >= max) break;
    }
    return out;
}

static bool inList(const std::string& c, const std::vector<std::string>& v) {
    for (const auto& x: v) if (x == c) return true;
    return false;
}

static std::string continentFor(const std::string& c) {
    static const std::vector<std::string> africa = {"Algeria","Angola","Benin","Botswana","Burkina Faso","Burundi","Cameroon","Cape Verde","Central African Rep.","Chad","Djibouti","Egypt","Eq. Guinea","Ethiopia","Gabon","The Gambia","Ghana","Guinea","Guinea-Bissau","Ivory Coast","Kenya","Lesotho","Liberia","Libya","Madagascar","Malawi","Mali","Mauritania","Mauritius","Morocco","Mozambique","Namibia","Niger","Nigeria","Rwanda","Sao Tome & Principe","Senegal","Seychelles","Sierra Leone","Somalia","South Africa","Sudan","Eswatini","Tanzania","Congo","Togo","Tunisia","Uganda","DR Congo","Zambia","Zimbabwe","Eritrea","Comoros","Somaliland","Zanzibar","Reunion"};
    static const std::vector<std::string> europe = {"Albania","Andorra","Armenia","Austria","Azerbaijan","Belarus","Belgium","Bosnia & Herz.","Bulgaria","Croatia","Cyprus","Czech Republic","Denmark","England","Estonia","Faroe Islands","Finland","France","Georgia","Germany","Gibraltar","Greece","Hungary","Iceland","Ireland","Israel","Italy","Kazakhstan","Kosovo","Latvia","Liechtenstein","Lithuania","Luxembourg","Malta","Moldova","Montenegro","Netherlands","North Macedonia","Northern Ireland","Norway","Poland","Portugal","Romania","Russia","San Marino","Scotland","Serbia","Slovakia","Slovenia","Spain","Sweden","Switzerland","Turkey","Ukraine","Wales"};
    static const std::vector<std::string> asia = {"Afghanistan","Bahrain","Bangladesh","Bhutan","Brunei Darussalam","Cambodia","China","China PR","Chinese Taipei","Guam","Hong Kong","India","Indonesia","Iran","Iraq","Japan","Jordan","Korea DPR","South Korea","Kuwait","Kyrgyzstan","Laos","Lebanon","Macau","Malaysia","Maldives","Mongolia","Myanmar","Nepal","Oman","Pakistan","Palestine","Philippines","Qatar","Saudi Arabia","Singapore","Sri Lanka","Syria","Tajikistan","Thailand","Timor-Leste","Turkmenistan","United Arab Emirates","Uzbekistan","Vietnam","Yemen"};
    static const std::vector<std::string> north = {"Anguilla","Antigua & Barbuda","Aruba","Bahamas","Barbados","Belize","Bermuda","British Virgin Islands","Canada","Cayman Islands","Costa Rica","Cuba","Curacao","Dominica","Dominican Republic","El Salvador","Grenada","Guatemala","Guyana","Haiti","Honduras","Jamaica","Mexico","Montserrat","Nicaragua","Panama","Puerto Rico","St. Kitts & Nevis","St. Lucia","St. Vincent","Suriname","Trinidad & Tobago","Turks & Caicos","United States","US Virgin Islands"};
    static const std::vector<std::string> south = {"Argentina","Bolivia","Brazil","Chile","Colombia","Ecuador","Paraguay","Peru","Uruguay","Venezuela"};
    static const std::vector<std::string> oceania = {"American Samoa","Australia","Cook Islands","Fiji","New Caledonia","New Zealand","Papua New Guinea","Samoa","Solomon Islands","Tahiti","Tonga","Vanuatu"};
    if (inList(c, africa)) return "Africa";
    if (inList(c, europe)) return "Europe";
    if (inList(c, asia)) return "Asia";
    if (inList(c, north)) return "North America";
    if (inList(c, south)) return "South America";
    if (inList(c, oceania)) return "Oceania";
    if (c == "World") return "World";
    return "Unclassified";
}

struct Engine {
    std::vector<std::string> continents = {"Africa","Asia","Europe","North America","South America","Oceania","World","Unclassified"};
    std::map<std::string, std::vector<std::string>> countriesByContinent;
    std::map<std::string, std::vector<std::string>> competitionsByCountry;
    std::map<std::string, std::vector<std::string>> clubsByCountry;
    int nationCount = 0;
    int playersBytes = 0;
    int competitionCount = 0;
    int clubCandidateCount = 0;

    void reset() {
        countriesByContinent.clear(); competitionsByCountry.clear(); clubsByCountry.clear();
        nationCount = playersBytes = competitionCount = clubCandidateCount = 0;
    }

    std::string assignCompetitionCountry(const std::string& s) {
        struct Rule { const char* key; const char* country; };
        static const Rule rules[] = {
            {"South African","South Africa"},{"Algerian","Algeria"},{"Angolan","Angola"},{"Burundian","Burundi"},{"Moroccan","Morocco"},{"Botola","Morocco"},{"Egyptian","Egypt"},{"Tunisian","Tunisia"},{"Ghanaian","Ghana"},{"Nigerian","Nigeria"},{"Kenyan","Kenya"},{"Cameroon","Cameroon"},{"Ivorian","Ivory Coast"},{"Senegal","Senegal"},{"DR Congo","DR Congo"},{"Congolese","Congo"},{"Rwandan","Rwanda"},{"Ugandan","Uganda"},{"Tanzanian","Tanzania"},{"Zambian","Zambia"},{"Zimbabwe","Zimbabwe"},
            {"Belgian","Belgium"},{"Jupiler","Belgium"},{"Danish","Denmark"},{"English","England"},{"Premier League","England"},{"Sky Bet","England"},{"French","France"},{"Ligue 1","France"},{"Ligue 2","France"},{"German","Germany"},{"Bundesliga","Germany"},{"Dutch","Netherlands"},{"Eredivisie","Netherlands"},{"Italian","Italy"},{"Serie A","Italy"},{"Serie B","Italy"},{"Scottish","Scotland"},{"Swedish","Sweden"},{"Portuguese","Portugal"},{"Spanish","Spain"},{"LaLiga","Spain"},{"Argentine","Argentina"},{"Mexican","Mexico"},{"Japanese","Japan"},{"J1 League","Japan"},{"J2 League","Japan"},{"Korean","South Korea"},{"K League","South Korea"},{"United States","United States"},{"Major League Soccer","United States"},{"Brazilian","Brazil"},{"Norwegian","Norway"},{"Greek","Greece"},{"Turkish","Turkey"},{"Russian","Russia"},{"Chinese","China PR"},{"Australian","Australia"}
        };
        for (const auto& r: rules) if (containsLower(s, r.key)) return r.country;
        return "";
    }

    void addClubIfMatches(const std::string& country, const std::vector<std::string>& keys, const std::string& club) {
        for (const auto& k: keys) {
            if (containsLower(club, k)) {
                auto& v = clubsByCountry[country];
                if (std::find(v.begin(), v.end(), club) == v.end()) v.push_back(club);
                return;
            }
        }
    }

    bool clubNameCandidate(const std::string& s) {
        if (s.size() < 3 || s.size() > 70 || isCode3(s)) return false;
        if (containsLower(s,"League") || containsLower(s,"Cup") || containsLower(s,"Division") || containsLower(s,"Championship")) return false;
        return true;
    }

    void load(AAssetManager* mgr) {
        reset();
        auto rawNations = extractStrings(mgr, "db/nation.dat", 2);
        std::set<std::string> seen;
        for (size_t i=0; i+2<rawNations.size(); ++i) {
            std::string country = trim(rawNations[i]);
            std::string code = trim(rawNations[i+2]);
            if (country == "tad." || country.size() < 2 || isCode3(country) || !isCode3(code)) continue;
            if (!seen.insert(country).second) continue;
            countriesByContinent[continentFor(country)].push_back(country);
            nationCount++;
            i += 2;
        }
        for (auto& kv: countriesByContinent) std::sort(kv.second.begin(), kv.second.end());

        auto comps = uniqueClean(extractStrings(mgr, "db/competition.dat", 3), 10000);
        for (const auto& comp: comps) {
            if (isCode3(comp)) continue;
            std::string country = assignCompetitionCountry(comp);
            if (!country.empty()) {
                auto& v = competitionsByCountry[country];
                if (std::find(v.begin(), v.end(), comp) == v.end()) v.push_back(comp);
            }
        }
        for (auto& kv: competitionsByCountry) { std::sort(kv.second.begin(), kv.second.end()); if (kv.second.size() > 70) kv.second.resize(70); competitionCount += (int)kv.second.size(); }

        auto rawClubs = uniqueClean(extractStrings(mgr, "db/club.dat", 3), 30000);
        std::map<std::string, std::vector<std::string>> keys = {
            {"Burundi", {"Vital", "Bumamuru", "Aigle Noir", "Flambeau", "Rukinzo", "Musongati", "Messager Ngozi", "Inter Star", "Olympic Star", "Kayanza"}},
            {"Angola", {"Petro", "Primeiro", "Sagrada", "Kabuscorp", "Interclube", "Maio"}},
            {"Morocco", {"Wydad", "Raja", "FAR Rabat", "Berkane", "FUS", "Hassania", "Ittihad Tanger", "Moghreb"}},
            {"Egypt", {"Al Ahly", "Zamalek", "Pyramids", "Ismaily", "Al Masry", "ENPPI", "Ghazl", "Ceramica"}},
            {"South Africa", {"Kaizer", "Mamelodi", "Orlando Pirates", "SuperSport", "AmaZulu", "Cape Town", "Stellenbosch", "Sekhukhune"}},
            {"DR Congo", {"Mazembe", "Vita Club", "Lupopo", "Maniema", "Aigles du Congo"}},
            {"Tunisia", {"Esperance", "Club Africain", "Etoile", "Sfaxien", "Stade Tunisien"}},
            {"Algeria", {"USM Alger", "MC Alger", "Kabylie", "Belouizdad", "Setif", "Constantine"}},
            {"Nigeria", {"Enyimba", "Kano Pillars", "Rivers United", "Remo Stars", "Plateau United"}},
            {"Ghana", {"Asante", "Hearts of Oak", "Medeama", "Dreams FC", "Aduana"}},
            {"England", {"Manchester", "Liverpool", "Arsenal", "Chelsea", "Tottenham", "Newcastle", "Aston Villa", "Everton", "Leeds"}},
            {"Spain", {"Real Madrid", "Barcelona", "Atletico", "Sevilla", "Valencia", "Villarreal", "Bilbao", "Betis"}},
            {"France", {"Paris", "Marseille", "Lyon", "Monaco", "Lille", "Rennes", "Nice", "Lens"}},
            {"Germany", {"Bayern", "Dortmund", "Leverkusen", "Leipzig", "Schalke", "Hamburg"}},
            {"Italy", {"Juventus", "Inter", "Milan", "Napoli", "Roma", "Lazio", "Fiorentina"}},
            {"Brazil", {"Flamengo", "Palmeiras", "Santos", "Corinthians", "Gremio", "Fluminense", "Vasco"}},
            {"Argentina", {"Boca", "River Plate", "Independiente", "Racing", "San Lorenzo", "Velez"}},
            {"United States", {"Atlanta", "Galaxy", "Inter Miami", "Seattle", "Orlando", "New York", "Columbus"}},
            {"Japan", {"Urawa", "Yokohama", "Kashima", "Gamba", "Cerezo", "Kawasaki"}},
            {"South Korea", {"Jeonbuk", "Ulsan", "Seoul", "Pohang", "Suwon"}}
        };
        for (const auto& club: rawClubs) {
            if (!clubNameCandidate(club)) continue;
            for (auto& kv: keys) addClubIfMatches(kv.first, kv.second, club);
        }
        for (auto& kv: clubsByCountry) { std::sort(kv.second.begin(), kv.second.end()); if (kv.second.size() > 80) kv.second.resize(80); clubCandidateCount += (int)kv.second.size(); }
        playersBytes = (int)readAsset(mgr, "db/players.dat").size();
        LOGI("engine loaded nations=%d comps=%d clubs=%d playersBytes=%d", nationCount, competitionCount, clubCandidateCount, playersBytes);
    }
};

static Engine gEngine;
static std::string join(const std::vector<std::string>& v) { std::ostringstream oss; for (const auto& s: v) oss << s << "\n"; return oss.str(); }
static jstring js(JNIEnv* env, const std::string& s) { return env->NewStringUTF(s.c_str()); }
static std::string fromJs(JNIEnv* env, jstring s) { const char* c = env->GetStringUTFChars(s, nullptr); std::string out = c ? c : ""; env->ReleaseStringUTFChars(s, c); return out; }

extern "C" JNIEXPORT jstring JNICALL Java_com_fcempire_nativecpp_MainActivity_nativeInit(JNIEnv* env, jobject, jobject assetManager) {
    AAssetManager* mgr = AAssetManager_fromJava(env, assetManager);
    gEngine.load(mgr);
    std::ostringstream oss;
    oss << "Nations : " << gEngine.nationCount << "\n";
    oss << "Players.dat : " << (gEngine.playersBytes / 1024 / 1024) << " MB\n";
    oss << "Compétitions indexées : " << gEngine.competitionCount << "\n";
    oss << "Clubs candidats : " << gEngine.clubCandidateCount;
    return js(env, oss.str());
}

extern "C" JNIEXPORT jstring JNICALL Java_com_fcempire_nativecpp_MainActivity_nativeContinents(JNIEnv* env, jobject) {
    std::vector<std::string> out;
    for (auto& c: gEngine.continents) if (!gEngine.countriesByContinent[c].empty()) out.push_back(c);
    return js(env, join(out));
}

extern "C" JNIEXPORT jstring JNICALL Java_com_fcempire_nativecpp_MainActivity_nativeCountries(JNIEnv* env, jobject, jstring continent) {
    std::string c = fromJs(env, continent);
    auto it = gEngine.countriesByContinent.find(c);
    if (it == gEngine.countriesByContinent.end()) return js(env, "");
    return js(env, join(it->second));
}

extern "C" JNIEXPORT jstring JNICALL Java_com_fcempire_nativecpp_MainActivity_nativeCompetitions(JNIEnv* env, jobject, jstring country) {
    std::string c = fromJs(env, country);
    auto it = gEngine.competitionsByCountry.find(c);
    if (it == gEngine.competitionsByCountry.end() || it->second.empty()) {
        std::vector<std::string> fallback = {"Championnat local DAT - liaison à finaliser"};
        return js(env, join(fallback));
    }
    return js(env, join(it->second));
}

extern "C" JNIEXPORT jstring JNICALL Java_com_fcempire_nativecpp_MainActivity_nativeClubs(JNIEnv* env, jobject, jstring country) {
    std::string c = fromJs(env, country);
    auto it = gEngine.clubsByCountry.find(c);
    if (it == gEngine.clubsByCountry.end() || it->second.empty()) {
        std::vector<std::string> fallback = {"Clubs DAT - relation exacte à finaliser"};
        return js(env, join(fallback));
    }
    return js(env, join(it->second));
}
