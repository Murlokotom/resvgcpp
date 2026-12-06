# Publishing checklist

Run through this before pushing this repository — or any project — to GitHub.
It exists because a credential that reaches a public repository is public
forever, even if it is deleted later: forks, caches and crawlers keep it.

## Credentials

- [ ] Credentials live **outside** the repository, in a file that is never
      committed (e.g. a sibling `remote.txt` outside the work tree, an
      environment variable, or the OS credential store). Never a file inside
      the checkout.
- [ ] Credentials are **never** written into:
  - `git config` (`user.*`, `remote.*.url` with `user:pass@`, `credential.*`),
  - the remote URL,
  - the shell history,
  - commit messages, tags or author/committer fields,
  - source files, comments, docs, tests or issue text,
  - `CMakeLists.txt`, CI files or scripts.
- [ ] The push authenticates through a **credential helper or a one-off
      in-memory token**, not a URL that embeds the secret. If a token ever ends
      up in a command line, a log or a chat transcript, **revoke it
      immediately** and issue a new one.
- [ ] Prefer a **fine-grained token** scoped to the single repository, with the
      minimum permissions (`Contents: read/write` is enough to push; `Metadata`
      is implied). Avoid account-wide classic tokens with `repo` + `workflow`
      when a narrower token works.
- [ ] Classify what the secret is. GitHub password authentication was removed
      for git and the API in 2021, so "user + password" pairs from a password
      manager will fail with 401 even when correct — expect a token
      (`ghp_…`, `github_pat_…`, `gho_…`).

## Before the first push

- [ ] `git log --all -p | grep` for the account name, the password, token
      prefixes (`ghp_`, `github_pat_`, `gho_`), and absolute local paths
      (Windows user directories, POSIX home directories, drive letters). A
      single commit with a secret means rewriting history, not amending.
- [ ] `git ls-files` contains no build output, no `.env`, no `remote.txt`, no
      editor or OS droppings, no reference renders that are not meant to ship.
- [ ] Every vendored or ported third-party component carries its licence, and
      the repository has the licence files the CMake install rules reference.
- [ ] The project builds from a **clean clone** in a fresh directory.
- [ ] The README tells a stranger how to build, whether tests are included, and
      what the external dependencies are.

## After the push

- [ ] The repository page shows the expected default branch and no unexpected
      files.
- [ ] Copy the visibility/public URL into the project docs if needed.
- [ ] Rotate the token if it was handled by hand at any point.

## Guard rails in this repository

- `.gitignore` ignores build trees and local artifacts.
- The credential file is referenced only by path in tooling, never read by
  anything under version control.
- Any script or doc that mentions credentials must describe the *procedure*,
  never the values.
