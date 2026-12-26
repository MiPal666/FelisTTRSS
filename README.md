# FelisTTRSS

FelisTTRSS is a Sailfish OS client for [Tiny Tiny RSS](https://tt-rss.org/),
written in Qt/QML and using the Tiny Tiny RSS JSON API.

It is a Sailfish-focused derivative of the original **TTRss** application by
Hauke Schade (`cnlpete`). The original project is available at
https://github.com/cnlpete/ttrss.

Release version: **1.0.3** (RPM **1.0.3-1**, aarch64).

## Highlights

- categories, feeds and article lists
- unread/all filtering
- **Read later** queue based on starred articles
- mark read/unread and star/unstar actions, including multi-select
- feed icons from Tiny Tiny RSS, with a generic RSS fallback when no icon is available
- inline article images and image attachments
- built-in article browser with persistent cookies/site data
- browser text zoom: 100 / 125 / 150 / 175 %
- open the current article in the external browser
- one-shot browser data cleanup from Settings
- Sailfish cover support
- Czech translation maintained with FelisTTRSS

## Requirements

- Sailfish OS
- a working Tiny Tiny RSS installation with the JSON API enabled, HTTPS and a trusted certificate (TLS 1.2 or newer)
- `sailfish-components-webview-qt5`
- `sailfishsecretsdaemon`

FelisTTRSS is developed and tested on Sailfish OS 5.x / aarch64.

## Install via Harpoon

Open [Harpoon](https://github.com/JuhaniLehtimaeki/Harpoon), choose **Scan QR code** and scan the code below to add the application and receive future updates from GitHub Releases. Alternatively, add the [repository URL](https://github.com/MiPal666/FelisTTRSS) manually.

<img src="docs/harpoon-qr.svg" alt="Harpoon QR code for FelisTTRSS" width="222">

## Building

See [BUILDING.md](BUILDING.md).

## Privacy

FelisTTRSS has no analytics or telemetry. Since 1.0.1, the server address and
login credentials are stored in owner-only Sailfish Secrets protected by the
device lock. Existing credentials are migrated after verified read-back.
The configuration holds preferences and opaque secret references. Older backups
may still contain plaintext credentials. The embedded browser stores its own
cookies, site data and cache; HTTP disk cache has a 32 MiB target.

See [PRIVACY.md](PRIVACY.md) for details.

## Known limitation

Version 1.0.3 fixes the intermittent retained process after closing the main
window and refreshes the Qt DNS cache when a network change is detected.

If connectivity is disabled while FelisTTRSS is running, closing it can take
several seconds while a pending system DNS lookup finishes. Immediately
reopening it during that interval may fail to start a new instance. Wait for
the previous instance to finish (about 10 seconds in the observed tests; allow
30 seconds if needed), then open the app again. No persistent leftover process
was observed in this scenario. An offline launch may show the login page
until connectivity is restored. No offline reading support is added by this
release. Do not remove the profile lock or disable Sailjail.

## Project

Repository and issue tracker:

- https://github.com/MiPal666/FelisTTRSS
- https://github.com/MiPal666/FelisTTRSS/issues

Current FelisTTRSS maintenance and modifications:

- Michal Kasík / Feliscatus (2026)

## Upstream and contributors

FelisTTRSS is based on the original TTRss application by Hauke Schade.
Original author and contributor credits are retained in
[CONTRIBUTORS.md](CONTRIBUTORS.md), the application About page and source
copyright notices.

The public FelisTTRSS tree is Sailfish-only; legacy Harmattan and Ubuntu Touch
packaging/UI files from the upstream repository are intentionally not carried
in this fork.

## Translations

English is the source language. Czech is maintained with FelisTTRSS.
Translations inherited from upstream are retained; newly added strings may
fall back to English until translated.

## License

FelisTTRSS is free software distributed under the GNU General Public License,
version 2 or, at your option, any later version (**GPL-2.0-or-later**).
See [LICENSE.txt](LICENSE.txt). Google Material Icons are licensed under
[Apache License 2.0](images/resources/material/LICENSE).

FelisTTRSS modifications by Michal with the assistance of Klára (AI).

More Felis applications: https://apps.feliscatus.cz
