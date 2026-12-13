// The OBS overlay (workshop_overlay.hpp): the JSON, the colours, the requests answered.
#include "workshop_overlay.hpp"

#include <iostream>

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; ++g_failures; } } while (0)

using namespace workshop::overlay;

int main() {
    CHECK(jsonEscape("a\"b\\c\nd") == "a\\\"b\\\\c\\nd");
    CHECK(jsonEscape(std::string("x\x01y", 3)) == "x\\u0001y");
    CHECK(jsonEscape("Ураган") == "Ураган");  // UTF-8 passes through

    const std::string json = panelJson({{"LIVE", 0xFF3B5CFF}, {"> Hurricane  12 s", 0xFFFFFFFF}});
    CHECK(json == "{\"rows\":[{\"t\":\"LIVE\",\"c\":\"#ff3b5c\"},{\"t\":\"> Hurricane  12 s\",\"c\":\"#ffffff\"}]}");
    CHECK(panelJson({}) == "{\"rows\":[]}");

    std::string path;
    CHECK(requestPath("GET /panel.json?t=1 HTTP/1.1\r\nHost: x\r\n\r\n", &path) && path == "/panel.json");
    CHECK(requestPath("GET / HTTP/1.1\r\n", &path) && path == "/");
    CHECK(!requestPath("POST / HTTP/1.1\r\n", &path));
    CHECK(!requestPath("GET", &path));

    const std::string page = answer("GET / HTTP/1.1\r\n\r\n", "{}");
    CHECK(page.rfind("HTTP/1.1 200 OK\r\n", 0) == 0 && page.find("text/html") != std::string::npos && page.find("/panel.json") != std::string::npos);
    const std::string data = answer("GET /panel.json HTTP/1.1\r\n\r\n", "{\"rows\":[]}");
    CHECK(data.find("application/json") != std::string::npos && data.size() > 11 && data.substr(data.size() - 11) == "{\"rows\":[]}");
    CHECK(answer("GET /../secret HTTP/1.1\r\n\r\n", "{}").rfind("HTTP/1.1 404", 0) == 0);
    CHECK(answer("DELETE / HTTP/1.1\r\n\r\n", "{}").rfind("HTTP/1.1 404", 0) == 0);

    if (g_failures) { std::cerr << g_failures << " check(s) failed\n"; return 1; }
    std::cout << "overlay: all checks passed\n";
    return 0;
}
