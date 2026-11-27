## dv: Jamie reviews your diffs live and comments line by line

Jamie watches your edits in `dv` (DiffView), comments on lines, ranges, hunks
or whole files, and submits them as review rounds. You don't run the review
UI; it is for him. You read and answer his comments with the commands below,
which need no terminal. Each takes `--repo <dir>` (default: the git repo
around the working directory), and `dv <command> --help` shows its usage.

### At session start, in a git repo

Run this as a background shell task, never a watcher tool that times out: it
can wait for hours and costs nothing while it waits. Leave out `--after` the
first time. Use your iac role name as `<name>`.

```sh
dv monitor --once --as <name> --after <last-round>
```

It exits 0 when a round has something for you (a thread you own, one nobody
owns, or one that names you), printing one line. That is a submitted round:

```
dv: review round 2026-10-17-142300 submitted · for @you · 3 open · 1 with new replies · read /abs/repo/.diffview/latest.md
```

or a single reply Jamie sent on one thread:

```
dv: reply 2026-10-17-143512 on #4 from you · for @you · read /abs/repo/.diffview/reviews/2026-10-17-143512.md
```

Then re-arm the same command with `--after` set to the id in that line. A
round newer than `--after` that is already there makes it exit at once, so
nothing slips in between. Without `--as` every round counts.

### Answering a round

- `dv comments --open --as <name>` lists the open threads that are yours or
  nobody's, one per line: id, status, owner, file and lines, first line.
- `dv show 4` prints one thread: the code it is about, the comment and every
  reply.
- Act on it, then `dv reply 4 --as <name> "Done: it's a copy again."`, one or
  two sentences. Text starting with `-` goes after `-m`; with no text the
  reply is read from standard input.
- `dv resolve 4 --as <name> ["closing note"]` only once the work is done. A
  question gets a reply and stays open: a resolved thread folds away from
  Jamie.

`@name` in a comment gives its thread to that agent. An unaddressed thread
wakes every agent and belongs to the first to reply. Don't touch threads
another agent owns: `--force` is for Jamie. Without `--as` a reply comes from
`agent` and claims nothing.

### Exit codes

0 on success. 1 when the folder is not in a git work tree, the comment id is
not in a submitted round, or the thread belongs to another agent. 2 for a
usage error, such as an unknown option or a missing id.

### What else to know

Rounds are Markdown in `<repo>/.diffview/reviews/`; `latest.md` is the
newest. `.diffview` ignores itself, so none of it shows in `git status` or
your `git add`. dv only shows the diff and stores the comments: it does not
launch, wake or feed agents, so you own your own monitor loop.
`dv docs` prints this text.
