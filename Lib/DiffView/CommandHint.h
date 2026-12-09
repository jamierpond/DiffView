#pragma once

#include <string>
#include <string_view>

namespace diffview
{
struct CommandHintContext
{
    std::string currentBase;
};

// The command name when the command line holds a name followed by a space,
// so its argument is being typed; empty otherwise.
std::string findCommandTakingArgument(std::string_view typedCommandLine);

std::string describeCommandArgumentHint(std::string_view commandName,
                                        const CommandHintContext& context);
} // namespace diffview
