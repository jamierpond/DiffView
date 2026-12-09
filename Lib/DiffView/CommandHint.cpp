#include "CommandHint.h"

#include <algorithm>

namespace diffview
{
std::string findCommandTakingArgument(std::string_view typedCommandLine)
{
    auto withoutLeadingSpace = typedCommandLine.substr(
        std::min(typedCommandLine.find_first_not_of(' '), typedCommandLine.size()));
    auto space = withoutLeadingSpace.find(' ');

    if (space == std::string_view::npos)
        return {};

    return std::string {withoutLeadingSpace.substr(0, space)};
}

std::string describeCommandArgumentHint(std::string_view commandName,
                                        const CommandHintContext& context)
{
    if (commandName == "base")
        return "branch, tag or commit · name... = merge-base · empty = HEAD · now "
               + context.currentBase;

    return {};
}
} // namespace diffview
