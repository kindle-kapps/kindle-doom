# AGENTS.md

Instructions for AI coding agents working in this repository.

## What this is

Doom for touch Kindles: [doomgeneric](doomgeneric/) with a Kindle framebuffer and touch backend (`kindle_fb.c`, `kindle_touch.c`, `doomgeneric_kindle.c`) and a KUAL extension (`kual_extension/`). `build.py` builds static ARM binaries with Zig 0.15.2: `python build.py all` writes `dist/`.

## Rules

1. Change only what the task needs. Keep the upstream engine files in `doomgeneric/` untouched unless the fix has to be there, so upstream changes still merge.
2. Code, comments and commit messages in English.
3. Do not claim something was tested on a Kindle unless it was. Say what was checked and how.
4. Never commit WAD files, personal data or local paths.

## Pull requests

`main` is protected: every change goes through a pull request, and a pull request can only be merged when all CI checks pass. Never push to `main`.

1. Work on a branch (`feat/...`, `fix/...`), one feature or one fix per pull request.
2. Add or update tests for what you change. CI builds both ABIs with `build.py`; when you add logic that can run on the host (input mapping, scaling), add a C test for it and a step that runs it in `.github/workflows/ci.yml`. A pull request that adds behavior without a test is not finished.
3. Run the checks locally before pushing: `python build.py all` (add `--zig PATH` if Zig 0.15.2 is not on your `PATH`, as in the WSL setup in README.md). CI runs the same checks on every pull request.
4. Open the pull request with the template in `.github/pull_request_template.md` and fill every section:
   - **What and why**: what changes and why, linking the issue (`Closes #12`).
   - **Screenshots**: before/after captures of everything visible you add or change (photo or fbgrab of the Kindle screen). Write "No visible change" only when nothing on screen changes. Never invent or reuse unrelated captures: if you cannot take them, say so in the pull request and ask the human to add them.
   - **How it was tested**: the exact commands and manual steps, and on which device.
   - **Checklist**: tick only what is true.
5. Answer every CodeRabbit review comment: fix it or reply why not. On repositories with few stars, ask for the review with a `@coderabbitai review` comment.
