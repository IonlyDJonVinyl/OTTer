# AGENTS.md: the public OTTer build and download repo

Read all of this before you touch this repo. It is short on purpose. Follow it exactly.

## What this repo is, and what it is not
- `IonlyDJonVinyl/OTTer` (this repo, **public**) holds only: this guide, the build workflow, README, LICENSE, third-party notices, two screenshots, and the **releases** (the downloads).
- The source code lives in `IonlyDJonVinyl/OTTer-source` (**private**). All code work happens there, never here. Locally that is `D:\OTTer`, whose `origin` points to OTTer-source.
- This repo is public only because GitHub runs Mac builds for free in public repos. The owner does not pay for Mac builds. Never suggest paying, never move builds to the private repo.

## Things that must never break
1. **The repo name and visibility.** The OTTer plug-in's built-in updater, the PEPPY website and older download links all read `github.com/IonlyDJonVinyl/OTTer/releases`. Never rename this repo, never make it private, never delete or edit existing releases, tags or their assets.
2. **Asset names.** Every release has exactly `OTTer-v<version>-Windows-x64.zip`, `OTTer-v<version>-macOS-Universal.zip` and `SHA256SUMS.txt`, under tag `v<version>`. The updater and the site depend on this pattern. Do not rename them.
3. **No source here, ever.** Do not copy, commit or upload any file from OTTer-source into this repo, not as a file, artifact, log or release asset. Only the finished zips leave the build.
4. **The secret.** `OTTER_SOURCE_KEY` is a read-only deploy key for OTTer-source. Never print it, never `echo` secrets, never add triggers that run with secrets on code from others (no `pull_request_target`, no `pull_request`, no `push` from forks). The workflow stays `workflow_dispatch` only.

## How to make a new OTTer release (the only normal task here)
1. In `D:\OTTer` (private source): finish the work, raise `project(OTTer VERSION x.y.z)` in `CMakeLists.txt`, run the tests (see AGENTS.md there), commit and push to OTTer-source. Tagging `vx.y.z` in OTTer-source is good practice.
2. Test build, nothing published:
   `gh workflow run build.yml -R IonlyDJonVinyl/OTTer -f ref=vx.y.z -f publish=false`
   then `gh run watch -R IonlyDJonVinyl/OTTer <run id>`. Both the Windows and the macOS job must be green.
3. Only after the owner says yes to publishing:
   `gh workflow run build.yml -R IonlyDJonVinyl/OTTer -f ref=vx.y.z -f publish=true -f notes="<short notes>"`
   The release job refuses to overwrite an existing version.
4. Check: `gh release view vx.y.z -R IonlyDJonVinyl/OTTer` shows the two zips and `SHA256SUMS.txt`.
5. If the website shows a version number for OTTer, it is updated in the site project, not here.

## If a build fails
- Read the failing step's log with `gh run view <id> -R IonlyDJonVinyl/OTTer --log-failed`.
- Fix the cause in **OTTer-source**, push, and run step 2 again. Do not weaken tests and do not edit this workflow to skip steps.
- "Permission denied (publickey)" at "Get private source" means the deploy key is missing or was removed. Tell the owner; do not create tokens yourself without their yes.

## Changing this repo itself
Only the workflow, this guide and README should ever change. Keep the commit small, explain it, and end the commit message with the attribution line your instructions give. Never force-push.

## The other PEPPY plug-ins
All follow this pattern: a public repo under the name the updater uses (only builds and releases) plus private source.
OTTer -> OTTer-source; Onyx -> Onyx-source; TapeStop9000 -> TapeStop9000-source;
PEPPY-Essentials, PEPPYPHAT, PEPPY-Parametric-EQ-2, PEPPY-Red-Overdrive -> peppy-plugins-source (one private repo, one folder each).
Each public repo has its own AGENTS.md; read that one, do not assume.
