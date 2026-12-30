# Keep routine PR checks selective and run comprehensive verification nightly

On [PR 354](https://github.com/xmms-classic/xmms-classic/actions/runs/52741692164),
two window tests failed inside offline archive verification after the build
succeeded. The same revision passed on a second attempt. Running almost the
same player suite in two parallel jobs made the archive result hard to
interpret and gave intermittent failures two chances to block a merge.

Developers and agents will run a deterministic local preflight before
submitting player changes. CI will independently check critical behaviour
and the affected areas on a clean build. The PR archive check owns offline
build and installation. Comprehensive nightly runs cover combinations and
stress cases. Before release, maintainers still verify the pristine export,
the full suite from the extracted archive and the distribution artifacts.

This can delay discovery of a configuration-specific regression until the
next night. Keep independent checks for [supported audio formats](0013-ffaudio-format-support.md)
and [pixel parity](0003-remove-gtk2-reference-harness.md). Require evidence
that deferred cases run, report overnight failures to an owner and restore
PR coverage when a deferral leaves a gap. The [rollout plan](../testing-strategy.md)
describes the targets. [Testing XMMS Classic](../TESTING.md) lists the
commands available today.
