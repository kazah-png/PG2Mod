# Security & secrets

## Local environment

- Optionally copy `.env.example` to `.env` and set `PG2_GAME` / `VCVARS64`.
- `.env` is git-ignored and must never be committed.
- No runtime secret is required for local builds or the documented research flow.

## GitHub secrets

Repo secrets live in **Settings → Secrets and variables → Actions** (namespace:
`repo:PG2Mod`). They are injected into workflows only, never into the tree.

Currently defined: *(none — nothing here needs a credential at runtime)*.

If a signing/notarization step is added later, the pattern is:

1. Add a repo secret, e.g. `WIN_SIGN_PFX` (base64) and `WIN_SIGN_PASSWORD`.
2. Reference it in a workflow via `${{ secrets.WIN_SIGN_PFX }}`.
3. Never echo it; only consume it inside the build step.

## Rules

- No secrets in code, logs, `.env`, `README`, or issues.
- `.gitignore` excludes `.env*` (except `.env.example`), key/pem files, and all
  PG2Mod runtime diagnostic artifacts.
- Rotate any secret immediately if it appears in a commit, then force-push the
  history or migrate the value.
