# Branch structure

This fork tracks multiple HailoRT versions in parallel because supported hardware requires
different versions (e.g. the Raspberry Pi 5 / Hailo-10H setup is pinned to HailoRT 5.1.1, while
upstream `main` has moved to 5.3.0). Upstream (`hailo-ai/hailo_model_zoo_genai`) does not keep
old versions on separate branches -- its `main` is a rolling branch that replaces old code with
each release -- so this fork maintains its own long-lived branches per supported version instead
of relying on upstream history for that.

| Branch | Base | HailoRT / target | Status |
|---|---|---|---|
| `main` | tracks `upstream/main` | 5.3.0 (latest) | Active, follows upstream releases |
| `v5.1.1` | tag `v5.1.1` | 5.1.1 (Raspberry Pi 5 / Hailo-10H) | Active maintenance branch. CI (`ci.yml`) + release pipeline (`release.yml`) live here; packages Linux amd64/arm64 `.deb` + Windows x86_64 `.zip` |
| `fix/ollama-tools-api-compatibility` | `main` | 5.3.0 | Ollama `tools` field HTTP 500 fix |
| `fix/ollama-tools-api-compatibility-v5.1.1` | tag `v5.1.1` | 5.1.1 | Backport of the above |

`.releaserc.json`'s `branches` config lists `v5.1.1` as a **maintenance branch** with
`"range": "5.1.x"`, so `semantic-release` on that branch only ever produces `5.1.x` versions
(5.1.2, 5.1.3, ...) and never collides with the `5.2.0`/`5.3.0` tags that already exist on
`main`'s line.

## Porting a fix between branches

Upstream's own code changes substantially between versions (confirmed while backporting Windows
support to `v5.1.1`: the `v5.1.1`→`main` diff turned out to be two releases' worth of unrelated
refactoring, not a clean changeset to replay). Treat porting differently depending on what
changed:

- **Infra: `.github/workflows/`, `scripts/`, root `CMakeLists.txt` packaging bits.** These rarely
  touch the same files upstream refactors (`src/`, `models/`), so `git cherry-pick` from one
  branch to another usually applies cleanly. Try this first.
- **Application code: anything under `src/`.** Upstream's actual APIs and surrounding code can
  differ between versions in ways that make a blind cherry-pick silently wrong (wrong types,
  stale signatures) even when it applies without conflicts. Re-implement the change against the
  target branch's real code, using the original commit as a spec, and re-verify it (compile
  errors, real CI) rather than trusting that a clean apply means it's correct.
