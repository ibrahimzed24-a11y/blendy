# The runners this project builds on

Blendy builds on GitHub-hosted runners. Windows runners are handed out immediately, every
time. macOS runners are not: a macOS job frequently sits queued for fifteen minutes with no
runner assigned and is then cancelled, with no step ever started and no error of its own. It
is not a workflow fault, not a missing label and not the repository's minutes: the repo is
public, Actions has been operational throughout, and both `macos-latest` and a pinned
`macos-14` queue the same way. It comes and goes in stretches of an hour or more.

What that means in practice:

- A red build is not automatically a broken build. Check whether the macOS job ran any step
  at all before treating its failure as a compile failure.
- The macOS dmg can only be cut while a macOS runner is being assigned. Re-running the
  cancelled job later is the whole of the workaround.
- Everything that does not need macOS is proven on Linux and Windows, and the Linux captures
  job refuses to take a picture until both other platforms have compiled, so a picture never
  describes a build nobody can open.
