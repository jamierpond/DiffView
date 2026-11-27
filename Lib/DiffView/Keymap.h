#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace diffview
{
enum class Action
{
    down,
    up,
    top,
    bottom,
    halfPageDown,
    halfPageUp,
    focusTree,
    focusDiff,
    togglePane,
    open,
    nextHunk,
    previousHunk,
    nextFile,
    previousFile,
    nextUnseen,
    previousUnseen,
    nextAnnotation,
    previousAnnotation,
    annotate,
    annotateHunk,
    visual,
    yank,
    deleteAnnotation,
    toggleResolved,
    reply,
    clearResolved,
    changeBase,
    refresh,
    search,
    searchBackward,
    searchNext,
    searchPrevious,
    commentFile,
    generalNote,
    toggleAllFiles,
    toggleFullContext,
    clearFilter,
    toggleTreeSort,
    submitRound,
    commandLine,
    openInEditor,
    openWithSystem,
    pickFiles,
    grepDiffs,
    pickComments,
    toggleFold,
    closeFold,
    openFold,
    closeAllFolds,
    openAllFolds,
    help,
    quit,
    cancel
};

struct Command
{
    Action action = Action::cancel;
    int count = 1;
};

// The action's name in the session log: "next-hunk" for Action::nextHunk.
std::string_view getActionName(Action action);

// A terminal sends Esc as one byte, and the same byte starts Alt+key, so a key
// typed within 50 ms of Esc arrives joined to it as "\x1bk". Returns that k.
std::optional<char> findKeyTypedRightAfterEscape(std::string_view terminalInput);

// Keys are named "j", "G", " " (the leader), "C-d", "Tab", "Enter", "Esc".
class KeyParser
{
public:
    // nullopt while a sequence is pending, or when it meant nothing.
    std::optional<Command> feed(const std::string& key);

    std::string pending() const;

    void reset();

private:
    std::optional<Command> finish(Action action);

    int count = 0;
    std::string prefix;
};
} // namespace diffview
