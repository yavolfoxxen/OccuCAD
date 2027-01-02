// SPDX-License-Identifier: LGPL-2.1-or-later
// Tests the number, name and command text without audio.
#include "../src/understand.h"
#include <cstdio>
using namespace occuvoice;
static int failed = 0;
static void same(const std::string& in, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failed;
    std::printf("FAIL: %s -> \"%s\", expected \"%s\"\n", in.c_str(), got.c_str(), want.c_str());
}
int main() {
    const std::vector<std::string> v = {"width", "wall", "wall_thickness", "boltCount2", "d"};
    const char* e[][2] = {
        {"twelve point five", "12.5"}, {"one hundred and twenty", "120"}, {"one hundred twenty five", "125"},
        {"two fifty", "250"}, {"one two five", "125"}, {"one oh five", "105"}, {"nineteen hundred", "1900"},
        {"one thousand two hundred and three", "1203"}, {"a hundred", "100"}, {"five hundred thousand", "500000"},
        {"point five", "0.5"}, {"nought point zero five", "0.05"}, {"seventeen point zero five", "17.05"},
        {"two point twenty five", "2.25"}, {"three point one four one six", "3.1416"},
        {"five and a half", "5.5"}, {"one hundred and a half", "100.5"}, {"one and three eighths inches", "1.375 in"},
        {"three quarters of an inch", "0.75 in"}, {"half an inch", "0.5 in"}, {"a quarter inch", "0.25 in"},
        {"twenty one thirty seconds", "0.65625"}, {"six foot two", "74 in"}, {"six feet", "72 in"},
        {"five thou", "0.005 in"},
        {"five sixty fourths", "0.078125"}, {"twenty one sixty fourths of an inch", "0.328125 in"}, {"sixty three sixty fourths", "0.984375"},
        {"one and a sixty fourth inches", "1.015625 in"}, {"five sixty four", "564"}, {"an inch", "1 in"}, {"an inch and a half", "1.5 in"},
        {"two inches and three eighths", "2.375 in"}, {"a foot", "12 in"}, {"a foot and a half", "18 in"},
        {"two feet three and a half inches", "27.5 in"}, {"five foot six and three quarters", "66.75 in"}, {"a thirty second of an inch", "0.03125 in"},
        {"an inch plus a quarter inch", "1 in + 0.25 in"}, {"a sixteenth of an inch", "0.0625 in"}, {"point zero zero five inches", "0.005 in"},
        {"ten thou", "0.01 in"}, {"an inch and", "?"}, {"ten millimeters and a half", "?"}, {"twenty five millimetres", "25 mm"}, {"minus thirty degrees", "-30 deg"},
        {"width", "width"}, {"half of the width", "0.5 * width"}, {"ten over half of the width", "10 / (0.5 * width)"},
        {"twice wall thickness plus one", "(2 * wall_thickness) + 1"}, {"wall plus two", "wall + 2"},
        {"bolt count two times three", "boltCount2 * 3"}, {"dee over two", "d / 2"}, {"pi times width", "pi * width"},
        {"square root of two", "sqrt(2)"}, {"width squared", "width^2"}, {"two millimeters squared", "(2 mm)^2"},
        {"minus width minus minus four", "-width - -4"},
        {"zero", "0"}, {"point", "?"}, {"", "?"}, {"five five plus", "?"}, {"hello", "?"}, {"point twelve hundred", "?"}};
    for (const auto& t : e) { std::string x; same(t[0], wordsToExpr(t[0], v, x) ? x : "?", t[1]); }
    same("wall thickness", wordsToName("wall thickness"), "wall_thickness");
    same("bolt two", wordsToName("bolt two"), "bolt_2");
    same("two bolt", wordsToName("two bolt"), "two_bolt");
    same("whole depth", wordsToName("whole depth"), "hole_depth");
    same("pi", wordsToName("pi"), "pi_1");
    same("maker's mark", wordsToName("maker's mark"), "makers_mark");
    const Commands k = {{"line", "line"}, {"circle", "circle"}, {"three point circle", "circle3"}, {"extrude", "pad"}, {"move solid", "move_solid"}, {"fewer points", "scan_thin"}, {"delete points", "scan_delete"}, {"undo", "undo"}, {"point", "point"}};
    const char* c[][2] = {{"line", "line,,"}, {"draw a circle", "circle,,"}, {"circle tool", "circle,,"}, {"three point circle", "circle3,,"},
        {"extrude ten millimeters", "pad,,10 mm"}, {"extrude wall thickness times two", "pad,,wall_thickness * 2"}, {"undo", "undo,,"},
        {"set width to forty", "var.set,width,40"}, {"hole depth equals width over two", "var.set,hole_depth,width / 2"},
        {"new variable gap is one point five", "var.set,gap,1.5"}, {"bolt count two equals four", "var.set,boltCount2,4"},
        {"make a point", "point,,"}, {"hello", "?"}, {"set width to", "?"},
        {"move solid", "move_solid,,"}, {"move solid eight", "?"}, {"fewer points two", "scan_thin,,2"}, {"delete points two", "?"}};
    for (const auto& t : c) { Command x; same(t[0], wordsToCommand(t[0], v, k, x) ? x.id + "," + x.name + "," + x.expr : "?", t[1]); }
    const Commands t2 = {{"box", "rect"}, {"slot", "slot"}, {"cylinder", "cylinder"}, {"sphere", "sphere"}, {"chamfer", "chamfer"}, {"fillet", "fillet"}, {"circle", "circle"}, {"offset", "offset"}, {"center box", "rect_center"}};
    const std::vector<std::string> v2 = {"width", "height", "radius"};
    const char* d[][2] = {{"box forty by twenty", "rect|40|20"}, {"draw a box forty by twenty millimeters", "rect|40 mm|20 mm"}, {"box two by three inches", "rect|2 in|3 in"},
        {"box width by three inches", "rect|width|3 in"}, {"box two millimeters by three inches", "rect|2 mm|3 in"}, {"box two by three inches plus one", "rect|2|3 in + 1"},
        {"box an inch and a half by three quarters of an inch", "rect|1.5 in|0.75 in"}, {"box one by width", "rect|1|width"},
        {"center box ten and a half by width divided by two", "rect_center|10.5|width / 2"}, {"box width by height", "rect|width|height"},
        {"box ten", "rect|10|"}, {"box width ten height five", "rect|10|5"}, {"box height five and width ten", "rect|10|5"},
        {"box length ten width five", "rect|10|5"}, {"slot thirty by eight", "slot|30|8"}, {"slot length thirty width eight", "slot|30|8"},
        {"cylinder radius ten height thirty", "cylinder|10|30"}, {"cylinder height thirty radius ten", "cylinder|10|30"},
        {"cylinder diameter twenty height thirty", "cylinder|20 / 2|30"}, {"cylinder diameter width plus one height two", "cylinder|(width + 1) / 2|2"},
        {"cylinder radius", "cylinder|radius|"}, {"cylinder ten by thirty", "cylinder|10|30"}, {"chamfer two by three", "chamfer|2|3"}, {"chamfer two", "chamfer|2|"}, {"fillet two by five", "fillet|2|5"}, {"fillet two", "fillet|2|"}, {"circle radius ten", "circle|10 * 2|"},
        {"circle diameter ten", "circle|10|"}, {"sphere diameter ten", "sphere|10 / 2|"}, {"offset three", "offset|3|"},
        {"offset three by four", "?"}, {"circle three by four", "?"}, {"box forty by", "?"}, {"box by forty", "?"}, {"box height five", "?"},
        {"box one by two by three", "?"}};
    for (const auto& t : d) { Command x; same(t[0], wordsToCommand(t[0], v2, t2, x) ? x.id + "|" + x.expr + "|" + x.expr2 : "?", t[1]); }
    const Commands t3 = {{"box", "box"}, {"cylinder", "cylinder"}};
    const char* d3[][2] = {{"box sixty by forty by twenty", "60|40|20"}, {"make a box two by three by four inches", "2 in|3 in|4 in"},
        {"box two millimeters by three by four inches", "2 mm|3|4 in"}, {"box width by three by height", "width|3|height"}, {"box sixty by forty", "60|40|"},
        {"box sixty", "60||"}, {"box width sixty depth forty height twenty", "60|40|20"}, {"box length sixty by width forty and height twenty", "60|40|20"},
        {"box width sixty height twenty", "60||20"}, {"box depth forty and width sixty", "60|40|"}, {"box height twenty width sixty", "60||20"}, {"box ten and a half by width divided by two by four", "10.5|width / 2|4"},
        {"box one by two by three by four", "?"}, {"box one by two by", "?"}, {"box height five", "?"}, {"cylinder one by two by three", "?"}};
    for (const auto& t : d3) { Command x; same(t[0], wordsToCommand(t[0], v2, t3, x) ? x.expr + "|" + x.expr2 + "|" + x.expr3 : "?", t[1]); }
    const char* h[][2] = {{"set antenna to for", "antenna,4"}, {"new variable gizmo is width over too", "gizmo,width / 2"},
        {"variable table equals one hundred", "table,100"}, {"set the bolt count two to three", "boltCount2,3"},
        {"set to three", "?"}, {"please go to three", "?"}, {"set antenna to hello", "?"}, {"set", "?"}, {"", "?"}};
    for (const auto& t : h) {
        const Understood u = understand(Mode::Command, {"", t[0], 0}, v, k);
        same(t[0], u.ok ? u.command.name + "," + u.command.expr : "?", t[1]);
    }
    // With an open number pad: a number, "okay" or "cancel". Without one: a command, or a number alone.
    struct { Mode mode; const char* words; double loss; const char* want; } n[] = {
        {Mode::Value, "twenty", 0, "value,20"}, {Mode::Value, "an inch and a half", 0, "value,1.5 in"}, {Mode::Value, "width over two", 0, "value,width / 2"},
        {Mode::Value, "zero", 0, "value,0"}, {Mode::Value, "okay", 0, "ok,"}, {Mode::Value, "o k", 1, "ok,"}, {Mode::Value, "okay", 5, "?"}, {Mode::Value, "cancel", 5, "cancel,"},
        {Mode::Value, "circle", 0, "?"}, {Mode::Value, "undo", 0, "?"}, {Mode::Value, "twenty", 9, "?"}, {Mode::Value, "", 0, "?"},
        {Mode::Size, "twenty", 0, "value,20"}, {Mode::Size, "minus five", 0, "value,-5"}, {Mode::Size, "circle twenty", 0, "circle,20"}, {Mode::Size, "circle", 0, "circle,"},
        {Mode::Size, "undo", 0, "undo,"}, {Mode::Size, "set width to forty", 0, "var.set,40"}, {Mode::Size, "twenty", 9, "?"}, {Mode::Size, "hello", 0, "?"},
        {Mode::Command, "twenty", 0, "?"}, {Mode::Command, "circle twenty", 0, "circle,20"}};
    for (const auto& t : n) {
        const Understood u = understand(t.mode, {t.words, t.loss > 3 ? "hum" : t.words, t.loss}, v, k);
        same(t.words, u.ok ? u.command.id + "," + u.command.expr : "?", t.want);
    }
    const char* z[][2] = {{"ten millimeters forty five degrees", "=10 mm|angle=45"}, {"ten forty five degrees", "=10|angle=45"}, {"five forty five degrees", "=5|angle=45"},
        {"twenty five forty five degrees", "=25|angle=45"}, {"ten millimeters at an angle of forty five", "=10 mm|angle=45"}, {"length ten angle minus thirty", "length=10|angle=-30"},
        {"ten millimeters minus forty five degrees", "=10 mm|angle=-45"}, {"ten millimeters at ninety degrees", "=10 mm|angle=90"}, {"angle sixty and length ten inches", "angle=60|length=10 in"},
        {"one hundred twenty degrees", "angle=120"}, {"forty by twenty", "=40|=20"}, {"two by three inches", "=2 in|=3 in"}, {"two millimeters by three inches", "=2 mm|=3 in"},
        {"forty millimeters twenty millimeters", "=40 mm|=20 mm"}, {"width forty height twenty", "width=40|height=20"}, {"depth twenty width forty", "depth=20|width=40"}, {"width by height", "=width|=height"},
        {"radius ten", "radius=10"}, {"radius", "=radius"}, {"diameter twenty five millimeters", "diameter=25 mm"}, {"twenty", "=20"}, {"ten and a half", "=10.5"}, {"ten and a half by width divided by two", "=10.5|=width / 2"},
        {"thirty by ninety degrees by eight", "=30|angle=90|=8"}, {"an inch and a half at twenty two point five degrees", "=1.5 in|angle=22.5"}, {"width plus five forty five degrees", "=width + 5|angle=45"},
        {"diameter five depth twelve", "diameter=5|depth=12"}, {"depth twelve and diameter five", "depth=12|diameter=5"}, {"thickness two", "thickness=2"}, {"pitch one point five turns six", "pitch=1.5|turns=6"},
        {"module two teeth twenty four thickness ten", "module=2|teeth=24|thickness=10"}, {"count six distance twenty millimeters", "count=6|distance=20 mm"}, {"size eight border three gap one", "size=8|border=3|gap=1"},
        {"two fifty", "=250"}, {"ten twenty", "?"}, {"one by two by three by four", "?"}, {"forty by", "?"}, {"by forty", "?"}, {"length thirty degrees", "?"}, {"angle", "?"}, {"", "?"}, {"hello", "?"}};
    for (const auto& t : z) {
        std::vector<Size> s;
        std::string got;
        if (!wordsToSizes(t[0], v2, s)) got = "?";
        for (const auto& x : s) got += (got.empty() ? "" : "|") + x.name + "=" + x.expr;
        same(t[0], got, t[1]);
        const Understood u = understand(Mode::Shape, {t[0], t[0], 0}, v2, k);
        same(t[0], u.ok ? u.command.id : "?", s.empty() ? "?" : "sizes");
    }
    struct { const char *words, *want; } y[] = {{"circle", "circle||"}, {"undo", "undo||"}, {"line ten millimeters forty five degrees", "line|10 mm|45"}, {"line length ten angle thirty", "line|10|30"},
        {"line ten", "line|10|"}, {"line forty five degrees", "?"}, {"line ten by twenty", "?"}, {"line radius ten", "?"}, {"set width to forty", "var.set|40|"}};
    for (const auto& t : y) {
        const Understood u = understand(Mode::Shape, {t.words, t.words, 0}, v, k);
        same(t.words, u.ok ? u.command.id + "|" + u.command.expr + "|" + u.command.expr2 : "?", t.want);
    }
    const Commands t4 = {{"hole", "hole"}, {"screw post", "screw_post"}, {"shell", "shell"}, {"fillet", "fillet"}, {"extrude", "pad"}, {"cut", "pocket"}, {"gear", "gear"}, {"helix", "helix"}, {"line pattern", "linear3d"}, {"offset", "offset"}};
    const char* d4[][2] = {{"hole diameter five depth twelve", "hole|5|12|"}, {"hole radius three depth twelve", "hole|3 * 2|12|"}, {"hole depth twelve diameter five", "hole|5|12|"}, {"hole five by twelve", "hole|5|12|"}, {"hole five", "hole|5||"},
        {"hole depth twelve", "?"}, {"screw post height ten", "screw_post|10||"}, {"shell thickness two", "shell|2||"}, {"fillet radius three", "fillet|3||"}, {"extrude height ten millimeters", "pad|10 mm||"}, {"cut depth five", "pocket|5||"},
        {"gear module two teeth twenty height ten", "gear|2|20|10"}, {"helix pitch five turns three", "helix|5|3|"}, {"line pattern count four distance twenty", "linear3d|4|20|"}, {"shell radius two", "?"}, {"offset thickness two", "?"}};
    for (const auto& t : d4) { Command x; same(t[0], wordsToCommand(t[0], v2, t4, x) ? x.id + "|" + x.expr + "|" + x.expr2 + "|" + x.expr3 : "?", t[1]); }
    // The pad of a tool: one number without a name stays a value.
    struct { const char *words, *want; } q[] = {{"twenty", "value,20,0"}, {"forty five degrees", "value,45 deg,0"}, {"okay", "ok,,0"}, {"cancel", "cancel,,0"}, {"diameter five", "sizes,,1"},
        {"diameter five depth twelve", "sizes,,2"}, {"forty by twenty by ten", "sizes,,3"}, {"circle", "?"}, {"undo", "?"}, {"hello", "?"}};
    for (const auto& t : q) {
        const Understood u = understand(Mode::PadSizes, {t.words, t.words, 0}, v2, k);
        same(t.words, u.ok ? u.command.id + "," + u.command.expr + "," + std::to_string(u.sizes.size()) : "?", t.want);
    }
    // One word alone that the model hears almost correctly. The loss is too large for the other rules.
    const Commands t5 = {{"delete", "delete"}, {"undo", "undo"}, {"okay", "ok"}, {"select", "select"}, {"circle", "circle"}, {"mirror", "mirror2d"}, {"slot", "slot"}, {"line", "line"}, {"sweep", "sweep"}, {"shell", "shell"}, {"lid", "lid"}, {"trim", "trim"}, {"thread", "thread"}, {"remove", "delete"}};
    const char* w[][2] = {{"delight", "delete"}, {"delights", "?"}, {"eight", "?"}, {"weight", "?"}, {"the light", "delete"}, {"deleted", "delete"}, {"delayed", "delete"}, {"dilate", "delete"}, {"selects", "select"}, {"cercle", "circle"}, {"sleep", "sweep"}, {"three", "?"}, {"thirty", "?"}, {"removed", "delete"},
        {"salt", "slot"}, {"the lid", "?"}, {"hello", "?"}, {"like", "?"}, {"mine", "?"}, {"oh", "?"}, {"", "?"}, {"yes please", "?"}, {"try", "?"}, {"light", "?"}};
    for (const auto& t : w) {
        const Understood u = understand(Mode::Size, {"", t[0], 0}, v, t5);
        same(t[0], u.ok ? u.command.id : "?", t[1]);
    }
    {
        Understood u = understand(Mode::Command, {"delete", "delight", 8}, v, t5);
        same("delete with a loss of 8", u.ok ? u.command.id : "?", "delete");
        u = understand(Mode::Size, {"eight", "delight", 6}, v, t5);
        same("delight, not eight", u.ok ? u.command.id : "?", "delete");
        u = understand(Mode::Size, {"eight", "ate", 6}, v, t5);
        same("eight", u.ok ? u.command.id + u.command.expr : "?", "value8");
        u = understand(Mode::Value, {"", "okey", 0}, v, t5);
        same("okey", u.ok ? u.command.id : "?", "ok");
        u = understand(Mode::Value, {"", "delight", 0}, v, t5);
        same("delight at the pad", u.ok ? u.command.id : "?", "?");
        u = understand(Mode::Name, {"", "delight", 0}, v, t5);
        same("a name", u.text, "delight");
    }
    std::printf(failed ? "%d tests failed\n" : "All phrase tests passed\n", failed);
    return failed != 0;
}
