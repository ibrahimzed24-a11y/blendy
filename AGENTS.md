# AGENTS.md

Binding rules for any agent working in this repository. Read this file, then `skills/INDEX.md`, before you build anything. Where a vendored skill and this file disagree, this file wins.

## The six stages

Every change goes through all six, in order. Skipping a stage is a defect, not a shortcut.

1. **Define.** Write what the change is for, who it serves, and the acceptance criteria you will check it against. If the criteria cannot be checked by looking at the running app or a test, they are not criteria.
2. **Plan.** Keep the plan in `PLAN.md` on disk, not only in your context, with atomic milestones small enough to finish and verify one at a time. Each milestone says what done looks like.
3. **Build.** Clean, typed, modular code. No speculative abstraction: build the thing the milestone needs, not the framework you imagine needing later. No dead branches, no unused state, no commented-out alternatives.
4. **Verify.** Real tests where behaviour is testable, and the packaged app run for real: build it, open it, use it. A green build is not verification. Capture the screen and look at it.
5. **Review.** Read the diff for security (what can be injected, what is trusted without proof, what leaks) and for performance (what runs per frame, per keystroke, per track). Then the design critique in the next section.
6. **Ship.** Ship with the exact commands below and name the rollback before you run them.

## The design bar

This is a DJ product. It is judged as a photograph before it is judged as software.

- No generic layout. No dashboard of cards, no settings-page look, no grey-on-grey.
- Deliberate art direction: dense, calm, hardware-like. Every control aligned to a grid that mirrors across the mixer.
- One accent colour doing all the emphasis, not five.
- The waveform is the loudest thing on screen, and each deck owns its own.
- Dark is the default. The light theme is a real light palette, not a tinted dark one.
- Mandatory visual check before anything is called done: captures at 1440x900 **and** at the 1180 minimum width, in both themes, with tracks loaded and empty. Look at the captures. If it reads as two boxes rather than two decks and a mixer, it is not done.
- The critique vocabulary is `skills/Leonxlnx_taste-skill`, `skills/pbakaus_impeccable` and `skills/emilkowalski_skills`. Use their terms when you judge your own work, and say which failure you are fixing.

## Verify with the real app

```
ELECTRON=1 npx next build          # the packaged UI is built from out/
cd out && python3 -m http.server 8099
```

`next build` wipes `out/`, so regenerate any test audio after a build, not before. Drive the app in a real browser, capture at 1440x900 and 1180x800, and read the build stamp off the page.

## Ship

```
ELECTRON=1 npx next build
npx vercel deploy --prod --build-env GATE31_SHA=<version>+<short sha>
```

Then prove it: fetch the production URL with no credentials, read the build stamp off the page, and confirm it matches the commit deployed. If the host serves a stale build, say so; never report a deploy as live without that check.

**Rollback:** `npx vercel ls` to find the previous production deployment, then `npx vercel promote <previous-deployment-url>`. For the desktop build, re-publish the previous release asset; never move or delete a published tag.

## Commit identity

Author and committer on every commit: `Ibrahim Zid <ibrahimzed24-a11y@users.noreply.github.com>`. Set it explicitly in the commit call. Never rewrite existing history.
