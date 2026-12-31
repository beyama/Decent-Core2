# GitHub Issues

Track issues and specs in `beyama/Decent-Core2`. Before the first write in a session, check `gh repo view --json nameWithOwner`. If it differs, confirm the destination. Check for related issues before creating one.

## Tickets and specs

- Fetch the ticket and discussion with `gh issue view <n> --json number,title,body,labels,comments`.
- List open work with `gh issue list --state open`. Filter with `--label` as needed.
- Publish in English with `gh issue create --title "…" --body-file -`. For bugs, include the platform, reproduction steps, expected and observed behavior, and a test that would catch the regression. Use synthetic data for public examples.
- Apply or remove [triage labels](triage-labels.md) with `gh issue edit <n> --add-label <label>` or `--remove-label <label>`.
- For code fixes, commit and push the verified changes to `main` first. Confirm the commit is on GitHub. Post the commit link, resolution and verification with `gh issue comment <n> --body "…"` before `gh issue close <n>`. Leave the issue open if publication fails.
- Use `gh issue create --parent <n>` for sub-issues and `--blocked-by <n>` for dependencies. Where unavailable, put `Part of #<n>` or `Blocked by: #<n>` at the top of the ticket. Work is unblocked when all blockers are closed.

## Pull requests as a triage surface

**PRs as a request surface: no.**

For ambiguous numbers, check `gh pr view <n>` before treating the number as an issue.

## Wayfinder

Label the map `wayfinder:map` and its children `wayfinder:<type>` using `research`, `prototype`, `grilling` or `task`. Claim the first open, unblocked, unassigned child in map order with `gh issue edit <n> --add-assignee @me`. Comment with the answer, close the ticket and link the decision from the map.
