# Issue tracker: GitHub

Issues and specs for Hell2Pomegranate live as GitHub issues on the **private** repo `The-Black-Lodge/Hell2Pomegranate`. Use the `gh` CLI; it infers the repo from `git remote -v`. Never file anything in the SGG-Modding/Hell2Modding tracker. Do not reference this private repo from public places.

History before 2026-11-28 was migrated from `.scratch/v1-loader-spec/` markdown files into issues #1 through #15. Research notes stay in `.scratch/v1-loader-spec/research/` and are linked from the issues.

## Conventions

- **Create an issue**: `gh issue create --title "..." --body "..." --label "priority:<p>" --label "size:<s>"`. See "Priority and size" below. Use a heredoc or `--body-file` for multi-line bodies.
- **Read an issue**: `gh issue view <number> --comments`, or `gh issue view <number> --json body,labels,comments,subIssues,blockedBy`.
- **List issues**: `gh issue list --state open --json number,title,labels,assignees` with `--label` / `--state` filters.
- **Comment**: `gh issue comment <number> --body "..."`
- **Labels**: `gh issue edit <number> --add-label "..."` / `--remove-label "..."`
- **Close**: `gh issue close <number> --reason completed --comment "..."`

Triage roles are labels; see `triage-labels.md`. `deferred` marks back-burnered work that stays in scope.

## Pull requests as a triage surface

**PRs as a request surface: no.**

GitHub shares one number space across issues and PRs, so a bare `#42` may be either.

## When a skill says "publish to the issue tracker"

Create a GitHub issue.

## When a skill says "fetch the relevant ticket"

`gh issue view <number> --comments`.

## Wayfinding operations

Used by `/wayfinder`.

- **Map**: an issue labelled `wayfinder:map` (currently #1). Its body holds Destination, Notes, Decisions so far, Not yet specified, and Out of scope.
- **Child ticket**: an issue labelled `wayfinder:<type>` (`research`, `prototype`, `grilling`, `task`), attached as a **sub-issue** of the map: `gh api -X POST repos/The-Black-Lodge/Hell2Pomegranate/issues/<map>/sub_issues -F sub_issue_id=<child issue id>` (the numeric `id` from `gh api repos/The-Black-Lodge/Hell2Pomegranate/issues/<n>`, not the number).
- **Blocking**: GitHub's native dependencies: `gh api -X POST repos/The-Black-Lodge/Hell2Pomegranate/issues/<n>/dependencies/blocked_by -F issue_id=<blocker issue id>`. Also note "Blocked by #a, #b" at the end of the body for readability.
- **Frontier**: open sub-issues of the map that have no open blockers and no assignee: `gh issue list --state open --json number,title,assignees,labels` plus `gh issue view <n> --json blockedBy`. Lowest number wins.
- **Claim**: assign the issue to the dev driving the map (`gh issue edit <n> --add-assignee @me`) before any work.
- **Resolve**: post the answer as a comment (`## Answer` with gist and links, plus the resolving commit). Close the issue as completed. Then add a one-line pointer `- [<title>] (#n): <gist>` to the map's Decisions so far (`gh issue edit <map> --body-file ...`).

## Priority and size

Give each new issue one priority label and one size label when you create it. Add them with `--label` in `gh issue create`. If you do not know the size, use the larger size and write the reason in the issue.

| Label | Meaning |
|---|---|
| `priority:high` | Do first: a crash, corruption, or undefined behavior |
| `priority:medium` | A bug that users can see, or a useful feature |
| `priority:low` | Few users, or blocked until someone can make it occur |
| `size:S` | Less than one day |
| `size:M` | One to three days |
| `size:L` | More than three days |

Research in the game binary and tests in the game are part of the size. If one part of an issue is much smaller than the rest, write this in a comment, for example "The first PR is S."
