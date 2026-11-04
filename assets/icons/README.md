# Button icons — qlementine-icons

All toolbar/button artwork comes from
[qlementine-icons](https://github.com/oclero/qlementine-icons) by Olivier Cléro
(MIT license, 900+ icons for Qt desktop applications).

## How it works

- `src/ui/IconLoader` loads **logical** names (`"connect"`, `"save"`, …) from
  the Qt resource `:/icons/<name>.svg`, falling back to `QStyle` standard
  pixmaps when a file is missing. The UI never breaks on a missing icon.
- This directory ships **fallback** SVGs (same filenames, same 16×16 outline
  style) so the project builds offline.
- `tools/fetch-icons.ps1` / `tools/fetch-icons.sh` clone the upstream repo and
  **overwrite** these files with the authoritative artwork. Run them whenever
  you want a pixel-perfect refresh; the mapping table lives inside the scripts.

## Refresh

```powershell
powershell -ExecutionPolicy Bypass -File tools\fetch-icons.ps1
```

```bash
./tools/fetch-icons.sh
```

## Current logical → upstream mapping (verified 2026-11-04, 18/18)

| Logical (`:/icons/…`) | Upstream file | Note |
|---|---|---|
| connect | `link.svg` | closest concept: linked |
| disconnect | `link-break.svg` | closest concept: unlinked |
| serial | `cpu.svg` | closest concept: MCU chip (no UART glyph upstream) |
| refresh | `update.svg` | standard refresh glyph |
| usb | `usb-key.svg` | only USB glyph upstream |
| pause/play/stop/send/filter/clear/… | exact names | direct matches |

Exact filename wins over qualified variants (`filter.svg` beats
`funnel.svg`); ties break alphabetically. Files not found upstream keep the
offline fallback committed here, so the UI never breaks.

## Attribution

qlementine-icons © Olivier Cléro, MIT. Vendored files keep the upstream
license header; see `third_party/qlementine-icons/LICENSE` after fetching.
Full gallery: <https://oclero.github.io/qlementine-icons/>.
