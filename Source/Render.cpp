#include "RenderParts.h"
#include "Viewer.h"

#include <CommandHint.h>
#include <Highlight.h>
#include <IntraLine.h>
#include <Text.h>

#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/terminal.hpp>

#include <algorithm>
#include <array>
#include <cstdint>

namespace diffview
{
using namespace ftxui;
using ftxui::text; // not the TextBuffer namespace

namespace
{
Color statusColor(FileStatus status)
{
    switch (status)
    {
        case FileStatus::added:
        case FileStatus::untracked:
            return Color::Green;
        case FileStatus::deleted:
            return Color::Red;
        case FileStatus::unchanged:
            return Color::Default;
        case FileStatus::renamed:
            return Color::Cyan;
        case FileStatus::modified:
            break;
    }

    return Color::Yellow;
}

// Not std::hash: an agent keeps its colour on every platform and build.
std::uint32_t hashFnv1a(std::string_view text)
{
    constexpr auto offsetBasis = std::uint32_t {2166136261u};
    constexpr auto prime = std::uint32_t {16777619u};
    auto hash = offsetBasis;

    for (auto c: text)
        hash = (hash ^ static_cast<unsigned char>(c)) * prime;

    return hash;
}

Color authorColor(const std::string& author)
{
    if (author == reviewerName)
        return Color::Yellow;

    static const auto palette = std::array<Color, 6> {Color::Cyan,
                                                      Color::Magenta,
                                                      Color::BlueLight,
                                                      Color::RGB(255, 175, 95),
                                                      Color::RGB(175, 135, 255),
                                                      Color::RGB(95, 215, 175)};
    return palette[hashFnv1a(author) % palette.size()];
}

std::string describePlace(const Annotation& note)
{
    if (note.path.empty())
        return "general";
    if (note.fileLevel)
        return "whole file";

    return lineLabel(note);
}

std::string describeThread(const Annotation& note)
{
    auto label =
        "┌─ comment #" + std::to_string(note.id) + " · " + describePlace(note);

    if (note.draft)
        label += " · draft";
    else
        label += " · submitted " + roundLabel(note.round).substr(6);

    if (auto owner = findOwner(note); !owner.empty())
        label += " · @" + owner;
    if (note.resolved)
        label += " · resolved";
    if (note.stale)
        label += " · stale: its lines left the diff";

    return label;
}

std::string findAuthor(const Annotation& note, int reply)
{
    if (reply < 0)
        return reviewerName;

    const auto& author = note.replies[static_cast<std::size_t>(reply)].author;
    return author.empty() ? "?" : author;
}

std::string describeWhen(const Annotation& note, int reply)
{
    if (reply < 0)
        return {};

    const auto& said = note.replies[static_cast<std::size_t>(reply)];
    auto when = std::string {};

    // "2026-10-18 19:56" without the year.
    if (said.time.size() > 5)
        when = "  " + said.time.substr(5);
    if (said.fresh)
        when += " · draft";

    return when;
}

std::string describeKeys(const Annotation& note)
{
    if (note.replies.empty())
        return " Enter edit · R reply";

    return " Enter reply · c edit";
}

// A dark background rather than inverted, so +/- colours stay readable.
const auto selectionBackground = Color::RGB(38, 58, 96);

const auto addedCursorRowBackground = Color::RGB(28, 70, 42);
const auto removedCursorRowBackground = Color::RGB(86, 32, 38);
} // namespace

Color cursorBackground(bool focused)
{
    return focused ? Color::RGB(58, 62, 84) : Color::RGB(40, 42, 54);
}

Element cursorLine(Element line, bool focused)
{
    return std::move(line) | bgcolor(cursorBackground(focused));
}

std::string padLeft(const std::string& text, int width)
{
    auto length = static_cast<int>(text.size());
    return length >= width
               ? text
               : std::string(static_cast<std::size_t>(width - length), ' ') + text;
}

namespace
{

std::string lineNumber(int number)
{
    return padLeft(number > 0 ? std::to_string(number) : std::string {}, 5);
}

int scrollFor(int cursor, int top, int height, int count)
{
    if (height <= 0)
        return 0;

    auto margin = std::min(3, height / 4);

    if (cursor < top + margin)
        top = cursor - margin;

    if (cursor >= top + height - margin)
        top = cursor - height + margin + 1;

    return std::clamp(top, 0, std::max(0, count - height));
}

Element withMatch(const std::string& text, std::size_t start, std::size_t length)
{
    if (start >= text.size())
        return ftxui::text(text);

    length = std::min(length, text.size() - start);
    return hbox({ftxui::text(text.substr(0, start)),
                 ftxui::text(text.substr(start, length)) | bgcolor(Color::Yellow)
                     | color(Color::Black),
                 ftxui::text(text.substr(start + length))});
}

Color tokenColor(TokenKind kind)
{
    switch (kind)
    {
        case TokenKind::keyword:
            return Color::RGB(255, 123, 114);
        case TokenKind::function:
            return Color::RGB(210, 168, 255);
        case TokenKind::type:
        case TokenKind::namespaceName:
        case TokenKind::number:
        case TokenKind::preprocessor:
            return Color::RGB(121, 192, 255);
        case TokenKind::string:
            return Color::RGB(165, 214, 255);
        case TokenKind::comment:
            return Color::RGB(139, 148, 158);
        case TokenKind::plain:
        case TokenKind::punctuation:
            break;
    }

    return Color::RGB(230, 237, 243);
}

struct LineTheme
{
    std::optional<Color> rowBackground;
    std::optional<Color> gutterBackground;
    std::optional<Color> changedBackground;
    Color marker = Color::Default;
};

LineTheme findLineTheme(LineKind kind)
{
    switch (kind)
    {
        case LineKind::added:
            return {.rowBackground = Color::RGB(18, 48, 30),
                    .gutterBackground = Color::RGB(22, 66, 38),
                    .changedBackground = Color::RGB(30, 96, 50),
                    .marker = Color::RGB(126, 231, 135)};
        case LineKind::removed:
            return {.rowBackground = Color::RGB(60, 22, 26),
                    .gutterBackground = Color::RGB(84, 30, 36),
                    .changedBackground = Color::RGB(120, 40, 46),
                    .marker = Color::RGB(255, 161, 152)};
        case LineKind::context:
            break;
    }

    return {};
}

Elements renderTreeChangeCounts(const FileDiff& file)
{
    return {text(" +" + std::to_string(file.added)) | color(Color::Green) | dim,
            text(" -" + std::to_string(file.removed) + " ") | color(Color::Red)
                | dim};
}

std::string describeFileHeaderTitle(const FileDiff& file)
{
    if (file.path.empty())
        return "General notes";

    if (file.status == FileStatus::unchanged)
        return file.path + "  unchanged";

    auto title = describePathWithRename(file) + "  " + statusLetter(file.status);

    if (!file.binary)
        title +=
            "  +" + std::to_string(file.added) + " -" + std::to_string(file.removed);

    return title;
}
} // namespace

void insertPathBeforeRename(Elements& parts,
                            std::size_t nameIndex,
                            const FileDiff& file,
                            int width)
{
    constexpr auto renameArrow = " → ";
    constexpr auto narrowestReadablePathBeforeRename = 4;

    auto rowWithoutPathBeforeRename = hbox(parts);
    rowWithoutPathBeforeRename->ComputeRequirement();
    auto room = width - rowWithoutPathBeforeRename->requirement().min_x
                - codepointCount(renameArrow);

    if (room < narrowestReadablePathBeforeRename)
        return;

    auto shown = fitPathToWidth(describePathBeforeRenameFromNewFolder(file), room);
    auto nameAt = parts.begin() + static_cast<std::ptrdiff_t>(nameIndex);
    parts.insert(nameAt, {text(shown) | dim, text(renameArrow) | dim});
}

// The search match's yellow wins over the changed span's background.
Element highlightText(const std::string& text,
                      const std::vector<Token>& tokens,
                      std::optional<TextRange> changed,
                      std::optional<Color> changedBackground,
                      std::optional<TextRange> match)
{
    auto cuts = std::vector<std::size_t> {0, text.size()};

    for (const auto& token: tokens)
    {
        cuts.push_back(token.start);
        cuts.push_back(token.start + token.length);
    }

    for (const auto& range: {changed, match})
    {
        if (!range)
            continue;

        cuts.push_back(range->start);
        cuts.push_back(range->end);
    }

    for (auto& cut: cuts)
        cut = std::min(cut, text.size());

    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());

    auto pieces = Elements {};
    auto token = tokens.begin();

    for (auto i = std::size_t {1}; i < cuts.size(); ++i)
    {
        auto start = cuts[i - 1];

        while (token != tokens.end() && token->start + token->length <= start)
            ++token;

        auto kind = TokenKind::plain;

        if (token != tokens.end() && token->start <= start)
            kind = token->kind;

        auto piece = ftxui::text(text.substr(start, cuts[i] - start));

        if (match && match->contains(start))
            piece = piece | bgcolor(Color::Yellow) | color(Color::Black);
        else if (changed && changedBackground && changed->contains(start))
            piece = piece | bgcolor(*changedBackground) | color(tokenColor(kind));
        else
            piece = piece | color(tokenColor(kind));

        pieces.push_back(piece);
    }

    return hbox(std::move(pieces));
}

namespace
{
std::string modeName(vim::Mode mode)
{
    switch (mode)
    {
        case vim::Mode::insert:
            return " INSERT ";
        case vim::Mode::command:
            return " COMMAND ";
        case vim::Mode::search:
            return " SEARCH ";
        case vim::Mode::normal:
            break;
    }

    return " NORMAL ";
}

} // namespace

Element Viewer::render()
{
    auto terminal = Terminal::Size();
    auto treeWidth = std::clamp(terminal.dimx * 3 / 10, 20, 50);
    auto bodyHeight = std::max(1, terminal.dimy - 2); // pane title + status bar
    auto diffWidth = std::max(10, terminal.dimx - treeWidth - 1);

    auto wantedWrap = std::max(10, diffWidth - 13); // less the "          │ " gutter

    if (wantedWrap != wrapWidth)
    {
        wrapWidth = wantedWrap;
        rebuildRows();
    }

    treeHeight = bodyHeight;
    diffHeight = bodyHeight + 1; // no title row: the file header is a row

    auto main = vbox(
        {hbox({renderTree(treeWidth, bodyHeight) | size(WIDTH, EQUAL, treeWidth),
               separator(),
               renderDiff(diffWidth, diffHeight) | flex})
             | flex,
         prompt != Prompt::none ? renderPrompt() : renderStatus()});

    if (modal == Modal::none)
        return main;

    return dbox({main, renderModal() | clear_under | center});
}

Element Viewer::renderTree(int width, int height)
{
    treeTop =
        scrollFor(treeCursor, treeTop, height, static_cast<int>(treeRows.size()));
    auto now = nowMs();
    auto lines = Elements {};

    lines.push_back(text(describeFileListTitle()) | bold
                    | (focus == Pane::tree ? inverted : dim));

    if (!loaded)
        lines.push_back(text(" loading…") | dim);
    else if (treeRows.empty())
        lines.push_back(text(" no changes vs " + describeBase()) | dim);

    auto end = std::min(static_cast<int>(treeRows.size()), treeTop + height);

    for (auto i = treeTop; i < end; ++i)
    {
        const auto& row = treeRows[static_cast<std::size_t>(i)];
        auto indent = std::string(static_cast<std::size_t>(row.depth * 2), ' ');
        auto parts = Elements {text(" " + indent)};

        if (row.isDirectory)
        {
            auto unseenInside = false;
            auto recentInside = false;

            if (!row.expanded)
                for (const auto& file: files)
                    if (file.path.starts_with(row.path + "/"))
                    {
                        unseenInside = unseenInside || tracker.isUnseen(file.path);
                        recentInside =
                            recentInside
                            || tracker.isRecent(file.path, now, recentWindowMs);
                    }

            parts.push_back(text(row.expanded ? "▾ " : "▸ ") | dim);
            parts.push_back(text(row.name + "/") | color(Color::Blue));

            if (recentInside)
                parts.push_back(text(" ◆") | color(Color::Magenta));
            if (unseenInside)
                parts.push_back(text(" ●") | color(Color::Cyan));
        }
        else
        {
            if (row.path.empty())
            {
                auto notes = countOpenGeneralNotes();
                parts.push_back(text("◆ General (" + std::to_string(notes) + ")")
                                | color(Color::Yellow));
                auto line = hbox(std::move(parts));

                if (i == treeCursor)
                    line = cursorLine(line, focus == Pane::tree);

                lines.push_back(line);
                continue;
            }

            parts = renderTreeFileParts(std::move(parts), row, width, now);
        }

        auto line = hbox(std::move(parts));

        if (i == treeCursor)
            line = cursorLine(line, focus == Pane::tree);

        lines.push_back(line | size(WIDTH, LESS_THAN, width + 1));
    }

    return vbox(std::move(lines)) | flex;
}

Elements Viewer::renderFileMarkers(const std::string& path, std::int64_t now)
{
    auto markers = Elements {};

    if (tracker.isRecent(path, now, recentWindowMs))
        markers.push_back(text(" ◆") | color(Color::Magenta));

    if (tracker.isUnseen(path))
        markers.push_back(text(" ●") | color(Color::Cyan));

    if (auto comments = countOpenComments(path); comments > 0)
        markers.push_back(text(" ✎" + std::to_string(comments))
                          | color(Color::Yellow));

    return markers;
}

Elements Viewer::renderTreeFileParts(Elements parts,
                                     const TreeRow& row,
                                     int width,
                                     std::int64_t now)
{
    auto file = changedFile(row.path);
    auto letter = file ? statusLetter(file->get().status) : ' ';

    parts.push_back(
        text(std::string(1, letter) + " ")
        | color(file ? statusColor(file->get().status) : Color::Default));

    auto nameIndex = parts.size();
    auto name = text(row.name);

    if (tracker.isRecent(row.path, now, recentWindowMs))
        name = name | color(Color::Magenta) | bold;

    parts.push_back(name);
    std::ranges::move(renderFileMarkers(row.path, now), std::back_inserter(parts));
    parts.push_back(filler());

    if (!file)
        return parts;

    if (!file->get().binary)
        std::ranges::move(renderTreeChangeCounts(file->get()),
                          std::back_inserter(parts));

    if (!file->get().pathBeforeRename.empty())
        insertPathBeforeRename(parts, nameIndex, file->get(), width);

    return parts;
}

Element Viewer::renderDiff(int width, int height)
{
    auto lines = Elements {};

    if (!selectedFile())
        return vbox(std::move(lines)) | flex;

    if (!editing)
    {
        diffTop =
            scrollFor(diffCursor, diffTop, height, static_cast<int>(rows.size()));
        auto end = std::min(static_cast<int>(rows.size()), diffTop + height);

        for (auto i = diffTop; i < end; ++i)
            lines.push_back(renderRow(rows[static_cast<std::size_t>(i)], i, width));

        return vbox(std::move(lines)) | flex;
    }

    auto count = static_cast<int>(rows.size());
    auto target = editorTarget();
    drawnTarget = target;
    auto boxAt = std::min(diffCursor + 1, count);

    auto pastComments = [&](int index)
    {
        while (index < count && rows[static_cast<std::size_t>(index)].annotation != 0
               && rows[static_cast<std::size_t>(index)].kind != RowKind::line)
            ++index;

        return index;
    };

    auto hiddenReply = -1;

    if (editingId != 0)
    {
        for (auto i = 0; i < count; ++i)
            if (rows[static_cast<std::size_t>(i)].annotation == editingId)
            {
                boxAt = i;
                break;
            }
    }
    else if (replyCommentId)
    {
        if (auto* note = annotation(*replyCommentId))
            if (auto pending = findPendingReply(*note))
                hiddenReply = static_cast<int>(*pending);

        for (auto i = 0; i < count; ++i)
            if (rows[static_cast<std::size_t>(i)].annotation == replyCommentId
                && rows[static_cast<std::size_t>(i)].kind
                       == RowKind::annotationBottom)
                boxAt = i;
    }
    else if (pendingAnnotation && pendingAnnotation->fileLevel)
    {
        boxAt = pastComments(1);
    }
    else if (target)
    {
        for (auto i = 0; i < count; ++i)
            if (rows[static_cast<std::size_t>(i)].kind == RowKind::line
                && rows[static_cast<std::size_t>(i)].flat == target->last)
                boxAt = i + 1;

        boxAt = pastComments(boxAt);
    }

    // Row indices, -1 for the box.
    auto items = std::vector<int> {};
    auto boxItem = 0;
    auto firstTargetItem = -1;

    for (auto i = 0; i <= count; ++i)
    {
        if (i == boxAt)
        {
            boxItem = static_cast<int>(items.size());
            items.push_back(-1);
        }

        if (i == count)
            break;

        const auto& row = rows[static_cast<std::size_t>(i)];

        if (editingId != 0 && row.annotation == editingId)
            continue;

        if (hiddenReply >= 0 && row.annotation == replyCommentId
            && row.reply == hiddenReply)
            continue;

        if (target && firstTargetItem < 0 && row.kind == RowKind::line
            && row.flat == target->first)
            firstTargetItem = static_cast<int>(items.size());

        items.push_back(i);
    }

    auto boxHeight = std::min(editorHeight(width), std::max(3, height - 1));

    auto top = 0;

    while (top < static_cast<int>(items.size())
           && items[static_cast<std::size_t>(top)] >= 0
           && items[static_cast<std::size_t>(top)] < diffTop)
        ++top;

    // Only on open: yanking back to the target on every key felt like losing
    // control.
    if (editorJustOpened)
    {
        if (firstTargetItem >= 0 && firstTargetItem < top)
            top = std::max(0, firstTargetItem - 1);

        if (boxItem < top)
            top = std::max(0, boxItem - 1);

        if (boxItem - top + boxHeight > height)
            top = std::max(0, boxItem - (height - boxHeight));

        editorJustOpened = false;
    }
    else if (boxItem - top + boxHeight > height && boxHeight <= height)
    {
        top = std::max(0, boxItem - (height - boxHeight));
    }

    if (items[static_cast<std::size_t>(top)] >= 0)
        diffTop = items[static_cast<std::size_t>(top)];

    auto used = 0;

    for (auto k = top; k < static_cast<int>(items.size()) && used < height; ++k)
    {
        auto index = items[static_cast<std::size_t>(k)];

        if (index < 0)
        {
            lines.push_back(renderEditor(width, std::min(boxHeight, height - used)));
            used += boxHeight;
            continue;
        }

        lines.push_back(
            renderRow(rows[static_cast<std::size_t>(index)], index, width));
        ++used;
    }

    return vbox(std::move(lines)) | flex;
}

std::optional<LineRange> Viewer::editorTarget() const
{
    auto selected = selectedFile();

    if (!selected)
        return std::nullopt;

    const auto& file = selected->get();

    if (editingId != 0 || replyCommentId)
    {
        auto id = editingId != 0 ? editingId : replyCommentId.value_or(0);

        for (const auto& note: annotations)
            if (note.id == id && !note.stale)
                return findAnchor(note, file);

        return std::nullopt;
    }

    return pendingAnnotation ? findAnchor(*pendingAnnotation, file) : std::nullopt;
}

int Viewer::editorHeight(int width)
{
    editor.setWrapWidth(std::max(1, width - 2));
    auto textRows = static_cast<int>(editor.visualRows().size());
    return std::max(3, textRows) + 3; // borders and the mode/command line
}

Element Viewer::renderEditor(int width, int boxHeight)
{
    editor.setWrapWidth(std::max(1, width - 2));

    const auto& lines = editor.lines();
    auto visual = editor.visualRows();
    auto cursorRow = editor.cursorVisualRow();
    auto cursorColumn = editor.cursorVisualColumn();
    auto body = Elements {};

    for (auto r = 0; r < static_cast<int>(visual.size()); ++r)
    {
        const auto& piece = visual[static_cast<std::size_t>(r)];
        auto textOfRow = lines[static_cast<std::size_t>(piece.line)].substr(
            static_cast<std::size_t>(piece.start),
            static_cast<std::size_t>(piece.end - piece.start));
        textOfRow = displayable(textOfRow);

        if (auto match = editor.searchMatch(); match && match->row == piece.line
                                               && match->column >= piece.start
                                               && match->column < piece.end)
        {
            body.push_back(
                withMatch(textOfRow,
                          static_cast<std::size_t>(match->column - piece.start),
                          static_cast<std::size_t>(match->length))
                | ftxui::focus);
            continue;
        }

        if (r != cursorRow || editor.mode() == vim::Mode::command)
        {
            body.push_back(text(textOfRow));
            continue;
        }

        auto bytes = std::size_t {0};

        for (auto column = 0; column < cursorColumn && bytes < textOfRow.size();
             ++column)
        {
            ++bytes;

            while (bytes < textOfRow.size()
                   && (static_cast<unsigned char>(textOfRow[bytes]) & 0xC0) == 0x80)
                ++bytes;
        }

        auto next = bytes;

        if (next < textOfRow.size())
        {
            ++next;

            while (next < textOfRow.size()
                   && (static_cast<unsigned char>(textOfRow[next]) & 0xC0) == 0x80)
                ++next;
        }

        auto under = next > bytes ? textOfRow.substr(bytes, next - bytes) : " ";
        auto cursor = text(under) | inverted;

        if (editor.mode() == vim::Mode::insert)
            cursor = cursor | underlined;

        body.push_back(hbox({text(textOfRow.substr(0, bytes)),
                             cursor | ftxui::focus,
                             text(textOfRow.substr(next))}));
    }

    auto footer = Element {};

    if (editor.promptChar() != 0)
        footer =
            text(std::string(1, editor.promptChar()) + editor.commandLine() + "█");
    else if (!editor.message().empty())
        footer = text(editor.message()) | color(Color::Red);
    else
        footer = text(describeEditorKeys()) | dim;

    return window(text(" " + editorTitle + " ") | bold,
                  vbox({vbox(std::move(body)) | yframe | flex, footer}))
           | color(Color::Yellow) | size(WIDTH, EQUAL, width)
           | size(HEIGHT, EQUAL, boxHeight);
}

Viewer::RowEmphasis Viewer::findRowEmphasis(const DiffRow& row, int index) const
{
    if (editing)
    {
        const auto& target = drawnTarget;
        auto inTarget = target && row.kind == RowKind::line
                        && row.flat >= target->first && row.flat <= target->last;

        return inTarget ? RowEmphasis::selected : RowEmphasis::none;
    }

    if (index == diffCursor)
        return RowEmphasis::cursor;

    auto inVisual = visualAnchor && index >= std::min(*visualAnchor, diffCursor)
                    && index <= std::max(*visualAnchor, diffCursor);

    return inVisual ? RowEmphasis::selected : RowEmphasis::none;
}

const std::vector<Token>& Viewer::findLineTokens(const DiffRow& row) const
{
    static const auto noTokens = std::vector<Token> {};
    auto hunk = static_cast<std::size_t>(row.hunk);
    auto line = static_cast<std::size_t>(row.line);

    if (hunk >= lineTokens.size() || line >= lineTokens[hunk].size())
        return noTokens;

    return lineTokens[hunk][line];
}

Element Viewer::renderRow(const DiffRow& row, int index, int width)
{
    const auto& file = selectedFile()->get();
    auto element = Element {};

    // incsearch without hlsearch: only while typing.
    auto match = prompt == Prompt::search && searchPane == Pane::diff && liveHit
                         && liveHit->row == index
                     ? liveHit
                     : std::nullopt;

    auto body = [&](const std::string& shown)
    { return match ? withMatch(shown, match->start, match->length) : text(shown); };

    switch (row.kind)
    {
        case RowKind::fileHeader:
        {
            auto title = describeFileHeaderTitle(file);

            element = hbox({text(" "), body(title) | bold, filler()})
                      | bgcolor(Color::RGB(40, 42, 54));
            break;
        }

        case RowKind::message:
            element = text("  " + row.text) | dim;
            break;

        case RowKind::hunkHeader:
            if (file.status == FileStatus::unchanged)
            {
                element = text("  unchanged file") | dim;
                break;
            }

            element = body(displayable(
                          file.hunks[static_cast<std::size_t>(row.hunk)].header()))
                      | color(Color::Cyan);
            break;

        case RowKind::line:
        {
            const auto& hunk = file.hunks[static_cast<std::size_t>(row.hunk)];
            auto lineIndex = static_cast<std::size_t>(row.line);
            const auto& line = hunk.lines[lineIndex];
            auto shown = displayable(line.text);
            const auto& tokens = findLineTokens(row);
            auto matchRange = std::optional<TextRange> {};

            if (match)
                matchRange = TextRange {match->start, match->start + match->length};

            // A whole unchanged file: one line number, no +/- column.
            if (file.status == FileStatus::unchanged)
            {
                element = hbox({text(lineNumber(line.newLine)) | dim,
                                text(" │ ") | dim,
                                highlightText(shown, tokens, {}, {}, matchRange)});
                break;
            }

            auto theme = findLineTheme(line.kind);
            auto changedRange = std::optional<TextRange> {};

            if (auto changed = findChangedSpanOfLine(hunk, lineIndex))
                changedRange =
                    TextRange {changed->start, changed->start + changed->length};

            auto emphasis = findRowEmphasis(row, index);

            if (theme.rowBackground && emphasis == RowEmphasis::selected)
            {
                theme.rowBackground = selectionBackground;
                theme.gutterBackground = selectionBackground;
            }
            else if (theme.rowBackground && emphasis != RowEmphasis::none)
            {
                theme.gutterBackground = cursorBackground(focus == Pane::diff);
                theme.rowBackground = removedCursorRowBackground;

                if (line.kind == LineKind::added)
                    theme.rowBackground = addedCursorRowBackground;
            }

            auto marker = [&]
            {
                if (line.kind == LineKind::added)
                    return "+";
                if (line.kind == LineKind::removed)
                    return "-";
                return " ";
            }();

            auto gutter = hbox({text(lineNumber(line.oldLine)),
                                text(lineNumber(line.newLine)),
                                text(" │")})
                          | dim;
            auto content = hbox({text(marker) | color(theme.marker),
                                 highlightText(shown,
                                               tokens,
                                               changedRange,
                                               theme.changedBackground,
                                               matchRange),
                                 filler()});

            if (theme.gutterBackground)
                gutter = gutter | bgcolor(*theme.gutterBackground);
            if (theme.rowBackground)
                content = content | bgcolor(*theme.rowBackground);

            element = hbox({gutter, content | flex});
            break;
        }

        case RowKind::annotationTop:
        case RowKind::annotationText:
        case RowKind::replyHeader:
        case RowKind::annotationBottom:
        case RowKind::collapsedThread:
        case RowKind::earlierReplies:
            if (auto* note = annotation(row.annotation))
                element = renderThreadRow(row, *note, index, body(row.text));
            else
                element = text("");
            break;
    }

    element = element | size(WIDTH, LESS_THAN, width + 1);

    switch (findRowEmphasis(row, index))
    {
        case RowEmphasis::selected:
            return element | bgcolor(selectionBackground);
        case RowEmphasis::cursor:
            return cursorLine(element, focus == Pane::diff);
        case RowEmphasis::none:
            break;
    }

    return element;
}

Element Viewer::renderThreadRow(const DiffRow& row,
                                const Annotation& note,
                                int index,
                                Element shown)
{
    const auto& indent = threadIndent;
    auto resolvedLook = note.resolved && !pinnedThreads.contains(note.id);
    auto accent = [&]
    {
        if (resolvedLook)
            return Color::GrayDark;
        if (note.stale)
            return Color::Red;

        return Color::Yellow;
    }();
    auto frame = text(indent + "│ ") | color(accent);

    if (index == diffCursor)
        markSeen(note);

    auto voiceOf = [&](int reply)
    {
        return resolvedLook ? Color::GrayDark : authorColor(findAuthor(note, reply));
    };

    switch (row.kind)
    {
        case RowKind::annotationTop:
            return text(indent + describeThread(note) + " ") | color(accent);

        case RowKind::collapsedThread:
        {
            auto owner = findOwner(note);
            auto voice =
                authorColor(owner.empty() ? std::string {reviewerName} : owner);
            return text(indent + "▸ " + row.text) | color(voice) | dim;
        }

        case RowKind::earlierReplies:
            return hbox({frame, text(row.text) | dim});

        case RowKind::replyHeader:
        {
            auto voice = voiceOf(row.reply);
            auto rule = text(row.reply < 0 ? "" : " ▍ ") | color(voice);

            return hbox({frame,
                         rule,
                         text(findAuthor(note, row.reply)) | bold | color(voice),
                         text(describeWhen(note, row.reply)) | dim});
        }

        case RowKind::annotationText:
        {
            if (resolvedLook)
                shown = shown | dim;

            if (row.reply < 0)
                return hbox({frame, shown});

            return hbox({frame, text(" ▍ ") | color(voiceOf(row.reply)), shown});
        }

        default:
        {
            auto cursorHere =
                diffCursor < static_cast<int>(rows.size())
                && rows[static_cast<std::size_t>(diffCursor)].annotation == note.id;
            auto hint = cursorHere ? describeKeys(note) : std::string {};

            return hbox({text(indent + "└─") | color(accent), text(hint) | dim});
        }
    }
}

Element Viewer::renderStatus()
{
    auto mode = editing               ? modeName(editor.mode())
                : visualAnchor        ? std::string {" VISUAL "}
                : focus == Pane::tree ? std::string {" TREE "}
                                      : std::string {" DIFF "};
    auto shortSha = baseSha.substr(0, 7);
    auto unseen = tracker.unseenCount();
    auto drafts = draftCount(annotations);

    auto parts = Elements {
        text(mode) | bold | inverted,
        text(" base ") | dim,
        text(describeBase()) | bold,
        text(shortSha.empty() ? "" : " (" + shortSha + ")") | dim,
        text("  │ ") | dim,
        text(std::to_string(files.size()) + " files"),
    };

    if (fullContext)
        parts.push_back(text("  full file") | dim);

    if (unseen > 0)
        parts.push_back(text("  ● " + std::to_string(unseen) + " unseen")
                        | color(Color::Cyan));

    if (drafts > 0)
        parts.push_back(text("  ✎ " + std::to_string(drafts) + " draft")
                        | color(Color::Yellow));

    if (!rounds.empty())
        parts.push_back(text("  sent " + roundLabel(rounds.back())) | dim);

    if (!listening.empty())
    {
        auto names = std::string {};

        for (const auto& name: listening)
            names += " @" + name;

        parts.push_back(text("  ◉" + names) | color(Color::Cyan));
    }

    parts.push_back(filler());

    auto pending = keys.pending();

    if (editing)
        parts.push_back(text("Ctrl-S save · :wq · :q! ") | bold);
    else if (!pending.empty())
        parts.push_back(text(pending + " ") | bold);
    else if (!message.empty() && nowMs() - messageAt < 5000)
        parts.push_back(text(message + " "));
    else
        parts.push_back(text("F1 help ") | dim);

    return hbox(std::move(parts));
}

Element Viewer::renderPrompt()
{
    auto lead = [&]
    {
        if (prompt == Prompt::command)
            return ":";

        if (prompt == Prompt::filter)
            return "filter: ";

        return searchForward ? "/" : "?";
    }();
    const auto& typed = promptLine.text();
    auto at = promptLine.cursor();
    auto typedColour = Color {Color::Default};

    if (prompt == Prompt::filter && isFilterPromptInvalid)
        typedColour = Color::Red;

    return hbox(
        {text(lead),
         text(typed.substr(0, at)) | color(typedColour),
         text(at < typed.size() ? typed.substr(at, 1) : " ") | inverted,
         text(at < typed.size() ? typed.substr(at + 1) : "") | color(typedColour),
         text(describePromptArgumentHint()) | dim | xflex_shrink,
         filler()});
}

std::string Viewer::describePromptArgumentHint() const
{
    if (prompt != Prompt::command)
        return {};

    auto hint = describeCommandArgumentHint(
        findCommandTakingArgument(promptLine.text()), {describeBase()});

    if (hint.empty())
        return {};

    return "  " + hint;
}

Element Viewer::renderModal()
{
    switch (modal)
    {
        case Modal::picker:
            return renderPicker();
        case Modal::confirmSubmit:
        case Modal::confirmQuit:
            return renderConfirm();
        case Modal::help:
            return renderHelp();
        case Modal::none:
            break;
    }

    return text("");
}

Element Viewer::renderPicker()
{
    auto terminal = Terminal::Size();
    auto width = std::max(40, terminal.dimx * 9 / 10);
    auto height = std::max(10, terminal.dimy * 8 / 10);
    auto listHeight = height - 4;
    auto withPreview = width >= 100;
    auto listWidth = withPreview ? width * 45 / 100 : width - 2;

    auto title = std::string {};

    switch (pickerKind)
    {
        case PickerKind::files:
            title = " Changed files ";
            break;
        case PickerKind::grep:
            title = " Grep the diff ";
            break;
        case PickerKind::comments:
            title = " Comments ";
            break;
        case PickerKind::base:
            title = " Diff base · now " + base.label() + " (name... = merge-base) ";
            break;
    }

    const auto& visible = picker.visible();
    auto selected = picker.selected();
    auto first =
        std::clamp(selected - listHeight / 2,
                   0,
                   std::max(0, static_cast<int>(visible.size()) - listHeight));
    auto list = Elements {};

    for (auto r = first;
         r < std::min(static_cast<int>(visible.size()), first + listHeight);
         ++r)
    {
        const auto& item = picker.items()[static_cast<std::size_t>(
            visible[static_cast<std::size_t>(r)])];
        auto marks = picker.highlights(r);
        auto label = Elements {};

        for (std::size_t i = 0; i < item.label.size();)
        {
            auto end = i + 1;

            while (end < item.label.size()
                   && (static_cast<unsigned char>(item.label[end]) & 0xC0) == 0x80)
                ++end;

            auto piece = text(displayable(item.label.substr(i, end - i)));

            if (std::find(marks.begin(), marks.end(), i) != marks.end())
                piece = piece | color(Color::Yellow) | bold;

            label.push_back(piece);
            i = end;
        }

        auto detailWidth = codepointCount(item.detail) + 1;
        auto line =
            hbox({hbox(std::move(label))
                      | size(WIDTH, LESS_THAN, std::max(8, listWidth - detailWidth)),
                  filler(),
                  text(" " + item.detail) | dim});

        list.push_back(r == selected ? line | inverted : line);
    }

    if (visible.empty())
        list.push_back(
            text(pickerKind == PickerKind::base
                     ? " no match: Enter uses what you typed"
                 : pickerKind == PickerKind::grep && pickerLine.text().empty()
                     ? " type to search every changed line"
                     : " no matches")
            | dim);

    auto query = hbox({text("> "),
                       text(pickerLine.text()),
                       text(" ") | inverted,
                       filler(),
                       text(std::to_string(visible.size()) + "/"
                            + std::to_string(picker.items().size()) + " ")
                           | dim});

    auto left = vbox({query, separator(), vbox(std::move(list)) | flex})
                | size(WIDTH, EQUAL, listWidth);

    if (!withPreview)
        return window(text(title), left) | size(WIDTH, EQUAL, width)
               | size(HEIGHT, EQUAL, height);

    auto preview = Elements {};

    if (const auto* item = picker.current())
        for (const auto& line: picker.preview(*item))
        {
            auto shown = text(displayable(line));

            if (line.starts_with("▶"))
                shown = shown | inverted;
            else if (line.starts_with("+"))
                shown = shown | color(Color::Green);
            else if (line.starts_with("-"))
                shown = shown | color(Color::Red);
            else if (line.starts_with("@@"))
                shown = shown | color(Color::Cyan);

            preview.push_back(shown);

            if (static_cast<int>(preview.size()) >= height - 2)
                break;
        }

    return window(text(title),
                  hbox({left, separator(), vbox(std::move(preview)) | flex}))
           | size(WIDTH, EQUAL, width) | size(HEIGHT, EQUAL, height);
}

Element Viewer::renderConfirm()
{
    auto drafts = std::to_string(draftCount(annotations));

    if (modal == Modal::confirmSubmit)
        return window(
            text(" Submit review "),
            vbox({text("Send " + drafts
                       + " new or changed comments as a review round?"),
                  text("Writes .diffview/reviews/<time>.md and .diffview/latest.md")
                      | dim,
                  text(""),
                  text("y submit · n cancel") | bold}));

    return window(
        text(" Quit "),
        vbox({text(drafts + " comments not submitted yet. Submit them first?"),
              text("n keeps them as the draft for next time") | dim,
              text(""),
              text("y submit and quit · n quit · c cancel") | bold}));
}

Element Viewer::renderHelp()
{
    auto row = [](const std::string& keyNames, const std::string& description)
    {
        return hbox(
            {text(keyNames) | bold | size(WIDTH, EQUAL, 18), text(description)});
    };

    return window(
               text(" Keys "),
               vbox({
                   row("j k  gg G", "move, top / bottom (counts: 5j)"),
                   row("Ctrl-d Ctrl-u", "half page down / up"),
                   row("h l  Tab", "tree / diff / switch pane"),
                   row("Enter  l", "tree: toggle directory, open file"),
                   row("a  s", "all files / changed only, tree / by size"),
                   row("f  :full", "whole file inline / diff context"),
                   row("f F  :filter",
                       "tree: filter files by regex (!re inverts) / clear"),
                   row("]c [c  ]f [f", "next / previous hunk, file"),
                   row("]u [u  ]a [a", "next / previous unseen file, comment"),
                   row("/ ?  n N", "search forward / back, next / previous"),
                   row("Space pf / ps", "find a file / grep the diff"),
                   row("Space pc", "all comments (Enter amends)"),
                   separator(),
                   row("Enter  c", "comment on line; c edits one already there"),
                   row("V … c", "comment on a range"),
                   row("y  V … y", "copy the line / range (works over ssh)"),
                   row("gh  C", "comment on hunk / whole file"),
                   row("gc  :note", "general note (about no file)"),
                   row("dd  x", "delete (withdraw if sent) / resolve"),
                   row("R  Enter", "reply on a thread (Enter once it has replies);"),
                   row("", "saving sends it, no S"),
                   row("X  :resolved", "show / hide resolved comments"),
                   row("za  zc zo", "fold a thread to one line / fold / show all"),
                   row("zM  zR", "fold every thread / unfold every thread"),
                   row("", "Enter opens a folded thread, or its earlier replies"),
                   row("S  :submit", "submit the draft as a review round"),
                   separator(),
                   row("e  o", "edit in $EDITOR / open with the OS"),
                   row("b  :base", "change base (branch... = merge-base);"),
                   row("", ":base alone goes back to HEAD"),
                   row("r  :q  q", "refresh, quit"),
                   separator(),
                   text("Comment box: vim. i a o insert, Esc normal, :w :wq :q!,")
                       | dim,
                   text(
                       "/ ? n N search, Ctrl-S save+close, Ctrl-V paste (images too).")
                       | dim,
                   text("Tab after @ completes an agent's name.") | dim,
                   text("● unseen  ◆ touched in the last 10s  ✎ comments  ◉ agents "
                        "listening")
                       | dim,
                   text("Agents read .diffview/latest.md") | dim,
               }))
           | size(WIDTH, EQUAL, 64);
}
} // namespace diffview
