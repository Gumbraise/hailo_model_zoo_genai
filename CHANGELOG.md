## 5.1.1

* docs: add BRANCHES.md, configure v5.1.1 as a semantic-release maintenance branch (80f8dd5)
* fix: fixed workflow 5.1.1 (146ef15)
* Potential fix for pull request finding (2461fa3)
* Potential fix for pull request finding (248e8f2)
* fix(build): v_int64 is a global-scope typedef, not oatpp::v_int64 (6927138)
* fix(build): fix MSVC compile errors surfaced by the Windows CI leg (0c50cad)
* fix(build): quote -DCMAKE_POLICY_VERSION_MINIMUM=3.5 in the PowerShell script (2cfaac7)
* fix(build): set CMAKE_POLICY_VERSION_MINIMUM=3.5 for HailoRT's vendored cli11 (eb4f657)
* ci: rewrite release.yml to drop Raspberry Pi and add a Windows zip target (9eb439b)
* ci: rewrite ci.yml as an arch matrix (linux amd64/arm64, windows x86_64) (455caae)
* refactor(packaging): drop distro-suffixed .deb naming and Raspberry Pi references (b1f380b)
* feat(build): add scripts/setup-hailort-windows.ps1 (f302bd1)
* feat(build): backport MSVC NOMINMAX/WIN32_LEAN_AND_MEAN guard from main (0596a57)
* fix(build): propagate HailoRT include directories to consumers (3b4d888)
* Merge branch 'feat/release-packaging' of github.com:Gumbraise/hailo_model_zoo_genai (272965b)
* feat(ci): run build and unit tests on every push and pull request (1a2f2b4)
* feat(ci): support an optional manual version override for releases (68a6a9d)
* Merge pull request #4 from Gumbraise/feat/release-packaging (e273713)
* fix: use npm install in release workflow (4afeaa0)
* Potential fix for pull request finding (aa34a8a)
* Potential fix for pull request finding (0f79b0b)
* Potential fix for pull request finding (f689e72)
* Potential fix for pull request finding (10279b3)
* Potential fix for pull request finding (769cc6b)
* Potential fix for pull request finding (794d728)
* Merge remote-tracking branch 'origin/v5.1.1' into feat/release-packaging (05ea5c7)
* feat(release): set up semantic-release (5784a23)
* feat(ci): add manual release workflow (986820a)
* feat(packaging): add HailoRT dependency verification script (1cb87dd)
* feat(packaging): add CPack Debian packaging foundation (7143909)
* Merge pull request #3 from Gumbraise/fix/ollama-tools-api-compatibility-v5.1.1 (4735106)
* fix(test): use std::string for expected status-line comparison (4dcc084)
* test(api): reproduce the real HttpServerError-wrapped error path end to end (7e4f113)
* fix(api): unwrap nested exceptions before classifying request errors (1988e21)
* fix(api): recognize raw oatpp mapping errors as HTTP 400 too (ad418cd)
* fix(test): resolve ctest executable via TARGET_FILE generator expression (2ac511c)
* fix(api): use namespace alias instead of invalid using-declaration (fa72b45)
* test(api): cover Ollama tools request mapping (6e89ad1)
* fix(api): accept standard Ollama tools payloads (f92a18e)
* disclaimer (eb3270c)
* Merge pull request #8 from hailo-ai/main-v5.1.1 (2af6c43)
* v5.1.1 (66901fc)

# Changelog

All notable changes to this project from this point forward are documented in this file,
generated automatically by [semantic-release](https://semantic-release.gitbook.io/) from
[Conventional Commits](https://www.conventionalcommits.org/) on `main`.

For the history up to and including v5.1.1, see [docs/CHANGELOG.rst](docs/CHANGELOG.rst).
