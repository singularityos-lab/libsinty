# libsinty

> [!IMPORTANT]
> Report bugs and request features in the
> [Singularity Desktop tracker](https://github.com/singularityos-lab/singularity-desktop/issues/new/choose).

The application and system framework for [Foundation](https://github.com/mirkobrombin/foundation) apps on the Singularity Desktop and Sinty OS.

One workspace, one library package per area. An app depends only on the packages it uses.

| Package | Directory | Contains |
|---|---|---|
| `sinty` | `sinty` | Runtime, windows, dialogs, widgets, motion, theme, D-Bus and settings |
| `sinty.system` | `system` | System facts, configuration files, firewall, updates, thumbnails |
| `sinty.services` | `services` | Clients for system services: power, audio, network, time, colour profiles |
| `sinty.collections` | `collections` | Native-backed numeric and byte vectors |
| `sinty.numeric` | `numeric` | Numeric helpers and processor count |
| `sinty.vector` | `vector` | Vector shapes and drawing |
| `sinty.imaging` | `imaging` | Image processing, one thread per processor |
| `sinty.keychain` | `keychain` | Secrets through the Secret Service |
| `sinty.equations` | `equations` | Equation parsing, numbering and speech |
| `sinty.xml` | `xml` | XML trees read the way GLib's markup parser reads them |
| `sinty.json` | `json` | JSON values read and written the way json-glib reads and writes them |
| `sinty.sqlite` | `sqlite` | SQLite connections, statements and functions |
| `sinty.qr` | `qr` | QR code encoding and drawing |
| `sinty.charts` | `charts` | Trend lines and statistics for charts |
| `sinty.plugins` | `plugins` | The signed plugin catalog and per-app plugin folders |
| `sinty.fibercore` | `fibercore` | Work with a stack of its own that pauses and goes on, without a main loop |
| `sinty.fibers` | `fibers` | Pausable work on the interface thread: waits, sleeps, answers and worker jobs |
| `sinty.streams` | `streams` | Files, sockets, TLS, compression and processes that pause a fiber while they wait |
| `sinty.live` | `live` | Live editing sessions between people on a network, through a cloud folder or nearby |
| `sinty.printing` | `printing` | Print dialog and jobs that a program draws page by page |
| `sinty.cloud` | `cloud` | Cloud drives for apps: provider drives and drives made by the program |
| `sinty.websocket` | `websocket` | WebSocket client and server connections that pause a fiber while they wait |
| `sinty.i18n` | `i18n` | Translated strings and placeholders |
| `sinty.textrecognition` | `textrecognition` | Text recognition in images and a view with selectable text |
| `sinty.drawing` | `drawing` | Pictures, patterns, fonts and text layouts shared by the creative apps |
| `sinty.appcore` | `appcore` | Settings, variants, addresses, HTTP sessions and local servers, bus calls, clipboard and file choices for applications |
| `sinty.disks` | `disks` | Drives, partitions and volumes of UDisks2 as shared handles, with their properties and calls |
| `sinty.pdf` | `pdf` | PDF reading, writing, signing, redaction and archival conversion |
| `sinty.pdfengine` | `pdfengine` | PDF documents, pages, forms, annotations and signatures as shared handles over `sinty.pdf` |
| `sinty.poppler` | `poppler` | PDF pages drawn, searched and selected with poppler-glib |
| `sinty.pdfpreview` | `pdfpreview` | The first page of a PDF document as an icon |
| `sinty.collab` | `collab` | Shared documents, texts, records and sessions with other people as shared handles |
| `sinty.print` | `print` | Printing over IPP: printers, options, media sizes and jobs |
| `sinty.markup` | `markup` | Image markup editor: shapes, text, redaction and crop |
| `sinty.media` | `media` | Audio and video playback through GStreamer, with a player view |

The style sheets come from [libsingularity](https://github.com/singularityos-lab/libsingularity), where they also build the GTK theme: the `sinty.style` package lives next to them in `src/`.

## Layout

Packages resolve their siblings by path. Check out the repositories side by side:

```plain
libsinty/
libsingularity/
sit/            (branch foundation)
```

## Building

```bash
foundation check .
foundation test sinty
```

## License

[LGPL-2.1-only](LICENSE).
