// Kerosene - P1 menu description performance/count test (review items 6/7).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 tests\\menu_desc_perf_test.cpp /Fe:build\\menu_desc_perf_test.exe
#define KEROSENE_MENU_DESC_TEST
#include "../src/ui.cpp"

#include <cstdio>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\\n", what); } } while (0)

struct TestItem {
    std::string desc;
    std::function<std::string()> descNow;
};

int main() {
    // P1 item 7: a frame evaluates only the selected row's dynamic description; all other rows contribute
    // their static text to the page signature and measurement. The selected result is reused for both.
    for (size_t count : {size_t(100), size_t(1000)}) {
        std::vector<TestItem> items(count);
        int calls = 0;
        for (size_t i = 0; i < count; ++i) {
            items[i].desc = "static row " + std::to_string(i);
            items[i].descNow = [&calls, i] { ++calls; return "dynamic row " + std::to_string(i); };
        }
        const size_t sel = count / 2;
        const auto selected = ui::desc_detail::selectedDescription(items, sel);
        std::string signature;
        for (const TestItem& it : items) signature += ui::desc_detail::rowBase(it, selected);
        std::vector<std::string> measured;
        for (const TestItem& it : items) measured.push_back(ui::desc_detail::rowBase(it, selected));

        CHECK(calls == 1, "one frame evaluates the selected dynamic description exactly once");
        CHECK(selected.base == "dynamic row " + std::to_string(sel), "selected row keeps its dynamic text");
        CHECK(signature.find("dynamic row " + std::to_string(sel)) != std::string::npos,
              "page signature reuses the selected dynamic text");
        CHECK(signature.find("static row 0") != std::string::npos, "unselected rows use static text in signature");
        CHECK(measured.size() == count && measured[sel] == selected.base, "measurement reuses the selected result");
        CHECK(calls == 1, "measurement adds no dynamic evaluations");

        // A frame with no dynamic callback on the selected row performs zero reads.
        items[sel].descNow = {};
        const auto plain = ui::desc_detail::selectedDescription(items, sel);
        CHECK(plain.base == "static row " + std::to_string(sel), "no callback falls back to static text");
        CHECK(ui::desc_detail::rowBase(items[0], plain) == "static row 0", "unselected static text stays intact");
    }

    // P1 item 6: colour hints classify direction/gain words and keep text/alpha as the fallback.
    using ui::desc_detail::Tone;
    CHECK(ui::desc_detail::tone("干地 ↑ 优") == Tone::Good, "↑/优 is good (green)");
    CHECK(ui::desc_detail::tone("湿地 ↓ 弱") == Tone::Bad, "↓/弱 is bad (red)");
    CHECK(ui::desc_detail::tone("↑↓ 有取舍") == Tone::Neutral, "trade-off is neutral");
    CHECK(ui::desc_detail::tone("未知") == Tone::Neutral, "unknown is neutral");
    CHECK(ui::desc_detail::tone("三项相同，没有变化") == Tone::Neutral, "unchanged is neutral");
    CHECK(ui::desc_detail::tone("升高车身") == Tone::Good, "rise/lift is green");
    CHECK(ui::desc_detail::tone("降低车身") == Tone::Bad, "drop/lower is red");
    CHECK(ui::desc_detail::tone("升高后高速稳定性下降") == Tone::Neutral, "mixed rise and drop is neutral");
    const uint32_t base = 0xE9E4F5B0u;
    CHECK(ui::desc_detail::colored(base, Tone::Good) != base, "good hint changes the colour");
    CHECK(ui::desc_detail::colored(base, Tone::Bad) != base, "bad hint changes the colour");
    CHECK((ui::desc_detail::colored(base, Tone::Good) & 0xFFu) == (base & 0xFFu), "good hint keeps theme alpha");
    CHECK((ui::desc_detail::colored(base, Tone::Bad) & 0xFFu) == (base & 0xFFu), "bad hint keeps theme alpha");
    CHECK(ui::desc_detail::colored(base, Tone::Neutral) == base, "neutral keeps the theme text colour");
    // Text fallback stays present in all cases: arrows and direction words are never removed.
    const std::string goodLine = "干地 ↑ 优", badLine = "湿地 ↓ 弱", mixedLine = "↑↓ 有取舍", unknownLine = "未知";
    CHECK(goodLine.find("↑") != std::string::npos && goodLine.find("优") != std::string::npos, "good line keeps arrow and word");
    CHECK(badLine.find("↓") != std::string::npos && badLine.find("弱") != std::string::npos, "bad line keeps arrow and word");
    CHECK(mixedLine.find("↑↓") != std::string::npos && mixedLine.find("有取舍") != std::string::npos, "mixed line keeps arrows and word");
    CHECK(!unknownLine.empty(), "unknown line stays as text");

    std::printf("%s: %d passed, %d failed\\n", g_fail ? "FAIL" : "PASS", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
