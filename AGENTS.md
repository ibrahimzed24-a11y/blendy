# AGENTS.md

Binding rules for any agent working in this repository. Read this file, then `skills/INDEX.md`, and `DESIGN.md` before touching the UI. Where a vendored skill and this file disagree, this file wins.

## The method has one source: the vendored skills

Ibrahim's instruction, in his terms: **the engineering method and the design method come from the sources vendored under `skills/` and from nothing else.** No invented process, no framework of our own, no borrowed convention from a blog post.

If a build decision is not covered by one of those skills, say so in `PLAN.md` and make the smallest decision that ships.

`skills/INDEX.md` lists every source. Two of them are large catalogues: their index is vendored, and an individual skill is pulled out only when a build step needs it, with the pull recorded there.

Three repositories he named do not exist and are not replaced by lookalikes. Seven he named are libraries, not skills; they are listed in `ARCHITECTURE.md` and none is used, because Blendy has no web layer.

## The six stages

Every change goes through all six, in order. Skipping a stage is a defect, not a shortcut.

1. **Define.** Write what the change is for, who it serves, and the acceptance criteria you will check it against. If the criteria cannot be checked by looking at the running app or a test, they are not criteria.
2. **Plan.** Keep the plan in `PLAN.md` on disk, not only in your context, with atomic milestones small enough to finish and verify one at a time. Each milestone says what done looks like.
3. **Build.** Clean, typed, modular code. No speculative abstraction: build the thing the milestone needs. No dead branches, no unused state, no commented-out alternatives.
4. **Verify.** Real tests where behaviour is testable, and the packaged app run for real: build it, open it, use it. A green build is not verification. Capture the screen and look at it.
5. **Review.** Read the diff for security (what can be injected, what is trusted without proof, what leaks) and for performance (what runs per frame, per keystroke, per block of audio). Then the design critique below.
6. **Ship.** Ship with the exact commands below and name the rollback before you run them.

## The design bar

This is a DJ product. It is judged as a photograph before it is judged as software.

- **`DESIGN.md` is the only source of visual decisions.** Every colour, size, radius, spacing step, type size and motion duration in the UI cites a token from it. If a value is not a token, it does not ship. Add the token to `DESIGN.md` and to `Source/UI/Tokens.h` together, in one commit.
- The faceplate is a piece of hardware: dense, calm, dark by default, one accent colour doing all the emphasis, the waveform the loudest thing on screen, density in the spirit of djay Pro.
- No purple or blue SaaS gradients. No generic three-card grids. No default OS or browser controls: every control is drawn or themed.
- Every view has four states designed, not one: loading, empty, error, and keyboard focus.
- Interactive targets are at least 44 px on their smallest side, and no view overflows horizontally at the 1180 px minimum width.
- Mandatory visual check before anything is called done: captures at 1440x900 **and** at 1180x800, with tracks loaded and with decks empty. Look at the captures. If it reads as two boxes rather than two decks and a mixer, it is not done.
- Self-critique against every rule above, in writing, before you report the work. Name the failure you fixed, in the vocabulary of `skills/Leonxlnx_taste-skill`, `skills/pbakaus_impeccable`, `skills/emilkowalski_skills` and `skills/ibelick_ui-skills`.

## Architecture rules for Blendy

- Blendy is a native desktop application: JUCE 8, C++20, one audio engine shared by every build. It is not a web app, and no web stack is added to it.
- The audio thread never allocates, never locks for long, and never touches the filesystem. Analysis and decoding happen off the audio thread; the audio thread reads finished buffers.
- No placeholders and no dead controls. If a control is on screen it does something, or it is not on screen.
- `third_party/GridTransitionRack` is vendored unmodified. It is the transition engine, not the product: it drives automated transitions only and must not shape the rest of the app around itself.

## Verify with the real app

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j
./build/blendy_selftest_artefacts/Release/blendy_selftest --synthetic --out selftest-out
open build/Blendy_artefacts/Release/Blendy.app
```

`blendy_selftest` is the offline harness: it analyses two tracks, renders a full automated transition through the real engine, writes the mix as WAV and prints measured numbers as JSON. A change to the engine is not verified until those numbers are in the report.

## Ship

```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"
cmake --build build --config Release -j
hdiutil create -volname Blendy -srcfolder build/Blendy_artefacts/Release/Blendy.app \
  -ov -format UDZO Blendy-<version>-macOS-universal.dmg
gh release create v<version> Blendy-<version>-macOS-universal.dmg SHA256SUMS.txt --notes-file notes.md
```

The macOS build is unsigned, so first launch is right-click then Open, or `xattr -dr com.apple.quarantine /Applications/Blendy.app`.

**Rollback:** re-publish the previous release asset; never move or delete a published tag. `gh release list` finds the previous tag.

## Commit identity

Author and committer on every commit: `Ibrahim Zid <ibrahimzed24-a11y@users.noreply.github.com>`. Set it explicitly in the commit call. Never rewrite existing history.
