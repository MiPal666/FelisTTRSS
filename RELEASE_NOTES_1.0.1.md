# FelisTTRSS 1.0.1

Security and stability update for Sailfish OS (aarch64).

## Changes

- Require HTTPS with certificate validation and TLS 1.2 or newer for Tiny Tiny RSS API connections; reject API redirects.
- Move login details to owner-only Sailfish Secrets protected by the device lock, with verified migration and recoverable account replacement.
- Restrict configuration access, remove the backup declaration and sensitive API diagnostic logging.
- Restore browser profile recovery, limit recovery backup retention and set a 32 MiB Gecko HTTP disk cache target.
- Keep article titles at normal font weight and preserve Unread/All and Read later workflows.
- Improve notification layout for display cutouts, update Czech and English security texts, and display the packaged version in About only.

## Upgrading

The existing account is migrated automatically. Sailfish may request permission or device authentication on first launch. Ensure you know your login details before upgrading. Old backups may contain plaintext credentials; protect or remove them separately. HTTPS with a trusted server certificate is now required; configure the final API server URL if your old URL redirects.

## Validation

Development builds on Jolla Phone 2026 passed 22 automated regression cases (12 network/TLS and 10 Secrets), normal functional checks, and simulated browser profile recovery. Actual power loss, Secrets daemon outage, sustained cache eviction, independent cookie/site-data clearing and notification layout were not independently tested.

## Known issue

Rarely, the application may fail to reopen from the launcher. Restarting Lipstick has restored operation on the maintainer's device; a phone reboot is another recovery option. Save other work before restarting the graphical session. The underlying cause is not confirmed. This issue predates 1.0.1. Do not disable Sailjail or remove the profile lock as a workaround.
