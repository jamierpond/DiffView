#include <CommandHint.h>

#include <NanoTest/NanoTest.h>

using namespace nano;
using namespace diffview;

auto tCommandHintNoSpace =
    test("CommandHint/a command name with no space yet takes no argument") = []
{
    check(findCommandTakingArgument("base").empty());
    check(findCommandTakingArgument("").empty());
};

auto tCommandHintTrailingSpace =
    test("CommandHint/a space after the name starts its argument") = []
{
    check(findCommandTakingArgument("base ") == "base");
    check(findCommandTakingArgument("base develop") == "base");
    check(findCommandTakingArgument("  base main...") == "base");
};

auto tCommandHintBase =
    test("CommandHint/base says what it accepts and what the base is now") = []
{
    auto hint = describeCommandArgumentHint("base", {"develop"});
    check(hint.find("empty = HEAD") != std::string::npos);
    check(hint.find("merge-base") != std::string::npos);
    check(hint.ends_with("now develop"));
};

auto tCommandHintOthers = test("CommandHint/other commands have no hint") = []
{
    check(describeCommandArgumentHint("grep", {"HEAD"}).empty());
    check(describeCommandArgumentHint("filter", {"HEAD"}).empty());
    check(describeCommandArgumentHint("", {"HEAD"}).empty());
};
