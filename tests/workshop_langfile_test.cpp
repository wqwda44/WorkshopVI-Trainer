// Language files (workshop_language.hpp + workshop_json.hpp) and the update check's parsing (workshop_update.hpp).
#include "workshop_language.hpp"
#include "workshop_update.hpp"

#include <iostream>
#include <string>

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; ++g_failures; } } while (0)

static void json() {
    using workshop::json::Value;
    Value v;
    std::string why;
    CHECK(workshop::json::parse("\xEF\xBB\xBF{\"a\": [1, -2.5e1, true, false, null, \"x\"], \"b\": {\"c\": \"d\"}}", &v, &why));
    CHECK(v.isObject() && v.get("a") && v.get("a")->a.size() == 6);
    CHECK(v.get("a")->a[1].n == -25.0);
    CHECK(v.get("b")->str("c") == "d");
    CHECK(v.str("missing", "def") == "def");
    // escapes: quote, backslash, new line, \u in the BMP and a surrogate pair (U+1F600)
    const char* escapes = R"({"s": "a\"b\\c\nd\u0416\ud83d\ude00"})";
    CHECK(workshop::json::parse(escapes, &v, &why));
    CHECK(v.str("s") == "a\"b\\c\nd\xD0\x96\xF0\x9F\x98\x80");
    // errors say where
    CHECK(!workshop::json::parse("{\n  \"a\": \"b\"\n  \"c\": 1\n}", &v, &why));
    CHECK(why.rfind("line 3", 0) == 0);
    CHECK(!workshop::json::parse("{\"a\": \"line\nbreak\"}", &v, &why));
    CHECK(!workshop::json::parse("{\"a\": \"\\q\"}", &v, &why));
    CHECK(!workshop::json::parse("{\"a\": \"\\ud83d\"}", &v, &why));  // half a surrogate pair
    CHECK(!workshop::json::parse("{\"a\": 1} x", &v, &why));
    CHECK(!workshop::json::parse("", &v, &why));
    std::string deep(200, '[');
    CHECK(!workshop::json::parse(deep, &v, &why));  // too deep, refused without blowing the stack
    CHECK(workshop::json::quote("a\"b\\\n\x01") == "\"a\\\"b\\\\\\n\\u0001\"");
}

static void formats() {
    using workshop::formatTokens;
    CHECK((formatTokens("%d of %s, %.1f%%") == std::vector<std::string>{"d", "s", "f", "%%"}));
    CHECK((formatTokens("%5.2f %-3d %llu %08X") == std::vector<std::string>{"f", "d", "llu", "X"}));
    CHECK((formatTokens("%*d %1$s %n") == std::vector<std::string>{"*d", "$s", "n"}));
    CHECK((formatTokens("100%") == std::vector<std::string>{"<end>"}));
    CHECK(workshop::usableAsFormat("Removed: %d"));
    CHECK(workshop::usableAsFormat("Nothing"));
    CHECK(!workshop::usableAsFormat("Auto heal (5% a second)"));  // "% a": a literal percent, never a format
    CHECK(workshop::safeTranslation("Removed: %d", "Удалено: %d"));
    CHECK(workshop::safeTranslation("%.0f m", "%.1f м"));            // precision may change: same argument
    CHECK(!workshop::safeTranslation("Removed: %d", "Удалено: %s"));  // a number printed as text: a crash
    CHECK(!workshop::safeTranslation("%s: %d", "%d: %s"));            // order matters
    CHECK(!workshop::safeTranslation("Removed: %d", "Удалено"));      // an argument left unread is refused too
    CHECK(!workshop::safeTranslation("Data files reloaded", "Готово на 100%"));
    CHECK(!workshop::safeTranslation("Data files reloaded", "Готово %n"));
    CHECK(workshop::safeTranslation("Auto heal (5% a second)", "Автолечение (5% в секунду)"));
}

static void files() {
    workshop::LanguageFile f;
    std::string why;
    const char* good = R"({
      "language": "Українська", "code": "UK", "author": "tester", "trainer_version": "1.0.2",
      "strings": {
        "Settings": "Налаштування",
        "Removed: %d": "Видалено: %d",
        "Version %s is out": "Вийшла %d",
        "God Mode": "God Mode",
        "Speedometer": "",
        "Count": 5
      }
    })";
    CHECK(workshop::parseLanguageFile(good, &f, &why));
    CHECK(f.code == "uk" && f.name == "Українська" && f.author == "tester");
    CHECK(f.words.size() == 2);  // the unsafe line, the untranslated ones and the number are left out
    CHECK(f.refused == 1);
    CHECK(workshop::parseLanguageFile(R"({"language":"French","code":"fr","strings":{"Settings":"Options"}})", &f, &why));
    CHECK(f.words.size() == 1 && f.words.at("Settings") == "Options" && f.refused == 0);
    CHECK(!workshop::parseLanguageFile(R"({"language": "X", "code": "ru", "strings": {}})", &f, &why));
    CHECK(!workshop::parseLanguageFile(R"({"language": "X", "code": "bad code", "strings": {}})", &f, &why));
    CHECK(!workshop::parseLanguageFile(R"({"language": "", "code": "xx", "strings": {}})", &f, &why));
    CHECK(!workshop::parseLanguageFile(R"({"language": "X", "code": "xx"})", &f, &why));
    CHECK(!workshop::parseLanguageFile(R"(["not", "an", "object"])", &f, &why));

    // In use: language 2 is the first file; a text it lacks stays English; the codes map both ways.
    workshop::languageFiles().clear();
    workshop::LanguageFile uk;
    CHECK(workshop::parseLanguageFile(good, &uk, &why));
    workshop::languageFiles().push_back(uk);
    CHECK(workshop::languageCount() == 3);
    CHECK(workshop::languageNames().back() == "Українська");
    CHECK(workshop::languageIndex("uk") == 2 && workshop::languageCode(2) == "uk");
    CHECK(workshop::languageIndex("en") == 1 && workshop::languageIndex("de") == 0 && workshop::languageCode(0) == "ru");
    workshop::language = 2;
    CHECK(workshop::russian("Settings") == "Налаштування");
    CHECK(workshop::russian("Version %s is out") == "Version %s is out");
    CHECK(workshop::russian("Not in any file") == "Not in any file");
    workshop::language = 7;  // a file that went away: back to Russian, never out of range
    CHECK(workshop::russian("Settings") == "Настройки");
    workshop::language = 0;
    workshop::languageFiles().clear();
}

static void updates() {
    namespace up = workshop::update;
    CHECK(up::parseVersion("v1.0.2").ok && up::parseVersion("v1.0.2").text() == "1.0.2");
    CHECK(up::parseVersion("1.2").text() == "1.2.0");
    CHECK(up::parseVersion("v1.10.0-beta").minor == 10);
    CHECK(!up::parseVersion("latest").ok);
    CHECK(up::newer(up::parseVersion("1.0.10"), up::parseVersion("1.0.9")));
    CHECK(up::newer(up::parseVersion("2.0.0"), up::parseVersion("1.9.9")));
    CHECK(!up::newer(up::parseVersion("1.0.2"), up::parseVersion("1.0.2")));
    CHECK(!up::newer(up::parseVersion("1.0.1"), up::parseVersion("1.0.2")));

    const std::string base = std::string("https://github.com/") + up::kRepo + "/releases/";
    const std::string answer = R"({"tag_name": "v1.0.3", "html_url": ")" + base + R"(tag/v1.0.3", "body": "notes [x]",
      "assets": [
        {"name": "WorkshopVI-Trainer-1.0.3-SHA256SUMS.txt", "size": 108, "browser_download_url": ")" + base + R"(download/v1.0.3/WorkshopVI-Trainer-1.0.3-SHA256SUMS.txt"},
        {"name": "WorkshopVI-Trainer-1.0.3-windows-x64.zip", "size": 5068815, "browser_download_url": ")" + base + R"(download/v1.0.3/WorkshopVI-Trainer-1.0.3-windows-x64.zip"},
        {"name": "WorkshopVI-Trainer-9.9.9-windows-x64.zip", "size": 1, "browser_download_url": "https://example.com/evil.zip"}
      ]})";
    up::Release r;
    std::string why;
    CHECK(up::readRelease(answer, &r, &why));
    CHECK(r.version.text() == "1.0.3" && r.tag == "v1.0.3");
    CHECK(r.zipName == "WorkshopVI-Trainer-1.0.3-windows-x64.zip" && r.zipSize == 5068815.0);  // the foreign link is ignored
    CHECK(r.sumsName == "WorkshopVI-Trainer-1.0.3-SHA256SUMS.txt");
    CHECK(r.page == base + "tag/v1.0.3");
    auto mixed = answer;
    mixed.replace(mixed.find("https://example.com/evil.zip"), std::string("https://example.com/evil.zip").size(),
                  base + "download/v1.0.3/WorkshopVI-Trainer-9.9.9-windows-x64.zip");
    CHECK(up::readRelease(mixed, &r, &why));
    CHECK(r.zipName == "WorkshopVI-Trainer-1.0.3-windows-x64.zip");
    CHECK(up::readRelease(R"({"tag_name":"v1.0.4","assets":[]})", &r, &why));
    CHECK(r.zipUrl.empty() && r.sumsUrl.empty() && r.zipSize == 0);
    CHECK(!up::parseVersion("v1.2.").ok);
    CHECK(!up::parseVersion("v1.2.999999999999").ok);
    CHECK(!up::readRelease(R"({"message": "Not Found", "documentation_url": "x"})", &r, &why) && why == "GitHub: Not Found");

    const std::string hash(64, 'a');
    const std::string sums = "B1FAEE9D3D1B7E6E9C7A63994F96CC443EF43BCE0BB0D7C8D3813236C71F6526  other.zip\r\n" + hash +
                             " *WorkshopVI-Trainer-1.0.3-windows-x64.zip\n";
    CHECK(up::sumFor(sums, "WorkshopVI-Trainer-1.0.3-windows-x64.zip") == hash);
    CHECK(up::sumFor(sums, "other.zip") == "b1faee9d3d1b7e6e9c7a63994f96cc443ef43bce0bb0d7c8d3813236c71f6526");
    CHECK(up::sumFor(sums, "missing.zip").empty());
    CHECK(up::sumFor("\xEF\xBB\xBF" + sums, "other.zip") == up::sumFor(sums, "other.zip"));
}

// workshop-langfile-test FILE...: loads each language file the way the trainer does; fails on an unusable file, a
// line left out for its placeholders, or a file that translates nothing.
static int checkFiles(int argc, char** argv) {
    int bad = 0;
    for (int i = 1; i < argc; ++i) {
        std::string text, why;
        FILE* f = nullptr;
        if (fopen_s(&f, argv[i], "rb") == 0 && f) {
            char buf[65536];
            size_t n;
            while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
            std::fclose(f);
        } else {
            std::cerr << argv[i] << ": can't read\n";
            ++bad;
            continue;
        }
        workshop::LanguageFile lf;
        if (!workshop::parseLanguageFile(text, &lf, &why)) {
            std::cerr << argv[i] << ": " << why << "\n";
            ++bad;
            continue;
        }
        std::cout << argv[i] << ": code " << lf.code << ", " << lf.words.size() << " texts, " << lf.refused << " left out\n";
        if (lf.refused || lf.words.empty()) ++bad;
    }
    return bad ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc > 1) return checkFiles(argc, argv);
    json();
    formats();
    files();
    updates();
    if (g_failures) std::cerr << g_failures << " checks failed\n";
    return g_failures ? 1 : 0;
}
