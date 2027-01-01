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
settings for the ports and endpoints you used, your auto-reconnect preference,
view preferences (view mode, timestamps, line wrap, relative timestamps, hex
bytes per row), your macro definitions, your custom controller widgets, capture
trigger rules (pattern, options and output paths), and your MCP server
preferences. They never leave your machine.

## Uninstalling

Uninstalling IOViewPro does not delete the stored preferences: on Windows they
remain in the registry under `HKCU\Software\IOViewPro\IOViewPro`, and on Linux
in the Qt configuration file in your home directory. You can remove them
manually at any time (delete that registry key or config file).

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
- **Outbound modes (TCP client, UDP remote)** open connections only to the
  addresses and ports you enter in the connection panel. Whatever you send is
  sent to that endpoint, and whatever arrives comes from it.
- **Listening modes (TCP server, UDP listen)** bind the port you choose and
  accept inbound connections or datagrams from any peer that can reach your
  machine on that port, so only use them on networks you trust.
- **MCP server (optional, off by default)** — the HTTP endpoint binds to
  `127.0.0.1` only, so it is reachable from your own machine and not from the
  network. The stdio mode (`--mcp-stdio`) talks to the parent process over
  standard input/output. Once you enable the MCP server, IOViewPro remembers
  that choice and restarts the localhost listener on later launches until you
  turn it off. If you enable MCP, the client you point at it decides what it
  reads from IOViewPro; IOViewPro itself does not forward anything anywhere
  else.

## Third-party components

IOViewPro is built with Qt and bundles the qlementine-icons artwork
(MIT-licensed) and the vendored Lua 5.5 (MIT, statically linked). None of them
collect data. The packaged distributions (installers, Snap, Flatpak, AppImage,
`.deb`, portable archives) contain the application (including its embedded Lua
runtime), the Qt runtime libraries, the supporting system libraries each
packager bundles (or the KDE runtime for the Flatpak), and the MSVC runtime in
the Windows installer.

## Changes to this policy

If the data practices described here ever change, this file will be updated in
the repository before the change ships, and the effective date above will be
advanced.

## Contact

Questions or concerns: open an issue at
https://github.com/EgorKonstrukt/IOViewPro/issues.
