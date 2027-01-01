# Publishing & releases

IOViewPro releases are fully automated from a Git tag. Pushing `vX.Y.Z`
runs `.github/workflows/release.yml`, which builds every artifact, publishes
the GitHub Release, and submits/updates the package in external stores.

## What a release produces

| Channel | Artifact | Build | Store submission |
|---|---|---|---|
| GitHub Release | all files below | `release` job | immediate |
| Windows 10+ portable | `IOViewPro-<v>-windows10-x64-portable.zip` | `windows` job (Qt 6.8 MSVC) | — |
| Windows installer | `IOViewPro-Setup-<v>-x64.exe` (Inno Setup) | `windows` job | — |
| **WinGet** | same installer | `winget` job → PR to `microsoft/winget-pkgs` | automatic when `WINGET_TOKEN` secret is set |
| Linux portable | `IOViewPro-<v>-linux-x64-portable.tar.gz` | `linux` job via `tools/package-linux.sh` | — |
| Linux **.deb** | `IOViewPro-<v>-linux-x64.deb` | same script (`dpkg-deb`) | attached to the release |
| Linux **AppImage** | `IOViewPro-<v>-x86_64.AppImage` | same script + `appimagetool` | attached to the release |
| Linux **Flatpak** | `IOViewPro-v<v>-x86_64.flatpak` bundle | `flatpak` job (`flatpak-builder`, KDE 6.8 runtime) | manifest in `packaging/flatpak/` ready for a Flathub PR (one-time, below) |
| Linux **Snap** | `ioviewpro_<v>_amd64.snap` | `snap` job (`snapcore/action-build`) | **Snap Store** automatic when `SNAPCRAFT_STORE_CREDENTIALS` secret is set |

Qt 6 runtime libraries are bundled into the tarball/.deb/AppImage, so they
run on any modern x86_64 distro without distro Qt packages.

## Cutting a release

1. Bump the version in `CMakeLists.txt` (`project(... VERSION X.Y.Z)`),
   `snapcraft.yaml`, `installer/IOViewPro.iss` (default), the Flatpak
   manifest tag in `packaging/flatpak/`, and add a `CHANGELOG.md` section
   (+ a `<release>` entry in the AppStream metainfo).
2. Merge to `master`.
3. Tag and push: `git tag -a vX.Y.Z -m "IOViewPro X.Y.Z" && git push origin vX.Y.Z`
4. Watch `.github/workflows/release.yml`. The `winget` job opens/updates
   the WinGet PR after the GitHub Release is published; the `snap` job
   publishes to the Snap Store when credentials exist. The Flatpak job
   pins the manifest to the tag/commit automatically for the bundle.

Prerelease tags (`vX.Y.Z-rc.N`) produce a prerelease GitHub Release and skip
WinGet and Snap Store submissions (the Windows installer keeps a numeric
version info (`VersionInfoVersion`), so its `.exe` stays valid);
`workflow_dispatch` builds artifacts only. Snap Store publishing is guarded
by both the credentials secret and a non-prerelease tag.

## One-time setup: WinGet

Initial submissions (v1.2.1): `microsoft/winget-pkgs` PR #504443 (the
releaser action can only *update* existing packages, so the first version
is a manual PR — manifests validated with `winget validate`), and
Flathub PR `flathub/flathub` #11595. After those merge, the jobs below
keep both stores current automatically.

The WinGet package manifest MUST carry a `PrivacyUrl` pointing at a public
privacy policy (WinGet policy 1.5.1):

```yaml
PrivacyUrl: https://github.com/EgorKonstrukt/IOViewPro/blob/master/PRIVACY.md
```

The open initial PR `microsoft/winget-pkgs#504443` still needs that field
added to its `manifests/e/EgorKonstrukt/IOViewPro/<version>/EgorKonstrukt.IOViewPro.locale.en-US.yaml`
(the reviewer requested it before the PR can be merged). The policy text
lives in `PRIVACY.md` at the repository root; keep it at that path so the
URL stays stable across versions.

The `winget` job needs a GitHub token that can fork `microsoft/winget-pkgs`
and open a PR:

1. Create a classic Personal Access Token with the **`repo`** scope
   (fine-grained tokens are not accepted by the releaser for forks):
   https://github.com/settings/tokens/new?scopes=repo
2. Add it as a repository secret:
   `gh secret set WINGET_TOKEN --repo EgorKonstrukt/IOViewPro`
   (or Settings → Secrets → Actions in the web UI).

Every following release then submits itself. Manual alternative:
`wingetcreate update EgorKonstrukt.IOViewPro -u <installer-url> -t <token>`.

## One-time setup: Snap Store

1. Reserve the name `ioviewpro` and register the app once at
   https://snapcraft.io/ (first submission may need publisher verification
   and changing `grade: devel` → `stable` in `snapcraft.yaml` after review).
2. Export login credentials and store them as a secret:

   ```bash
   snapcraft login            # interactive, your Ubuntu One account
   snapcraft export-login --snaps=ioviewpro creds.txt
   gh secret set SNAPCRAFT_STORE_CREDENTIALS --repo EgorKonstrukt/IOViewPro < creds.txt
   rm creds.txt
   ```

Until the secret exists, CI still builds the `.snap` and attaches it to
the GitHub Release (install with `sudo snap install --dangerous`).

## One-time setup: Flathub

Flathub apps are submitted as a pull request; after the first acceptance,
version bumps are one-line manifest PRs. The release bundle in every
GitHub Release can be installed today without Flathub:

```bash
flatpak install ./IOViewPro-vX.Y.Z-x86_64.flatpak
```

To submit to Flathub:

1. Fork `flathub/flathub`, copy
   `packaging/flatpak/io.github.EgorKonstrukt.IOViewPro.yml` to the fork
   root, make sure its `tag`/`commit` pin the released commit.
2. Open a "New app: IOViewPro" pull request and follow the review-bot
   comments (screenshots come from the AppStream metainfo).
3. After acceptance, bump `tag`/`commit` in the manifest on each release.

## Verifying a build in WSL (Ubuntu)

The Linux packaging was verified end-to-end under WSL2/Ubuntu 24.04:

```bash
sudo apt install cmake ninja-build g++ patchelf dpkg-dev \
  libgl1-mesa-dev libegl1-mesa-dev libxkbcommon-dev libxkbcommon-x11-0 \
  libfontconfig1-dev libdbus-1-dev libxcb-cursor0 libxcb-icccm4 \
  libxcb-keysyms1 libxcb-xkb1 libxcb-xinerama0
# Qt 6.8 via aqtinstall (or distro qt6-base-dev >= 6.4)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$QT_PREFIX
cmake --build build && QT_QPA_PLATFORM=offscreen ctest --test-dir build
bash tools/package-linux.sh --qt $QT_PREFIX --build build --version X.Y.Z --out dist --all
# smoke-test each artifact: tarball bin, `dpkg -i` .deb, AppImage --appimage-extract
appstreamcli validate --no-net packaging/io.github.EgorKonstrukt.IOViewPro.metainfo.xml
desktop-file-validate packaging/io.github.EgorKonstrukt.IOViewPro.desktop
```

`tools/package-linux.sh` fails loudly if a runtime library is missing
from the build environment, so a green local run means the bundles are
complete for a clean system.

## Windows installer note

`tools/package-inno.ps1` passes absolute paths to ISCC: Inno resolves
relative `[Files]` paths against the `.iss` directory, which silently
broke the release installer before 1.2.1 (the step was best-effort and
the Setup.exe never reached GitHub Releases). The release workflow now
fails if `IOViewPro-Setup-<v>-x64.exe` is missing.
