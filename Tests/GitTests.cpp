#include <Diff.h>
#include <Git.h>
#include <Text.h>

#include <NanoTest/NanoTest.h>

#include <eacp/Core/Utils/Files.h>

#include <filesystem>

using namespace nano;
using namespace diffview;

namespace
{
std::string freshRepo(const std::string& name)
{
    auto dir = std::filesystem::temp_directory_path() / "DiffViewTests" / name;
    eacp::Files::removeAll(dir);
    eacp::Files::createDirectories(dir);
    auto repo = dir.string();

    git::run(git::command(repo, {"init", "-q", "-b", "main"}));
    git::run(git::command(repo, {"config", "user.email", "test@example.com"}));
    git::run(git::command(repo, {"config", "user.name", "Test"}));

    eacp::Files::writeFile(dir / "tracked.txt", "one\ntwo\nthree\n");
    git::run(git::command(repo, {"add", "."}));
    git::run(git::command(repo, {"commit", "-q", "-m", "first"}));

    return repo;
}

void write(const std::string& repo, const std::string& path, const std::string& text)
{
    eacp::Files::writeFile(std::filesystem::path {repo} / path, text);
}
} // namespace

auto tBaseSpec = test("Git/BaseSpec reads the merge-base spelling") = []
{
    check(git::BaseSpec::parse("main...").mergeBase);
    check(git::BaseSpec::parse("main...").ref == "main");
    check(!git::BaseSpec::parse("abc123").mergeBase);
    check(git::BaseSpec::parse("  ").ref == "HEAD");
    check(git::BaseSpec::parse("main...").label() == "main...");
};

auto tCommits = test("Git/parseCommits") = []
{
    auto commits = git::parseCommits("abc1234\tFirst thing\ndef5678\tSecond\tone\n");

    check(commits.size() == 2);
    check(commits[1].sha == "def5678" && commits[1].subject == "Second\tone");
};

auto tChoices = test("Git/baseChoices offers merge-base and tip per branch") = []
{
    auto choices =
        git::baseChoices({"main", "origin/HEAD", "origin/main"}, {{"abc", "x"}});

    check(choices.size() == 6);
    check(choices[0].value == "HEAD");
    check(choices[1].value == "main...");
    check(choices[2].value == "main");
    check(choices[3].value == "origin/main...");
    check(choices[5].value == "abc");
};

auto tWorkingTree = test("Git/diffs the working tree and lists untracked files") = []
{
    auto repo = freshRepo("working-tree");
    write(repo, "tracked.txt", "one\nTWO\nthree\n");
    write(repo, "new file.txt", "hello\n");

    auto sha = git::run(git::resolveBase(repo, {}));
    check(sha.has_value());

    auto files = parseDiff(*git::run(git::diff(repo, trim(*sha))));
    check(files.size() == 1);
    check(files[0].path == "tracked.txt");
    check(files[0].added == 1 && files[0].removed == 1);

    auto untracked = splitNul(*git::run(git::untracked(repo)));
    check(untracked.size() == 1 && untracked[0] == "new file.txt");
};

auto tRemovedFromIndex = test(
    "Git/a path removed from the index but kept on disk diffs against the base") = []
{
    auto repo = freshRepo("removed-from-index");
    git::run(git::command(repo, {"rm", "-q", "--cached", "tracked.txt"}));
    write(repo, "tracked.txt", "one\nTWO\nthree\n");

    auto sha = trim(*git::run(git::resolveBase(repo, {})));
    auto file = git::diffBaseCopyAgainstWorkingFile(
        repo, sha, "tracked.txt", git::defaultContextLines);

    check(file.has_value());
    check(file->path == "tracked.txt");
    check(file->status == FileStatus::modified);
    check(file->added == 1 && file->removed == 1);

    write(repo, "tracked.txt", "one\ntwo\nthree\n");
    auto same = git::diffBaseCopyAgainstWorkingFile(
        repo, sha, "tracked.txt", git::defaultContextLines);
    check(same.has_value() && same->status == FileStatus::unchanged);
};

auto tCommittedMove = test("Git/a committed move is one renamed file") = []
{
    auto repo = freshRepo("committed-move");
    constexpr auto tenLines =
        "one\ntwo\nthree\nfour\nfive\nsix\nseven\neight\nnine\nten\n";
    write(repo, "tracked.txt", tenLines);
    git::run(git::command(repo, {"commit", "-q", "-am", "ten lines"}));
    auto base = trim(*git::run(git::resolveBase(repo, {})));

    eacp::Files::createDirectories(std::filesystem::path {repo} / "moved");
    git::run(git::command(repo, {"mv", "tracked.txt", "moved/tracked.txt"}));
    write(repo,
          "moved/tracked.txt",
          "one\ntwo\nthree\nfour\nFIVE\nsix\nseven\neight\nnine\nten\n");
    git::run(git::command(repo, {"commit", "-q", "-am", "move"}));

    auto files = parseDiff(*git::run(git::diff(repo, base)));

    check(files.size() == 1);
    check(files[0].status == FileStatus::renamed);
    check(files[0].path == "moved/tracked.txt");
    check(files[0].pathBeforeRename == "tracked.txt");
    check(files[0].added == 1 && files[0].removed == 1);
};

auto tWholeFileContext =
    test("Git/whole file context puts every line in one hunk") = []
{
    auto repo = freshRepo("whole-file");
    write(repo,
          "tracked.txt",
          "one\ntwo\nthree\nfour\nfive\nsix\nseven\neight\nnine\nten\n");
    git::run(git::command(repo, {"commit", "-q", "-am", "ten lines"}));
    write(repo,
          "tracked.txt",
          "one\ntwo\nthree\nfour\nFIVE\nsix\nseven\neight\nnine\nten\n");

    auto sha = trim(*git::run(git::resolveBase(repo, {})));
    auto context = parseDiff(*git::run(git::diff(repo, sha)));
    auto whole =
        parseDiff(*git::run(git::diff(repo, sha, git::wholeFileContextLines)));

    check(context.size() == 1 && context[0].hunks.size() == 1);
    check(context[0].hunks[0].lines.size() == 8);
    check(whole.size() == 1 && whole[0].hunks.size() == 1);
    check(whole[0].hunks[0].lines.size() == 11);
};

auto tMergeBase = test("Git/resolves a merge-base") = []
{
    auto repo = freshRepo("merge-base");
    auto mainSha = trim(*git::run(git::resolveBase(repo, {})));

    git::run(git::command(repo, {"checkout", "-q", "-b", "feature"}));
    write(repo, "tracked.txt", "changed\n");
    git::run(git::command(repo, {"commit", "-q", "-am", "feature work"}));

    auto base = git::run(git::resolveBase(repo, git::BaseSpec::parse("main...")));
    check(base && trim(*base) == mainSha);

    check(!git::run(git::resolveBase(repo, git::BaseSpec::parse("nope"))));
};

auto tRoot = test("Git/findRoot") = []
{
    auto repo = freshRepo("root");
    std::filesystem::create_directories(std::filesystem::path {repo} / "sub");

    auto root = git::findRoot(repo + "/sub");
    check(root.has_value());
    check(std::filesystem::equivalent(*root, repo));
};

auto tAffectsDiff = test("Git/only HEAD, the index and refs count inside .git") = []
{
    check(git::affectsDiff("src/a.cpp"));
    check(git::affectsDiff(".gitignore"));
    check(git::affectsDiff(".git/HEAD"));
    check(git::affectsDiff(".git/index"));
    check(git::affectsDiff(".git/refs/heads/main"));
    check(!git::affectsDiff(".git/index.lock"));
    check(!git::affectsDiff(".git/objects/ab/cdef"));
    check(!git::affectsDiff(".git/logs/HEAD"));
};
