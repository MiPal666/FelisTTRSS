# FelisTTRSS 1.0.3

Stability update for Sailfish OS (aarch64).

## Changes

- Fix intermittent failure to reopen after closing the application by explicitly completing the main-window shutdown.
- Refresh the Qt hostname cache after detected network changes, including split-DNS Wi-Fi/mobile transitions, without restarting the application.
- Improve recovery after connection failures and show localized network/timeout errors.
- Preserve HTTPS certificate validation, TLS 1.2 minimum, redirect rejection, Sailfish Secrets and profile protection.
- Disable lifecycle diagnostic logging by default; optional local diagnostics remain available.

## Known limitation

If the network is disabled while the application is open, closing it may take several seconds while the system DNS resolver finishes. An immediate relaunch during that interval may fail. Wait for the previous instance to exit, then reopen. In device tests the process exited cleanly; waiting 30 seconds before relaunch worked. Offline startup may show the login page. No offline reading support is added.

## Validation

The 1.0.3-1 candidate passed functional Wi-Fi/mobile transitions, offline recovery, normal and pending-request shutdown, and reopening after shutdown on Jolla Phone 2026. See LIFECYCLE-TEST.md for the test history and known limitation. The final clean-build RPM passed installation and smoke tests, including a clean process exit. JavaScript API regression passed 7/7. Standalone TLS and Secrets regression suites were not rerun for this release. See LIFECYCLE-TEST.md for the final package checksum.
