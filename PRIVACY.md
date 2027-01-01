# IOViewPro Privacy Policy

IOViewPro is a desktop application that runs entirely on your own machine. It
has no accounts, no telemetry, and no analytics, and it does not send data to
the developer or to any third party.

- **Effective date:** 2027-01-01
- **Applies to:** the IOViewPro desktop application for Windows and Linux,
  distributed via GitHub Releases, WinGet, Snap, Flatpak, and the release
  archives and installers published alongside them.
- **Scope note:** this policy covers the application itself. GitHub hosts the
  releases and the source repository, and GitHub's own privacy statement
  applies to your use of GitHub.

## What IOViewPro does not do

- No telemetry, crash reporting, or usage analytics.
- No user accounts, logins, or cloud service.
- No advertising, tracking pixels, or third-party SDKs that collect data.
- No data is transmitted to the developer or to any third party.

The application makes no network connection unless you start one: you choose
the endpoint in the connection panel, and the only traffic that leaves your
machine is the traffic you configured.

## Data stored on your device

IOViewPro keeps its preferences locally in Qt's settings store (`QSettings`,
which is the Windows registry on Windows and a configuration file under your
home directory on Linux). The stored values are window geometry, connection
settings for the ports and endpoints you used, your macro definitions, your
custom controller widgets, and your MCP server preferences. They never leave
your machine. Removing the application's settings (or uninstalling and
clearing the settings data) deletes them.

## Files you create

IOViewPro writes files only where you tell it to:

- **TSV session logs** — text logs started and stopped by you.
- **Binary captures (`.iovcap`)** — lossless recordings you save.
- **Exports** — TXT/CSV exports and any other file you choose to save.

These files are ordinary files on your storage, under your control. Nothing
uploads them anywhere.

## Network traffic

- **Serial/COM and USB devices** are accessed directly through your operating
  system; no network is involved.
- **TCP client, TCP server, and UDP** open connections only to the addresses
  and ports you enter in the connection panel. Whatever you send is sent to
  that endpoint, and whatever arrives comes from it.
- **MCP server (optional, off by default)** — the HTTP endpoint binds to
  `127.0.0.1` only, so it is reachable from your own machine and not from the
  network. The stdio mode (`--mcp-stdio`) talks to the parent process over
  standard input/output. If you enable MCP, the client you point at it decides
  what it reads from IOViewPro; IOViewPro itself does not forward anything
  anywhere else.

## Third-party components

IOViewPro is built with Qt and bundles the qlementine-icons artwork
(MIT-licensed). Neither collects data. The packaged distributions (installers,
Snap, Flatpak, AppImage, `.deb`, portable archives) contain only the
application and its Qt runtime libraries.

## Changes to this policy

If the data practices described here ever change, this file will be updated in
the repository before the change ships, and the effective date above will be
advanced.

## Contact

Questions or concerns: open an issue at
https://github.com/EgorKonstrukt/IOViewPro/issues.
